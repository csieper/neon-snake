#ifndef RENDER_H
#define RENDER_H

#include <stdbool.h>
#include "game_types.h"

typedef struct {
    bool audio_ready;
    Music bgm;
    Sound sfx_eat;
    Sound sfx_booster;
    Sound sfx_shield;
    Sound sfx_ai_down;
    Sound sfx_win;
    Sound sfx_lose;
    bool has_bgm;
    bool has_eat;
    bool has_booster;
    bool has_shield;
    bool has_ai_down;
    bool has_win;
    bool has_lose;
} RenderAudio;

typedef enum {
    MENU_ACTION_NONE = 0,
    MENU_ACTION_START_GAME,
    MENU_ACTION_RESTART,
    MENU_ACTION_NEXT_LEVEL,
    MENU_ACTION_QUIT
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

MenuAction render_update_menu_input(GameState *state, int *input_w, int *input_h, int *active_field);
void render_draw_frame(const GameState *state, const RenderAudio *audio, int input_w, int input_h, int active_field);

#endif /* RENDER_H */
