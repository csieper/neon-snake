/*
 * snake.c - snake movement, player input, spawning and per-snake animation.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - rewrite of the movement/animation core.
 *  Verified with tests/visual_smoothness.c (headless) and by reading every function.]
 */
#include <limits.h>
#include <stdlib.h>
#include "raylib.h"
#include "snake.h"
#include "map.h"
#include "ai_snake.h"
#include "booster.h"

/* ------------------------------------------------------------------ helpers */

bool snake_is_opposite(Direction a, Direction b) {
    return (a == DIR_UP && b == DIR_DOWN) || (a == DIR_DOWN && b == DIR_UP) ||
           (a == DIR_LEFT && b == DIR_RIGHT) || (a == DIR_RIGHT && b == DIR_LEFT);
}

void snake_dir_delta(Direction dir, int *dx, int *dy) {
    *dx = 0;
    *dy = 0;
    if (dir == DIR_UP) *dy = -1;
    else if (dir == DIR_DOWN) *dy = 1;
    else if (dir == DIR_LEFT) *dx = -1;
    else *dx = 1;
}

LevelConfig snake_get_level_config(int level) {
    /* {level, target length, seconds per cell, obstacle ratio, AI count}
     * Obstacle ratios were halved (0.03 / 0.06 / 0.10 before). */
    if (level <= 1) return (LevelConfig){ 1, 12, 0.16f, 0.015f, 1 };
    if (level == 2) return (LevelConfig){ 2, 18, 0.12f, 0.030f, 1 };
    return (LevelConfig){ 3, 25, 0.09f, 0.050f, 2 };
}

LevelConfig snake_get_game_config(const GameState *state) {
    LevelConfig cfg = snake_get_level_config(state->current_level);
    if (state->mode == MODE_ENDLESS) {
        cfg.obstacle_ratio = 0.0f;                 /* endless: no obstacles */
        cfg.target_length = 0;                     /* endless: no length goal */
        cfg.ai_count = 1;                          /* endless: you vs. one AI */
    }
    int inner_cells = (state->map.width - 2) * (state->map.height - 2);
    if (inner_cells < MIN_CELLS_FOR_TWO_AI && cfg.ai_count > 1) cfg.ai_count = 1;   /* tiny board */
    return cfg;
}

float snake_step_interval(const Snake *s, int level, bool is_ai) {
    float interval = snake_get_level_config(level).base_move_interval;
    if (is_ai) interval *= AI_INTERVAL_SCALE;
    if (s->speed_timer > 0.0f) interval *= SPEED_BOOST_FACTOR;
    return (interval < MIN_STEP_INTERVAL) ? MIN_STEP_INTERVAL : interval;
}

/* ------------------------------------------------------------ animation core */

/* No movement this tick: make previous == current so nothing slides back. */
void snake_hold(Snake *s) {
    for (int i = 0; i < s->length; i++) s->prev_segments[i] = s->segments[i];
}

/*
 * Move the snake one cell. A newly grown tail segment starts at the old tail
 * cell (prev == cur), so it appears to stay put while the rest slides forward.
 * (The old code left stale data in prev_segments for the new tail segment.)
 */
void snake_advance(Snake *s, Point new_head, bool grow) {
    int old_len = s->length;
    int new_len = old_len + (grow ? 1 : 0);
    if (new_len > MAX_SNAKE_SEGMENTS) new_len = MAX_SNAKE_SEGMENTS;

    for (int i = 0; i < old_len; i++) s->prev_segments[i] = s->segments[i];
    for (int i = old_len; i < new_len; i++) s->prev_segments[i] = s->segments[old_len - 1];
    for (int i = new_len - 1; i > 0; i--) s->segments[i] = s->segments[i - 1];
    s->segments[0] = new_head;
    s->length = new_len;
}

