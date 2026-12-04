#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include "game_types.h"

/* 取得指定關卡（1 ~ MAX_LEVELS）的設定參數 */
LevelConfig snake_get_level_config(int level);

/* 初始化玩家蛇與關卡對應數量的 AI 蛇 */
void snake_init_for_level(GameState *state, int level, bool keep_progress);

/* 讀取鍵盤輸入並更新玩家期望轉向（禁止 180 度反向） */
void snake_handle_player_input(Snake *player);

/* 推進單條蛇一格移動並處理食物、道具與碰撞 */
void snake_step_player(GameState *state, float dt);

/* 更新無敵計時器與 AI 蛇重生冷卻 */
void snake_update_timers(GameState *state, float dt);

#endif /* SNAKE_H */
