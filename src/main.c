/*
 * main.c - window, main loop and high-score file.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include "raylib.h"
#include "game_types.h"
#include "map.h"
#include "world.h"
#include "snake.h"
#include "booster.h"
#include "ai_snake.h"
#include "render.h"

#if defined(_WIN32)
#define Rectangle WinRect_
#define CloseWindow WinCloseWindow_
#define ShowCursor WinShowCursor_
#define LoadImage WinLoadImage_
#define DrawText WinDrawText_
#define DrawTextEx WinDrawTextEx_
#define PlaySound WinPlaySound_
#include <windows.h>
#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#undef LoadImage
#undef DrawText
#undef DrawTextEx
#undef PlaySound
#endif

#define HIGHSCORE_FILE "highscore.dat"
#define WINDOW_W 1100
#define WINDOW_H 720

/*
 * Windows: detach the input method (IME) so typing WASD with a Chinese IME active does not
 * pop up composition windows. Called once at start and whenever the window regains focus.
 * (It used to run on EVERY frame: a LoadLibraryA call 60-240 times a second that never
 * released the DLL.)
 */
static void disable_window_ime(void) {
#if defined(_WIN32)
    HWND hwnd = (HWND)GetWindowHandle();
    if (hwnd) {
        typedef HIMC (WINAPI *ImmAssociateContextFn)(HWND, HIMC);
        HMODULE imm = LoadLibraryA("imm32.dll");
        if (imm) {
            FARPROC raw = GetProcAddress(imm, "ImmAssociateContext");
            if (raw) {
                ImmAssociateContextFn fn;
                memcpy(&fn, &raw, sizeof(fn));
                fn(hwnd, NULL);
            }
            FreeLibrary(imm);                      /* balance LoadLibraryA */
        }
    }
#endif
}

static int load_high_score(void) {
    FILE *fp = fopen(HIGHSCORE_FILE, "rb");
    if (!fp) return 0;
    int hs = 0;
    if (fread(&hs, sizeof(int), 1, fp) != 1 || hs < 0) hs = 0;
    fclose(fp);
    return hs;
}

static void save_high_score(int hs) {
    FILE *fp = fopen(HIGHSCORE_FILE, "wb");
    if (!fp) return;
    if (hs < 0) hs = 0;
    fwrite(&hs, sizeof(int), 1, fp);
    fclose(fp);
}

static bool start_new_session(GameState *state, int width, int height, int level, bool keep_progress) {
    if (state->mode == MODE_INFINITE) {
        map_free(&state->map);
        unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)rand();
        world_init(&state->world, seed);
        snake_init_for_level(state, INFINITE_DEFAULT_LEVEL, keep_progress);
        state->screen = SCREEN_PLAYING;
        return true;
    }

    world_free(&state->world);
    if (width < MIN_MAP_SIZE) width = MIN_MAP_SIZE;
    if (height < MIN_MAP_SIZE) height = MIN_MAP_SIZE;
    if (!map_init(&state->map, width, height)) return false;

    snake_init_for_level(state, level, keep_progress);
    state->screen = SCREEN_PLAYING;
    return true;
}

static void apply_menu_action(GameState *state, MenuAction action, int input_w, int input_h, bool *quit) {
    if (action == MENU_ACTION_START_GAME) {
        start_new_session(state, input_w, input_h, 1, false);
    } else if (action == MENU_ACTION_RESTART) {
        int w = (state->map.width >= MIN_MAP_SIZE) ? state->map.width : input_w;
        int h = (state->map.height >= MIN_MAP_SIZE) ? state->map.height : input_h;
        start_new_session(state, w, h, 1, false);
    } else if (action == MENU_ACTION_NEXT_LEVEL) {
        int next = state->current_level + 1;
        if (next > MAX_LEVELS) next = MAX_LEVELS;
        start_new_session(state, state->map.width, state->map.height, next, true);
    } else if (action == MENU_ACTION_BACK_TO_MENU) {
        state->screen = SCREEN_MENU;
    } else if (action == MENU_ACTION_QUIT) {
        *quit = true;
    }
}

static int count_alive_ai(const GameState *state) {
    int n = 0;
    for (int i = 0; i < state->active_ai_count; i++)
        if (state->ai_snakes[i].alive) n++;
    return n;
}

static void compute_board_layout(const GameState *state, int sw, int sh, int *ox, int *oy, int *cs) {
    int top_bar_h = 68;
    int avail_w = sw - 40, avail_h = sh - top_bar_h - 30;
    if (avail_w < 100) avail_w = 100;
    if (avail_h < 100) avail_h = 100;
    int cell = avail_w / state->map.width;
    if (avail_h / state->map.height < cell) cell = avail_h / state->map.height;
    if (cell < 4) cell = 4;
    *cs = cell;
    *ox = (sw - state->map.width * cell) / 2;
    *oy = top_bar_h + (avail_h - state->map.height * cell) / 2;
}

