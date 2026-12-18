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

/* Keep every BODY segment inside the arena. When a very long snake is squeezed together the
 * follow-the-leader movement can push its tail through a wall; the head is left alone so that
 * hitting a wall still counts as a collision. */
void  snake_clamp_body(Snake *s, const GameMap *map);

void snake_ensure_food(GameState *state);
void snake_drop_as_food(GameState *state, const Snake *s);   /* player death: ordinary small orbs */
void snake_drop_ai_as_food(GameState *state, const Snake *s); /* AI death: distinct AI-energy drops */
/* Drop segments [first, last) of a snake as small orbs. With avoid_snakes, cells that a snake
 * still occupies are skipped (used by Shrink, so orbs never appear under a body). */
void snake_drop_segments(GameState *state, const Snake *s, int first, int last, bool avoid_snakes);
void snake_board_fill(const GameState *state, int *occupied, int *inner);
void snake_check_board_full(GameState *state);

void snake_init_for_level(GameState *state, int level, bool keep_progress);
void snake_handle_player_input(Snake *player, int ox, int oy, int cs);
void snake_handle_player_input_world(Snake *player, float mouse_world_x, float mouse_world_y);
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
    float max_turn_rate,
    float dt);
#endif /* SNAKE_H */
