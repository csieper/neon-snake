/*
 * snake.c - snake movement, player input, spawning and per-snake animation.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - movement core, spawning, growth-orb hookup.
 *  Verified with tests/rules_test.c (headless) and by reading every function.
 *  Dec 2026 review fixes: player facing direction, mouse steering only after the mouse moves.]
 */
#include <limits.h>
#include <stdlib.h>
#include "raylib.h"
#include <math.h>
#include "snake.h"
#include "map.h"
#include "ai_snake.h"
#include "booster.h"
#include "growth.h"
#include "world.h"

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

    /* The move that caused this hit is cancelled: put every segment back where it was before
     * this tick. Without this the continuous head keeps travelling through walls. */
    for (int i = 0; i < p->length; i++) {
        p->position[i] = p->previous_position[i];
        p->segments[i] = (Point){
            (int)lroundf(p->position[i].x),
            (int)lroundf(p->position[i].y)
        };
        p->prev_segments[i] = p->segments[i];
    }

    if (p->invincible_timer > 0.0f) return;

    /* Extra Life: keep the current position and movement state. */
    if (p->lives > 1) {
        p->lives--;
        p->invincible_timer = INVINCIBLE_DURATION;
        p->respawn_timer = 0.0f;
        return;
    }

    p->lives = 0;
    p->alive = false;
    if (state->mode == MODE_ENDLESS) {                /* endless: body becomes energy points, game goes on */
        /* Player death does not drop energy orbs. */
        p->respawn_timer = 0.0f;
        snake_hold(p);
    } else {
        state->screen = SCREEN_GAME_OVER;
    }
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

