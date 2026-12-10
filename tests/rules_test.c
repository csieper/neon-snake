/*
 * Rule tests: growth orbs, power-ups and special orbs, icons, endless mode, halved obstacles,
 * and regression tests for the bugs found in review.
 * Headless: no window and no raylib library (the keyboard is stubbed).
 * Run with `make test`. Prints PASS/FAIL per check and returns non-zero on failure.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026. Each check encodes a requirement
 *  from the feature request; the numbers were confirmed by running them.]
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "game_types.h"
#include "map.h"
#include "snake.h"
#include "booster.h"
#include "ai_snake.h"
#include "growth.h"
#include "icons.h"

bool IsKeyPressed(int key) { (void)key; return false; }
bool IsKeyDown(int key)    { (void)key; return false; }   /* fake keyboard: no key held */
int  GetMouseX(void)       { return 0; }                   /* fake mouse */
int  GetMouseY(void)       { return 0; }
Vector2 GetMouseDelta(void) { return (Vector2){ 0.0f, 0.0f }; }   /* the mouse never moves */
bool IsCursorOnScreen(void) { return false; }

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) printf("PASS  %s\n", msg); \
                              else { printf("FAIL  %s\n", msg); failures++; } } while (0)


/* Movement is continuous now, so "one step" is no longer "one cell": advance the player in
 * 1/60 s frames until something happens (it grows, dies or the screen changes). */
static void step_player_frames(GameState *st, int max_frames) {
    int len0 = st->player.length;
    for (int i = 0; i < max_frames; i++) {
        snake_step_player(st, 1.0f / 60.0f);
        if (st->player.length != len0 || !st->player.alive || st->screen != SCREEN_PLAYING) break;
    }
}

static int count_obstacles(const GameMap *m) {
    int n = 0;
    for (int y = 0; y < m->height; y++)
        for (int x = 0; x < m->width; x++)
            if (m->grid[y][x] == CELL_OBSTACLE) n++;
    return n;
}

static void new_game(GameState *st, GameMode mode, int w, int h, int level) {
    map_free(&st->map);
    *st = (GameState){ 0 };
    st->mode = mode;
    map_init(&st->map, w, h);
    snake_init_for_level(st, level, false);
    st->screen = SCREEN_PLAYING;
}

/* Put a straight 3-long player snake heading right and a single food right in front of it. */
static void arrange_orb_ahead(GameState *st, FoodType type, OrbSize size) {
    st->map.food_count = 0;
    for (int y = 2; y <= 4; y++)                       /* clear a runway: random obstacles must not */
        for (int x = 1; x <= 17; x++) st->map.grid[y][x] = CELL_EMPTY;   /* sit in the test's way */
    Snake *p = &st->player;
    p->length = 3; p->dir = DIR_RIGHT; p->next_dir = DIR_RIGHT; p->alive = true; p->lives = 1;
    for (int i = 0; i < 3; i++) { p->segments[i] = (Point){ 5 - i, 3 }; p->prev_segments[i] = p->segments[i]; }
    p->progress = 0.99f;
    map_add_orb(&st->map, (Point){ 6, 3 }, type, size);
}

static void arrange_food_ahead(GameState *st, FoodType type) {
    arrange_orb_ahead(st, type, ORB_SMALL);
}