void snake_visual_pos(const Snake *s, int i, float *fx, float *fy) {
    Point cur = s->segments[i];
    Point prev = s->prev_segments[i];
    if (abs(cur.x - prev.x) > 1 || abs(cur.y - prev.y) > 1) prev = cur;   /* teleport: don't slide */

    float t = s->progress;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    *fx = (float)prev.x + (float)(cur.x - prev.x) * t;
    *fy = (float)prev.y + (float)(cur.y - prev.y) * t;
}

/* --------------------------------------------------------------- spawning */

static bool occupies(const Snake *s, int x, int y) {
    if (!s || !s->alive) return false;
    for (int i = 0; i < s->length; i++)
        if (s->segments[i].x == x && s->segments[i].y == y) return true;
    return false;
}

static bool cell_free_for_spawn(const GameState *state, int x, int y, bool ignore_player) {
    const GameMap *m = &state->map;
    if (x <= 0 || y <= 0 || x >= m->width - 1 || y >= m->height - 1) return false;
    if (m->grid[y][x] == CELL_WALL || m->grid[y][x] == CELL_OBSTACLE) return false;
    if (!ignore_player && occupies(&state->player, x, y)) return false;
    for (int a = 0; a < state->active_ai_count; a++)
        if (occupies(&state->ai_snakes[a], x, y)) return false;
    if (state->booster.active && state->booster.pos.x == x && state->booster.pos.y == y) return false;
    return true;
}

typedef struct { Point head; Direction dir; int len; } SpawnPlan;

/* Try to lay a straight snake of `len` cells (plus `front` free cells ahead). */
static bool try_line(const GameState *state, Point pref, Direction dir, int len, int front,
                     bool ignore_player, SpawnPlan *out) {
    int dx, dy, best = INT_MAX;
    bool found = false;
    snake_dir_delta(dir, &dx, &dy);

    for (int y = 1; y < state->map.height - 1; y++) {
        for (int x = 1; x < state->map.width - 1; x++) {
            bool ok = true;
            for (int i = -front; i < len && ok; i++)
                ok = cell_free_for_spawn(state, x - dx * i, y - dy * i, ignore_player);
            if (!ok) continue;
            int d = abs(x - pref.x) + abs(y - pref.y);
            if (d < best) { best = d; out->head = (Point){ x, y }; out->dir = dir; out->len = len; found = true; }
        }
    }
    return found;
}

/*
 * Find the free straight line closest to `pref`. Prefers the requested length
 * and direction, then relaxes (other directions, less clearance, shorter body)
 * so even a 5x5 map always gets a valid, fully-inside snake.
 * (The old code could place a body outside the map on small maps.)
 */
static bool find_spawn_plan(const GameState *state, Point pref, Direction dir, int len,
                            bool ignore_player, SpawnPlan *out) {
    const Direction tries[5] = { dir, DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };   /* preferred first */
    for (int l = len; l >= MIN_SNAKE_LENGTH; l--)
        for (int front = 2; front >= 1; front--)
            for (int t = 0; t < 5; t++)
                if (try_line(state, pref, tries[t], l, front, ignore_player, out)) return true;
    return try_line(state, pref, dir, MIN_SNAKE_LENGTH, 0, ignore_player, out);
}

static void setup_snake_body(Snake *s, const SpawnPlan *plan) {
    int dx, dy;
    snake_dir_delta(plan->dir, &dx, &dy);
    s->length = plan->len;
    s->dir = plan->dir;
    s->next_dir = plan->dir;
    s->alive = true;
    s->progress = 0.0f;
    s->respawn_timer = 0.0f;
    for (int i = 0; i < s->length; i++) {
        s->segments[i] = (Point){ plan->head.x - dx * i, plan->head.y - dy * i };
        s->prev_segments[i] = s->segments[i];
    }
}

/* A snake that appears on top of food simply absorbs it (the food is removed). */
static void claim_cells(GameState *state, const Snake *s) {
    for (int i = 0; i < s->length; i++) {
        int f = map_food_index_at(&state->map, s->segments[i].x, s->segments[i].y);
        if (f >= 0) map_remove_food(&state->map, f);
    }
}

