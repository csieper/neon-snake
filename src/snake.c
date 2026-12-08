/*
 * snake.c - snake movement, player input, spawning and per-snake animation.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - rewrite of the movement/animation core.
 *  Verified with tests/visual_smoothness.c (headless) and by reading every function.]
 */
#include <limits.h>
#include <stdlib.h>
#include "raylib.h"
#include <math.h>
#include "snake.h"
#include "map.h"
#include "ai_snake.h"
#include "booster.h"

static bool player_blocked_by_ai(const GameState *state, int x, int y);
static void handle_player_hit(GameState *state);

static bool player_blocked_by_ai(const GameState *state, int x, int y) {
    if (!state) return false;
    for (int i = 0; i < state->active_ai_count; i++) {
        const Snake *ai = &state->ai_snakes[i];
        if (!ai->alive) continue;
        for (int s = 0; s < ai->length; s++) {
            if (ai->segments[s].x == x && ai->segments[s].y == y) return true;
        }
    }
    return false;
}

static void handle_player_hit(GameState *state) {
    if (!state) return;
    Snake *p = &state->player;
    if (p->invincible_timer > 0.0f) return;
    if (p->lives > 1) {
        p->lives--;
        p->invincible_timer = 1.5f;
        return;
    }
    p->lives = 0;
    p->alive = false;
    state->screen = SCREEN_GAME_OVER;
}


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
    if (!s || !fx || !fy || i < 0 || i >= s->length) return;

    if (s->continuous_initialized) {
        *fx = s->position[i].x;
        *fy = s->position[i].y;
        return;
    }

    Point cur = s->segments[i];
    Point prev = s->prev_segments[i];

    if (abs(cur.x - prev.x) > 1 || abs(cur.y - prev.y) > 1)
        prev = cur;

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

    s->heading = atan2f((float)dy, (float)dx);
    s->target_heading = s->heading;
    s->move_speed = 5.0f;
    s->continuous_initialized = false;

    for (int i = 0; i < s->length; i++) {
        float x = (float)(plan->head.x - dx * i);
        float y = (float)(plan->head.y - dy * i);

        s->segments[i] = (Point){ (int)lroundf(x), (int)lroundf(y) };
        s->prev_segments[i] = s->segments[i];

        s->position[i] = (Vec2f){ x, y };
        s->previous_position[i] = s->position[i];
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

void snake_step_player(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING ||
        !state->player.alive || dt <= 0.0f) return;

    Snake *p = &state->player;
    LevelConfig cfg = snake_get_game_config(state);

    if (!p->continuous_initialized) {
        for (int i = 0; i < p->length; i++) {
            p->position[i] = (Vec2f){
                (float)p->segments[i].x,
                (float)p->segments[i].y
            };
            p->previous_position[i] = p->position[i];
        }
        p->heading = atan2f(
            (float)(p->segments[0].y - p->segments[1].y),
            (float)(p->segments[0].x - p->segments[1].x)
        );
        p->target_heading = p->heading;
        p->continuous_initialized = true;
    }

    for (int i = 0; i < p->length; i++)
        p->previous_position[i] = p->position[i];

    float interval = snake_step_interval(p, state->current_level, false);
    if (interval < 0.01f) interval = 0.01f;

    float speed = 1.0f / interval;
    p->move_speed = speed;

    snake_continuous_update(
        p->position,
        p->length,
        &p->heading,
        p->target_heading,
        speed,
        0.72f,
        dt
    );

    int hx = (int)lroundf(p->position[0].x);
    int hy = (int)lroundf(p->position[0].y);

    if (!map_is_inside(&state->map, hx, hy) ||
        state->map.grid[hy][hx] == CELL_WALL ||
        state->map.grid[hy][hx] == CELL_OBSTACLE) {
        handle_player_hit(state);
        return;
    }

    /* Continuous self-collision check. */
    for (int i = 2; i < p->length; i++) {
        float dx = p->position[0].x - p->position[i].x;
        float dy = p->position[0].y - p->position[i].y;
        if (dx * dx + dy * dy < 0.20f) {
            handle_player_hit(state);
            return;
        }
    }

    /* Keep legacy coordinates synchronized for existing game systems. */
    for (int i = 0; i < p->length; i++) {
        p->segments[i] = (Point){
            (int)lroundf(p->position[i].x),
            (int)lroundf(p->position[i].y)
        };
        p->prev_segments[i] = p->segments[i];
    }

    if (player_blocked_by_ai(state, hx, hy)) {
        handle_player_hit(state);
        return;
    }

    int food_idx = map_food_index_at(&state->map, hx, hy);
    bool ate_food = food_idx >= 0;
    FoodType food_type = ate_food
        ? state->map.foods[food_idx].type
        : FOOD_NORMAL;

    bool ate_booster =
        state->booster.active &&
        hx == state->booster.pos.x &&
        hy == state->booster.pos.y;

    if (ate_food) {
        map_remove_food(&state->map, food_idx);

        /* Add a new segment at the current tail position. */
        if (p->length < MAX_SNAKE_SEGMENTS) {
            p->position[p->length] = p->position[p->length - 1];
            p->previous_position[p->length] = p->position[p->length];
            p->segments[p->length] = p->segments[p->length - 1];
            p->prev_segments[p->length] = p->segments[p->length];
            p->length++;
        }

        state->foods_eaten++;
        booster_apply_food(p, food_type);

        float mult = (p->speed_timer > 0.0f)
            ? SPEED_SCORE_MULTIPLIER : 1.0f;

        state->score += (int)((float)SCORE_PER_FOOD * mult);
        if (state->score > state->high_score)
            state->high_score = state->score;

        snake_ensure_food(state);
        snake_check_board_full(state);
    }

    if (ate_booster)
        booster_collect(state, p);

    if (state->mode == MODE_CLASSIC &&
        state->screen == SCREEN_PLAYING &&
        p->length >= cfg.target_length) {
        state->screen = (state->current_level >= MAX_LEVELS)
            ? SCREEN_VICTORY : SCREEN_LEVEL_CLEAR;
    }
}

