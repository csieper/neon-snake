#ifndef MAP_H
#define MAP_H

#include <stdbool.h>
#include "game_types.h"

/* Allocate / free the 2D grid (grid[y][x]) dynamically. */
bool map_init(GameMap *map, int width, int height);
void map_free(GameMap *map);

/* Reset the grid (walls on the border) and scatter obstacles with rand(),
 * keeping a safe zone around both spawn points. */
void map_generate_obstacles(GameMap *map, float obstacle_ratio, Point player_spawn,
                            Point ai_spawn, int safe_radius);

/* Rebuild the dynamic layer (food, booster, snakes) of the grid. */
void map_clear_dynamic_entities(GameMap *map);
void map_sync_entities(GameMap *map, const Snake *player, const Snake *ai_snakes, int ai_count,
                       const BoosterManager *booster);
void map_sync_state(GameState *state);   /* convenience wrapper over map_sync_entities */

/* Food list: any number of foods can be on the map (endless mode drops many). */
int  map_food_index_at(const GameMap *map, int x, int y);      /* -1 if none */
bool map_add_orb(GameMap *map, Point pos, FoodType type, OrbSize size);
bool map_add_food(GameMap *map, Point pos, FoodType type);     /* small orb */
void map_remove_food(GameMap *map, int index);

/* Pick a random empty cell for an orb / a booster (call map_sync_state first). */
bool map_spawn_orb(GameMap *map, FoodType type, OrbSize size, Point *out_pos);
bool map_spawn_food(GameMap *map, FoodType type, Point *out_pos);   /* small orb */
bool map_spawn_booster_pos(const GameMap *map, Point *out_pos);

bool map_is_inside(const GameMap *map, int x, int y);
bool map_is_walkable_for_snake(const GameMap *map, int x, int y);

#endif /* MAP_H */
