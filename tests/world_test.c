/*
 * tests/world_test.c - Headless unit and integration tests for v8.0 Infinite World.
 *
 * Tests:
 *   1. Signed coordinate math (positive, zero, negative) and 16x16 chunk boundaries.
 *   2. Dynamic chunk generation around player (5x5 active neighborhood = 25 chunks).
 *   3. Food and obstacle generation plus origin safe-zone guarantee.
 *   4. Unloading distant chunks that are NOT occupied by the snake body.
 *   5. Keeping distant chunks loaded when ANY snake segment occupies them.
 *   6. Continuous snake movement crossing chunk boundaries (0 <-> -1, 15 <-> 16, -16 <-> -17).
 *   7. Food consumption, score/growth, and obstacle collision across chunks.
 *   8. Full memory cleanup (world_free leaves zero loaded chunks).
 *   9. Coexistence check: Classic and Endless initialization still work cleanly.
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

static void count_chunk_items(const WorldChunk *chunk, void *user_data) {
    int *counts = (int *)user_data;
    counts[0] += chunk->food_count;
    for (int ly = 0; ly < WORLD_CHUNK_SIZE; ly++) {
        for (int lx = 0; lx < WORLD_CHUNK_SIZE; lx++) {
            if (chunk->cells[ly][lx] == CELL_OBSTACLE) counts[1]++;
        }
    }
}

int main(void) {
    printf("== 1. Signed coordinate math & chunk boundaries ==\n");
    {
        int cx, cy, lx, ly;
        world_cell_to_chunk(0, 0, &cx, &cy);
        world_cell_to_local(0, 0, &lx, &ly);
        CHECK(cx == 0 && cy == 0 && lx == 0 && ly == 0, "(0, 0) -> chunk (0,0) local (0,0)");

        world_cell_to_chunk(15, 15, &cx, &cy);
        world_cell_to_local(15, 15, &lx, &ly);
        CHECK(cx == 0 && cy == 0 && lx == 15 && ly == 15, "(15, 15) -> chunk (0,0) local (15,15)");

        world_cell_to_chunk(16, 0, &cx, &cy);
        world_cell_to_local(16, 0, &lx, &ly);
        CHECK(cx == 1 && cy == 0 && lx == 0 && ly == 0, "(16, 0) -> chunk (1,0) local (0,0)");

        world_cell_to_chunk(-1, -1, &cx, &cy);
        world_cell_to_local(-1, -1, &lx, &ly);
        CHECK(cx == -1 && cy == -1 && lx == 15 && ly == 15, "(-1, -1) -> chunk (-1,-1) local (15,15)");

        world_cell_to_chunk(-16, -16, &cx, &cy);
        world_cell_to_local(-16, -16, &lx, &ly);
        CHECK(cx == -1 && cy == -1 && lx == 0 && ly == 0, "(-16, -16) -> chunk (-1,-1) local (0,0)");

        world_cell_to_chunk(-17, -32, &cx, &cy);
        world_cell_to_local(-17, -32, &lx, &ly);
        CHECK(cx == -2 && cy == -2 && lx == 15 && ly == 0, "(-17, -32) -> chunk (-2,-2) local (15,0)");
    }

    printf("== 2. Chunk generation & safe zone ==\n");
    GameState st = { 0 };
    st.mode = MODE_INFINITE;
    world_init(&st.world, 12345u);
    snake_init_for_level(&st, INFINITE_DEFAULT_LEVEL, false);
    st.screen = SCREEN_PLAYING;

    int expected_active = (2 * WORLD_ACTIVE_RADIUS + 1) * (2 * WORLD_ACTIVE_RADIUS + 1);
    CHECK(st.world.chunk_count == expected_active, "origin spawns 5x5 = 25 chunks around player");
    CHECK(world_find_chunk(&st.world, 0, 0) != NULL, "origin chunk (0,0) loaded");
    CHECK(world_find_chunk(&st.world, -2, -2) != NULL, "negative corner chunk (-2,-2) loaded");
    CHECK(world_find_chunk(&st.world, 2, 2) != NULL, "positive corner chunk (2,2) loaded");
    CHECK(world_get_cell(&st.world, 0, 0) == CELL_EMPTY, "origin cell (0,0) is empty (safe zone)");

    bool safe_clear = true;
    for (int y = -WORLD_SPAWN_SAFE_RADIUS; y <= WORLD_SPAWN_SAFE_RADIUS; y++) {
        for (int x = -WORLD_SPAWN_SAFE_RADIUS; x <= WORLD_SPAWN_SAFE_RADIUS; x++) {
            if (abs(x) + abs(y) <= WORLD_SPAWN_SAFE_RADIUS) {
                if (world_get_cell(&st.world, x, y) != CELL_EMPTY) safe_clear = false;
            }
        }
    }
    CHECK(safe_clear, "entire origin safe zone is obstacle-free");

    int counts[2] = { 0, 0 };
    world_for_each_chunk(&st.world, count_chunk_items, counts);
    CHECK(counts[0] >= expected_active * WORLD_CHUNK_FOOD_MIN, "chunks generated food orbs");
    CHECK(counts[1] > 0, "chunks generated obstacles outside safe zone");

    printf("== 3. Unloading distant unoccupied chunks ==\n");
    /* Teleport a short snake far into negative coordinates to trigger recycling. */
    st.player.length = 3;
    for (int i = 0; i < 3; i++) {
        st.player.segments[i] = (Point){ -160 - i, -160 };
        st.player.position[i] = (Vec2f){ (float)(-160 - i), -160.0f };
    }
    st.player.continuous_initialized = true;
    world_update(&st.world, &st.player);
    CHECK(world_find_chunk(&st.world, 0, 0) == NULL, "old origin chunk (0,0) unloaded when far and unoccupied");
    CHECK(world_find_chunk(&st.world, -10, -10) != NULL, "new negative chunk (-10,-10) generated");
    CHECK(st.world.chunk_count == expected_active, "chunk count stays bounded at 25 after move");
    CHECK(st.world.total_chunks_unloaded == expected_active, "all 25 old unoccupied chunks were recycled");

    printf("== 4. Protecting distant chunks occupied by snake body ==\n");
    /* Head at chunk (10, 0), tail stretching back into chunk (0, 0) (distance > unload_radius). */
    world_get_or_create_chunk(&st.world, 0, 0);
    st.player.length = 4;
    st.player.segments[0] = (Point){ 160, 0 };
    st.player.position[0] = (Vec2f){ 160.0f, 0.0f };
    st.player.segments[1] = (Point){ 159, 0 };
    st.player.position[1] = (Vec2f){ 159.0f, 0.0f };
    st.player.segments[2] = (Point){ 1, 0 };
    st.player.position[2] = (Vec2f){ 1.0f, 0.0f };
    st.player.segments[3] = (Point){ 0, 0 };
    st.player.position[3] = (Vec2f){ 0.0f, 0.0f };
    world_update(&st.world, &st.player);
    CHECK(world_chunk_has_snake(0, 0, &st.player), "occupancy detects tail in chunk (0,0)");
    CHECK(world_find_chunk(&st.world, 0, 0) != NULL, "distant chunk (0,0) NOT unloaded while snake tail is inside");

    /* Once tail leaves chunk (0,0), it must be recycled on the next world_update. */
    st.player.segments[2] = (Point){ 158, 0 };
    st.player.position[2] = (Vec2f){ 158.0f, 0.0f };
    st.player.segments[3] = (Point){ 157, 0 };
    st.player.position[3] = (Vec2f){ 157.0f, 0.0f };
    world_update(&st.world, &st.player);
    CHECK(world_find_chunk(&st.world, 0, 0) == NULL, "chunk (0,0) recycled once snake tail leaves it");

    printf("== 5. Snake crossing negative chunk boundary & eating food ==\n");
    world_free(&st.world);
    world_init(&st.world, 777u);
    st.score = 0;
    st.foods_eaten = 0;
    snake_init_for_level(&st, INFINITE_DEFAULT_LEVEL, false);
    st.screen = SCREEN_PLAYING;

    /* Force snake near chunk boundary x=0 heading LEFT toward x=-1. */
    Snake *p = &st.player;
    p->length = 3;
    p->dir = DIR_LEFT;
    p->next_dir = DIR_LEFT;
    p->heading = (float)3.14159265359f;
    p->target_heading = p->heading;
    p->continuous_initialized = true;
    for (int i = 0; i < 3; i++) {
        p->segments[i] = (Point){ 1 + i, 0 };
        p->position[i] = (Vec2f){ (float)(1 + i), 0.0f };
    }
    WorldChunk *neg_chunk = world_get_or_create_chunk(&st.world, -1, 0);
    neg_chunk->cells[0][15] = CELL_EMPTY; /* (-1, 0) guaranteed clear */
    neg_chunk->food_count = 0;
    CHECK(world_add_food(neg_chunk, (Point){ -1, 0 }, FOOD_NORMAL, ORB_MEDIUM), "placed test food at (-1,0)");

    int score_before = st.score;
    for (int f = 0; f < 60; f++) {
        snake_step_player(&st, 1.0f / 60.0f);
        if (st.score > score_before) break;
    }
    CHECK(st.player.alive, "snake survives crossing x=0 -> x=-1 boundary");
    CHECK(st.score == score_before + SCORE_PER_FOOD * ORB_VALUE_MEDIUM, "eating food at (-1,0) awards score");
    CHECK(st.foods_eaten == 1, "foods_eaten incremented after eating across chunk boundary");

    printf("== 6. Obstacle collision in negative chunk ==\n");
    p->invincible_timer = 0.0f;
    p->lives = 1;
    p->alive = true;
    st.screen = SCREEN_PLAYING;
    for (int i = 0; i < 3; i++) {
        p->segments[i] = (Point){ -1 + i, -1 };
        p->position[i] = (Vec2f){ (float)(-1 + i), -1.0f };
    }
    p->heading = 3.14159265359f;
    p->target_heading = p->heading;
    WorldChunk *neg_ob = world_get_or_create_chunk(&st.world, -1, -1);
    /* (-2, -1) -> local (14, 15) in chunk (-1, -1) */
    neg_ob->cells[15][14] = CELL_OBSTACLE;
    for (int f = 0; f < 60; f++) {
        snake_step_player(&st, 1.0f / 60.0f);
        if (!st.player.alive) break;
    }
    CHECK(!st.player.alive && st.screen == SCREEN_GAME_OVER, "hitting obstacle in chunk (-1,-1) triggers Game Over");

    printf("== 7. Cleanup & deterministic regeneration ==\n");
    world_free(&st.world);
    CHECK(st.world.chunk_count == 0, "world_free leaves chunk_count == 0");

    world_init(&st.world, 9999u);
    WorldChunk *c1 = world_get_or_create_chunk(&st.world, -3, 5);
    CellType sample1[WORLD_CHUNK_SIZE][WORLD_CHUNK_SIZE];
    memcpy(sample1, c1->cells, sizeof(sample1));
    world_free(&st.world);

    world_init(&st.world, 9999u);
    WorldChunk *c2 = world_get_or_create_chunk(&st.world, -3, 5);
    CHECK(memcmp(sample1, c2->cells, sizeof(sample1)) == 0, "chunk terrain regenerates deterministically from seed");
    world_free(&st.world);

    printf("== 8. Classic & Endless coexistence ==\n");
    GameState classic = { 0 };
    classic.mode = MODE_CLASSIC;
    CHECK(map_init(&classic.map, 20, 15), "Classic map_init succeeds");
    snake_init_for_level(&classic, 1, false);
    CHECK(classic.active_ai_count == 1 && classic.player.alive, "Classic initializes AI and player");
    map_free(&classic.map);

    GameState endless = { 0 };
    endless.mode = MODE_ENDLESS;
    CHECK(map_init(&endless.map, 30, 20), "Endless map_init succeeds");
    snake_init_for_level(&endless, 2, false);
    CHECK(endless.active_ai_count == 1 && endless.player.alive, "Endless initializes AI and player");
    map_free(&endless.map);

    printf("== 9. v9.0 AI in Infinite World ==\n");
    {
        GameState inf = { 0 };
        inf.mode = MODE_INFINITE;
        world_init(&inf.world, 4242u);
        snake_init_for_level(&inf, INFINITE_DEFAULT_LEVEL, false);
        inf.screen = SCREEN_PLAYING;

        CHECK(inf.active_ai_count == INFINITE_AI_COUNT && inf.ai_snakes[0].alive,
              "AI spawns alive in Infinite World");
        int acx, acy;
        world_cell_to_chunk(inf.ai_snakes[0].segments[0].x, inf.ai_snakes[0].segments[0].y, &acx, &acy);
        CHECK(world_find_chunk(&inf.world, acx, acy) != NULL,
              "AI spawns inside a loaded chunk");

        /* Test AI pathfinding across chunk boundary (x=0 -> x=-1) to eat food. */
        Snake *ai = &inf.ai_snakes[0];
        inf.player.alive = false;
        ai->length = 3;
        ai->dir = DIR_LEFT;
        ai->heading = 3.14159265359f;
        ai->target_heading = ai->heading;
        ai->continuous_initialized = true;
        ai->ai_decision_cell = (Point){ -9999, -9999 };
        for (int i = 0; i < 3; i++) {
            ai->segments[i] = (Point){ 1 + i, 0 };
            ai->position[i] = (Vec2f){ (float)(1 + i), 0.0f };
        }
        /* Clear existing food in nearby chunks so AI targets our test orb at (-2, 0). */
        for (int cy = -1; cy <= 1; cy++) {
            for (int cx = -1; cx <= 1; cx++) {
                WorldChunk *c = world_find_chunk(&inf.world, cx, cy);
                if (c) c->food_count = 0;
            }
        }
        WorldChunk *cneg = world_get_or_create_chunk(&inf.world, -1, 0);
        cneg->cells[0][15] = CELL_EMPTY; /* (-1,0) */
        cneg->cells[0][14] = CELL_EMPTY; /* (-2,0) */
        cneg->cells[0][13] = CELL_EMPTY; /* (-3,0) */
        world_add_food(cneg, (Point){ -2, 0 }, FOOD_NORMAL, ORB_LARGE);
        for (int f = 0; f < 120; f++) {
            ai_snake_update(&inf, 1.0f / 60.0f);
            if (!world_find_food_at(&inf.world, -2, 0, NULL, NULL)) break;
        }
        CHECK(ai->alive && !world_find_food_at(&inf.world, -2, 0, NULL, NULL),
              "AI crosses chunk boundary (0 -> -1) and eats orb at (-2,0)");

        /* Test AI avoids unloaded chunk: remove chunk (-3, 0) ahead of AI at x=-32. */
        world_free(&inf.world);
        world_init(&inf.world, 555u);
        world_get_or_create_chunk(&inf.world, -2, 0); /* x in [-32, -17], y in [0, 15] */
        WorldChunk *c_loaded = world_find_chunk(&inf.world, -2, 0);
        c_loaded->food_count = 0;
        for (int ly = 0; ly < WORLD_CHUNK_SIZE; ly++)
            for (int lx = 0; lx < WORLD_CHUNK_SIZE; lx++)
                c_loaded->cells[ly][lx] = CELL_EMPTY;
        ai->alive = true;
        ai->length = 3;
        ai->dir = DIR_LEFT;
        ai->heading = 3.14159265359f;
        ai->target_heading = ai->heading;
        ai->continuous_initialized = true;
        ai->ai_decision_cell = (Point){ -9999, -9999 };
        ai->segments[0] = (Point){ -32, 8 };
        ai->position[0] = (Vec2f){ -32.0f, 8.0f };
        ai->segments[1] = (Point){ -31, 8 };
        ai->position[1] = (Vec2f){ -31.0f, 8.0f };
        ai->segments[2] = (Point){ -30, 8 };
        ai->position[2] = (Vec2f){ -30.0f, 8.0f };
        ai_snake_update(&inf, 1.0f / 60.0f);
        CHECK(ai->dir != DIR_LEFT && ai->alive,
              "AI turns away from unloaded chunk instead of entering it");

        /* Test AI death drops land in correct chunk coordinates (including negative). */
        ai->length = 3;
        ai->segments[0] = (Point){ -20, 4 };
        ai->segments[1] = (Point){ -19, 4 };
        ai->segments[2] = (Point){ -18, 4 };
        c_loaded->food_count = 0;
        ai_snake_eliminate(&inf, 0);
        WorldChunk *dc = NULL;
        int di = -1;
        bool found0 = world_find_food_at(&inf.world, -20, 4, &dc, &di) && dc->foods[di].type == FOOD_AI_DROP;
        bool found1 = world_find_food_at(&inf.world, -19, 4, &dc, &di) && dc->foods[di].type == FOOD_AI_DROP;
        bool found2 = world_find_food_at(&inf.world, -18, 4, &dc, &di) && dc->foods[di].type == FOOD_AI_DROP;
        CHECK(!ai->alive && found0 && found1 && found2,
              "AI death drops FOOD_AI_DROP orbs at exact negative world coordinates");

        /* Test AI respawn after cooldown near player. */
        inf.player.alive = true;
        inf.player.segments[0] = (Point){ 0, 0 };
        inf.player.position[0] = (Vec2f){ 0.0f, 0.0f };
        world_update(&inf.world, &inf.player);
        snake_update_timers(&inf, AI_RESPAWN_COOLDOWN + 0.1f);
        CHECK(inf.ai_snakes[0].alive, "AI respawns cleanly near player after cooldown");

        world_free(&inf.world);
    }

    printf("\nSummary: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
