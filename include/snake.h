#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include "game_types.h"

LevelConfig snake_get_level_config(int level);
/* Config actually used by the current game (endless mode: no obstacles, exactly 1 AI). */
LevelConfig snake_get_game_config(const GameState *state);

/* Shared helpers (used by the player code, the AI and the renderer). */
bool  snake_is_opposite(Direction a, Direction b);
void  snake_dir_delta(Direction dir, int *dx, int *dy);
float snake_step_interval(const Snake *s, int level, bool is_ai);  /* seconds per cell */
void  snake_hold(Snake *s);                        /* prev := current (no sliding) */
void  snake_advance(Snake *s, Point new_head, bool grow);  /* move one cell */

/* Where to draw segment i right now (cell units, interpolated with s->progress). */
void  snake_visual_pos(const Snake *s, int i, float *fx, float *fy);

/* Food helpers shared by the player, the AI and endless mode. */
void snake_ensure_food(GameState *state);                 /* keep at least one food on the map */
void snake_drop_as_food(GameState *state, const Snake *s); /* endless: dead body -> normal foods */
void snake_board_fill(const GameState *state, int *occupied, int *inner);
void snake_check_board_full(GameState *state);            /* endless: end when the board is full */

void snake_init_for_level(GameState *state, int level, bool keep_progress);
void snake_handle_player_input(Snake *player);
void snake_step_player(GameState *state, float dt);
void snake_update_timers(GameState *state, float dt);

#endif /* SNAKE_H */
