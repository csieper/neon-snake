#ifndef AI_SNAKE_H
#define AI_SNAKE_H

#include "game_types.h"

/* 更新所有 AI 蛇的決策、移動、碰撞與淘汰重生地點 */
void ai_snake_update(GameState *state, float dt);

#endif /* AI_SNAKE_H */