static void place_snake(GameState *state, Snake *s, Point pref, Direction dir, int len,
                        bool ignore_player) {
    SpawnPlan plan = { { state->map.width / 2, state->map.height / 2 }, dir, MIN_SNAKE_LENGTH };
    find_spawn_plan(state, pref, dir, len, ignore_player, &plan);   /* plan keeps the fallback if none */
    setup_snake_body(s, &plan);
    claim_cells(state, s);
}

/* ------------------------------------------------------------- food rules */

/* Classic mode: 12% speed food + 8% life food + 80% normal. Endless: always normal. */
static FoodType roll_food_type(const GameState *state) {
    if (state->mode != MODE_CLASSIC) return FOOD_NORMAL;
    int r = rand() % 100;
    if (r < SPECIAL_SPEED_CHANCE) return FOOD_SPEED;
    if (r < SPECIAL_SPEED_CHANCE + SPECIAL_LIFE_CHANCE) return FOOD_LIFE;
    return FOOD_NORMAL;
}

void snake_ensure_food(GameState *state) {
    if (state->map.food_count > 0) return;
    map_sync_state(state);                         /* grid must be current to find an empty cell */
    map_spawn_food(&state->map, roll_food_type(state), NULL);
}

void snake_drop_as_food(GameState *state, const Snake *s) {
    for (int i = 0; i < s->length; i++) map_add_food(&state->map, s->segments[i], FOOD_NORMAL);
}

void snake_board_fill(const GameState *state, int *occupied, int *inner) {
    int n = 0;
    if (state->player.alive) n += state->player.length;
    for (int a = 0; a < state->active_ai_count; a++)
        if (state->ai_snakes[a].alive) n += state->ai_snakes[a].length;
    *occupied = n;
    *inner = (state->map.width - 2) * (state->map.height - 2);
}

/* Endless mode ends when snakes cover every inner cell; the longest snake wins (ties: player). */
void snake_check_board_full(GameState *state) {
    if (state->mode != MODE_ENDLESS || state->screen != SCREEN_PLAYING) return;
    int occupied, inner;
    snake_board_fill(state, &occupied, &inner);
    if (occupied < inner) return;

    int best_ai = 0;
    for (int a = 0; a < state->active_ai_count; a++)
        if (state->ai_snakes[a].alive && state->ai_snakes[a].length > best_ai) best_ai = state->ai_snakes[a].length;
    bool player_wins = state->player.alive && state->player.length >= best_ai;
    state->screen = player_wins ? SCREEN_VICTORY : SCREEN_GAME_OVER;
}

void snake_init_for_level(GameState *state, int level, bool keep_progress) {
    if (!state) return;
    if (level < 1) level = 1;
    if (level > MAX_LEVELS) level = MAX_LEVELS;
    if (state->mode == MODE_ENDLESS) level = ENDLESS_LEVEL;      /* endless uses one fixed difficulty */
    state->current_level = level;

    if (!keep_progress) {
        state->score = 0;
        state->foods_eaten = 0;
        state->player.lives = INITIAL_LIVES;
    } else if (state->player.lives <= 0) {
        state->player.lives = INITIAL_LIVES;
    }
    state->player.invincible_timer = 0.0f;
    state->player.speed_timer = 0.0f;
    state->booster = (BoosterManager){ 0 };
    state->map.food_count = 0;

    LevelConfig cfg = snake_get_game_config(state);
    Point p_pref = { state->map.width / 4, state->map.height / 2 };
    Point a_pref = { (state->map.width * 3) / 4, state->map.height / 2 };
    map_generate_obstacles(&state->map, cfg.obstacle_ratio, p_pref, a_pref, 2);

    /* Clear every AI slot first so stale snakes from a previous level can't block spawns. */
    state->active_ai_count = cfg.ai_count;
    for (int i = 0; i < MAX_AI_SNAKES; i++) state->ai_snakes[i] = (Snake){ 0 };
    for (int i = 0; i < MAX_AI_SNAKES; i++) state->ai_snakes[i].lives = 1;

    place_snake(state, &state->player, p_pref, DIR_RIGHT, 3, true);
    for (int i = 0; i < state->active_ai_count; i++) {
        Point op = { a_pref.x, a_pref.y + (i == 0 ? -1 : 1) };
        place_snake(state, &state->ai_snakes[i], op, DIR_LEFT, 3, false);
    }

    snake_ensure_food(state);              /* snakes are placed first, so food can't spawn under them */
    map_sync_state(state);
}

