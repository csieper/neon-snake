#ifndef BOOSTER_H
#define BOOSTER_H

#include "game_types.h"

/*
 * Power-ups. Every effect exists exactly once:
 *
 *   power-ups (one lies on the map at a time, the TYPE is rolled with rand()):
 *     Speed Boost   faster for 5 s, score x1.5
 *     Shrink        cuts 3 segments off the tail; they drop as small orbs (never below 4 segments)
 *     Extra Life    +1 life (max 3)
 *   special orbs (classic mode only, they also feed the snake +1 like a small orb):
 *     Score Star    score x2 for 8 s
 *     Freeze        every AI snake stops for 3 s (only when the player eats it)
 */

/* Per frame: tick every effect timer, expire / spawn the power-up on the map. */
void booster_update(GameState *state, float dt);

/* A snake picked up the power-up lying on the map: apply its effect. */
void booster_collect(GameState *state, Snake *snake);

/* A snake ate a special orb (FOOD_STAR / FOOD_FREEZE); normal orbs do nothing here. */
void booster_apply_food(GameState *state, Snake *snake, FoodType type);

/* Score multiplier of a snake right now: x1 normally, x1.5 Speed Boost, x2 Score Star (not stacked). */
float booster_score_multiplier(const Snake *snake);

#endif /* BOOSTER_H */
