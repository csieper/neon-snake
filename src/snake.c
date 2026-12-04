#include <stdlib.h>
#include "raylib.h"
#include "snake.h"
#include "map.h"

static bool is_opposite_dir(Direction a, Direction b) {
    return (a == DIR_UP && b == DIR_DOWN) || (a == DIR_DOWN && b == DIR_UP) ||
           (a == DIR_LEFT && b == DIR_RIGHT) || (a == DIR_RIGHT && b == DIR_LEFT);
}

static void dir_delta(Direction dir, int *dx, int *dy) {
    *dx = 0; *dy = 0;
    if (dir == DIR_UP) *dy = -1;
    else if (dir == DIR_DOWN) *dy = 1;
    else if (dir == DIR_LEFT) *dx = -1;
    else if (dir == DIR_RIGHT) *dx = 1;
}

static bool is_cell_occupied(const Snake *s, int x, int y) {
    if (!s || !s->alive) return false;
    for (int i = 0; i < s->length; i++) {
        if (s->segments[i].x == x && s->segments[i].y == y) return true;
    }
    return false;
}

static Point find_safe_spawn(const GameState *state, Point preferred, Direction dir) {
    int dx = 0, dy = 0;
    dir_delta(dir, &dx, &dy);
    if (map_is_inside(&state->map, preferred.x, preferred.y) &&
        state->map.grid[preferred.y][preferred.x] != CELL_WALL &&
        state->map.grid[preferred.y][preferred.x] != CELL_OBSTACLE) {
        int tx = preferred.x - dx * 2, ty = preferred.y - dy * 2;
        if (map_is_inside(&state->map, tx, ty) &&
            state->map.grid[ty][tx] != CELL_WALL &&
            state->map.grid[ty][tx] != CELL_OBSTACLE) return preferred;
    }
    for (int y = 1; y < state->map.height - 1; y++) {
        for (int x = 1; x < state->map.width - 1; x++) {
            if (state->map.grid[y][x] != CELL_EMPTY || is_cell_occupied(&state->player, x, y)) continue;
            bool hit_ai = false;
            for (int i = 0; i < state->active_ai_count; i++) {
                if (is_cell_occupied(&state->ai_snakes[i], x, y)) { hit_ai = true; break; }
            }
            if (!hit_ai) return (Point){ x, y };
        }
    }
    return (Point){ state->map.width / 2, state->map.height / 2 };
}

static void setup_snake_body(Snake *s, Point head, Direction dir, int initial_len) {
    int dx = 0, dy = 0;
    dir_delta(dir, &dx, &dy);
    if (initial_len < MIN_SNAKE_LENGTH) initial_len = MIN_SNAKE_LENGTH;
    if (initial_len > MAX_SNAKE_SEGMENTS) initial_len = MAX_SNAKE_SEGMENTS;
    s->length = initial_len;
    s->dir = dir;
    s->next_dir = dir;
    s->alive = true;
    s->move_timer = 0.0f;
    s->respawn_timer = 0.0f;
    for (int i = 0; i < s->length; i++) {
        s->segments[i] = (Point){ head.x - dx * i, head.y - dy * i };
        s->prev_segments[i] = s->segments[i];
    }
}

LevelConfig snake_get_level_config(int level) {
    if (level <= 1) return (LevelConfig){ 1, 12, 0.16f, 0.03f, 1 };
    if (level == 2) return (LevelConfig){ 2, 18, 0.12f, 0.06f, 1 };
    return (LevelConfig){ 3, 25, 0.09f, 0.10f, 2 };
}

void snake_init_for_level(GameState *state, int level, bool keep_progress) {
    if (!state) return;
    if (level < 1) level = 1;
    if (level > MAX_LEVELS) level = MAX_LEVELS;
    state->current_level = level;
    if (!keep_progress) {
        state->score = 0;
        state->foods_eaten = 0;
        state->player.lives = INITIAL_LIVES;
    } else if (state->player.lives <= 0) {
        state->player.lives = INITIAL_LIVES;
    }
    state->player.invincible_timer = 0.0f;
    state->booster = (BoosterManager){ 0 };
    state->booster.score_multiplier = 1.0f;
    state->move_progress = 0.0f;

    LevelConfig cfg = snake_get_level_config(level);
    Point p_pref = { state->map.width / 4, state->map.height / 2 };
    Point a_pref = { (state->map.width * 3) / 4, state->map.height / 2 };
    map_generate_obstacles(&state->map, cfg.obstacle_ratio, p_pref, a_pref, 2);
    setup_snake_body(&state->player, find_safe_spawn(state, p_pref, DIR_RIGHT), DIR_RIGHT, 3);

    state->active_ai_count = cfg.ai_count;
    for (int i = 0; i < 2; i++) {
        state->ai_snakes[i] = (Snake){ 0 };
        state->ai_snakes[i].lives = 1;
        if (i < state->active_ai_count) {
            Point op = { a_pref.x, a_pref.y + (i == 0 ? -1 : 1) };
            setup_snake_body(&state->ai_snakes[i], find_safe_spawn(state, op, DIR_LEFT), DIR_LEFT, 3);
        }
    }
    map_spawn_food(&state->map, NULL);
    map_sync_entities(&state->map, &state->player, state->ai_snakes, state->active_ai_count,
                      &state->booster, state->map.food_pos, state->map.has_food);
}

