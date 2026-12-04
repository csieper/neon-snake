/*
 * Headless smoothness test (no window, no raylib library needed).
 *
 * It runs the real game logic for N frames and, every frame, computes where the
 * renderer would draw the HEAD of each AI snake. It then reports:
 *   - max_jump   : largest single-frame movement of the drawn head (in cells)
 *   - pops       : frames where the head moved more than POP_CELLS in one frame
 *   - backwards  : frames where the drawn head moved opposite to its heading
 *   - worst_ms   : slowest ai_snake_update() call
 *   - violations : broken rules (snake in a wall, two snakes overlapping, food under a snake)
 *
 * Usage: visual_smoothness [level] [width] [height] [jitter 0/1] [mode 0=classic 1=endless] [player lives]
 *
 * Build with -DLEGACY against the original sources to reproduce the old bug.
 *
 * [AI-assisted: Claude. Verified by running it against both the original and
 *  the fixed sources and comparing the numbers.]
 */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "raylib.h"        /* only for the IsKeyPressed prototype */
#include "game_types.h"
#include "map.h"
#include "snake.h"
#include "booster.h"
#include "ai_snake.h"

bool IsKeyPressed(int key) { (void)key; return false; }   /* stub: no keyboard */

#define POP_CELLS 0.35f

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
}

/* Where would the renderer draw the head of this snake right now? */
static void drawn_head(const GameState *st, const Snake *s, float *fx, float *fy) {
#ifdef LEGACY
    float t = st->move_progress;                 /* old code: ONE shared progress */
    Point cur = s->segments[0], prev = s->prev_segments[0];
    if (abs(cur.x - prev.x) > 1 || abs(cur.y - prev.y) > 1) prev = cur;
    *fx = (float)prev.x + (float)(cur.x - prev.x) * t;
    *fy = (float)prev.y + (float)(cur.y - prev.y) * t;
#else
    (void)st;
    snake_visual_pos(s, 0, fx, fy);              /* new code: per-snake progress */
#endif
}

/* Count rule violations in the current state. */
static int count_violations(const GameState *st) {
    int bad = 0;
    const Snake *all[1 + MAX_AI_SNAKES];
    int n = 0;
    all[n++] = &st->player;
    for (int a = 0; a < st->active_ai_count; a++) all[n++] = &st->ai_snakes[a];

    for (int i = 0; i < n; i++) {
        if (!all[i]->alive) continue;
        for (int k = 0; k < all[i]->length; k++) {
            Point p = all[i]->segments[k];
            if (!map_is_inside(&st->map, p.x, p.y) || st->map.grid[p.y][p.x] == CELL_WALL ||
                st->map.grid[p.y][p.x] == CELL_OBSTACLE) bad++;
#ifndef LEGACY
            if (map_food_index_at(&st->map, p.x, p.y) >= 0) bad++;               /* food under a snake */
#endif
            for (int j = i; j < n; j++) {                                          /* overlaps */
                if (!all[j]->alive) continue;
                for (int m = (j == i ? k + 1 : 0); m < all[j]->length; m++)
                    if (all[j]->segments[m].x == p.x && all[j]->segments[m].y == p.y) bad++;
            }
        }
    }
    return bad;
}

int main(int argc, char **argv) {
    int level    = (argc > 1) ? atoi(argv[1]) : 2;
    int w        = (argc > 2) ? atoi(argv[2]) : 20;
    int h        = (argc > 3) ? atoi(argv[3]) : 15;
    int jitter   = (argc > 4) ? atoi(argv[4]) : 0;     /* 1 = +-35% frame-time jitter */
    int mode     = (argc > 5) ? atoi(argv[5]) : 0;
    int lives    = (argc > 6) ? atoi(argv[6]) : 100000;
    int frames   = 60 * 120;                            /* two simulated minutes */
    srand(12345);

    GameState st = { 0 };
    st.mode = (GameMode)mode;
    map_init(&st.map, w, h);
    snake_init_for_level(&st, level, false);
    st.player.lives = lives;
    int violations = 0;

    float px[2] = {0}, py[2] = {0};
    bool  had[2] = { false, false };
    float max_jump = 0; int pops = 0, backwards = 0, samples = 0;
    double worst_ms = 0, total_ms = 0; long ai_calls = 0;

    for (int f = 0; f < frames; f++) {
        float dt = 1.0f / 60.0f;
        if (jitter) dt *= 0.65f + 0.7f * ((float)rand() / (float)RAND_MAX);
        if (f % 25 == 0) st.player.next_dir = (Direction)(rand() % 4);   /* wander */
        st.screen = SCREEN_PLAYING;

        snake_handle_player_input(&st.player);
        snake_step_player(&st, dt);
        double t0 = now_ms();
        ai_snake_update(&st, dt);
        double ms = now_ms() - t0; total_ms += ms; ai_calls++;
        if (ms > worst_ms) worst_ms = ms;
        booster_update(&st, dt);
        snake_update_timers(&st, dt);
        map_sync_state(&st);
        violations += count_violations(&st);

        for (int a = 0; a < st.active_ai_count; a++) {
            const Snake *s = &st.ai_snakes[a];
            if (!s->alive) { had[a] = false; continue; }
            float fx, fy; drawn_head(&st, s, &fx, &fy);
            if (had[a]) {
                float dx = fx - px[a], dy = fy - py[a];
                float d = sqrtf(dx * dx + dy * dy);
                int hx = 0, hy = 0;
                if (s->dir == DIR_UP) hy = -1; else if (s->dir == DIR_DOWN) hy = 1;
                else if (s->dir == DIR_LEFT) hx = -1; else hx = 1;
                if (d > max_jump) max_jump = d;
                if (d > POP_CELLS) pops++;
                if (dx * hx + dy * hy < -0.01f) backwards++;
                samples++;
            }
            px[a] = fx; py[a] = fy; had[a] = true;
        }
    }
    printf("level=%d map=%dx%d jitter=%d mode=%d | samples=%d max_jump=%.2f cells pops=%d backwards=%d "
           "violations=%d | ai_update avg=%.4f ms worst=%.3f ms\n",
           level, w, h, jitter, mode, samples, max_jump, pops, backwards, violations,
           total_ms / (double)ai_calls, worst_ms);
    map_free(&st.map);
    return 0;
}
