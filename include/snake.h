#ifndef SNAKE_H
#define SNAKE_H

#include <stdbool.h>
#include "game_types.h"

LevelConfig snake_get_level_config(int level);
LevelConfig snake_get_game_config(const GameState *state);

bool  snake_is_opposite(Direction a, Direction b);
void  snake_dir_delta(Direction dir, int *dx, int *dy);
float snake_step_interval(const Snake *s, int level, bool is_ai);
void  snake_hold(Snake *s);
void  snake_advance(Snake *s, Point new_head, bool grow);

void  snake_visual_pos(const Snake *s, int i, float *fx, float *fy);

void snake_ensure_food(GameState *state);
void snake_drop_as_food(GameState *state, const Snake *s);
void snake_board_fill(const GameState *state, int *occupied, int *inner);
void snake_check_board_full(GameState *state);

void snake_init_for_level(GameState *state, int level, bool keep_progress);
void snake_handle_player_input(Snake *player, int ox, int oy, int cs);
void snake_step_player(GameState *state, float dt);
void snake_update_timers(GameState *state, float dt);


/* Continuous 360-degree movement; heading values are radians. */
void snake_continuous_update(
    Vec2f *positions,
    int length,
    float *heading,
    float target_heading,
    float speed,
    float segment_spacing,
    float dt);
#endif /* SNAKE_H */
