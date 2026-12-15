#ifndef AI_SNAKE_H
#define AI_SNAKE_H

#include "game_types.h"

/* Decide, move and collide every AI snake (each on its own clock). */
void ai_snake_update(GameState *state, float dt);

/* Knock an AI snake out (it fades out, then respawns after a cooldown). */
void ai_snake_eliminate(GameState *state, int idx);

#endif /* AI_SNAKE_H */
