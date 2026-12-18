/*
 * world.c - Infinite World 16x16 chunk manager (v8.0).
 *
 * Features:
 *   - Signed world coordinate system supporting negative, zero, and positive cells.
 *   - Proper floor division and Euclidean modulo so chunk boundaries are uniform
 *     across all four quadrants (e.g. -1 is local 15 of chunk -1, not local -1 of chunk 0).
 *   - Dynamic chunk allocation via malloc/calloc in a hash table (zero global variables).
 *   - Deterministic per-chunk obstacle and food generation seeded from (world.seed, cx, cy).
 *   - Safe chunk recycling: chunks beyond unload_radius are freed ONLY when no snake
 *     body segment occupies them.
 *
 * [AI-assisted: Gemini (Google), Dec 2026 - Infinite World chunk architecture,
 *  signed coordinate math, dynamic hash table, deterministic generation, and recycling.
 *  Verified with tests/world_test.c (headless).]
 */
#include <stdlib.h>
#include <string.h>
#include "world.h"

/* --------------------------------------------------------- coordinate math */

int world_floor_div(int a, int b) {
    int q = a / b;
    int r = a % b;
    if (r != 0 && ((r < 0) != (b < 0))) q--;
    return q;
}

int world_floor_mod(int a, int b) {
    int r = a % b;
    if (r < 0) r += (b < 0) ? -b : b;
    return r;
}

void world_cell_to_chunk(int wx, int wy, int *out_cx, int *out_cy) {
    if (out_cx) *out_cx = world_floor_div(wx, WORLD_CHUNK_SIZE);
    if (out_cy) *out_cy = world_floor_div(wy, WORLD_CHUNK_SIZE);
}

void world_cell_to_local(int wx, int wy, int *out_lx, int *out_ly) {
    if (out_lx) *out_lx = world_floor_mod(wx, WORLD_CHUNK_SIZE);
    if (out_ly) *out_ly = world_floor_mod(wy, WORLD_CHUNK_SIZE);
}

void world_chunk_origin(int cx, int cy, int *out_ox, int *out_oy) {
    if (out_ox) *out_ox = cx * WORLD_CHUNK_SIZE;
    if (out_oy) *out_oy = cy * WORLD_CHUNK_SIZE;
}

/* ------------------------------------------------------ local PRNG & hash */

static unsigned int chunk_hash_index(int cx, int cy) {
    unsigned int h = (unsigned int)cx * 73856093u ^ (unsigned int)cy * 19349663u;
    return h % (unsigned int)WORLD_HASH_BUCKETS;
}

static unsigned int mix_seed(unsigned int world_seed, int cx, int cy) {
    unsigned int h = world_seed;
    h ^= (unsigned int)cx * 0x9e3779b1u + 0x85ebca6bu;
    h ^= (unsigned int)cy * 0xc2b2ae35u + 0x27d4eb2fu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return (h == 0u) ? 1u : h;
}

static unsigned int rng_next(unsigned int *state) {
    unsigned int x = *state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *state = (x == 0u) ? 1u : x;
    return *state;
}

static bool is_origin_safe_zone(int wx, int wy) {
    return (abs(wx) + abs(wy)) <= WORLD_SPAWN_SAFE_RADIUS;
}

static int chebyshev_dist(int ax, int ay, int bx, int by) {
    int dx = abs(ax - bx);
    int dy = abs(ay - by);
    return (dx > dy) ? dx : dy;
}

/* --------------------------------------------------------------- lifecycle */

void world_init(InfiniteWorld *world, unsigned int seed) {
    if (!world) return;
    world_free(world);
    memset(world, 0, sizeof(*world));
    world->seed = (seed == 0u) ? 20261218u : seed;
    world->active_radius = WORLD_ACTIVE_RADIUS;
    world->unload_radius = WORLD_UNLOAD_RADIUS;
}

void world_free(InfiniteWorld *world) {
    if (!world) return;
    for (int i = 0; i < WORLD_HASH_BUCKETS; i++) {
        WorldChunk *cur = world->buckets[i];
        while (cur) {
            WorldChunk *next = cur->next;
            free(cur->foods);
            free(cur);
            cur = next;
        }
        world->buckets[i] = NULL;
    }
    world->chunk_count = 0;
}

/* -------------------------------------------------------- chunk generation */

