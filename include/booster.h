#ifndef BOOSTER_H
#define BOOSTER_H

#include "game_types.h"

/* Tick speed-boost timers and spawn a booster every BOOSTER_SPAWN_INTERVAL. */
void booster_update(GameState *state, float dt);

/* A snake picked up the booster on the map: apply its (rand()-chosen) effect. */
void booster_collect(GameState *state, Snake *snake);

/* A snake ate a special food: gold = short speed boost, red = +1 life. */
void booster_apply_food(Snake *snake, FoodType type);

#endif /* BOOSTER_H */