static Direction dir_from_pointer(const Snake *player, float hx, float hy, int ox, int oy, int cs) {
    if (cs <= 0) return player->next_dir;
    float mx = ((float)GetMouseX() - (float)ox) / (float)cs - 0.5f;
    float my = ((float)GetMouseY() - (float)oy) / (float)cs - 0.5f;
    float vx = mx - hx;
    float vy = my - hy;

    if (vx * vx + vy * vy < 0.09f) return player->next_dir;

    Direction primary = DIR_RIGHT;
    Direction secondary = DIR_DOWN;
    if (fabsf(vx) >= fabsf(vy)) {
        primary = (vx >= 0.0f) ? DIR_RIGHT : DIR_LEFT;
        secondary = (vy >= 0.0f) ? DIR_DOWN : DIR_UP;
    } else {
        primary = (vy >= 0.0f) ? DIR_DOWN : DIR_UP;
        secondary = (vx >= 0.0f) ? DIR_RIGHT : DIR_LEFT;
    }

    if (!snake_is_opposite(player->dir, primary)) return primary;
    if (!snake_is_opposite(player->dir, secondary)) return secondary;
    return player->next_dir;
}



void snake_update_timers(GameState *state, float dt) {
    if (!state) return;
    if (state->player.speed_timer > 0.0f) {
        state->player.speed_timer -= dt;
        if (state->player.speed_timer < 0.0f) state->player.speed_timer = 0.0f;
    }
    if (state->player.invincible_timer > 0.0f) {
        state->player.invincible_timer -= dt;
        if (state->player.invincible_timer < 0.0f) state->player.invincible_timer = 0.0f;
    }
    if (!state->player.alive && state->mode == MODE_ENDLESS) {
        state->player.respawn_timer += dt;
    }
    for (int i = 0; i < state->active_ai_count; i++) {
        Snake *ai = &state->ai_snakes[i];
        if (ai->speed_timer > 0.0f) {
            ai->speed_timer -= dt;
            if (ai->speed_timer < 0.0f) ai->speed_timer = 0.0f;
        }
        if (ai->invincible_timer > 0.0f) {
            ai->invincible_timer -= dt;
            if (ai->invincible_timer < 0.0f) ai->invincible_timer = 0.0f;
        }
        if (!ai->alive) {
            ai->respawn_timer += dt;
        }
    }
}




// ============================================================
// Continuous movement core
// All coordinates are world-space floats, independent of cells.
// heading is measured in radians.
// ============================================================

static float snake_continuous_wrap_angle(float angle)
{
    const float two_pi = 6.28318530718f;
    while (angle > 3.14159265359f) angle -= two_pi;
    while (angle < -3.14159265359f) angle += two_pi;
    return angle;
}

void snake_continuous_update(
    Vec2f *positions,
    int length,
    float *heading,
    float target_heading,
    float speed,
    float segment_spacing,
    float dt)
{
    if (!positions || !heading || length <= 0 || dt <= 0.0f)
        return;

    const float max_turn_rate = 6.0f;
    const float follow_rate = 14.0f;

    float difference = snake_continuous_wrap_angle(target_heading - *heading);
    float max_turn = max_turn_rate * dt;

    if (difference > max_turn) difference = max_turn;
    if (difference < -max_turn) difference = -max_turn;

    *heading = snake_continuous_wrap_angle(*heading + difference);

    Vec2f old_head = positions[0];

    positions[0].x += cosf(*heading) * speed * dt;
    positions[0].y += sinf(*heading) * speed * dt;

    float follow_alpha = 1.0f - expf(-follow_rate * dt);

    for (int i = 1; i < length; ++i) {
        Vec2f previous = positions[i - 1];
        Vec2f current = positions[i];

        float dx = current.x - previous.x;
        float dy = current.y - previous.y;
        float distance = sqrtf(dx * dx + dy * dy);

        if (distance < 0.0001f) {
            dx = -cosf(*heading);
            dy = -sinf(*heading);
            distance = 1.0f;
        }

        float target_x = previous.x + (dx / distance) * segment_spacing;
        float target_y = previous.y + (dy / distance) * segment_spacing;

        positions[i].x += (target_x - current.x) * follow_alpha;
        positions[i].y += (target_y - current.y) * follow_alpha;
    }

    (void)old_head;
}
void snake_handle_player_input(Snake *player, int ox, int oy, int cs) {
    if (!player || !player->alive) return;

    float dx = 0.0f;
    float dy = 0.0f;

    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) dy -= 1.0f;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) dy += 1.0f;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) dx -= 1.0f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) dx += 1.0f;

    if (dx != 0.0f || dy != 0.0f) {
        player->target_heading = atan2f(dy, dx);
        return;
    }

    if (cs <= 0) return;

    float mx = ((float)GetMouseX() - (float)ox) / (float)cs - 0.5f;
    float my = ((float)GetMouseY() - (float)oy) / (float)cs - 0.5f;

    float hx = player->continuous_initialized
        ? player->position[0].x
        : (float)player->segments[0].x;

    float hy = player->continuous_initialized
        ? player->position[0].y
        : (float)player->segments[0].y;

    float vx = mx - hx;
    float vy = my - hy;

    if (vx * vx + vy * vy > 0.01f)
        player->target_heading = atan2f(vy, vx);
}