static void populate_chunk(WorldChunk *chunk, unsigned int world_seed) {
    unsigned int rng = mix_seed(world_seed, chunk->cx, chunk->cy);
    int ox, oy;
    world_chunk_origin(chunk->cx, chunk->cy, &ox, &oy);

    for (int ly = 0; ly < WORLD_CHUNK_SIZE; ly++) {
        for (int lx = 0; lx < WORLD_CHUNK_SIZE; lx++) {
            chunk->cells[ly][lx] = CELL_EMPTY;
        }
    }

    int total_cells = WORLD_CHUNK_SIZE * WORLD_CHUNK_SIZE;
    int obstacle_target = (int)((float)total_cells * WORLD_CHUNK_OBSTACLE_RATIO);
    int placed = 0;
    int attempts = 0;
    int max_attempts = total_cells * 6;

    while (placed < obstacle_target && attempts < max_attempts) {
        int lx = (int)(rng_next(&rng) % (unsigned int)WORLD_CHUNK_SIZE);
        int ly = (int)(rng_next(&rng) % (unsigned int)WORLD_CHUNK_SIZE);
        int wx = ox + lx;
        int wy = oy + ly;
        attempts++;

        if (chunk->cells[ly][lx] != CELL_EMPTY) continue;
        if (is_origin_safe_zone(wx, wy)) continue;

        chunk->cells[ly][lx] = CELL_OBSTACLE;
        placed++;
    }

    int food_range = WORLD_CHUNK_FOOD_MAX - WORLD_CHUNK_FOOD_MIN + 1;
    int food_target = WORLD_CHUNK_FOOD_MIN + (int)(rng_next(&rng) % (unsigned int)food_range);
    int food_placed = 0;
    attempts = 0;

    while (food_placed < food_target && attempts < max_attempts) {
        int lx = (int)(rng_next(&rng) % (unsigned int)WORLD_CHUNK_SIZE);
        int ly = (int)(rng_next(&rng) % (unsigned int)WORLD_CHUNK_SIZE);
        int wx = ox + lx;
        int wy = oy + ly;
        attempts++;

        if (chunk->cells[ly][lx] != CELL_EMPTY) continue;
        if (wx == 0 && wy == 0) continue;

        bool duplicate = false;
        for (int i = 0; i < chunk->food_count; i++) {
            if (chunk->foods[i].pos.x == wx && chunk->foods[i].pos.y == wy) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;

        FoodType type = ((rng_next(&rng) % 100u) < (unsigned int)SPECIAL_STAR_CHANCE)
            ? FOOD_STAR : FOOD_NORMAL;
        OrbSize size = (type == FOOD_STAR)
            ? ORB_SMALL
            : (((rng_next(&rng) % 100u) < (unsigned int)ORB_CHANCE_MEDIUM)
                ? ORB_MEDIUM : ORB_SMALL);
        unsigned char color_idx = (unsigned char)(rng_next(&rng) % (unsigned int)ORB_COLOR_VARIANTS);

        if (chunk->food_count < chunk->food_cap) {
            chunk->foods[chunk->food_count++] = (FoodItem){
                (Point){ wx, wy }, type, size, color_idx
            };
            food_placed++;
        }
    }
}

WorldChunk *world_find_chunk(const InfiniteWorld *world, int cx, int cy) {
    if (!world) return NULL;
    unsigned int idx = chunk_hash_index(cx, cy);
    WorldChunk *cur = world->buckets[idx];
    while (cur) {
        if (cur->cx == cx && cur->cy == cy) return cur;
        cur = cur->next;
    }
    return NULL;
}

WorldChunk *world_get_or_create_chunk(InfiniteWorld *world, int cx, int cy) {
    if (!world) return NULL;
    WorldChunk *existing = world_find_chunk(world, cx, cy);
    if (existing) return existing;

    WorldChunk *chunk = (WorldChunk *)calloc(1, sizeof(WorldChunk));
    if (!chunk) return NULL;

    chunk->food_cap = WORLD_CHUNK_FOOD_CAP;
    chunk->foods = (FoodItem *)calloc((size_t)chunk->food_cap, sizeof(FoodItem));
    if (!chunk->foods) {
        free(chunk);
        return NULL;
    }

    chunk->cx = cx;
    chunk->cy = cy;
    populate_chunk(chunk, world->seed);

    unsigned int idx = chunk_hash_index(cx, cy);
    chunk->next = world->buckets[idx];
    world->buckets[idx] = chunk;
    world->chunk_count++;
    world->total_chunks_generated++;
    return chunk;
}

/* ----------------------------------------------------- occupancy & recycle */

bool world_chunk_has_snake(int cx, int cy, const Snake *snake) {
    if (!snake || !snake->alive || snake->length <= 0) return false;
    for (int i = 0; i < snake->length; i++) {
        int sx, sy;
        if (snake->continuous_initialized) {
            sx = (int)(snake->position[i].x >= 0.0f
                ? snake->position[i].x + 0.5f
                : snake->position[i].x - 0.5f);
            sy = (int)(snake->position[i].y >= 0.0f
                ? snake->position[i].y + 0.5f
                : snake->position[i].y - 0.5f);
        } else {
            sx = snake->segments[i].x;
            sy = snake->segments[i].y;
        }
        int scx, scy;
        world_cell_to_chunk(sx, sy, &scx, &scy);
        if (scx == cx && scy == cy) return true;
    }
    return false;
}

void world_update_with_snakes(InfiniteWorld *world, const Snake *player, const Snake *ai_snakes, int ai_count) {
    if (!world || !player) return;

    int hx = player->continuous_initialized
        ? (int)(player->position[0].x >= 0.0f
            ? player->position[0].x + 0.5f
            : player->position[0].x - 0.5f)
        : player->segments[0].x;
    int hy = player->continuous_initialized
        ? (int)(player->position[0].y >= 0.0f
            ? player->position[0].y + 0.5f
            : player->position[0].y - 0.5f)
        : player->segments[0].y;

    int pcx, pcy;
    world_cell_to_chunk(hx, hy, &pcx, &pcy);

    /* 1. Generate missing chunks inside active_radius. */
    int r = world->active_radius;
    for (int dy = -r; dy <= r; dy++) {
        for (int dx = -r; dx <= r; dx++) {
            world_get_or_create_chunk(world, pcx + dx, pcy + dy);
        }
    }

    /* 2. Recycle chunks strictly beyond unload_radius with no snake segment inside. */
    int ur = world->unload_radius;
    for (int i = 0; i < WORLD_HASH_BUCKETS; i++) {
        WorldChunk **pp = &world->buckets[i];
        while (*pp) {
            WorldChunk *cur = *pp;
            int dist = chebyshev_dist(cur->cx, cur->cy, pcx, pcy);
            bool occupied = world_chunk_has_snake(cur->cx, cur->cy, player);
            for (int a = 0; !occupied && a < ai_count; a++) {
                occupied = world_chunk_has_snake(cur->cx, cur->cy, &ai_snakes[a]);
            }

            if (dist > ur && !occupied) {
                *pp = cur->next;
                free(cur->foods);
                free(cur);
                world->chunk_count--;
                world->total_chunks_unloaded++;
            } else {
                pp = &cur->next;
            }
        }
    }
}

void world_update(InfiniteWorld *world, const Snake *player) {
    world_update_with_snakes(world, player, NULL, 0);
}

/* ----------------------------------------------------- cell & food queries */

CellType world_get_cell(const InfiniteWorld *world, int wx, int wy) {
    if (!world) return CELL_EMPTY;
    int cx, cy, lx, ly;
    world_cell_to_chunk(wx, wy, &cx, &cy);
    world_cell_to_local(wx, wy, &lx, &ly);

    WorldChunk *chunk = world_find_chunk(world, cx, cy);
    if (!chunk) return CELL_EMPTY;
    return chunk->cells[ly][lx];
}

bool world_find_food_at(InfiniteWorld *world, int wx, int wy,
                        WorldChunk **out_chunk, int *out_index) {
    if (!world) return false;
    int cx, cy;
    world_cell_to_chunk(wx, wy, &cx, &cy);
    WorldChunk *chunk = world_find_chunk(world, cx, cy);
    if (!chunk || !chunk->foods) return false;

    for (int i = 0; i < chunk->food_count; i++) {
        if (chunk->foods[i].pos.x == wx && chunk->foods[i].pos.y == wy) {
            if (out_chunk) *out_chunk = chunk;
            if (out_index) *out_index = i;
            return true;
        }
    }
    return false;
}

void world_remove_food(WorldChunk *chunk, int index) {
    if (!chunk || !chunk->foods || index < 0 || index >= chunk->food_count) return;
    chunk->foods[index] = chunk->foods[chunk->food_count - 1];
    chunk->food_count--;
}

bool world_add_food(WorldChunk *chunk, Point world_pos, FoodType type, OrbSize size) {
    if (!chunk || !chunk->foods || chunk->food_count >= chunk->food_cap) return false;
    int lx, ly;
    world_cell_to_local(world_pos.x, world_pos.y, &lx, &ly);
    if (chunk->cells[ly][lx] == CELL_OBSTACLE || chunk->cells[ly][lx] == CELL_WALL) return false;

    for (int i = 0; i < chunk->food_count; i++) {
        if (chunk->foods[i].pos.x == world_pos.x && chunk->foods[i].pos.y == world_pos.y)
            return false;
    }

    chunk->foods[chunk->food_count++] = (FoodItem){
        world_pos, type, size, (unsigned char)(rand() % ORB_COLOR_VARIANTS)
    };
    return true;
}

void world_for_each_chunk(const InfiniteWorld *world, WorldChunkVisitor visitor, void *user_data) {
    if (!world || !visitor) return;
    for (int i = 0; i < WORLD_HASH_BUCKETS; i++) {
        const WorldChunk *cur = world->buckets[i];
        while (cur) {
            visitor(cur, user_data);
            cur = cur->next;
        }
    }
}
