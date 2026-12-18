#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>
#include "raylib.h"
#include "game_types.h"

typedef struct {
    bool audio_ready;
    Music bgm;
    Sound sfx_eat, sfx_booster, sfx_shield, sfx_ai_down, sfx_win, sfx_lose;
    bool has_bgm, has_eat, has_booster, has_shield, has_ai_down, has_win, has_lose;
} RenderAudio;

typedef enum {
    MENU_ACTION_NONE = 0, MENU_ACTION_START_GAME, MENU_ACTION_RESTART,
    MENU_ACTION_NEXT_LEVEL, MENU_ACTION_BACK_TO_MENU, MENU_ACTION_QUIT
} MenuAction;

void render_audio_init(RenderAudio *audio);
void render_audio_free(RenderAudio *audio);
void render_audio_update(RenderAudio *audio, bool playing);
void render_play_eat(RenderAudio *audio);
void render_play_booster(RenderAudio *audio);
void render_play_shield(RenderAudio *audio);
void render_play_ai_down(RenderAudio *audio);
void render_play_win(RenderAudio *audio);
void render_play_lose(RenderAudio *audio);

#define INFINITE_CELL_SIZE 26

Camera2D render_build_infinite_camera(const GameState *state, int sw, int sh);
MenuAction render_update_menu_input(GameState *state, int *input_w, int *input_h, int *active_field);
void render_draw_frame(const GameState *state, const RenderAudio *audio,
                       int input_w, int input_h, int active_field);

#endif /* RENDER_H */
