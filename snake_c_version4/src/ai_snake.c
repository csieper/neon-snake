/*
 * ai_snake.c - AI opponents: path-finding (BFS), safety check (flood fill), movement.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - performance + animation rewrite.
 *  What changed: (1) every AI has its own animation clock (snake.progress);
 *  (2) one scratch workspace is malloc'd once per frame instead of 3-6 mallocs
 *  per decision; (3) a "blocked" bitmap is built once per decision so BFS looks
 *  cells up in O(1) instead of scanning every snake segment for every cell;
 *  (4) a single BFS now serves both the food and the booster target.
 *  Dec 2026 review fixes: the AI plans once per grid cell (not every frame), steers
 *  towards the centre of its next cell and turns tightly, so it no longer grazes
 *  walls; it also prefers larger orbs. Verified with tests/rules_test.c.]
 */
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "ai_snake.h"
#include "booster.h"
#include "growth.h"
#include "snake.h"
#include "map.h"

static const Direction ALL_DIRS[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };

/* Reusable scratch memory for one ai_snake_update() call. */
typedef struct {
    int w, h, cap;
    unsigned char *blocked;   /* 1 = impassable for the AI being decided */
    unsigned char *visited;   /* flood-fill marks */
    int   *dist;              /* BFS distance from the head, -1 = unreached */
    Point *parent;            /* BFS parent cell */
    Point *queue;             /* shared BFS / flood-fill queue */
} AiWorkspace;

static bool ws_init(AiWorkspace *ws, int w, int h) {
    ws->w = w;
    ws->h = h;
    ws->cap = w * h;
    ws->blocked = (unsigned char *)malloc((size_t)ws->cap);
    ws->visited = (unsigned char *)malloc((size_t)ws->cap);
    ws->dist    = (int *)malloc((size_t)ws->cap * sizeof(int));
    ws->parent  = (Point *)malloc((size_t)ws->cap * sizeof(Point));
    ws->queue   = (Point *)malloc((size_t)ws->cap * sizeof(Point));
    if (ws->blocked && ws->visited && ws->dist && ws->parent && ws->queue) return true;
    free(ws->blocked); free(ws->visited); free(ws->dist); free(ws->parent); free(ws->queue);
    *ws = (AiWorkspace){ 0 };
    return false;
}

static void ws_free(AiWorkspace *ws) {
    free(ws->blocked); free(ws->visited); free(ws->dist); free(ws->parent); free(ws->queue);
    *ws = (AiWorkspace){ 0 };
}

static bool is_blocked(const AiWorkspace *ws, int x, int y) {
    if (x < 0 || y < 0 || x >= ws->w || y >= ws->h) return true;
    return ws->blocked[y * ws->w + x] != 0;
}

static void mark_snake_blocked(AiWorkspace *ws, const Snake *s, int count) {
    for (int i = 0; i < count; i++) {
        Point p = s->segments[i];
        if (p.x >= 0 && p.y >= 0 && p.x < ws->w && p.y < ws->h) ws->blocked[p.y * ws->w + p.x] = 1;
    }
}

/* Walls, obstacles and every snake body. Our own tail is free: it moves away. */
static void build_blocked_map(const GameState *state, int self_idx, AiWorkspace *ws) {
    for (int y = 0; y < ws->h; y++) {
        for (int x = 0; x < ws->w; x++) {
            CellType c = state->map.grid[y][x];
            ws->blocked[y * ws->w + x] = (c == CELL_WALL || c == CELL_OBSTACLE);
        }
    }
    if (state->player.alive) mark_snake_blocked(ws, &state->player, state->player.length);
    for (int a = 0; a < state->active_ai_count; a++) {
        const Snake *o = &state->ai_snakes[a];
        if (!o->alive) continue;
        mark_snake_blocked(ws, o, (a == self_idx) ? o->length - 1 : o->length);
    }
}

/* Breadth-first search over the whole board from `start`. */
static void bfs_all(AiWorkspace *ws, Point start) {
    for (int i = 0; i < ws->cap; i++) ws->dist[i] = -1;

    int head = 0, tail = 0;
    ws->dist[start.y * ws->w + start.x] = 0;
    ws->queue[tail++] = start;

    while (head < tail) {
        Point cur = ws->queue[head++];
        int cur_d = ws->dist[cur.y * ws->w + cur.x];
        for (int i = 0; i < 4; i++) {
            int dx, dy;
            snake_dir_delta(ALL_DIRS[i], &dx, &dy);
            int nx = cur.x + dx, ny = cur.y + dy;
            if (is_blocked(ws, nx, ny)) continue;
            int idx = ny * ws->w + nx;
            if (ws->dist[idx] != -1) continue;
            ws->dist[idx] = cur_d + 1;
            ws->parent[idx] = cur;
            ws->queue[tail++] = (Point){ nx, ny };
        }
    }
}

