#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "raylib.h"
#include "game_types.h"
#include "map.h"
#include "snake.h"
#include "booster.h"
#include "ai_snake.h"
#include "render.h"

#define HIGHSCORE_FILE "highscore.dat"

static int load_high_score(void) {
    FILE *fp = fopen(HIGHSCORE_FILE, "rb");
    if (!fp) return 0;
    int hs = 0;
    if (fread(&hs, sizeof(int), 1, fp) != 1 || hs < 0) {
        hs = 0;
    }
    fclose(fp);
    return hs;
}

static void save_high_score(int hs) {
    if (hs < 0) hs = 0;
    FILE *fp = fopen(HIGHSCORE_FILE, "wb");
    if (!fp) return;
    fwrite(&hs, sizeof(int), 1, fp);
    fclose(fp);
}

static bool start_new_session(GameState *state, int width, int height, int level, bool keep_progress) {
    if (!state) return false;
    if (width < MIN_MAP_SIZE) width = MIN_MAP_SIZE;
    if (height < MIN_MAP_SIZE) height = MIN_MAP_SIZE;

    if (!map_init(&state->map, width, height)) {
        return false;
    }

    snake_init_for_level(state, level, keep_progress);
    state->screen = SCREEN_PLAYING;
    return true;
}

int main(void) {
    srand((unsigned int)time(NULL));

    GameState state = { 0 };
    state.screen = SCREEN_MENU;
    state.current_level = 1;
    state.high_score = load_high_score();

    int input_w = DEFAULT_MAP_WIDTH;
    int input_h = DEFAULT_MAP_HEIGHT;
    int active_field = 0;

    InitWindow(960, 680, "Neon Arena: Snake vs. AI");
    SetTargetFPS(60);

    RenderAudio audio = { 0 };
    render_audio_init(&audio);

    bool should_quit = false;

    while (!WindowShouldClose() && !should_quit) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;

        GameScreenState prev_screen = state.screen;
        int prev_score = state.score;
        float prev_speed_timer = state.booster.speed_boost_timer;
        int prev_lives = state.player.lives;

        MenuAction action = render_update_menu_input(&state, &input_w, &input_h, &active_field);
        if (action == MENU_ACTION_START_GAME) {
            start_new_session(&state, input_w, input_h, 1, false);
        } else if (action == MENU_ACTION_RESTART) {
            int w = (state.map.width >= MIN_MAP_SIZE) ? state.map.width : input_w;
            int h = (state.map.height >= MIN_MAP_SIZE) ? state.map.height : input_h;
            start_new_session(&state, w, h, 1, false);
        } else if (action == MENU_ACTION_NEXT_LEVEL) {
            int next_lv = state.current_level + 1;
            if (next_lv > MAX_LEVELS) next_lv = MAX_LEVELS;
            start_new_session(&state, state.map.width, state.map.height, next_lv, true);
        } else if (action == MENU_ACTION_QUIT) {
            should_quit = true;
        }

        if (state.screen == SCREEN_PLAYING) {
            snake_handle_player_input(&state.player);
            snake_step_player(&state, dt);
            ai_snake_update(&state, dt);
            booster_update(&state, dt);
            snake_update_timers(&state, dt);

            map_sync_entities(&state.map, &state.player, state.ai_snakes, state.active_ai_count,
                              &state.booster, state.map.food_pos, state.map.has_food);

            if (state.score > prev_score) {
                render_play_eat(&audio);
            }
            if (state.booster.speed_boost_timer > prev_speed_timer ||
                state.player.lives > prev_lives) {
                render_play_booster(&audio);
            }
            if (state.player.invincible_timer > 0.0f && state.player.lives < prev_lives) {
                render_play_shield(&audio);
            }
        }

        if (state.screen != prev_screen) {
            if (state.screen == SCREEN_LEVEL_CLEAR || state.screen == SCREEN_VICTORY) {
                render_play_win(&audio);
            } else if (state.screen == SCREEN_GAME_OVER) {
                render_play_lose(&audio);
            }
        }

        render_audio_update(&audio, state.screen == SCREEN_PLAYING);

        BeginDrawing();
            render_draw_frame(&state, &audio, input_w, input_h, active_field);
        EndDrawing();
    }

    save_high_score(state.high_score);
    map_free(&state.map);
    render_audio_free(&audio);
    CloseWindow();

    return 0;
}
