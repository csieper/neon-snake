#include <stdlib.h>
#include "map.h"

static bool is_in_safe_zone(int x, int y, Point center, int radius) {
    int dx = x - center.x;
    int dy = y - center.y;
    if (dx < 0) dx = -dx;
    if (dy < 0) dy = -dy;
    return (dx + dy) <= radius;
}

bool map_init(GameMap *map, int width, int height) {
    if (!map) return false;
    if (width < MIN_MAP_SIZE || height < MIN_MAP_SIZE) return false;

    map_free(map);

    map->width = width;
    map->height = height;
    map->has_food = false;
    map->food_pos.x = -1;
    map->food_pos.y = -1;

    map->grid = (CellType **)malloc((size_t)height * sizeof(CellType *));
    if (!map->grid) {
        map->width = 0;
        map->height = 0;
        return false;
    }

    for (int y = 0; y < height; y++) {
        map->grid[y] = (CellType *)calloc((size_t)width, sizeof(CellType));
        if (!map->grid[y]) {
            for (int prev = 0; prev < y; prev++) {
                free(map->grid[prev]);
            }
            free(map->grid);
            map->grid = NULL;
            map->width = 0;
            map->height = 0;
            return false;
        }
    }

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            if (x == 0 || y == 0 || x == width - 1 || y == height - 1) {
                map->grid[y][x] = CELL_WALL;
            } else {
                map->grid[y][x] = CELL_EMPTY;
            }
        }
    }

    return true;
}

void map_free(GameMap *map) {
    if (!map) return;

    if (map->grid) {
        for (int y = 0; y < map->height; y++) {
            free(map->grid[y]);
        }
        free(map->grid);
        map->grid = NULL;
    }

    map->width = 0;
    map->height = 0;
    map->has_food = false;
    map->food_pos.x = -1;
    map->food_pos.y = -1;
}

void map_generate_obstacles(GameMap *map, float obstacle_ratio, Point player_spawn, Point ai_spawn, int safe_radius) {
    if (!map || !map->grid) return;

    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            if (x == 0 || y == 0 || x == map->width - 1 || y == map->height - 1) {
                map->grid[y][x] = CELL_WALL;
            } else {
                map->grid[y][x] = CELL_EMPTY;
            }
        }
    }

    if (obstacle_ratio <= 0.0f) return;

    int inner_w = map->width - 2;
    int inner_h = map->height - 2;
    if (inner_w <= 0 || inner_h <= 0) return;

    int target_obstacles = (int)((float)(inner_w * inner_h) * obstacle_ratio);
    int placed = 0;
    int attempts = 0;
    int max_attempts = inner_w * inner_h * 10;

    while (placed < target_obstacles && attempts < max_attempts) {
        int rx = 1 + (rand() % inner_w);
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
            if (c == CELL_FOOD || c == CELL_BOOSTER ||
                c == CELL_PLAYER_HEAD || c == CELL_PLAYER_BODY ||
                c == CELL_AI_HEAD || c == CELL_AI_BODY) {
                map->grid[y][x] = CELL_EMPTY;
            }
        }
    }
}

void map_sync_entities(GameMap *map, const Snake *player, const Snake *ai_snakes, int ai_count,
                       const BoosterManager *booster, Point food_pos, bool has_food) {
    if (!map || !map->grid) return;

    map_clear_dynamic_entities(map);

    if (has_food && map_is_inside(map, food_pos.x, food_pos.y) &&
        map->grid[food_pos.y][food_pos.x] == CELL_EMPTY) {
        map->grid[food_pos.y][food_pos.x] = CELL_FOOD;
    }

    if (booster && booster->active && map_is_inside(map, booster->pos.x, booster->pos.y) &&
        map->grid[booster->pos.y][booster->pos.x] == CELL_EMPTY) {
        map->grid[booster->pos.y][booster->pos.x] = CELL_BOOSTER;
    }

    if (player && player->alive) {
        for (int i = player->length - 1; i >= 0; i--) {
            Point seg = player->segments[i];
            if (map_is_inside(map, seg.x, seg.y)) {
                map->grid[seg.y][seg.x] = (i == 0) ? CELL_PLAYER_HEAD : CELL_PLAYER_BODY;
            }
        }
    }

    if (ai_snakes && ai_count > 0) {
        for (int a = 0; a < ai_count; a++) {
            const Snake *ai = &ai_snakes[a];
            if (!ai->alive) continue;
            for (int i = ai->length - 1; i >= 0; i--) {
                Point seg = ai->segments[i];
                if (map_is_inside(map, seg.x, seg.y)) {
                    map->grid[seg.y][seg.x] = (i == 0) ? CELL_AI_HEAD : CELL_AI_BODY;
                }
            }
        }
    }
}

static bool pick_random_empty_cell(const GameMap *map, Point *out_pos) {
    if (!map || !map->grid || !out_pos) return false;

    int inner_w = map->width - 2;
    int inner_h = map->height - 2;
    if (inner_w <= 0 || inner_h <= 0) return false;

    int total_inner = inner_w * inner_h;
    int start_idx = rand() % total_inner;

    for (int offset = 0; offset < total_inner; offset++) {
        int idx = (start_idx + offset) % total_inner;
        int x = 1 + (idx % inner_w);
        int y = 1 + (idx / inner_w);
        if (map->grid[y][x] == CELL_EMPTY) {
            out_pos->x = x;
            out_pos->y = y;
            return true;
        }
    }
    return false;
}

bool map_spawn_food(GameMap *map, Point *out_pos) {
    Point pos = { -1, -1 };
    if (!pick_random_empty_cell(map, &pos)) {
        map->has_food = false;
        return false;
    }
    map->food_pos = pos;
    map->has_food = true;
    map->grid[pos.y][pos.x] = CELL_FOOD;
    if (out_pos) *out_pos = pos;
    return true;
}

bool map_spawn_booster_pos(const GameMap *map, Point *out_pos) {
    return pick_random_empty_cell(map, out_pos);
}

bool map_is_inside(const GameMap *map, int x, int y) {
    if (!map) return false;
    return (x >= 0 && x < map->width && y >= 0 && y < map->height);
}

bool map_is_walkable_for_snake(const GameMap *map, int x, int y) {
    if (!map || !map->grid || !map_is_inside(map, x, y)) return false;
    CellType c = map->grid[y][x];
    return (c == CELL_EMPTY || c == CELL_FOOD || c == CELL_BOOSTER);
}