/* ------------------------------------------------------------------ player */

void snake_handle_player_input(Snake *player) {
    if (!player || !player->alive) return;
    Direction cand = player->next_dir;
    if (IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP)) cand = DIR_UP;
    else if (IsKeyPressed(KEY_S) || IsKeyPressed(KEY_DOWN)) cand = DIR_DOWN;
    else if (IsKeyPressed(KEY_A) || IsKeyPressed(KEY_LEFT)) cand = DIR_LEFT;
    else if (IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT)) cand = DIR_RIGHT;
    if (!snake_is_opposite(player->dir, cand)) player->next_dir = cand;   /* no 180-degree turns */
}

/*
 * Extra Life: the whole snake is re-laid on a free straight line near the
 * map centre. (The old code teleported only the head and left the body
 * behind, tearing the snake in two.)
 */
static void relocate_player(GameState *state) {
    Snake *p = &state->player;
    SpawnPlan plan;
    Point center = { state->map.width / 2, state->map.height / 2 };
    if (find_spawn_plan(state, center, p->dir, p->length, true, &plan)) {
        setup_snake_body(p, &plan);
        claim_cells(state, p);
        snake_ensure_food(state);
    }
}

static void handle_player_hit(GameState *state) {
    Snake *p = &state->player;
    if (p->invincible_timer > 0.0f) return;          /* still protected */
    if (p->lives > 1) {
        p->lives -= 1;
        p->invincible_timer = INVINCIBLE_DURATION;
        relocate_player(state);
    } else {
        p->lives = 0;
        p->alive = false;
        if (state->mode == MODE_ENDLESS) {
            snake_drop_as_food(state, p);        /* body becomes energy points; game goes on */
            p->respawn_timer = 0.0f;
            snake_hold(p);
        } else {
            state->screen = SCREEN_GAME_OVER;
        }
    }
}

/* Returns true if the player's move into (x,y) is blocked by an AI snake. */
static bool player_blocked_by_ai(GameState *state, int x, int y) {
    for (int a = 0; a < state->active_ai_count; a++) {
        const Snake *ai = &state->ai_snakes[a];
        if (!ai->alive) continue;
        for (int i = 0; i < ai->length; i++) {
            if (ai->segments[i].x != x || ai->segments[i].y != y) continue;
            if (i == 0 && state->player.length > ai->length) {   /* longer snake wins a head-on */
                ai_snake_eliminate(state, a);
                return false;
            }
            return true;
        }
    }
    return false;
}

