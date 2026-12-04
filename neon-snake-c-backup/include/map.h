#ifndef MAP_H
#define MAP_H

#include <stdbool.h>
#include "game_types.h"

/* 動態配置與釋放二維地圖網格（grid[y][x]） */
bool map_init(GameMap *map, int width, int height);
void map_free(GameMap *map);

/* 依關卡障礙物比例重設網格並隨機擺放障礙物（避開出生安全區） */
void map_generate_obstacles(GameMap *map, float obstacle_ratio, Point player_spawn, Point ai_spawn, int safe_radius);

/* 同步網格狀態（清除舊蛇身/食物/道具標記後重新寫入） */
void map_clear_dynamic_entities(GameMap *map);
void map_sync_entities(GameMap *map, const Snake *player, const Snake *ai_snakes, int ai_count,
                       const BoosterManager *booster, Point food_pos, bool has_food);

/* 在合法空格隨機生成一般食物或 Booster 位置 */
bool map_spawn_food(GameMap *map, Point *out_pos);
bool map_spawn_booster_pos(const GameMap *map, Point *out_pos);

/* 邊界與可通行查詢輔助函式 */
bool map_is_inside(const GameMap *map, int x, int y);
bool map_is_walkable_for_snake(const GameMap *map, int x, int y);

#endif /* MAP_H */
