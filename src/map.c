/*
 * map.c - the dynamic 2D grid, obstacles and random spawn helpers.
 * The grid is a CellType** built with malloc/calloc (no globals anywhere).
 */
#include <stdlib.h>
#include "map.h"

static bool is_in_safe_zone(int x, int y, Point center, int radius) {
    return (abs(x - center.x) + abs(y - center.y)) <= radius;
}

/* Border = wall, inside = empty. Shared by map_init and map_generate_obstacles. */
static void reset_grid(GameMap *map) {
    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            bool border = (x == 0 || y == 0 || x == map->width - 1 || y == map->height - 1);
            map->grid[y][x] = border ? CELL_WALL : CELL_EMPTY;
        }
    }
}

bool map_init(GameMap *map, int width, int height) {
    if (!map) return false;
    if (width < MIN_MAP_SIZE || height < MIN_MAP_SIZE) return false;

    map_free(map);   /* safe to call again for a new session */

    map->grid = (CellType **)malloc((size_t)height * sizeof(CellType *));
    if (!map->grid) return false;
    map->food_cap = width * height;
    map->foods = (FoodItem *)calloc((size_t)map->food_cap, sizeof(FoodItem));
    if (!map->foods) { free(map->grid); map->grid = NULL; return false; }

    for (int y = 0; y < height; y++) {
        map->grid[y] = (CellType *)calloc((size_t)width, sizeof(CellType));
        if (!map->grid[y]) {                       /* roll back on failure */
            for (int prev = 0; prev < y; prev++) free(map->grid[prev]);
            free(map->grid);
            free(map->foods);
            map->grid = NULL;
            map->foods = NULL;
            return false;
        }
    }

    map->width = width;
    map->height = height;
    map->food_count = 0;
    reset_grid(map);
    return true;
}

void map_free(GameMap *map) {
    if (!map) return;
    if (map->grid) {
        for (int y = 0; y < map->height; y++) free(map->grid[y]);
        free(map->grid);
        map->grid = NULL;
    }
    free(map->foods);
    map->foods = NULL;
    map->food_count = 0;
    map->food_cap = 0;
    map->width = 0;
    map->height = 0;
}

void map_generate_obstacles(GameMap *map, float obstacle_ratio, Point player_spawn,
                            Point ai_spawn, int safe_radius) {
    if (!map || !map->grid) return;
    reset_grid(map);
    if (obstacle_ratio <= 0.0f) return;

    int inner_w = map->width - 2;
    int inner_h = map->height - 2;
    if (inner_w <= 0 || inner_h <= 0) return;

    int target = (int)((float)(inner_w * inner_h) * obstacle_ratio);
    int placed = 0, attempts = 0, max_attempts = inner_w * inner_h * 10;

    while (placed < target && attempts < max_attempts) {
        int rx = 1 + (rand() % inner_w);            /* positions come from rand() */
        int ry = 1 + (rand() % inner_h);
        attempts++;
        if (map->grid[ry][rx] != CELL_EMPTY) continue;
        if (is_in_safe_zone(rx, ry, player_spawn, safe_radius)) continue;
        if (is_in_safe_zone(rx, ry, ai_spawn, safe_radius)) continue;
        map->grid[ry][rx] = CELL_OBSTACLE;
        placed++;
    }
}

void map_clear_dynamic_entities(GameMap *map) {
    if (!map || !map->grid) return;
    for (int y = 1; y < map->height - 1; y++) {
        for (int x = 1; x < map->width - 1; x++) {
            CellType c = map->grid[y][x];
            if (c != CELL_WALL && c != CELL_OBSTACLE) map->grid[y][x] = CELL_EMPTY;
        }
    }
}

static void mark_snake(GameMap *map, const Snake *s, CellType head, CellType body) {
    if (!s || !s->alive) return;

    for (int i = s->length - 1; i >= 0; i--) {
        Point p = s->segments[i];

        if (!map_is_inside(map, p.x, p.y)) continue;

        CellType current = map->grid[p.y][p.x];

        if (current == CELL_WALL || current == CELL_OBSTACLE)
            continue;

        map->grid[p.y][p.x] = (i == 0) ? head : body;
    }
}