void snake_step_player(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING || !state->player.alive) return;
    Snake *p = &state->player;
    LevelConfig cfg = snake_get_game_config(state);

    /* Advance the animation phase; its own clock, continuous even if speed changes. */
    p->progress += dt / snake_step_interval(p, state->current_level, false);
    if (p->progress < 1.0f) return;
    p->progress -= 1.0f;                              /* keep the remainder: no hitch */
    if (p->progress > 0.99f) p->progress = 0.99f;

    snake_hold(p);
    p->dir = p->next_dir;
    int dx, dy;
    snake_dir_delta(p->dir, &dx, &dy);
    Point nh = { p->segments[0].x + dx, p->segments[0].y + dy };

    if (!map_is_inside(&state->map, nh.x, nh.y) ||
        state->map.grid[nh.y][nh.x] == CELL_WALL || state->map.grid[nh.y][nh.x] == CELL_OBSTACLE) {
        handle_player_hit(state);
        return;
    }
    for (int i = 0; i < p->length - 1; i++) {          /* tail cell is about to move away */
        if (p->segments[i].x == nh.x && p->segments[i].y == nh.y) { handle_player_hit(state); return; }
    }
    if (player_blocked_by_ai(state, nh.x, nh.y)) { handle_player_hit(state); return; }

    int food_idx = map_food_index_at(&state->map, nh.x, nh.y);
    bool ate_food = (food_idx >= 0);
    FoodType food_type = ate_food ? state->map.foods[food_idx].type : FOOD_NORMAL;
    bool ate_booster = state->booster.active && nh.x == state->booster.pos.x && nh.y == state->booster.pos.y;

    if (ate_food) map_remove_food(&state->map, food_idx);
    snake_advance(p, nh, ate_food);                    /* every food (even special) grows the snake */

    if (ate_food) {
        state->foods_eaten += 1;
        booster_apply_food(p, food_type);              /* gold: speed 2 s, red: +1 life */
        float mult = (p->speed_timer > 0.0f) ? SPEED_SCORE_MULTIPLIER : 1.0f;
        state->score += (int)((float)SCORE_PER_FOOD * mult);
        if (state->score > state->high_score) state->high_score = state->score;
        snake_ensure_food(state);
        snake_check_board_full(state);                 /* endless mode only */
    }
    if (ate_booster) booster_collect(state, p);

    if (state->mode == MODE_CLASSIC && state->screen == SCREEN_PLAYING && p->length >= cfg.target_length)
        state->screen = (state->current_level >= MAX_LEVELS) ? SCREEN_VICTORY : SCREEN_LEVEL_CLEAR;
}

void snake_update_timers(GameState *state, float dt) {
    if (!state) return;
    Snake *p = &state->player;
    if (p->invincible_timer > 0.0f) {
        p->invincible_timer -= dt;
        if (p->invincible_timer < 0.0f) p->invincible_timer = 0.0f;
    }

    /* Endless mode: a dead player comes back after a short pause, with a fresh life. */
    if (state->mode == MODE_ENDLESS && !p->alive) {
        p->respawn_timer += dt;                        /* also drives the fade-out */
        if (p->respawn_timer >= ENDLESS_PLAYER_RESPAWN) {
            SpawnPlan plan;
            Point pref = { state->map.width / 4, state->map.height / 2 };
            if (find_spawn_plan(state, pref, DIR_RIGHT, 3, true, &plan)) {
                setup_snake_body(p, &plan);
                claim_cells(state, p);
                p->lives = INITIAL_LIVES;
                p->speed_timer = 0.0f;
                p->invincible_timer = INVINCIBLE_DURATION;
                snake_ensure_food(state);
            } else {
                p->respawn_timer = ENDLESS_PLAYER_RESPAWN - 0.5f;   /* crowded: retry shortly */
            }
        }
    }

    for (int i = 0; i < state->active_ai_count; i++) {
        Snake *ai = &state->ai_snakes[i];
        if (ai->alive) continue;
        ai->respawn_timer += dt;                       /* also drives the fade-out */
        if (ai->respawn_timer < AI_RESPAWN_COOLDOWN) continue;

        Point pref = { (state->map.width * 3) / 4, state->map.height / 2 + (i == 0 ? -1 : 1) };
        SpawnPlan plan;
        if (find_spawn_plan(state, pref, DIR_LEFT, 3, false, &plan)) {
            setup_snake_body(ai, &plan);
            claim_cells(state, ai);
            snake_ensure_food(state);
            ai->lives = 1;
            ai->speed_timer = 0.0f;
        } else {
            ai->respawn_timer = AI_RESPAWN_COOLDOWN - 0.5f;   /* board crowded: retry shortly */
        }
    }
}