/* After bfs_all: distance to `target` and the first move of the shortest path. */
static int first_step_to(const AiWorkspace *ws, Point start, Point target, Direction *out_dir) {
    if (target.x < 0 || target.y < 0 || target.x >= ws->w || target.y >= ws->h) return -1;
    int d = ws->dist[target.y * ws->w + target.x];
    if (d <= 0) return -1;

    Point step = target;
    while (ws->parent[step.y * ws->w + step.x].x != start.x ||
           ws->parent[step.y * ws->w + step.x].y != start.y)
        step = ws->parent[step.y * ws->w + step.x];

    if (step.y < start.y) *out_dir = DIR_UP;
    else if (step.y > start.y) *out_dir = DIR_DOWN;
    else if (step.x < start.x) *out_dir = DIR_LEFT;
    else *out_dir = DIR_RIGHT;
    return d;
}

/* Count free cells reachable from (sx,sy), stopping at max_cells. */
static int flood_fill_count(AiWorkspace *ws, int sx, int sy, int max_cells) {
    if (is_blocked(ws, sx, sy)) return 0;
    memset(ws->visited, 0, (size_t)ws->cap);

    int head = 0, tail = 0, count = 0;
    ws->visited[sy * ws->w + sx] = 1;
    ws->queue[tail++] = (Point){ sx, sy };

    while (head < tail && count < max_cells) {
        Point cur = ws->queue[head++];
        count++;
        for (int i = 0; i < 4; i++) {
            int dx, dy;
            snake_dir_delta(ALL_DIRS[i], &dx, &dy);
            int nx = cur.x + dx, ny = cur.y + dy;
            if (is_blocked(ws, nx, ny)) continue;
            int idx = ny * ws->w + nx;
            if (ws->visited[idx]) continue;
            ws->visited[idx] = 1;
            ws->queue[tail++] = (Point){ nx, ny };
        }
    }
    return count;
}

/*
 * Pick the most attractive reachable orb: its growth value divided by how far away it is,
 * so a large orb is worth a longer trip than a small one. Returns the distance, or -1.
 */
static int best_orb_step(const GameState *state, const AiWorkspace *ws, Point head, Direction *out_dir) {
    int best_i = -1, best_score = -1;
    for (int i = 0; i < state->map.food_count; i++) {
        Point f = state->map.foods[i].pos;
        if (f.x < 0 || f.y < 0 || f.x >= ws->w || f.y >= ws->h) continue;
        int d = ws->dist[f.y * ws->w + f.x];
        if (d <= 0) continue;
        int score = growth_orb_value(state->map.foods[i].size) * 100 / (d + 3);
        if (score > best_score) { best_score = score; best_i = i; }
    }
    if (best_i < 0) return -1;
    return first_step_to(ws, head, state->map.foods[best_i].pos, out_dir);
}