/* Nearest of the four axis directions to a heading angle (used for facing / spawn hints). */
static Direction dir_from_heading(float heading) {
    float c = cosf(heading), s = sinf(heading);
    if (fabsf(c) >= fabsf(s)) return (c >= 0.0f) ? DIR_RIGHT : DIR_LEFT;
    return (s >= 0.0f) ? DIR_DOWN : DIR_UP;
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
    if (state->mode == MODE_INFINITE) {
        cfg.obstacle_ratio = 0.0f;                 /* chunks generate their own obstacles */
        cfg.target_length = 0;                     /* infinite: no length goal */
        cfg.ai_count = INFINITE_AI_COUNT;          /* infinite: AI snakes active (v9.0) */
        return cfg;
    }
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
void snake_clamp_body(Snake *s, const GameMap *map) {
    /* Cell centres of the arena run from 1 to size-2; positions in [0.5, size-1.5) round to them. */
    const float lo = 0.5f;
    float hi_x = (float)map->width - 1.5f - 0.001f;
    float hi_y = (float)map->height - 1.5f - 0.001f;
    for (int i = 1; i < s->length; i++) {
        if (s->position[i].x < lo) s->position[i].x = lo;
        if (s->position[i].y < lo) s->position[i].y = lo;
        if (s->position[i].x > hi_x) s->position[i].x = hi_x;
        if (s->position[i].y > hi_y) s->position[i].y = hi_y;
    }
}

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

static bool infinite_cell_free_for_spawn(const GameState *state, int wx, int wy) {
    int cx, cy;
    world_cell_to_chunk(wx, wy, &cx, &cy);
    const WorldChunk *ch = world_find_chunk(&state->world, cx, cy);
    if (!ch) return false;                         /* never spawn in an unloaded chunk */
    int lx, ly;
    world_cell_to_local(wx, wy, &lx, &ly);
    CellType c = ch->cells[ly][lx];
    if (c == CELL_WALL || c == CELL_OBSTACLE) return false;
    if (occupies(&state->player, wx, wy)) return false;
    for (int a = 0; a < state->active_ai_count; a++)
        if (occupies(&state->ai_snakes[a], wx, wy)) return false;
    if (state->booster.active && state->booster.pos.x == wx && state->booster.pos.y == wy) return false;
    return true;
}

static bool find_infinite_spawn_plan(const GameState *state, Point pref, Direction dir, int len,
                                     SpawnPlan *out) {
    (void)pref;
    (void)dir;

    if (!state || !out || state->world.chunk_count <= 0) return false;

    /* ?????????????????????????? */
    int attempts = state->world.chunk_count * 40;
    if (attempts < 400) attempts = 400;

    for (int attempt = 0; attempt < attempts; attempt++) {
        int target = rand() % state->world.chunk_count;
        const WorldChunk *chunk = NULL;

        for (int b = 0; b < WORLD_HASH_BUCKETS && !chunk; b++) {
            const WorldChunk *cur = state->world.buckets[b];
            while (cur) {
                if (target-- == 0) {
                    chunk = cur;
                    break;
                }
                cur = cur->next;
            }
        }
        if (!chunk) continue;

        int ox, oy;
        world_chunk_origin(chunk->cx, chunk->cy, &ox, &oy);

        Point head = {
            ox + rand() % WORLD_CHUNK_SIZE,
            oy + rand() % WORLD_CHUNK_SIZE
        };
        Direction chosen = (Direction)(rand() % 4);

        for (int length = len; length >= MIN_SNAKE_LENGTH; length--) {
            int dx, dy;
            snake_dir_delta(chosen, &dx, &dy);

            bool ok = true;
            for (int i = -2; i < length && ok; i++) {
                ok = infinite_cell_free_for_spawn(
                    state, head.x - dx * i, head.y - dy * i
                );
            }

            if (ok) {
                out->head = head;
                out->dir = chosen;
                out->len = length;
                return true;
            }
        }
    }

    return false;
}

static void setup_snake_body(Snake *s, const SpawnPlan *plan) {
    int dx, dy;
    snake_dir_delta(plan->dir, &dx, &dy);

    s->length = plan->len;
    s->minimum_length = plan->len;
    s->manual_boost_timer = 0.0f;
    s->manual_boost = false;
    s->dir = plan->dir;
    s->next_dir = plan->dir;
    s->alive = true;
    s->progress = 0.0f;
    s->respawn_timer = 0.0f;

    s->heading = atan2f((float)dy, (float)dx);
    s->target_heading = s->heading;
    s->move_speed = 5.0f;
    s->continuous_initialized = false;
    s->growth_energy = 0;
    s->grow_pending = 0;
    s->grow_timer = 0.0f;
    s->mouse_steer = false;
    s->ai_decision_cell = (Point){ INT_MIN, INT_MIN }; /* forces the AI to plan on its first frame */
    s->ai_target_cell = (Point){ plan->head.x, plan->head.y };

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

/* Keep the map stocked with orbs (several at once, refilled automatically; see growth.c). */
void snake_ensure_food(GameState *state) {
    growth_refill_orbs(state);
}

static bool cell_has_snake(const GameState *state, int x, int y) {
    if (occupies(&state->player, x, y)) return true;
    for (int a = 0; a < state->active_ai_count; a++)
        if (occupies(&state->ai_snakes[a], x, y)) return true;
    return false;
}

void snake_drop_segments(GameState *state, const Snake *s, int first, int last, bool avoid_snakes) {
    if (first < 0) first = 0;
    if (last > MAX_SNAKE_SEGMENTS) last = MAX_SNAKE_SEGMENTS;
    for (int i = first; i < last; i++) {
        Point p = s->segments[i];
        if (state->mode == MODE_INFINITE) {
            if (avoid_snakes && cell_has_snake(state, p.x, p.y)) continue;
            int cx, cy;
            world_cell_to_chunk(p.x, p.y, &cx, &cy);
            WorldChunk *ch = world_get_or_create_chunk(&state->world, cx, cy);
            if (ch) world_add_food(ch, p, FOOD_NORMAL, ORB_SMALL);
            continue;
        }
        /* A body segment can round onto the wall ring when it hugs a wall: drop it on the nearest
         * free cell inside instead (an orb inside a wall could never be eaten). */
        if (p.x < 1) p.x = 1;
        if (p.y < 1) p.y = 1;
        if (p.x > state->map.width - 2) p.x = state->map.width - 2;
        if (p.y > state->map.height - 2) p.y = state->map.height - 2;
        if (avoid_snakes && cell_has_snake(state, p.x, p.y)) continue;
        map_add_food(&state->map, p, FOOD_NORMAL);     /* silently skipped if that cell is taken */
    }
}

void snake_drop_as_food(GameState *state, const Snake *s) {
    snake_drop_segments(state, s, 0, s->length, false);
}

/* ?? AI ?????? 4 ? 5 ????? */
void snake_drop_ai_as_food(GameState *state, const Snake *s) {
    if (!state || !s) return;

    if (state->mode == MODE_INFINITE) {
        for (int i = 0; i < s->length; i++) {
            Point p = s->segments[i];
            int cx, cy;
            world_cell_to_chunk(p.x, p.y, &cx, &cy);
            WorldChunk *ch = world_get_or_create_chunk(&state->world, cx, cy);
            if (!ch) continue;
            OrbSize size = (rand() % 100 < AI_DROP_LEVEL4_CHANCE)
                ? ORB_LEVEL4 : ORB_LARGE;
            world_add_food(ch, p, FOOD_AI_DROP, size);
        }
        return;
    }

    if (!state->map.grid) return;

    for (int i = 0; i < s->length && state->map.food_count < state->map.food_cap; i++) {
        Point p = s->segments[i];

        if (p.x < 1) p.x = 1;
        if (p.y < 1) p.y = 1;
        if (p.x > state->map.width - 2) p.x = state->map.width - 2;
        if (p.y > state->map.height - 2) p.y = state->map.height - 2;

        OrbSize size = (rand() % 100 < AI_DROP_LEVEL4_CHANCE)
            ? ORB_LEVEL4 : ORB_LARGE;

        /* Only drop at the original body segment position. */
        map_add_orb(&state->map, p, FOOD_AI_DROP, size);
    }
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
    if (state->mode == MODE_INFINITE) level = INFINITE_DEFAULT_LEVEL;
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
    state->player.score_timer = 0.0f;
    state->ai_freeze_timer = 0.0f;
    state->booster = (BoosterManager){ 0 };

    if (state->mode == MODE_INFINITE) {
        state->active_ai_count = INFINITE_AI_COUNT;
        for (int i = 0; i < MAX_AI_SNAKES; i++) state->ai_snakes[i] = (Snake){ 0 };
        for (int i = 0; i < MAX_AI_SNAKES; i++) state->ai_snakes[i].lives = 1;
        SpawnPlan plan = { { 0, 0 }, DIR_RIGHT, 3 };
        setup_snake_body(&state->player, &plan);
        state->camera_target = (Vec2f){ 0.0f, 0.0f };
        world_update_with_snakes(&state->world, &state->player, state->ai_snakes, state->active_ai_count);

        for (int i = 0; i < state->active_ai_count; i++) {
            Point pref = { INFINITE_AI_SPAWN_DIST, (i == 0) ? 0 : (i * 3) };
            SpawnPlan ai_plan = { pref, DIR_LEFT, 3 };
            if (find_infinite_spawn_plan(state, pref, DIR_LEFT, 3, &ai_plan)) {
                setup_snake_body(&state->ai_snakes[i], &ai_plan);
                state->ai_snakes[i].lives = 1;
            } else {
                state->ai_snakes[i].alive = false;
                state->ai_snakes[i].respawn_timer = AI_RESPAWN_COOLDOWN - 0.5f;
            }
        }
        return;
    }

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

    /* Hold the left mouse button to trade body length for temporary speed. */
    p->manual_boost = false;
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && p->length > p->minimum_length) {
        p->manual_boost_timer += dt;
        while (p->manual_boost_timer >= 1.0f && p->length > p->minimum_length) {
            p->length--;
            p->manual_boost_timer -= 1.0f;
        }
        p->manual_boost = (p->length > p->minimum_length);
    } else {
        p->manual_boost_timer = 0.0f;
    }

    float interval = snake_step_interval(p, state->current_level, false);
    if (interval < 0.01f) interval = 0.01f;

    float speed = 1.0f / interval;
    if (p->manual_boost) speed *= 1.5f;
    p->move_speed = speed;

    snake_continuous_update(
        p->position,
        p->length,
        &p->heading,
        p->target_heading,
        speed,
        SEGMENT_SPACING,
        speed / PLAYER_TURN_RADIUS,                    /* same turning circle at any speed */
        dt
    );
    if (state->mode != MODE_INFINITE)
        snake_clamp_body(p, &state->map);              /* a squeezed tail must not leave the arena */
    p->dir = dir_from_heading(p->heading);             /* so facing / respawn hints follow the movement */

    /* Growth depends on time only: it must keep going even when this frame ends in a collision
     * (a snake pressed against a wall while invincible used to stop growing). */
    if (growth_update(p, dt))
        snake_check_board_full(state);

    int hx = (int)lroundf(p->position[0].x);
    int hy = (int)lroundf(p->position[0].y);

    if (state->mode == MODE_INFINITE) {
        world_update_with_snakes(&state->world, p, state->ai_snakes, state->active_ai_count);
        CellType c = world_get_cell(&state->world, hx, hy);
        if (c == CELL_WALL || c == CELL_OBSTACLE) {
            handle_player_hit(state);
            return;
        }
    } else if (!map_is_inside(&state->map, hx, hy) ||
               state->map.grid[hy][hx] == CELL_WALL ||
               state->map.grid[hy][hx] == CELL_OBSTACLE) {
        handle_player_hit(state);
        return;
    }

    /* Continuous self-collision check. */
    for (int i = SELF_HIT_FIRST_SEGMENT; i < p->length; i++) {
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

    if (state->mode == MODE_INFINITE) {
        WorldChunk *food_chunk = NULL;
        int food_idx = -1;
        if (world_find_food_at(&state->world, hx, hy, &food_chunk, &food_idx)) {
            FoodType food_type = food_chunk->foods[food_idx].type;
            OrbSize orb_size = food_chunk->foods[food_idx].size;
            int value = growth_orb_value(orb_size);
            world_remove_food(food_chunk, food_idx);
            growth_add(p, value);

            state->foods_eaten++;
            booster_apply_food(state, p, food_type);

            float mult = booster_score_multiplier(p);
            state->score += (int)((float)(SCORE_PER_FOOD * value) * mult);
            if (state->score > state->high_score)
                state->high_score = state->score;
        }
        if (state->booster.active &&
            hx == state->booster.pos.x &&
            hy == state->booster.pos.y) {
            booster_collect(state, p);
        }
        return;
    }

    int food_idx = map_food_index_at(&state->map, hx, hy);
    bool ate_food = food_idx >= 0;
    FoodType food_type = ate_food
        ? state->map.foods[food_idx].type
        : FOOD_NORMAL;
    OrbSize orb_size = ate_food
        ? state->map.foods[food_idx].size
        : ORB_SMALL;

    bool ate_booster =
        state->booster.active &&
        hx == state->booster.pos.x &&
        hy == state->booster.pos.y;

    if (ate_food) {
        int value = growth_orb_value(orb_size);        /* small +1, medium +3, large +5 */
        map_remove_food(&state->map, food_idx);
        growth_add(p, value);                          /* the tail grows segment by segment */

        state->foods_eaten++;
        booster_apply_food(state, p, food_type);

        float mult = booster_score_multiplier(p);     /* x1.5 Speed Boost, x2 Score Star (not stacked) */

        state->score += (int)((float)(SCORE_PER_FOOD * value) * mult);
        if (state->score > state->high_score)
            state->high_score = state->score;

        growth_refill_orbs(state);                     /* automatic replenishment */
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

void snake_update_timers(GameState *state, float dt) {
    if (!state) return;
    growth_refill_orbs(state);        /* cheap when the map is already stocked */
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
                p->score_timer = 0.0f;
                p->invincible_timer = INVINCIBLE_DURATION;
                snake_ensure_food(state);
            } else {
                p->respawn_timer = ENDLESS_PLAYER_RESPAWN - 0.5f;   /* crowded: retry shortly */
            }
        }
    }

    for (int i = 0; i < state->active_ai_count; i++) {
        Snake *ai = &state->ai_snakes[i];
        if (ai->invincible_timer > 0.0f) {
            ai->invincible_timer -= dt;
            if (ai->invincible_timer < 0.0f) ai->invincible_timer = 0.0f;
        }
        if (ai->alive) continue;
        ai->respawn_timer += dt;                       /* also drives the fade-out */
        if (ai->respawn_timer < AI_RESPAWN_COOLDOWN) continue;

        if (state->mode == MODE_INFINITE) {
            Point pref = { 0, 0 };
            SpawnPlan plan;
            if (find_infinite_spawn_plan(state, pref, DIR_LEFT, 3, &plan)) {
                setup_snake_body(ai, &plan);
                ai->lives = 1;
                ai->speed_timer = 0.0f;
                ai->score_timer = 0.0f;
            } else {
                ai->respawn_timer = AI_RESPAWN_COOLDOWN - 0.5f;
            }
            continue;
        }

        Point pref = { (state->map.width * 3) / 4, state->map.height / 2 + (i == 0 ? -1 : 1) };
        SpawnPlan plan;
        if (find_spawn_plan(state, pref, DIR_LEFT, 3, false, &plan)) {
            setup_snake_body(ai, &plan);
            claim_cells(state, ai);
            snake_ensure_food(state);
            ai->lives = 1;
            ai->speed_timer = 0.0f;
            ai->score_timer = 0.0f;
        } else {
            ai->respawn_timer = AI_RESPAWN_COOLDOWN - 0.5f;   /* board crowded: retry shortly */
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
    float max_turn_rate,
    float dt)
{
    if (!positions || !heading || length <= 0 || dt <= 0.0f)
        return;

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
void snake_handle_player_input_world(Snake *player, float mouse_world_x, float mouse_world_y) {
    if (!player || !player->alive) return;

    float dx = 0.0f;
    float dy = 0.0f;

    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) dy -= 1.0f;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) dy += 1.0f;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) dx -= 1.0f;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) dx += 1.0f;

    if (dx != 0.0f || dy != 0.0f) {
        player->target_heading = atan2f(dy, dx);
        player->mouse_steer = false;
        return;
    }

    Vector2 mouse_delta = GetMouseDelta();
    if ((mouse_delta.x != 0.0f || mouse_delta.y != 0.0f) && IsCursorOnScreen())
        player->mouse_steer = true;
    if (!player->mouse_steer || !IsCursorOnScreen()) return;

    float hx = player->continuous_initialized
        ? player->position[0].x
        : (float)player->segments[0].x;
    float hy = player->continuous_initialized
        ? player->position[0].y
        : (float)player->segments[0].y;

    float vx = mouse_world_x - hx;
    float vy = mouse_world_y - hy;
    if (vx * vx + vy * vy > 0.01f)
        player->target_heading = atan2f(vy, vx);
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
        player->mouse_steer = false;                   /* the keyboard is in charge now */
        return;
    }

    if (cs <= 0) return;

    /* The mouse only takes over once it really moves inside the window; a parked pointer
     * must not drag the snake around (it used to turn towards the pointer at game start). */
    Vector2 mouse_delta = GetMouseDelta();
    if ((mouse_delta.x != 0.0f || mouse_delta.y != 0.0f) && IsCursorOnScreen())
        player->mouse_steer = true;
    if (!player->mouse_steer || !IsCursorOnScreen()) return;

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