void map_sync_entities(GameMap *map, const Snake *player, const Snake *ai_snakes, int ai_count,
                       const BoosterManager *booster) {
    if (!map || !map->grid) return;
    map_clear_dynamic_entities(map);

    for (int i = 0; i < map->food_count; i++) {
        Point f = map->foods[i].pos;
        if (map_is_inside(map, f.x, f.y) && map->grid[f.y][f.x] == CELL_EMPTY)
            map->grid[f.y][f.x] = CELL_FOOD;
    }

    if (booster && booster->active && map_is_inside(map, booster->pos.x, booster->pos.y) &&
        map->grid[booster->pos.y][booster->pos.x] == CELL_EMPTY)
        map->grid[booster->pos.y][booster->pos.x] = CELL_BOOSTER;

    mark_snake(map, player, CELL_PLAYER_HEAD, CELL_PLAYER_BODY);
    for (int a = 0; a < ai_count; a++)
        mark_snake(map, &ai_snakes[a], CELL_AI_HEAD, CELL_AI_BODY);
}

void map_sync_state(GameState *state) {
    if (!state) return;
    map_sync_entities(&state->map, &state->player, state->ai_snakes, state->active_ai_count,
                      &state->booster);
}

/* Scan from a random start so the pick is uniform-ish yet always finds a cell. */
static bool pick_random_empty_cell(const GameMap *map, Point *out_pos) {
    if (!map || !map->grid || !out_pos) return false;
    int inner_w = map->width - 2, inner_h = map->height - 2;
    if (inner_w <= 0 || inner_h <= 0) return false;

    int total = inner_w * inner_h;
    int start = rand() % total;
    for (int offset = 0; offset < total; offset++) {
        int idx = (start + offset) % total;
        int x = 1 + (idx % inner_w), y = 1 + (idx / inner_w);
        if (map->grid[y][x] == CELL_EMPTY) { *out_pos = (Point){ x, y }; return true; }
    }
    return false;
}

int map_food_index_at(const GameMap *map, int x, int y) {
    if (!map || !map->foods) return -1;
    for (int i = 0; i < map->food_count; i++)
        if (map->foods[i].pos.x == x && map->foods[i].pos.y == y) return i;
    return -1;
}

bool map_add_orb(GameMap *map, Point pos, FoodType type, OrbSize size) {
    if (!map || !map->foods || !map->grid || !map_is_inside(map, pos.x, pos.y)) return false;
    if (pos.x < 1 || pos.y < 1 || pos.x > map->width - 2 || pos.y > map->height - 2) return false;  /* not on the wall ring */
    if (map->grid[pos.y][pos.x] == CELL_WALL || map->grid[pos.y][pos.x] == CELL_OBSTACLE) return false;
    if (map->food_count >= map->food_cap) return false;
    if (map_food_index_at(map, pos.x, pos.y) >= 0) return false;      /* one orb per cell */
    map->foods[map->food_count++] = (FoodItem){ pos, type, size, (unsigned char)(rand() % ORB_COLOR_VARIANTS) };
    return true;
}

bool map_add_food(GameMap *map, Point pos, FoodType type) {
    return map_add_orb(map, pos, type, ORB_SMALL);
}

void map_remove_food(GameMap *map, int index) {
    if (!map || index < 0 || index >= map->food_count) return;
    map->foods[index] = map->foods[map->food_count - 1];             /* swap-remove, O(1) */
    map->food_count--;
}

bool map_spawn_orb(GameMap *map, FoodType type, OrbSize size, Point *out_pos) {
    Point pos;
    if (!pick_random_empty_cell(map, &pos)) return false;
    if (!map_add_orb(map, pos, type, size)) return false;
    map->grid[pos.y][pos.x] = CELL_FOOD;
    if (out_pos) *out_pos = pos;
    return true;
}

bool map_spawn_food(GameMap *map, FoodType type, Point *out_pos) {
    return map_spawn_orb(map, type, ORB_SMALL, out_pos);
}

bool map_spawn_booster_pos(const GameMap *map, Point *out_pos) {
    return pick_random_empty_cell(map, out_pos);
}

bool map_is_inside(const GameMap *map, int x, int y) {
    return map && x >= 0 && x < map->width && y >= 0 && y < map->height;
}

bool map_is_walkable_for_snake(const GameMap *map, int x, int y) {
    if (!map || !map->grid || !map_is_inside(map, x, y)) return false;
    CellType c = map->grid[y][x];
    return (c == CELL_EMPTY || c == CELL_FOOD || c == CELL_BOOSTER);
}