static Direction choose_ai_direction(const GameState *state, int self_idx, const Snake *ai,
                                     AiWorkspace *ws) {
    int level = state->current_level;
    Point head = ai->segments[0];

    build_blocked_map(state, self_idx, ws);
    bfs_all(ws, head);

    /* 1) head towards food (level 1+), and towards a nearby booster (level 2+). */
    Direction chosen = ai->dir;
    bool found = false;

    {
        Direction d;
        if (best_orb_step(state, ws, head, &d) > 0 && !snake_is_opposite(ai->dir, d)) {
            chosen = d;
            found = true;
        }
    }
    if (level >= 2 && state->booster.active) {
        Direction d;
        int bd = first_step_to(ws, head, state->booster.pos, &d);
        if (bd > 0 && !snake_is_opposite(ai->dir, d) && (!found || bd <= 5)) {
            chosen = d;
            found = true;
        }
    }

    /* 2) level 1 AI is a bit clumsy: 15% of the time it wanders randomly. */
    if (level == 1 && (rand() % 100) < 15) {
        Direction cand[4];
        int n = 0;
        for (int i = 0; i < 4; i++) {
            int dx, dy;
            if (snake_is_opposite(ai->dir, ALL_DIRS[i])) continue;
            snake_dir_delta(ALL_DIRS[i], &dx, &dy);
            if (!is_blocked(ws, head.x + dx, head.y + dy)) cand[n++] = ALL_DIRS[i];
        }
        if (n > 0) return cand[rand() % n];
    }

    /* 3) accept the choice if it is safe (level 3 also demands enough room to live). */
    int cdx, cdy;
    snake_dir_delta(chosen, &cdx, &cdy);
    bool valid = !snake_is_opposite(ai->dir, chosen) && !is_blocked(ws, head.x + cdx, head.y + cdy);
    int space_needed = (level >= 3) ? ai->length : 1;
    int space = valid ? flood_fill_count(ws, head.x + cdx, head.y + cdy, space_needed + 4) : 0;
    if (valid && (level < 3 || space >= space_needed)) return chosen;

    /* 4) otherwise take the neighbour with the most open space. */
    int best_space = -1;
    Direction best = ai->dir;
    for (int i = 0; i < 4; i++) {
        int dx, dy;
        if (snake_is_opposite(ai->dir, ALL_DIRS[i])) continue;
        snake_dir_delta(ALL_DIRS[i], &dx, &dy);
        if (is_blocked(ws, head.x + dx, head.y + dy)) continue;
        int s = flood_fill_count(ws, head.x + dx, head.y + dy, ai->length + 8);
        if (s > best_space) { best_space = s; best = ALL_DIRS[i]; }
    }
    return best;
}

void ai_snake_eliminate(GameState *state, int idx) {
    Snake *ai = &state->ai_snakes[idx];
    if (!ai->alive) return;
    if (state->mode == MODE_ENDLESS) snake_drop_as_food(state, ai);   /* body becomes energy points */
    ai->alive = false;
    ai->respawn_timer = 0.0f;      /* starts the fade-out, then the respawn cooldown */
    ai->progress = 1.0f;           /* frozen at its last cell while it fades */
    snake_hold(ai);
}

/* Crash handling: an AI with an Extra Life survives (and stays put this tick). */
static void ai_crash(GameState *state, int idx) {
    Snake *ai = &state->ai_snakes[idx];
    if (ai->lives > 1) ai->lives -= 1;
    else ai_snake_eliminate(state, idx);
}

static bool hits_other_ai(const GameState *state, int self_idx, Point p) {
    for (int a = 0; a < state->active_ai_count; a++) {
        if (a == self_idx || !state->ai_snakes[a].alive) continue;
        const Snake *o = &state->ai_snakes[a];
        for (int i = 0; i < o->length; i++)
            if (o->segments[i].x == p.x && o->segments[i].y == p.y) return true;
    }
    return false;
}