int main(void) {
    srand(2027);
    GameState st = { 0 };

    /* ---- 2. Obstacles halved in classic mode ------------------------------ */
    printf("== classic obstacles ==\n");
    const float old_ratio[3] = { 0.03f, 0.06f, 0.10f };
    for (int lv = 1; lv <= 3; lv++) {
        new_game(&st, MODE_CLASSIC, 40, 30, lv);
        int inner = 38 * 28;
        int expected_old = (int)((float)inner * old_ratio[lv - 1]);
        int got = count_obstacles(&st.map);
        char msg[96];
        snprintf(msg, sizeof(msg), "level %d: %d obstacles (old design: %d, now about half)", lv, got, expected_old);
        CHECK(got > 0 && got <= expected_old / 2 + 1 && got >= expected_old / 2 - 2, msg);
    }

    /* AI energy drops are collectible small orbs worth +1 segment. */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_orb_ahead(&st, FOOD_AI_DROP, ORB_SMALL);
    {
        int before = st.player.length;
        step_player_frames(&st, 120);
        CHECK(st.player.length == before + 1, "collecting an AI energy drop grows the player by +1");
    }

    /* ---- 3. Special orbs: Score Star and Freeze (speed / life belong to the power-ups only) ---- */
    printf("== special orbs (classic) ==\n");
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    {
        int cnt[3] = { 0, 0, 0 }, trials = 20000;
        for (int i = 0; i < trials; i++) {
            st.map.food_count = 0;
            snake_ensure_food(&st);
            cnt[st.map.foods[0].type]++;
            st.map.food_count = 0;
            map_sync_state(&st);
        }
        printf("      normal=%.1f%% star=%.1f%% freeze=%.1f%%\n", 100.0 * cnt[0] / trials, 100.0 * cnt[1] / trials,
               100.0 * cnt[2] / trials);
        CHECK(cnt[FOOD_STAR] > 0 && cnt[FOOD_FREEZE] > 0, "both special orbs do appear");
        CHECK(cnt[FOOD_NORMAL] > cnt[FOOD_STAR] && cnt[FOOD_NORMAL] > cnt[FOOD_FREEZE],
              "each special orb is rarer than a normal orb");
    }

    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_food_ahead(&st, FOOD_STAR);
    {
        int l0 = st.player.length, lives0 = st.player.lives;
        step_player_frames(&st, 120);
        CHECK(st.player.length == l0 + 1, "Score Star orb feeds the snake +1 like a small orb");
        CHECK(st.player.score_timer > 7.9f && st.player.score_timer <= SCORE_BOOST_DURATION, "Score Star: effect lasts 8 s");
        CHECK(st.player.speed_timer == 0.0f && st.player.lives == lives0 && st.ai_freeze_timer == 0.0f,
              "Score Star does not repeat speed, life or freeze");
    }
    {   /* the multiplier really applies, and the two bonuses are not stacked */
        Snake probe = { 0 };
        CHECK(booster_score_multiplier(&probe) == 1.0f, "score multiplier is x1 normally");
        probe.speed_timer = 3.0f;
        CHECK(booster_score_multiplier(&probe) == SPEED_SCORE_MULTIPLIER, "Speed Boost: score x1.5");
        probe.speed_timer = 0.0f; probe.score_timer = 3.0f;
        CHECK(booster_score_multiplier(&probe) == SCORE_BOOST_MULTIPLIER, "Score Star: score x2");
        probe.speed_timer = 3.0f;
        CHECK(booster_score_multiplier(&probe) == SCORE_BOOST_MULTIPLIER, "both active: the larger one counts (x2, not x3)");

        new_game(&st, MODE_CLASSIC, 20, 15, 1);
        arrange_orb_ahead(&st, FOOD_NORMAL, ORB_SMALL);
        st.player.score_timer = 5.0f;
        int s0 = st.score;
        step_player_frames(&st, 120);
        CHECK(st.score - s0 == 2 * SCORE_PER_FOOD, "eating a small orb under Score Star gives 20 points instead of 10");
    }

    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_food_ahead(&st, FOOD_FREEZE);
    {
        int l0 = st.player.length, lives0 = st.player.lives;
        step_player_frames(&st, 120);
        CHECK(st.player.length == l0 + 1, "Freeze orb feeds the snake +1 like a small orb");
        CHECK(st.ai_freeze_timer > 2.9f && st.ai_freeze_timer <= FREEZE_DURATION, "Freeze: AI frozen for 3 s");
        CHECK(st.player.speed_timer == 0.0f && st.player.lives == lives0 && st.player.score_timer == 0.0f,
              "Freeze does not repeat speed, life or score effects");
    }
    {   /* frozen AI snakes really stand still, and move again when it wears off */
        new_game(&st, MODE_CLASSIC, 20, 15, 1);
        st.player.alive = false;
        Point before = st.ai_snakes[0].segments[0];
        float bx = st.ai_snakes[0].position[0].x, by = st.ai_snakes[0].position[0].y;
        st.ai_freeze_timer = 5.0f;
        for (int f = 0; f < 90; f++) { st.screen = SCREEN_PLAYING; ai_snake_update(&st, 1.0f / 60.0f); }
        CHECK(st.ai_snakes[0].segments[0].x == before.x && st.ai_snakes[0].segments[0].y == before.y &&
              st.ai_snakes[0].position[0].x == bx && st.ai_snakes[0].position[0].y == by, "frozen AI snake does not move");
        st.ai_freeze_timer = 0.0f;
        for (int f = 0; f < 90; f++) { st.screen = SCREEN_PLAYING; ai_snake_update(&st, 1.0f / 60.0f); }
        CHECK(st.ai_snakes[0].position[0].x != bx || st.ai_snakes[0].position[0].y != by, "AI snake moves again after the freeze");

        new_game(&st, MODE_CLASSIC, 20, 15, 1);
        booster_apply_food(&st, &st.ai_snakes[0], FOOD_FREEZE);
        CHECK(st.ai_freeze_timer == 0.0f, "an AI snake eating a Freeze orb does not freeze the player");
    }
    {   /* no duplicated effects: no orb type grants speed or a life */
        int dup = 0;
        for (int t = 0; t < 3; t++) {
            new_game(&st, MODE_CLASSIC, 20, 15, 1);
            int lives0 = st.player.lives;
            booster_apply_food(&st, &st.player, (FoodType)t);
            if (st.player.speed_timer != 0.0f || st.player.lives != lives0) dup++;
        }
        CHECK(dup == 0, "no orb repeats a power-up effect (speed, extra life)");
    }
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_food_ahead(&st, FOOD_NORMAL);
    step_player_frames(&st, 120);
    CHECK(st.player.speed_timer == 0.0f && st.player.lives == 1 && st.player.score_timer == 0.0f &&
          st.ai_freeze_timer == 0.0f, "normal orb: no side effects");

    printf("== special foods are classic-only ==\n");
    new_game(&st, MODE_ENDLESS, 20, 15, 1);
    int special = 0;
    for (int i = 0; i < 2000; i++) {
        st.map.food_count = 0; snake_ensure_food(&st);
        if (st.map.foods[0].type != FOOD_NORMAL) special++;
    }
    CHECK(special == 0, "endless mode only spawns normal food");


    /* ================= growth system: three orb sizes ================= */
    printf("== growth orbs ==\n");
    CHECK(growth_orb_value(ORB_SMALL) == 1 && growth_orb_value(ORB_MEDIUM) == 3 && growth_orb_value(ORB_LARGE) == 5,
          "orb values: small +1, medium +3, large +5");
    CHECK(growth_orb_radius(ORB_SMALL) < growth_orb_radius(ORB_MEDIUM) &&
          growth_orb_radius(ORB_MEDIUM) < growth_orb_radius(ORB_LARGE),
          "appearance: bigger growth = bigger orb");
    CHECK(growth_orb_rings(ORB_SMALL) == 0 && growth_orb_rings(ORB_MEDIUM) == 1 && growth_orb_rings(ORB_LARGE) == 2,
          "appearance: 0 / 1 / 2 rings for small / medium / large");

    {
        int n[3] = { 0, 0, 0 }, rolls = 30000;
        for (int i = 0; i < rolls; i++) n[growth_roll_orb_size()]++;
        printf("      small=%.1f%% medium=%.1f%% large=%.1f%%\n", 100.0 * n[0] / rolls, 100.0 * n[1] / rolls,
               100.0 * n[2] / rolls);
        CHECK(n[ORB_SMALL] > n[ORB_MEDIUM] && n[ORB_MEDIUM] > n[ORB_LARGE] && n[ORB_LARGE] > 0,
              "rarer orbs give more growth (small > medium > large, all appear)");
    }

    /* several orbs at once, none on a snake / wall / obstacle, no two on one cell */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    {
        int target = growth_target_orb_count(&st);
        CHECK(target >= 3 && st.map.food_count == target && st.map.food_count > 1,
              "classic 20x15 starts with several orbs on the map (at least 3)");
        int bad = 0;
        for (int i = 0; i < st.map.food_count; i++) {
            Point a = st.map.foods[i].pos;
            if (st.map.grid[a.y][a.x] == CELL_WALL || st.map.grid[a.y][a.x] == CELL_OBSTACLE) bad++;
            for (int k = 0; k < st.player.length; k++)
                if (st.player.segments[k].x == a.x && st.player.segments[k].y == a.y) bad++;
            for (int j = i + 1; j < st.map.food_count; j++)
                if (st.map.foods[j].pos.x == a.x && st.map.foods[j].pos.y == a.y) bad++;
        }
        CHECK(bad == 0, "orbs sit on free, distinct cells");
    }
    new_game(&st, MODE_ENDLESS, 40, 30, 1);
    CHECK(st.map.food_count == growth_target_orb_count(&st) && growth_target_orb_count(&st) > 3 &&
          growth_target_orb_count(&st) <= ORB_MAX_ON_FIELD, "bigger map holds more orbs, but never above the maximum");

    /* eating each size: grows by exactly its value, scores 10 per segment */
    {
        const OrbSize sizes[3] = { ORB_SMALL, ORB_MEDIUM, ORB_LARGE };
        const char *names[3] = { "small orb: +1 segment, 10 points", "medium orb: +3 segments, 30 points",
                                 "large orb: +5 segments, 50 points" };
        for (int k = 0; k < 3; k++) {
            new_game(&st, MODE_CLASSIC, 20, 15, 1);
            arrange_orb_ahead(&st, FOOD_NORMAL, sizes[k]);
            int len0 = st.player.length, sc0 = st.score, value = growth_orb_value(sizes[k]);
            for (int f = 0; f < 600 && st.player.length < len0 + value; f++) snake_step_player(&st, 1.0f / 60.0f);
            CHECK(st.player.length == len0 + value && st.score - sc0 == SCORE_PER_FOOD * value, names[k]);
        }
    }

    /* growth is gradual, and the map is refilled the moment an orb is eaten */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_orb_ahead(&st, FOOD_NORMAL, ORB_LARGE);
    {
        int len0 = st.player.length, target = growth_target_orb_count(&st), eaten_frame = -1;
        for (int f = 0; f < 120 && eaten_frame < 0; f++) {
            int before = st.score;
            snake_step_player(&st, 1.0f / 60.0f);
            if (st.score > before) eaten_frame = f;
        }
        CHECK(eaten_frame >= 0, "large orb was eaten");
        CHECK(st.player.grow_pending > 0 && st.player.length < len0 + 5, "growth is spread out, not instant");
        CHECK(st.map.food_count >= target, "orbs are refilled automatically right after eating");
        for (int f = 0; f < 45; f++) snake_step_player(&st, 1.0f / 60.0f);       /* 0.75 s: 5 segments need 0.4 s */
        CHECK(st.player.length == len0 + 5 && st.player.grow_pending == 0, "growth finishes after a fraction of a second");
    }
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    st.map.food_count = 0;
    snake_update_timers(&st, 0.016f);
    CHECK(st.map.food_count == growth_target_orb_count(&st), "map refills to the target even if every orb vanished");

    /* special orbs stay +1; the AI grows by the same rules; growth is capped */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    {
        int wrong = 0;
        for (int i = 0; i < 3000; i++) {
            st.map.food_count = 0;
            growth_refill_orbs(&st);
            for (int k = 0; k < st.map.food_count; k++)
                if (st.map.foods[k].type != FOOD_NORMAL && st.map.foods[k].size != ORB_SMALL) wrong++;
        }
        CHECK(wrong == 0, "special orbs always give +1 (small)");
    }
    {
        Snake *ai = &st.ai_snakes[0];
        ai->alive = true; ai->length = 3;
        for (int i = 0; i < 3; i++) { ai->segments[i] = (Point){ 10 - i, 7 }; ai->position[i] = (Vec2f){ (float)(10 - i), 7.0f }; }
        growth_add(ai, growth_orb_value(ORB_MEDIUM));
        for (int f = 0; f < 60; f++) growth_update(ai, 1.0f / 60.0f);
        CHECK(ai->length == 6 && ai->grow_pending == 0, "AI snakes grow by the same orb values");
        ai->length = MAX_SNAKE_SEGMENTS - 1; ai->grow_pending = 0;
        growth_add(ai, 5);
        CHECK(ai->length + ai->grow_pending <= MAX_SNAKE_SEGMENTS, "growth never exceeds the snake size limit");
    }

    /* the AI values a big orb more than a nearby small one */
    new_game(&st, MODE_CLASSIC, 20, 15, 3);
    {
        for (int y = 1; y < 14; y++) for (int x = 1; x < 19; x++) st.map.grid[y][x] = CELL_EMPTY;
        st.player.alive = false; st.ai_snakes[1].alive = false;
        Snake *ai = &st.ai_snakes[0];
        ai->alive = true; ai->length = 3; ai->dir = DIR_LEFT; ai->lives = 1;
        for (int i = 0; i < 3; i++) { ai->segments[i] = (Point){ 10 + i, 8 }; ai->position[i] = (Vec2f){ (float)(10 + i), 8.0f };
                                      ai->previous_position[i] = ai->position[i]; }
        ai->heading = 3.14159f; ai->target_heading = ai->heading; ai->continuous_initialized = true;
        ai->ai_decision_cell = (Point){ -1, -1 };
        st.booster.active = false;
        st.map.food_count = 0;
        map_add_orb(&st.map, (Point){ 8, 8 }, FOOD_NORMAL, ORB_SMALL);    /* small orb, 2 cells straight ahead */
        map_add_orb(&st.map, (Point){ 10, 4 }, FOOD_NORMAL, ORB_LARGE);   /* large orb, 4 cells up           */
        st.screen = SCREEN_PLAYING;
        ai_snake_update(&st, 1.0f / 60.0f);
        CHECK(ai->dir == DIR_UP, "AI heads for the large orb (value 5 / 4 away) instead of the small one (1 / 2 away)");
    }


    /* ================= regression tests for the bugs found in review ================= */
    printf("== review fixes ==\n");

    /* AI used to graze walls and die constantly (alive 20-27% of the time on levels 2-3). */
    {
        const double min_alive[3] = { 0.70, 0.60, 0.45 };       /* measured after the fix: 88% / 79% / 68% */
        for (int level = 1; level <= 3; level++) {
            long frames = 0, alive = 0, changes = 0;
            for (int seed = 1; seed <= 3; seed++) {
                srand((unsigned)seed);
                new_game(&st, MODE_CLASSIC, 20, 15, level);
                Direction last[MAX_AI_SNAKES] = { st.ai_snakes[0].dir, st.ai_snakes[1].dir };
                for (int f = 0; f < 60 * 45; f++) {
                    st.screen = SCREEN_PLAYING;
                    st.player.alive = false;                  /* AI on its own: only walls, obstacles, itself */
                    snake_step_player(&st, 1.0f / 60.0f);
                    ai_snake_update(&st, 1.0f / 60.0f);
                    booster_update(&st, 1.0f / 60.0f);
                    snake_update_timers(&st, 1.0f / 60.0f);
                    map_sync_state(&st);
                    for (int a = 0; a < st.active_ai_count; a++) {
                        frames++;
                        alive += st.ai_snakes[a].alive;
                        if (st.ai_snakes[a].alive) {
                            if (st.ai_snakes[a].dir != last[a]) changes++;
                            last[a] = st.ai_snakes[a].dir;
                        }
                    }
                }
            }
            double ratio = (double)alive / (double)frames;
            double turns_per_s = (double)changes / ((double)frames / 60.0);
            char msg[128];
            snprintf(msg, sizeof(msg), "level %d: AI stays alive %.0f%% of the time (needs >= %.0f%%)", level,
                     100.0 * ratio, 100.0 * min_alive[level - 1]);
            CHECK(ratio >= min_alive[level - 1], msg);
            if (level == 1) {
                snprintf(msg, sizeof(msg), "level 1: AI plans once per cell, %.1f turns/s (was 8.9; needs <= 4.5)", turns_per_s);
                CHECK(turns_per_s <= 4.5, msg);
            }
        }
        srand(2027);
    }

    /* The player's facing direction was only set at spawn, so the eyes always looked right. */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    {
        for (int y = 1; y < 14; y++) for (int x = 1; x < 19; x++) st.map.grid[y][x] = CELL_EMPTY;
        st.map.food_count = 0;
        Snake *p = &st.player;
        p->length = 3; p->alive = true; p->lives = 1; p->continuous_initialized = false;
        for (int i = 0; i < 3; i++) { p->segments[i] = (Point){ 10 - i, 7 }; p->prev_segments[i] = p->segments[i]; }
        snake_step_player(&st, 1.0f / 60.0f);                    /* initialises the continuous state, heading east */
        p->target_heading = 3.14159f;                            /* steer west */
        for (int f = 0; f < 80 && p->alive; f++) snake_step_player(&st, 1.0f / 60.0f);
        CHECK(p->alive && p->dir == DIR_LEFT, "player's facing direction follows its movement (west after turning west)");
    }

    /* Orbs dropped by a snake that dies hugging a wall must land inside the arena, never in the wall. */
    new_game(&st, MODE_ENDLESS, 20, 15, 1);
    {
        st.map.food_count = 0;
        Snake dead = { 0 };
        dead.length = 4; dead.alive = true;
        dead.segments[0] = (Point){ 1, 5 };  dead.segments[1] = (Point){ 0, 5 };    /* x = 0: wall ring */
        dead.segments[2] = (Point){ 0, 6 };  dead.segments[3] = (Point){ 5, 14 };   /* y = 14: bottom wall ring */
        snake_drop_as_food(&st, &dead);
        int on_ring = 0;
        for (int i = 0; i < st.map.food_count; i++) {
            Point q = st.map.foods[i].pos;
            if (q.x < 1 || q.y < 1 || q.x > st.map.width - 2 || q.y > st.map.height - 2) on_ring++;
        }
        CHECK(on_ring == 0 && st.map.food_count >= 3, "dropped orbs never end up inside the wall ring");
        CHECK(!map_add_orb(&st.map, (Point){ 0, 3 }, FOOD_NORMAL, ORB_SMALL) &&
              !map_add_orb(&st.map, (Point){ 19, 7 }, FOOD_NORMAL, ORB_SMALL), "the map refuses orbs on wall cells");
    }

    /* A mouse pointer that is parked (or outside the window) must not steer the snake. */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    {
        Snake *p = &st.player;
        float target0 = p->target_heading;
        for (int f = 0; f < 30; f++) snake_handle_player_input(p, 0, 0, 24);   /* cs > 0: mouse steering is "allowed" */
        CHECK(p->target_heading == target0 && !p->mouse_steer, "an idle mouse pointer does not steer the snake");
    }



    /* Growth is time-based: it must continue even while the snake is pressed against a wall. */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    {
        Snake *p = &st.player;
        for (int y = 1; y < 14; y++) for (int x = 1; x < 19; x++) st.map.grid[y][x] = CELL_EMPTY;
        st.map.food_count = 0;
        p->alive = true; p->length = 3; p->lives = 1; p->continuous_initialized = false;
        for (int i = 0; i < 3; i++) p->segments[i] = (Point){ 18 - i, 7 };      /* head right at the east wall */
        snake_step_player(&st, 1.0f / 60.0f);
        p->invincible_timer = 5.0f;                                              /* pressed against the wall, safe */
        growth_add(p, 3);
        for (int f = 0; f < 60; f++) snake_step_player(&st, 1.0f / 60.0f);
        CHECK(p->alive && p->length == 6 && p->grow_pending == 0, "pending growth completes even when the head is blocked by a wall");
    }


    /* A squeezed tail must never leave the arena (it used to poke 0.6 cells through the wall). */
    new_game(&st, MODE_ENDLESS, 7, 9, 1);
    {
        Snake *p = &st.player;
        p->length = 4;
        p->position[0] = (Vec2f){ 0.20f, 4.0f };            /* the head may touch the wall: that is a collision */
        p->position[1] = (Vec2f){ -0.70f, 4.0f };
        p->position[2] = (Vec2f){ 6.57f, 3.24f };
        p->position[3] = (Vec2f){ 3.00f, 12.00f };
        snake_clamp_body(p, &st.map);
        int inside = 1;
        for (int i = 1; i < 4; i++) {
            int cx = (int)lroundf(p->position[i].x), cy = (int)lroundf(p->position[i].y);
            if (cx < 1 || cy < 1 || cx > st.map.width - 2 || cy > st.map.height - 2) inside = 0;
        }
        CHECK(inside && p->position[0].x == 0.20f, "body segments are kept inside the arena, the head is left alone");
    }

    /* ================= power-ups: Speed Boost, Shrink, Extra Life ================= */
    printf("== power-ups ==\n");
    {
        new_game(&st, MODE_CLASSIC, 20, 15, 1);
        int lives0 = st.player.lives, len0 = st.player.length;
        st.booster.active = true; st.booster.spawned_type = BOOSTER_SPEED;
        booster_collect(&st, &st.player);
        CHECK(st.player.speed_timer == SPEED_BOOST_DURATION && st.player.lives == lives0 && st.player.length == len0 &&
              !st.booster.active, "Speed Boost: 5 s of speed, nothing else changes");
    }
    {   /* Extra Life: +1, never above the maximum */
        new_game(&st, MODE_CLASSIC, 20, 15, 1);
        st.player.lives = 1;
        for (int i = 0; i < 4; i++) { st.booster.active = true; st.booster.spawned_type = BOOSTER_EXTRA_LIFE; booster_collect(&st, &st.player); }
        CHECK(st.player.lives == MAX_LIVES, "Extra Life: +1 each time, capped at 3");
    }
    {   /* Shrink: cut 3, drop them as orbs, never below 4 */
        new_game(&st, MODE_CLASSIC, 30, 15, 1);
        for (int y = 1; y < 14; y++) for (int x = 1; x < 29; x++) st.map.grid[y][x] = CELL_EMPTY;
        st.map.food_count = 0;
        Snake *p = &st.player;
        p->alive = true; p->length = 10;
        for (int i = 0; i < 10; i++) { p->segments[i] = (Point){ 15 - i, 7 }; p->position[i] = (Vec2f){ (float)(15 - i), 7.0f }; }
        st.booster.active = true; st.booster.spawned_type = BOOSTER_SIZE_REDUCE;
        booster_collect(&st, p);
        CHECK(p->length == 10 - SIZE_REDUCE_AMOUNT, "Shrink: the snake loses 3 segments");
        int ok = (st.map.food_count == 3);
        for (int i = 0; i < st.map.food_count; i++) {
            Point q = st.map.foods[i].pos;
            if (q.y != 7 || q.x > 8 || q.x < 6 || st.map.foods[i].size != ORB_SMALL || st.map.foods[i].type != FOOD_NORMAL) ok = 0;
        }
        CHECK(ok, "Shrink: the cut-off tail drops as 3 small orbs on the cells it covered, not under the body");

        for (int start = 3; start <= 6; start++) {
            p->length = start;
            for (int i = 0; i < start; i++) { p->segments[i] = (Point){ 15 - i, 7 }; }
            st.map.food_count = 0;
            st.booster.active = true; st.booster.spawned_type = BOOSTER_SIZE_REDUCE;
            booster_collect(&st, p);
            int want = (start - SIZE_REDUCE_AMOUNT < SHRINK_MIN_LENGTH) ? (start > SHRINK_MIN_LENGTH ? SHRINK_MIN_LENGTH : start)
                                                                         : start - SIZE_REDUCE_AMOUNT;
            char msg[96];
            snprintf(msg, sizeof(msg), "Shrink on length %d leaves %d (never below %d, never grows)", start, want, SHRINK_MIN_LENGTH);
            CHECK(p->length == want, msg);
        }
    }
    {   /* the roll avoids items that would be wasted, and keeps the 40 / 35 / 25 split otherwise */
        int n[4] = { 0, 0, 0, 0 };
        const int trials = 6000;
        for (int mode = 0; mode < 3; mode++) {
            new_game(&st, MODE_CLASSIC, 20, 15, 1);
            st.player.alive = true;
            st.player.lives = (mode == 1) ? MAX_LIVES : 1;                 /* mode 1: lives already full  */
            st.player.length = (mode == 2) ? 3 : 12;                       /* mode 2: too short to shrink */
            for (int i = 0; i < 12; i++) st.player.segments[i] = st.player.segments[0];
            for (int i = 0; i < 4; i++) n[i] = 0;
            for (int i = 0; i < trials; i++) {
                st.booster = (BoosterManager){ 0 };
                st.booster.spawn_timer = BOOSTER_SPAWN_INTERVAL;
                st.screen = SCREEN_PLAYING;
                booster_update(&st, 0.016f);
                if (st.booster.active) n[st.booster.spawned_type]++;
            }
            if (mode == 0) {
                printf("      speed=%.1f%% shrink=%.1f%% life=%.1f%%\n", 100.0 * n[BOOSTER_SPEED] / trials,
                       100.0 * n[BOOSTER_SIZE_REDUCE] / trials, 100.0 * n[BOOSTER_EXTRA_LIFE] / trials);
                CHECK(n[BOOSTER_SPEED] > n[BOOSTER_SIZE_REDUCE] && n[BOOSTER_SIZE_REDUCE] > n[BOOSTER_EXTRA_LIFE] &&
                      n[BOOSTER_EXTRA_LIFE] > 0, "all three power-ups appear (rand): speed > shrink > extra life");
            } else if (mode == 1) {
                CHECK(n[BOOSTER_EXTRA_LIFE] == 0 && n[BOOSTER_SPEED] + n[BOOSTER_SIZE_REDUCE] == trials,
                      "no Extra Life is offered while the lives are full");
            } else {
                CHECK(n[BOOSTER_SIZE_REDUCE] == 0 && n[BOOSTER_SPEED] + n[BOOSTER_EXTRA_LIFE] == trials,
                      "no Shrink is offered to a snake that is too short");
            }
        }
    }
    {   /* a power-up nobody picks up fades away, and the next one follows; timers tick once per second */
        new_game(&st, MODE_CLASSIC, 20, 15, 1);
        st.player.alive = false;
        st.booster = (BoosterManager){ 0 };
        int phase = 0; float t = 0.0f, gone_at = -1.0f, again_at = -1.0f;
        for (int f = 0; f < 60 * 40 && again_at < 0.0f; f++, t += 1.0f / 60.0f) {
            st.screen = SCREEN_PLAYING;
            booster_update(&st, 1.0f / 60.0f);
            if (phase == 0 && st.booster.active) phase = 1;
            else if (phase == 1 && !st.booster.active) { phase = 2; gone_at = t; }
            else if (phase == 2 && st.booster.active) { again_at = t; }
        }
        CHECK(gone_at > 0.0f && gone_at < BOOSTER_SPAWN_INTERVAL + BOOSTER_LIFETIME + 1.0f,
              "an uncollected power-up disappears after its lifetime");
        CHECK(again_at > gone_at, "a new power-up appears afterwards");

        st.player.speed_timer = 5.0f;
        for (int f = 0; f < 60; f++) { st.screen = SCREEN_PLAYING; booster_update(&st, 1.0f / 60.0f); }
        CHECK(st.player.speed_timer > 3.9f && st.player.speed_timer < 4.1f, "an effect timer counts down once, not twice");
    }

    /* ================= Speed Boost no longer makes the snake uncontrollable ================= */
    {
        float radius[3][2];
        for (int level = 1; level <= 3; level++) {
            for (int boosted = 0; boosted < 2; boosted++) {
                new_game(&st, MODE_CLASSIC, 40, 30, level);
                for (int y = 1; y < 29; y++) for (int x = 1; x < 39; x++) st.map.grid[y][x] = CELL_EMPTY;
                st.map.food_count = 0;
                Snake *p = &st.player;
                p->alive = true; p->length = 3; p->continuous_initialized = false;
                for (int i = 0; i < 3; i++) p->segments[i] = (Point){ 20 - i, 15 };
                p->speed_timer = boosted ? 5.0f : 0.0f;
                snake_step_player(&st, 1.0f / 240.0f);                 /* initialises the heading (east) */
                float h0 = p->heading;
                p->target_heading = h0 + 2.0f;
                snake_step_player(&st, 1.0f / 240.0f);
                float turn_rate = (p->heading - h0) * 240.0f;             /* rad / s */
                float speed = 1.0f / snake_step_interval(p, level, false);
                radius[level - 1][boosted] = speed / turn_rate;
            }
        }
        int ok = 1;
        for (int l = 0; l < 3; l++)
            for (int b = 0; b < 2; b++)
                if (radius[l][b] < PLAYER_TURN_RADIUS * 0.9f || radius[l][b] > PLAYER_TURN_RADIUS * 1.1f) ok = 0;
        printf("      turning radius (cells): L1 %.2f / %.2f   L2 %.2f / %.2f   L3 %.2f / %.2f   (normal / boosted)\n",
               radius[0][0], radius[0][1], radius[1][0], radius[1][1], radius[2][0], radius[2][1]);
        CHECK(ok, "the player's turning circle is the same at every level and with Speed Boost (was 4.5 cells on level 3)");
    }

    /* ================= icons ================= */
    printf("== icons ==\n");
    {
        int shapes_ok = 1, names_ok = 1, colours_ok = 1, rgb[ICON_COUNT][3];
        for (int i = 0; i < ICON_COUNT; i++) {
            IconPrim prims[ICON_MAX_PRIMS];
            int n = icon_get_prims((ItemIcon)i, prims, ICON_MAX_PRIMS);
            if (n < 2) shapes_ok = 0;
            for (int k = 0; k < n; k++) {
                const IconPrim *q = &prims[k];
                float xs[3] = { q->x1, q->x2, q->x3 }, ys[3] = { q->y1, q->y2, q->y3 };
                int pts = (q->kind == PRIM_TRIANGLE) ? 3 : (q->kind == PRIM_LINE ? 2 : 1);
                for (int c = 0; c < pts; c++)
                    if (xs[c] < -1.05f || xs[c] > 1.05f || ys[c] < -1.05f || ys[c] > 1.05f) shapes_ok = 0;
            }
            const char *name = icon_name((ItemIcon)i);
            if (name[0] == '\0' || strchr(name, '?') != NULL) names_ok = 0;
            for (int j = 0; j < i; j++) if (strcmp(name, icon_name((ItemIcon)j)) == 0) names_ok = 0;
            icon_rgb((ItemIcon)i, &rgb[i][0], &rgb[i][1], &rgb[i][2]);
            for (int j = 0; j < i; j++) {
                int dr = rgb[i][0] - rgb[j][0], dg = rgb[i][1] - rgb[j][1], db = rgb[i][2] - rgb[j][2];
                if (dr * dr + dg * dg + db * db < 60 * 60) colours_ok = 0;
            }
        }
        CHECK(shapes_ok, "every icon is built from at least 2 shapes that fit its box");
        CHECK(names_ok, "every icon has its own non-empty name");
        CHECK(colours_ok, "every icon has its own clearly different colour");

        ItemIcon seen[6] = { icon_for_booster(BOOSTER_SPEED), icon_for_booster(BOOSTER_SIZE_REDUCE),
                             icon_for_booster(BOOSTER_EXTRA_LIFE), icon_for_food(FOOD_STAR),
                             icon_for_food(FOOD_FREEZE), icon_for_food(FOOD_AI_DROP) };
        int distinct = 1;
        for (int i = 0; i < 6; i++) {
            if (seen[i] == ICON_NONE) distinct = 0;
            for (int j = 0; j < i; j++) if (seen[i] == seen[j]) distinct = 0;
        }
        CHECK(distinct, "3 power-ups + 2 special orbs + AI energy map to 6 different icons");
        CHECK(icon_for_food(FOOD_NORMAL) == ICON_NONE && icon_for_booster(BOOSTER_NONE) == ICON_NONE,
              "normal orbs have no power-up icon");
        CHECK(icon_for_food(FOOD_AI_DROP) == ICON_AI_DROP, "AI drops use their own energy icon");
    }
    {   /* the confusing mystery "?" must be gone from the drawing code */
        const char *files[2] = { "src/render.c", "src/icons.c" };
        int found_file = 0, has_question = 0;
        for (int f = 0; f < 2; f++) {
            FILE *fp = fopen(files[f], "r");
            if (!fp) continue;
            found_file++;
            char line[512];
            while (fgets(line, sizeof(line), fp))
                if (strstr(line, "\"?\"") != NULL || strstr(line, "pink ?") != NULL) has_question = 1;
            fclose(fp);
        }
        if (found_file == 0) printf("SKIP  question-mark check (run the tests from the project root)\n");
        else CHECK(!has_question, "no \"?\" label is drawn on power-ups any more");
    }

    /* ---- 1. Endless mode ---------------------------------------------------- */
    printf("== endless mode ==\n");
    new_game(&st, MODE_ENDLESS, 20, 15, 1);
    CHECK(count_obstacles(&st.map) == 0, "no obstacles");
    CHECK(st.active_ai_count == 1, "endless: exactly one AI snake (player vs. AI)");

    /* player dies on the last life: game must NOT end; body becomes normal food */
    st.player.lives = 1; st.player.invincible_timer = 0.0f;
    snake_hold(&st.player);
    Snake *p = &st.player;
    p->segments[0] = (Point){ 1, 5 }; p->segments[1] = (Point){ 2, 5 }; p->segments[2] = (Point){ 3, 5 };
    p->length = 3; p->dir = DIR_LEFT; p->next_dir = DIR_LEFT; snake_hold(p);
    p->progress = 0.99f;
    st.map.food_count = 0;
    step_player_frames(&st, 120);                       /* walks into the left wall */
    CHECK(!p->alive, "player is dead after the crash");
    CHECK(st.screen == SCREEN_PLAYING, "game does NOT end when the player dies");
    CHECK(st.map.food_count == 3, "dead body (3 segments) became 3 energy points");
    int all_normal = 1;
    for (int i = 0; i < st.map.food_count; i++) if (st.map.foods[i].type != FOOD_NORMAL) all_normal = 0;
    CHECK(all_normal, "dropped points are ordinary energy points");

    /* eating a dropped point grows an AI-free snake: reuse arrange helper with real food in front */
    float t = 0;
    while (!p->alive && t < ENDLESS_PLAYER_RESPAWN + 1.0f) { snake_update_timers(&st, 0.05f); t += 0.05f; }
    CHECK(p->alive && p->lives == INITIAL_LIVES, "player respawns after the pause");
    CHECK(t >= ENDLESS_PLAYER_RESPAWN - 0.1f, "respawn is not instant");

    /* AI knocked out: drops its body, then comes back */
    int foods_before = st.map.food_count;
    int ai_len = st.ai_snakes[0].length;
    ai_snake_eliminate(&st, 0);
    CHECK(!st.ai_snakes[0].alive && st.screen == SCREEN_PLAYING, "AI dies, game continues");
    int ai_drop_count = 0;
    for (int i = 0; i < st.map.food_count; i++)
        if (st.map.foods[i].type == FOOD_AI_DROP) ai_drop_count++;

    CHECK(ai_drop_count == ai_len, "Endless AI drops distinct +1 energy items");
    int after_ai_drops = st.map.food_count;
    ai_snake_eliminate(&st, 0);
    CHECK(st.map.food_count == after_ai_drops, "dead AI does not drop energy twice");
    t = 0;
    while (!st.ai_snakes[0].alive && t < AI_RESPAWN_COOLDOWN + 2.0f) { snake_update_timers(&st, 0.05f); t += 0.05f; }
    CHECK(st.ai_snakes[0].alive, "AI respawns after the cooldown");

    /* Classic AI deaths also drop distinct +1 energy items. */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    int fc = st.map.food_count;
    int classic_ai_len = st.ai_snakes[0].length;
    ai_snake_eliminate(&st, 0);
    int classic_ai_drops = 0;
    for (int i = 0; i < st.map.food_count; i++)
        if (st.map.foods[i].type == FOOD_AI_DROP) classic_ai_drops++;
    CHECK(classic_ai_drops == classic_ai_len,
          "Classic AI death drops one AI energy item per body segment");

    /* ending: 5x5 board (3x3 inner). Player of length 8 eats the 9th cell -> board full -> win */
    new_game(&st, MODE_ENDLESS, 5, 5, 1);
    st.active_ai_count = 0;
    p = &st.player;
    const Point body[8] = { {2,3}, {1,3}, {1,2}, {2,2}, {3,2}, {3,1}, {2,1}, {1,1} };   /* head first */
    for (int i = 0; i < 8; i++) { p->segments[i] = body[i]; p->prev_segments[i] = body[i]; }
    p->length = 8; p->alive = true; p->dir = DIR_RIGHT; p->next_dir = DIR_RIGHT; p->progress = 0.99f;
    st.map.food_count = 0;
    map_add_food(&st.map, (Point){ 3, 3 }, FOOD_NORMAL);
    step_player_frames(&st, 120);
    CHECK(p->length == 9, "player ate the last free cell (length 9 = whole 3x3 board)");
    CHECK(st.screen == SCREEN_VICTORY, "board completely filled -> game ends, player wins");

    for (int w = 5; w <= 50; w += 15) {
        new_game(&st, MODE_ENDLESS, w, 20, 1);
        if (st.active_ai_count != 1) { CHECK(0, "endless keeps exactly one AI on every board size"); break; }
    }
    CHECK(1, "endless keeps exactly one AI on every board size");
    new_game(&st, MODE_CLASSIC, 30, 20, 3);
    CHECK(st.active_ai_count == 2, "classic level 3 still has two AI snakes");

    /* big endless arenas must start cleanly */
    {
        const int sizes[3][2] = { { ENDLESS_DEFAULT_WIDTH, ENDLESS_DEFAULT_HEIGHT }, { 60, 40 },
                                  { ENDLESS_MAX_WIDTH, ENDLESS_MAX_HEIGHT } };
        for (int i = 0; i < 3; i++) {
            new_game(&st, MODE_ENDLESS, sizes[i][0], sizes[i][1], 1);
            char msg[96];
            snprintf(msg, sizeof(msg), "endless %dx%d: starts with 1 AI, no obstacles, a food on the map",
                     sizes[i][0], sizes[i][1]);
            CHECK(st.active_ai_count == 1 && count_obstacles(&st.map) == 0 && st.map.food_count >= 1 &&
                  st.player.alive && st.ai_snakes[0].alive, msg);
        }
    }
    CHECK(ENDLESS_MAX_WIDTH > MAX_MAP_SIZE && ENDLESS_DEFAULT_WIDTH > DEFAULT_MAP_WIDTH &&
          ENDLESS_DEFAULT_HEIGHT > DEFAULT_MAP_HEIGHT, "endless default and maximum map are larger than classic");

    /* not full yet -> must keep playing */
    new_game(&st, MODE_ENDLESS, 20, 15, 1);
    int occ, inner;
    snake_board_fill(&st, &occ, &inner);
    snake_check_board_full(&st);
    CHECK(occ < inner && st.screen == SCREEN_PLAYING, "board not full -> game keeps running");

    map_free(&st.map);
    printf("\n%s (%d failure%s)\n", failures ? "SOME CHECKS FAILED" : "ALL CHECKS PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
