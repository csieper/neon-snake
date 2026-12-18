#ifndef WORLD_H
#define WORLD_H

#include <stdbool.h>
#include "game_types.h"

/*
 * world.h - Infinite World 16x16 chunk manager (v8.0).
 *
 * Coordinates (wx, wy) are signed integers supporting negative, zero, and positive
 * positions. Floor division and Euclidean modulo guarantee uniform 16x16 chunk
 * boundaries across all four quadrants.
 */

/* Floor division and positive modulo (always in [0, b-1] for b > 0). */
int world_floor_div(int a, int b);
int world_floor_mod(int a, int b);

/* Coordinate conversions between world cells and chunk/local indices. */
void world_cell_to_chunk(int wx, int wy, int *out_cx, int *out_cy);
void world_cell_to_local(int wx, int wy, int *out_lx, int *out_ly);
void world_chunk_origin(int cx, int cy, int *out_ox, int *out_oy);

/* Lifecycle: initialize and free the entire hash table of dynamically allocated chunks. */
void world_init(InfiniteWorld *world, unsigned int seed);
void world_free(InfiniteWorld *world);

/* Chunk lookup and dynamic generation. */
WorldChunk *world_find_chunk(const InfiniteWorld *world, int cx, int cy);
WorldChunk *world_get_or_create_chunk(InfiniteWorld *world, int cx, int cy);

/* Generate missing chunks near the player's head and unload distant unoccupied chunks. */
void world_update(InfiniteWorld *world, const Snake *player);
void world_update_with_snakes(InfiniteWorld *world, const Snake *player, const Snake *ai_snakes, int ai_count);

/* Returns true if any segment of `snake` currently occupies chunk (cx, cy). */
bool world_chunk_has_snake(int cx, int cy, const Snake *snake);

/* Cell and food access in signed world coordinates. */
CellType world_get_cell(const InfiniteWorld *world, int wx, int wy);
bool world_find_food_at(InfiniteWorld *world, int wx, int wy,
                        WorldChunk **out_chunk, int *out_index);
void world_remove_food(WorldChunk *chunk, int index);
bool world_add_food(WorldChunk *chunk, Point world_pos, FoodType type, OrbSize size);

/* Iterate over every currently loaded chunk (returns false if none). */
typedef void (*WorldChunkVisitor)(const WorldChunk *chunk, void *user_data);
void world_for_each_chunk(const InfiniteWorld *world, WorldChunkVisitor visitor, void *user_data);

#endif /* WORLD_H */
