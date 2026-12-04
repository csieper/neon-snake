/*
 * main.c - window, main loop and high-score file.
 * main() only wires things together; the rules live in snake.c / ai_snake.c /
 * booster.c / map.c and the drawing in render.c. No global variables: all state
 * lives in a GameState that is passed around by pointer.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - split the old main() into small
 *  functions, added vsync/MSAA flags and the AI-down sound trigger.]
 */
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
#define WINDOW_W 1100
#define WINDOW_H 720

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

/* (Re)build the map for a new run or the next level. */
static bool start_new_session(GameState *state, int width, int height, int level, bool keep_progress) {
    if (width < MIN_MAP_SIZE) width = MIN_MAP_SIZE;
    if (height < MIN_MAP_SIZE) height = MIN_MAP_SIZE;
    if (!map_init(&state->map, width, height)) return false;

    snake_init_for_level(state, level, keep_progress);
    state->screen = SCREEN_PLAYING;
    return true;
}

/* Turn a menu / end-screen choice into game state changes. */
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
        state->screen = SCREEN_MENU;                 /* mode and map size can be changed again */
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

/* One simulation tick while the game is running, plus the sounds it triggers. */
static void update_playing(GameState *state, RenderAudio *audio, float dt) {
    int prev_score = state->score;
    int prev_lives = state->player.lives;
    float prev_speed = state->player.speed_timer;
    int prev_ai_alive = count_alive_ai(state);
    bool prev_player_alive = state->player.alive;

    snake_handle_player_input(&state->player);
    snake_step_player(state, dt);
    ai_snake_update(state, dt);
    booster_update(state, dt);
    snake_update_timers(state, dt);
    map_sync_state(state);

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
    state.mode = MODE_CLASSIC;                        /* press M in the menu for endless mode */
    state.current_level = 1;
    state.high_score = load_high_score();

    /* Map size chosen in the menu is remembered separately for each mode. */
    state.setup_w[MODE_CLASSIC] = DEFAULT_MAP_WIDTH;
    state.setup_h[MODE_CLASSIC] = DEFAULT_MAP_HEIGHT;
    state.setup_w[MODE_ENDLESS] = ENDLESS_DEFAULT_WIDTH;
    state.setup_h[MODE_ENDLESS] = ENDLESS_DEFAULT_HEIGHT;
    int input_w = state.setup_w[state.mode], input_h = state.setup_h[state.mode], active_field = 0;

    /* VSYNC locks drawing to the monitor refresh (no tearing / uneven frame pacing);
     * MSAA smooths the rounded snake shapes. The high FPS cap is only a safety net in
     * case vsync is unavailable: all movement is time-based, so any frame rate is fine. */
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(WINDOW_W, WINDOW_H, "Neon Arena: Snake vs. AI");
    SetWindowMinSize(640, 480);
    SetExitKey(KEY_NULL);                          /* ESC opens the "leave game?" dialog instead of closing */
    SetTargetFPS(240);

    RenderAudio audio = { 0 };
    render_audio_init(&audio);

    bool should_quit = false;
    while (!WindowShouldClose() && !should_quit) {
        float dt = GetFrameTime();
        if (dt > 0.05f) dt = 0.05f;                    /* avoid huge jumps after a window drag */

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
    render_audio_free(&audio);
    CloseWindow();
    return 0;
}