void snake_handle_player_input(Snake *player) {
    if (!player || !player->alive) return;
    Direction cand = player->next_dir;
    if (IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP)) cand = DIR_UP;
    else if (IsKeyPressed(KEY_S) || IsKeyPressed(KEY_DOWN)) cand = DIR_DOWN;
    else if (IsKeyPressed(KEY_A) || IsKeyPressed(KEY_LEFT)) cand = DIR_LEFT;
    else if (IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT)) cand = DIR_RIGHT;
    if (!is_opposite_dir(player->dir, cand)) player->next_dir = cand;
}

static void handle_player_hit(GameState *state) {
    if (state->player.invincible_timer > 0.0f) return;
    if (state->player.lives > 1) {
        state->player.lives -= 1;
        state->player.invincible_timer = INVINCIBLE_DURATION;
        Point safe = find_safe_spawn(state, (Point){ state->map.width / 2, state->map.height / 2 }, state->player.dir);
        state->player.segments[0] = safe;
        state->player.prev_segments[0] = safe;
    } else {
        state->player.lives = 0;
        state->player.alive = false;
        state->screen = SCREEN_GAME_OVER;
    }
}

void snake_step_player(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING || !state->player.alive) return;
    LevelConfig cfg = snake_get_level_config(state->current_level);
    float interval = cfg.base_move_interval * ((state->booster.speed_boost_timer > 0.0f) ? SPEED_BOOST_FACTOR : 1.0f);
    if (interval < 0.03f) interval = 0.03f;

    state->player.move_timer += dt;
    state->move_progress = state->player.move_timer / interval;
    if (state->move_progress > 1.0f) state->move_progress = 1.0f;
    if (state->player.move_timer < interval) return;

    state->player.move_timer -= interval;
    state->move_progress = 0.0f;
    for (int i = 0; i < state->player.length; i++) state->player.prev_segments[i] = state->player.segments[i];

    state->player.dir = state->player.next_dir;
    int dx = 0, dy = 0;
    dir_delta(state->player.dir, &dx, &dy);
    Point nh = { state->player.segments[0].x + dx, state->player.segments[0].y + dy };

    if (!map_is_inside(&state->map, nh.x, nh.y) ||
        state->map.grid[nh.y][nh.x] == CELL_WALL || state->map.grid[nh.y][nh.x] == CELL_OBSTACLE) {
        handle_player_hit(state);
        return;
    }
    for (int i = 0; i < state->player.length - 1; i++) {
        if (state->player.segments[i].x == nh.x && state->player.segments[i].y == nh.y) {
            handle_player_hit(state);
            return;
        }
    }
    for (int a = 0; a < state->active_ai_count; a++) {
        const Snake *ai = &state->ai_snakes[a];
        if (!ai->alive) continue;
        for (int i = 0; i < ai->length; i++) {
            if (ai->segments[i].x == nh.x && ai->segments[i].y == nh.y) {
                if (i == 0 && state->player.length > ai->length) continue;
                handle_player_hit(state);
                return;
            }
        }
    }

    bool ate_food = (state->map.has_food && nh.x == state->map.food_pos.x && nh.y == state->map.food_pos.y);
    bool ate_booster = (state->booster.active && nh.x == state->booster.pos.x && nh.y == state->booster.pos.y);
    int new_len = state->player.length + (ate_food ? 1 : 0);
    if (new_len > MAX_SNAKE_SEGMENTS) new_len = MAX_SNAKE_SEGMENTS;

    for (int i = new_len - 1; i > 0; i--) state->player.segments[i] = state->player.segments[i - 1];
    state->player.segments[0] = nh;
    state->player.length = new_len;

    if (ate_food) {
        state->foods_eaten += 1;
        float mult = (state->booster.speed_boost_timer > 0.0f) ? state->booster.score_multiplier : 1.0f;
        state->score += (int)((float)SCORE_PER_FOOD * mult);
        if (state->score > state->high_score) state->high_score = state->score;
        map_spawn_food(&state->map, NULL);
    }
    if (ate_booster) {
        state->booster.active = false;
        if (state->booster.spawned_type == BOOSTER_SPEED) {
            state->booster.speed_boost_timer = SPEED_BOOST_DURATION;
            state->booster.score_multiplier = SPEED_SCORE_MULTIPLIER;
        } else if (state->booster.spawned_type == BOOSTER_SIZE_REDUCE) {
            int r = state->player.length - SIZE_REDUCE_AMOUNT;
            state->player.length = (r < MIN_SNAKE_LENGTH) ? MIN_SNAKE_LENGTH : r;
        } else if (state->booster.spawned_type == BOOSTER_EXTRA_LIFE && state->player.lives < MAX_LIVES) {
            state->player.lives += 1;
        }
        state->booster.spawned_type = BOOSTER_NONE;
    }

    if (state->player.length >= cfg.target_length) {
        state->screen = (state->current_level >= MAX_LEVELS) ? SCREEN_VICTORY : SCREEN_LEVEL_CLEAR;
    }
}

void snake_update_timers(GameState *state, float dt) {
    if (!state) return;
    if (state->player.invincible_timer > 0.0f) {
        state->player.invincible_timer -= dt;
        if (state->player.invincible_timer < 0.0f) state->player.invincible_timer = 0.0f;
    }
    for (int i = 0; i < state->active_ai_count; i++) {
        Snake *ai = &state->ai_snakes[i];
        if (!ai->alive) {
            ai->respawn_timer += dt;
            if (ai->respawn_timer >= AI_RESPAWN_COOLDOWN) {
                Point pref = { (state->map.width * 3) / 4, state->map.height / 2 + (i == 0 ? -1 : 1) };
                setup_snake_body(ai, find_safe_spawn(state, pref, DIR_LEFT), DIR_LEFT, 3);
            }
        }
    }
}
