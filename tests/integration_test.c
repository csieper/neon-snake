/*
 * tests/integration_test.c - v10.0 Three-Mode Integration & Stress Acceptance Suite.
 *
 * Verifies:
 *   1. Mode initialization, restart, and cross-mode switching (Classic / Endless / Infinite).
 *   2. Movement, growth energy, boosters, special orbs, collisions, death, and respawn.
 *   3. AI behavior across all three modes (pathing, boundary avoidance, drops, respawn).
 *   4. Long-running Infinite World simulation (3,000 frames = 50 s) verifying bounded
 *      chunk count, finite coordinates (no NaN/Inf), and clean dynamic memory lifecycle.
 *
 * Run with:  make test-integration
 *
 * [AI-assisted: Gemini (Google), Dec 2026 - v10.0 acceptance suite.]
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "raylib.h"
#include "game_types.h"
#include "map.h"
#include "world.h"
#include "snake.h"
#include "booster.h"
#include "growth.h"
#include "ai_snake.h"

bool IsKeyPressed(int key) { (void)key; return false; }
bool IsKeyDown(int key)    { (void)key; return false; }
bool IsMouseButtonDown(int button) { (void)button; return false; }
int  GetMouseX(void)       { return 0; }
int  GetMouseY(void)       { return 0; }
Vector2 GetMouseDelta(void) { return (Vector2){ 0.0f, 0.0f }; }
bool IsCursorOnScreen(void) { return false; }

static int failures = 0;
#define CHECK(cond, msg) do { \
    if (cond) printf("PASS  %s\n", msg); \
    else { printf("FAIL  %s\n", msg); failures++; } \
} while (0)

static void start_mode(GameState *st, GameMode mode, int w, int h, int level, unsigned int seed) {
    st->mode = mode;
    if (mode == MODE_INFINITE) {
        map_free(&st->map);
        world_init(&st->world, seed);
        snake_init_for_level(st, INFINITE_DEFAULT_LEVEL, false);
    } else {
        world_free(&st->world);
        map_init(&st->map, w, h);
        snake_init_for_level(st, level, false);
    }
    st->screen = SCREEN_PLAYING;
}

static bool snake_coords_finite(const Snake *s) {
    for (int i = 0; i < s->length; i++) {
        if (!isfinite(s->position[i].x) || !isfinite(s->position[i].y)) return false;
    }
    return isfinite(s->heading) && isfinite(s->target_heading);
}

static void assert_no_stale_world(const GameState *st, const char *label) {
    CHECK(st->world.chunk_count == 0, label);
}

int main(void) {
    srand(10102026u);
    GameState st = { 0 };

    printf("== 1. Cross-mode init / switch / restart lifecycle ==\n");
    start_mode(&st, MODE_CLASSIC, 20, 15, 1, 1u);
    CHECK(st.map.grid != NULL && st.world.chunk_count == 0 && st.active_ai_count == 1,
          "Classic starts cleanly with finite map and 1 AI");

    start_mode(&st, MODE_ENDLESS, 40, 30, 2, 2u);
    CHECK(st.map.grid != NULL && st.map.width == 40 && st.active_ai_count == 1,
          "Switching Classic -> Endless resizes cleanly");
    assert_no_stale_world(&st, "No Infinite chunks remain in Endless mode");

    start_mode(&st, MODE_INFINITE, 20, 15, 2, 123u);
    CHECK(st.map.grid == NULL && st.world.chunk_count == 25 && st.active_ai_count == INFINITE_AI_COUNT,
          "Switching Endless -> Infinite frees GameMap and loads 25 chunks + AI");

    start_mode(&st, MODE_CLASSIC, 30, 20, 3, 4u);
    CHECK(st.map.grid != NULL && st.active_ai_count == 2,
          "Switching Infinite -> Classic level 3 restores 2 AI snakes");
    assert_no_stale_world(&st, "No Infinite chunks remain after switching back to Classic");

    printf("== 2. Classic mode gameplay flow (growth, boosters, end states) ==\n");
    start_mode(&st, MODE_CLASSIC, 20, 15, 1, 5u);
    {
        int start_len = st.player.length;
        growth_add(&st.player, GROWTH_ENERGY_PER_SEGMENT);
        CHECK(st.player.grow_pending == 1, "Classic: 5 energy queues 1 segment");
        for (int i = 0; i < 20; i++) growth_update(&st.player, 1.0f / 60.0f);
        CHECK(st.player.length == start_len + 1, "Classic: gradual growth extends snake by 1");

        st.booster.active = true;
        st.booster.spawned_type = BOOSTER_EXTRA_LIFE;
        booster_collect(&st, &st.player);
        CHECK(st.player.lives == INITIAL_LIVES + 1, "Classic: Extra Life increments lives");

        st.booster.active = true;
        st.booster.spawned_type = BOOSTER_SPEED;
        booster_collect(&st, &st.player);
        CHECK(st.player.speed_timer > 0.0f, "Classic: Speed Boost activates timer");

        /* Run AI safely for 2 seconds */
        for (int f = 0; f < 120; f++) {
            ai_snake_update(&st, 1.0f / 60.0f);
            booster_update(&st, 1.0f / 60.0f);
            snake_update_timers(&st, 1.0f / 60.0f);
        }
        CHECK(snake_coords_finite(&st.ai_snakes[0]), "Classic: AI coordinates remain finite");
    }

    printf("== 3. Endless mode gameplay flow (death, respawn, no obstacles) ==\n");
    start_mode(&st, MODE_ENDLESS, 20, 15, 2, 6u);
    {
        int obs = 0;
        for (int y = 0; y < st.map.height; y++)
            for (int x = 0; x < st.map.width; x++)
                if (st.map.grid[y][x] == CELL_OBSTACLE) obs++;
        CHECK(obs == 0, "Endless: zero obstacles generated");

        st.player.alive = false;
        st.player.lives = 0;
        st.player.respawn_timer = 0.0f;
        snake_update_timers(&st, ENDLESS_PLAYER_RESPAWN + 0.1f);
        CHECK(st.player.alive && st.screen == SCREEN_PLAYING,
              "Endless: dead player respawns cleanly and game keeps running");

        ai_snake_eliminate(&st, 0);
        CHECK(!st.ai_snakes[0].alive, "Endless: AI can be eliminated");
        snake_update_timers(&st, AI_RESPAWN_COOLDOWN + 0.1f);
        CHECK(st.ai_snakes[0].alive, "Endless: eliminated AI respawns cleanly");
    }

    printf("== 4. Infinite World mode flow (Extra Life, Shrink, Game Over, boosters) ==\n");
    start_mode(&st, MODE_INFINITE, 20, 15, 2, 777u);
    {
        /* Extra Life saves player on obstacle hit in negative chunk */
        Snake *p = &st.player;
        p->lives = 2;
        p->invincible_timer = 0.0f;
        p->length = 3;
        p->heading = 3.14159265359f;
        p->target_heading = p->heading;
        p->continuous_initialized = true;
        for (int i = 0; i < 3; i++) {
            p->segments[i] = (Point){ i, 0 };
            p->position[i] = (Vec2f){ (float)i, 0.0f };
        }
        WorldChunk *cn = world_get_or_create_chunk(&st.world, -1, 0);
        cn->cells[0][15] = CELL_OBSTACLE; /* (-1, 0) */
        for (int f = 0; f < 60; f++) {
            snake_step_player(&st, 1.0f / 60.0f);
            if (p->lives < 2) break;
        }
        CHECK(p->alive && p->lives == 1 && p->invincible_timer > 0.0f,
              "Infinite: Extra Life protects player on obstacle hit");

        /* Shrink drops orbs cleanly into chunks */
        p->length = 7;
        for (int i = 0; i < 7; i++) {
            p->segments[i] = (Point){ 5 + i, 5 };
            p->position[i] = (Vec2f){ (float)(5 + i), 5.0f };
        }
        st.booster.active = true;
        st.booster.spawned_type = BOOSTER_SIZE_REDUCE;
        booster_collect(&st, p);
        CHECK(p->length == 4, "Infinite: Shrink reduces length from 7 to 4");
        CHECK(world_find_food_at(&st.world, 11, 5, NULL, NULL),
              "Infinite: Shrink drops cut-off tail segment as orb inside chunk");

        /* Booster spawning succeeds in Infinite World */
        st.booster.active = false;
        st.booster.spawn_timer = BOOSTER_SPAWN_INTERVAL;
        booster_update(&st, 0.02f);
        CHECK(st.booster.active && world_get_cell(&st.world, st.booster.pos.x, st.booster.pos.y) == CELL_EMPTY,
              "Infinite: dynamic booster spawns on an empty loaded cell");

        /* Final life crash triggers Game Over */
        p->lives = 1;
        p->invincible_timer = 0.0f;
        p->heading = 3.14159265359f;
        p->target_heading = p->heading;
        for (int i = 0; i < 3; i++) {
            p->segments[i] = (Point){ i, 0 };
            p->position[i] = (Vec2f){ (float)i, 0.0f };
        }
        p->length = 3;
        for (int f = 0; f < 60; f++) {
            snake_step_player(&st, 1.0f / 60.0f);
            if (!p->alive) break;
        }
        CHECK(!p->alive && st.screen == SCREEN_GAME_OVER,
              "Infinite: losing final life triggers Game Over");
    }

    printf("== 5. Long-running Infinite World stress test (3,000 frames = 50 s) ==\n");
    start_mode(&st, MODE_INFINITE, 20, 15, 2, 20261218u);
    {
        const float dt = 1.0f / 60.0f;
        int max_chunks = 0;
        bool all_finite = true;

        for (int frame = 0; frame < 3000; frame++) {
            /* Keep player alive & sweeping continuously across positive and negative chunks. */
            st.player.alive = true;
            st.player.invincible_timer = 1.0f;
            st.player.target_heading = 0.8f * sinf((float)frame * 0.015f) + (float)frame * 0.002f;
            st.screen = SCREEN_PLAYING;

            snake_step_player(&st, dt);
            ai_snake_update(&st, dt);
            booster_update(&st, dt);
            snake_update_timers(&st, dt);
            world_update(&st.world, &st.player);

            if (st.world.chunk_count > max_chunks) max_chunks = st.world.chunk_count;
            if (!snake_coords_finite(&st.player)) all_finite = false;
            for (int a = 0; a < st.active_ai_count; a++) {
                if (st.ai_snakes[a].alive && !snake_coords_finite(&st.ai_snakes[a]))
                    all_finite = false;
            }
        }
        printf("      generated=%d unloaded=%d current=%d peak=%d\n",
               st.world.total_chunks_generated, st.world.total_chunks_unloaded,
               st.world.chunk_count, max_chunks);
        CHECK(all_finite, "Stress: zero NaN/Inf coordinates across 3,000 frames");
        CHECK(st.world.total_chunks_generated > 25 && st.world.total_chunks_unloaded > 0,
              "Stress: chunks were dynamically generated AND recycled during travel");
        CHECK(max_chunks <= 121,
              "Stress: loaded chunk count stayed strictly bounded (<= 11x11)");
    }

    printf("== 6. Final memory teardown ==\n");
    map_free(&st.map);
    world_free(&st.world);
    CHECK(st.map.grid == NULL && st.map.foods == NULL && st.world.chunk_count == 0,
          "Final teardown leaves zero allocated map grids or world chunks");

    printf("\nSummary: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
