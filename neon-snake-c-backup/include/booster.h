#ifndef BOOSTER_H
#define BOOSTER_H

#include "game_types.h"

/* 更新 Booster 生成計時器、加速倒數與分數倍率 */
void booster_update(GameState *state, float dt);

/* 讓指定蛇吃下目前地圖上的 Booster 並套用隨機效果（rand() % 3） */
void booster_apply_random_effect(GameState *state, Snake *snake);

#endif /* BOOSTER_H */