void ai_snake_update(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING || dt <= 0.0f)
        return;
    if (state->ai_freeze_timer > 0.0f)
        return;                                    /* Freeze orb: every AI snake stands still */

    AiWorkspace ws = { 0 };
    bool ws_ready = false;

    for (int a = 0; a < state->active_ai_count; a++) {
        Snake *ai = &state->ai_snakes[a];
        if (!ai->alive || ai->length <= 0)
            continue;

        /* Initialize continuous coordinates on the first update. */
        if (!ai->continuous_initialized) {
            for (int i = 0; i < ai->length; i++) {
                ai->position[i] = (Vec2f){
                    (float)ai->segments[i].x,
                    (float)ai->segments[i].y
                };
                ai->previous_position[i] = ai->position[i];
            }

            int dx, dy;
            snake_dir_delta(ai->dir, &dx, &dy);

            ai->heading = atan2f((float)dy, (float)dx);
            ai->target_heading = ai->heading;
            ai->continuous_initialized = true;
        }

        /* Synchronize legacy grid coordinates for the existing BFS. */
        for (int i = 0; i < ai->length; i++) {
            ai->segments[i] = (Point){
                (int)lroundf(ai->position[i].x),
                (int)lroundf(ai->position[i].y)
            };
            ai->prev_segments[i] = ai->segments[i];
        }

        /* Plan ONCE per grid cell, like the original grid AI. (Planning every frame made the
         * level-1 random wandering fire 60 times a second.) */
        Point head_cell = ai->segments[0];
        if (head_cell.x != ai->ai_decision_cell.x || head_cell.y != ai->ai_decision_cell.y) {
            if (!ws_ready)
                ws_ready = ws_init(&ws, state->map.width, state->map.height);
            if (ws_ready) {
                ai->dir = choose_ai_direction(state, a, ai, &ws);
                ai->ai_decision_cell = head_cell;
                int ddx, ddy;
                snake_dir_delta(ai->dir, &ddx, &ddy);
                ai->ai_target_cell = (Point){ head_cell.x + ddx, head_cell.y + ddy };
            }
        }

        /* Steer towards the CENTRE of the next cell. Steering along a bare axis direction made the
         * head run along cell borders and clip walls and obstacles on either side. */
        ai->target_heading = atan2f((float)ai->ai_target_cell.y - ai->position[0].y,
                                    (float)ai->ai_target_cell.x - ai->position[0].x);

        float interval = snake_step_interval(
            ai, state->current_level, true
        );

        if (interval < 0.01f)
            interval = 0.01f;

        float speed = 1.0f / interval;
        ai->move_speed = speed;

        for (int i = 0; i < ai->length; i++)
            ai->previous_position[i] = ai->position[i];

        /* Smooth continuous movement and body following. */
        snake_continuous_update(
            ai->position,
            ai->length,
            &ai->heading,
            ai->target_heading,
            speed,
            SEGMENT_SPACING,
            speed / AI_TURN_RADIUS,                   /* faster AI turns faster: same tight radius */
            dt
        );

        snake_clamp_body(ai, &state->map);             /* a squeezed tail must not leave the arena */

        if (growth_update(ai, dt))                     /* time-based: also while a crash is handled */
            snake_check_board_full(state);

        int hx = (int)lroundf(ai->position[0].x);
        int hy = (int)lroundf(ai->position[0].y);

        /* Wall and obstacle collision. */
        bool crash =
            !map_is_inside(&state->map, hx, hy);

        if (!crash) {
            crash =
                state->map.grid[hy][hx] == CELL_WALL ||
                state->map.grid[hy][hx] == CELL_OBSTACLE;
        }

        /* Continuous self-collision. */
        for (int i = SELF_HIT_FIRST_SEGMENT; !crash && i < ai->length; i++) {
            float sx = ai->position[0].x - ai->position[i].x;
            float sy = ai->position[0].y - ai->position[i].y;

            if (sx * sx + sy * sy < 0.20f)
                crash = true;
        }

        /* Synchronize coordinates before checking other snakes. */
        for (int i = 0; i < ai->length; i++) {
            ai->segments[i] = (Point){
                (int)lroundf(ai->position[i].x),
                (int)lroundf(ai->position[i].y)
            };
            ai->prev_segments[i] = ai->segments[i];
        }

        /* Preserve existing player and other-AI collision checks. */
        if (!crash && state->player.alive) {
            for (int i = 0; i < state->player.length; i++) {
                float px = state->player.continuous_initialized
                    ? state->player.position[i].x
                    : (float)state->player.segments[i].x;

                float py = state->player.continuous_initialized
                    ? state->player.position[i].y
                    : (float)state->player.segments[i].y;

                float cx = ai->position[0].x - px;
                float cy = ai->position[0].y - py;

                if (cx * cx + cy * cy < 0.20f) {
                    crash = true;
                    break;
                }
            }
        }

        if (!crash)
            crash = hits_other_ai(state, a, (Point){ hx, hy });

        if (crash) {
            /* Restore the previous frame before applying the life penalty. */
            for (int i = 0; i < ai->length; i++) {
                ai->position[i] = ai->previous_position[i];
                ai->segments[i] = (Point){
                    (int)lroundf(ai->position[i].x),
                    (int)lroundf(ai->position[i].y)
                };
                ai->prev_segments[i] = ai->segments[i];
            }

            ai->ai_decision_cell = (Point){ -1, -1 };      /* choose a new way out next frame */
            ai_crash(state, a);
            continue;
        }

        /* Food and booster collection. */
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
            map_remove_food(&state->map, food_idx);
            growth_add(ai, growth_orb_value(orb_size));   /* same growth rules as the player */
            booster_apply_food(state, ai, food_type);
            growth_refill_orbs(state);                    /* automatic replenishment */
        }

        if (ate_booster)
            booster_collect(state, ai);

        if (state->screen != SCREEN_PLAYING)
            break;
    }

    if (ws_ready)
        ws_free(&ws);
}