static void update_playing(GameState *state, RenderAudio *audio, float dt) {
    int prev_score = state->score;
    int prev_lives = state->player.lives;
    float prev_speed = state->player.speed_timer;
    int prev_ai_alive = count_alive_ai(state);
    bool prev_player_alive = state->player.alive;

    if (state->mode == MODE_INFINITE) {
        Camera2D cam = render_build_infinite_camera(state, GetScreenWidth(), GetScreenHeight());
        Vector2 mw = GetScreenToWorld2D(GetMousePosition(), cam);
        float wx = mw.x / (float)INFINITE_CELL_SIZE - 0.5f;
        float wy = mw.y / (float)INFINITE_CELL_SIZE - 0.5f;

        snake_handle_player_input_world(&state->player, wx, wy);
        snake_step_player(state, dt);
        ai_snake_update(state, dt);
        booster_update(state, dt);
        snake_update_timers(state, dt);
        world_update(&state->world, &state->player);

        /* Smooth Camera2D target tracking of the player snake head. */
        float hx = state->player.continuous_initialized
            ? state->player.position[0].x : (float)state->player.segments[0].x;
        float hy = state->player.continuous_initialized
            ? state->player.position[0].y : (float)state->player.segments[0].y;
        float alpha = 1.0f - expf(-10.0f * dt);
        state->camera_target.x += (hx - state->camera_target.x) * alpha;
        state->camera_target.y += (hy - state->camera_target.y) * alpha;
    } else {
        int ox = 0, oy = 0, cs = 20;
        if (state->map.grid && state->map.width > 0 && state->map.height > 0) {
            compute_board_layout(state, GetScreenWidth(), GetScreenHeight(), &ox, &oy, &cs);
        }

        snake_handle_player_input(&state->player, ox, oy, cs);
        snake_step_player(state, dt);
        ai_snake_update(state, dt);
        booster_update(state, dt);
        snake_update_timers(state, dt);
        map_sync_state(state);
    }

    if (state->score > prev_score) render_play_eat(audio);
    if (state->player.speed_timer > prev_speed || state->player.lives > prev_lives) render_play_booster(audio);
    if (state->player.lives < prev_lives && state->player.alive) render_play_shield(audio);
    if (count_alive_ai(state) < prev_ai_alive) render_play_ai_down(audio);
    if (prev_player_alive && !state->player.alive && state->mode == MODE_ENDLESS) render_play_lose(audio);
}

static void play_screen_change_sound(GameScreenState from, GameScreenState to, RenderAudio *audio) {
    if (from == to) return;
    if (to == SCREEN_LEVEL_CLEAR || to == SCREEN_VICTORY) render_play_win(audio);
    else if (to == SCREEN_GAME_OVER) render_play_lose(audio);
}

int main(void) {
    srand((unsigned int)time(NULL));

    GameState state = { 0 };
    state.screen = SCREEN_MENU;
    state.mode = MODE_CLASSIC;
    state.current_level = 1;
    state.high_score = load_high_score();

    state.setup_w[MODE_CLASSIC] = DEFAULT_MAP_WIDTH;
    state.setup_h[MODE_CLASSIC] = DEFAULT_MAP_HEIGHT;
    state.setup_w[MODE_ENDLESS] = ENDLESS_DEFAULT_WIDTH;
    state.setup_h[MODE_ENDLESS] = ENDLESS_DEFAULT_HEIGHT;
    state.setup_w[MODE_INFINITE] = DEFAULT_MAP_WIDTH;
    state.setup_h[MODE_INFINITE] = DEFAULT_MAP_HEIGHT;
    int input_w = state.setup_w[state.mode], input_h = state.setup_h[state.mode], active_field = 0;

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(WINDOW_W, WINDOW_H, "Neon Arena: Snake vs. AI");
    disable_window_ime();
    SetWindowMinSize(640, 480);
    SetExitKey(KEY_NULL);
    SetTargetFPS(240);

    RenderAudio audio = { 0 };
    render_audio_init(&audio);

    bool should_quit = false;
    bool was_focused = true;
    while (!WindowShouldClose() && !should_quit) {
        bool focused = IsWindowFocused();
        if (focused && !was_focused) disable_window_ime();    /* e.g. after Alt+Tab */
        was_focused = focused;

        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;

        GameScreenState prev_screen = state.screen;
        MenuAction action = render_update_menu_input(&state, &input_w, &input_h, &active_field);
        apply_menu_action(&state, action, input_w, input_h, &should_quit);

        if (state.screen == SCREEN_PLAYING) update_playing(&state, &audio, dt);
        play_screen_change_sound(prev_screen, state.screen, &audio);
        render_audio_update(&audio, state.screen == SCREEN_PLAYING);

        BeginDrawing();
        render_draw_frame(&state, &audio, input_w, input_h, active_field);
        EndDrawing();
    }

    save_high_score(state.high_score);
    map_free(&state.map);
    world_free(&state.world);
    render_audio_free(&audio);
    CloseWindow();
    return 0;
}
