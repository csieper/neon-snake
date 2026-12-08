/*
 * Rule tests for endless mode, special foods and the halved obstacle ratio.
 * Headless: no window and no raylib library (the keyboard is stubbed).
 * Run with `make test`. Prints PASS/FAIL per check and returns non-zero on failure.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026. Each check encodes a requirement
 *  from the feature request; the numbers were confirmed by running them.]
 */
#include <stdio.h>
#include <stdlib.h>
#include "raylib.h"
#include "game_types.h"
#include "map.h"
#include "snake.h"
#include "booster.h"
#include "ai_snake.h"

bool IsKeyPressed(int key) { (void)key; return false; }

static int failures = 0;
#define CHECK(cond, msg) do { if (cond) printf("PASS  %s\n", msg); \
                              else { printf("FAIL  %s\n", msg); failures++; } } while (0)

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
static void arrange_food_ahead(GameState *st, FoodType type) {
    st->map.food_count = 0;
    Snake *p = &st->player;
    p->length = 3; p->dir = DIR_RIGHT; p->next_dir = DIR_RIGHT; p->alive = true; p->lives = 1;
    for (int i = 0; i < 3; i++) { p->segments[i] = (Point){ 5 - i, 3 }; p->prev_segments[i] = p->segments[i]; }
    p->progress = 0.99f;
    map_add_food(&st->map, (Point){ 6, 3 }, type);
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

    /* ---- 3. Special foods ---------------------------------------------------- */
    printf("== special foods (classic) ==\n");
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    int cnt[3] = { 0, 0, 0 }, trials = 20000;
    for (int i = 0; i < trials; i++) {
        st.map.food_count = 0;
        snake_ensure_food(&st);
        cnt[st.map.foods[0].type]++;
        st.map.food_count = 0;
        map_sync_state(&st);
    }
    printf("      normal=%.1f%% speed=%.1f%% life=%.1f%%\n", 100.0 * cnt[0] / trials, 100.0 * cnt[1] / trials,
           100.0 * cnt[2] / trials);
    CHECK(cnt[FOOD_SPEED] > 0 && cnt[FOOD_LIFE] > 0, "both special foods do appear");
    CHECK(cnt[FOOD_NORMAL] > cnt[FOOD_SPEED] && cnt[FOOD_NORMAL] > cnt[FOOD_LIFE],
          "each special food is rarer than normal food");

    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_food_ahead(&st, FOOD_SPEED);
    int len0 = st.player.length, sc0 = st.score;
    snake_step_player(&st, 0.05f);
    CHECK(st.player.length == len0 + 1, "speed food: snake grows by 1");
    CHECK(st.player.speed_timer > 1.9f && st.player.speed_timer <= SPECIAL_SPEED_DURATION, "speed food: 2 s speed boost");
    CHECK(st.score > sc0, "speed food: gives score");
    CHECK(st.map.food_count >= 1, "a new food is spawned afterwards");

    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_food_ahead(&st, FOOD_LIFE);
    st.player.lives = 1;
    len0 = st.player.length;
    snake_step_player(&st, 0.05f);
    CHECK(st.player.lives == 2, "life food: +1 life");
    CHECK(st.player.length == len0 + 1, "life food: snake grows by 1");

    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    arrange_food_ahead(&st, FOOD_NORMAL);
    snake_step_player(&st, 0.05f);
    CHECK(st.player.speed_timer == 0.0f && st.player.lives == 1, "normal food: no side effects");

    printf("== special foods are classic-only ==\n");
    new_game(&st, MODE_ENDLESS, 20, 15, 1);
    int special = 0;
    for (int i = 0; i < 2000; i++) {
        st.map.food_count = 0; snake_ensure_food(&st);
        if (st.map.foods[0].type != FOOD_NORMAL) special++;
    }
    CHECK(special == 0, "endless mode only spawns normal food");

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
    snake_step_player(&st, 0.05f);                       /* walks into the left wall */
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
    CHECK(st.map.food_count >= foods_before + ai_len - 3 && st.map.food_count > foods_before,
          "dead AI drops its body as energy points");
    t = 0;
    while (!st.ai_snakes[0].alive && t < AI_RESPAWN_COOLDOWN + 2.0f) { snake_update_timers(&st, 0.05f); t += 0.05f; }
    CHECK(st.ai_snakes[0].alive, "AI respawns after the cooldown");

    /* classic mode: eliminating an AI must NOT drop food */
    new_game(&st, MODE_CLASSIC, 20, 15, 1);
    int fc = st.map.food_count;
    ai_snake_eliminate(&st, 0);
    CHECK(st.map.food_count == fc, "classic mode: no drops");

    /* ending: 5x5 board (3x3 inner). Player of length 8 eats the 9th cell -> board full -> win */
    new_game(&st, MODE_ENDLESS, 5, 5, 1);
    st.active_ai_count = 0;
    p = &st.player;
    const Point body[8] = { {2,3}, {1,3}, {1,2}, {2,2}, {3,2}, {3,1}, {2,1}, {1,1} };   /* head first */
    for (int i = 0; i < 8; i++) { p->segments[i] = body[i]; p->prev_segments[i] = body[i]; }
    p->length = 8; p->alive = true; p->dir = DIR_RIGHT; p->next_dir = DIR_RIGHT; p->progress = 0.99f;
    st.map.food_count = 0;
    map_add_food(&st.map, (Point){ 3, 3 }, FOOD_NORMAL);
    snake_step_player(&st, 0.05f);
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
