#include <stdio.h>
#include <math.h>
#include "raylib.h"
#include "render.h"
#include "snake.h"
#include "map.h"

static Sound try_load_sound(const char *path, bool *ok) {
    *ok = false;
    if (FileExists(path)) {
        Sound s = LoadSound(path);
        if (s.frameCount > 0) {
            *ok = true;
            return s;
        }
    }
    Sound empty = { 0 };
    return empty;
}

void render_audio_init(RenderAudio *audio) {
    if (!audio) return;
    *audio = (RenderAudio){ 0 };
    InitAudioDevice();
    audio->audio_ready = IsAudioDeviceReady();
    if (!audio->audio_ready) return;

    if (FileExists("assets/bgm.ogg")) {
        audio->bgm = LoadMusicStream("assets/bgm.ogg");
        audio->has_bgm = (audio->bgm.frameCount > 0);
        if (audio->has_bgm) {
            audio->bgm.looping = true;
            SetMusicVolume(audio->bgm, 0.35f);
            PlayMusicStream(audio->bgm);
        }
    }

    audio->sfx_eat = try_load_sound("assets/eat.wav", &audio->has_eat);
    audio->sfx_booster = try_load_sound("assets/booster.wav", &audio->has_booster);
    audio->sfx_shield = try_load_sound("assets/shield.wav", &audio->has_shield);
    audio->sfx_ai_down = try_load_sound("assets/ai_down.wav", &audio->has_ai_down);
    audio->sfx_win = try_load_sound("assets/win.wav", &audio->has_win);
    audio->sfx_lose = try_load_sound("assets/lose.wav", &audio->has_lose);
}

void render_audio_free(RenderAudio *audio) {
    if (!audio || !audio->audio_ready) return;
    if (audio->has_bgm) UnloadMusicStream(audio->bgm);
    if (audio->has_eat) UnloadSound(audio->sfx_eat);
    if (audio->has_booster) UnloadSound(audio->sfx_booster);
    if (audio->has_shield) UnloadSound(audio->sfx_shield);
    if (audio->has_ai_down) UnloadSound(audio->sfx_ai_down);
    if (audio->has_win) UnloadSound(audio->sfx_win);
    if (audio->has_lose) UnloadSound(audio->sfx_lose);
    CloseAudioDevice();
    *audio = (RenderAudio){ 0 };
}

void render_audio_update(RenderAudio *audio, bool playing) {
    if (!audio || !audio->audio_ready || !audio->has_bgm) return;
    UpdateMusicStream(audio->bgm);
    SetMusicVolume(audio->bgm, playing ? 0.35f : 0.15f);
}

void render_play_eat(RenderAudio *audio) {
    if (audio && audio->audio_ready && audio->has_eat) PlaySound(audio->sfx_eat);
}
void render_play_booster(RenderAudio *audio) {
    if (audio && audio->audio_ready && audio->has_booster) PlaySound(audio->sfx_booster);
}
void render_play_shield(RenderAudio *audio) {
    if (audio && audio->audio_ready && audio->has_shield) PlaySound(audio->sfx_shield);
}
void render_play_ai_down(RenderAudio *audio) {
    if (audio && audio->audio_ready && audio->has_ai_down) PlaySound(audio->sfx_ai_down);
}
void render_play_win(RenderAudio *audio) {
    if (audio && audio->audio_ready && audio->has_win) PlaySound(audio->sfx_win);
}
void render_play_lose(RenderAudio *audio) {
    if (audio && audio->audio_ready && audio->has_lose) PlaySound(audio->sfx_lose);
}

static void adjust_dimension(int *val, int delta) {
    int next = *val + delta;
    if (next < MIN_MAP_SIZE) next = MIN_MAP_SIZE;
    if (next > 50) next = 50;
    *val = next;
}

MenuAction render_update_menu_input(GameState *state, int *input_w, int *input_h, int *active_field) {
    if (!state) return MENU_ACTION_NONE;

    if (state->screen == SCREEN_MENU) {
        if (IsKeyPressed(KEY_TAB)) {
            *active_field = (*active_field == 0) ? 1 : 0;
        }
        int *target = (*active_field == 0) ? input_w : input_h;
        if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_W)) adjust_dimension(target, 1);
        if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_S)) adjust_dimension(target, -1);
        if (IsKeyPressed(KEY_RIGHT)) adjust_dimension(input_w, 1);
        if (IsKeyPressed(KEY_LEFT)) adjust_dimension(input_w, -1);

        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) {
            return MENU_ACTION_START_GAME;
        }
        return MENU_ACTION_NONE;
    }

    if (state->screen == SCREEN_PLAYING && IsKeyPressed(KEY_P)) {
        state->screen = SCREEN_PAUSED;
        return MENU_ACTION_NONE;
    } else if (state->screen == SCREEN_PAUSED && IsKeyPressed(KEY_P)) {
        state->screen = SCREEN_PLAYING;
        return MENU_ACTION_NONE;
    }

    if (state->screen == SCREEN_LEVEL_CLEAR) {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_N)) return MENU_ACTION_NEXT_LEVEL;
        if (IsKeyPressed(KEY_R)) return MENU_ACTION_RESTART;
        if (IsKeyPressed(KEY_Q)) return MENU_ACTION_QUIT;
    } else if (state->screen == SCREEN_GAME_OVER || state->screen == SCREEN_VICTORY) {
        if (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER)) return MENU_ACTION_RESTART;
        if (IsKeyPressed(KEY_Q)) return MENU_ACTION_QUIT;
    }

    return MENU_ACTION_NONE;
}

static Vector2 cell_to_px(int gx, int gy, int origin_x, int origin_y, int cell_size) {
    Vector2 v = {
        (float)(origin_x + gx * cell_size),
        (float)(origin_y + gy * cell_size)
    };
    return v;
}

static void draw_snake_smooth(const Snake *s, int origin_x, int origin_y, int cell_size,
                              float alpha, Color head_col, Color body_col) {
    if (!s || !s->alive || s->length <= 0) return;

    if (s->invincible_timer > 0.0f) {
        int blink = (int)(s->invincible_timer * 14.0f);
        if (blink % 2 == 1) return;
    }

    float t = (alpha < 0.0f) ? 0.0f : (alpha > 1.0f ? 1.0f : alpha);

    for (int i = s->length - 1; i >= 0; i--) {
        Point cur = s->segments[i];
        Point prev = s->prev_segments[i];
        if (abs(cur.x - prev.x) > 1 || abs(cur.y - prev.y) > 1) {
            prev = cur;
        }

        float fx = (float)prev.x + ((float)cur.x - (float)prev.x) * t;
        float fy = (float)prev.y + ((float)cur.y - (float)prev.y) * t;

        float px = (float)origin_x + fx * (float)cell_size;
        float py = (float)origin_y + fy * (float)cell_size;
        float pad = (float)cell_size * (i == 0 ? 0.10f : 0.16f);
        Rectangle rect = { px + pad, py + pad, (float)cell_size - pad * 2.0f, (float)cell_size - pad * 2.0f };

        Color col = (i == 0) ? head_col : body_col;
        DrawRectangleRounded(rect, 0.45f, 8, col);

        if (i == 0) {
            float cx = rect.x + rect.width * 0.5f;
            float cy = rect.y + rect.height * 0.5f;
            float ex = 0.0f, ey = 0.0f;
            if (s->dir == DIR_RIGHT) { ex = rect.width * 0.22f; }
            else if (s->dir == DIR_LEFT) { ex = -rect.width * 0.22f; }
            else if (s->dir == DIR_DOWN) { ey = rect.height * 0.22f; }
            else if (s->dir == DIR_UP) { ey = -rect.height * 0.22f; }
            float eye_r = (float)cell_size * 0.09f;
            if (eye_r < 2.0f) eye_r = 2.0f;
            DrawCircleV((Vector2){ cx + ex - ey * 0.6f, cy + ey - ex * 0.6f }, eye_r, WHITE);
            DrawCircleV((Vector2){ cx + ex + ey * 0.6f, cy + ey + ex * 0.6f }, eye_r, WHITE);
        }
    }
}

void render_draw_frame(const GameState *state, const RenderAudio *audio, int input_w, int input_h, int active_field) {
    (void)audio;
    int sw = GetScreenWidth();
    int sh = GetScreenHeight();

    ClearBackground((Color){ 10, 14, 24, 255 });

    if (!state) return;

    if (state->screen == SCREEN_MENU) {
        DrawText("NEON ARENA: SNAKE VS. AI", 70, 55, 38, (Color){ 0, 240, 255, 255 });
        DrawText("Pure C11 + Raylib 5.5 | Zero Globals | Dynamic Grid", 70, 105, 20, (Color){ 160, 180, 210, 255 });

        DrawRectangle(70, 155, 520, 170, (Color){ 20, 28, 46, 255 });
        DrawRectangleLines(70, 155, 520, 170, (Color){ 0, 200, 255, 180 });

        DrawText("Map Size Setup (Min 5 x 5):", 92, 172, 22, RAYWHITE);

        Color w_col = (*(&active_field) == 0) ? (Color){ 255, 220, 70, 255 } : RAYWHITE;
        Color h_col = (*(&active_field) == 1) ? (Color){ 255, 220, 70, 255 } : RAYWHITE;

        char w_buf[32], h_buf[32];
        snprintf(w_buf, sizeof(w_buf), "Width  (W): %2d", input_w);
        snprintf(h_buf, sizeof(h_buf), "Height (H): %2d", input_h);

        DrawText(w_buf, 95, 212, 24, w_col);
        DrawText(h_buf, 95, 248, 24, h_col);
        DrawText("Use UP/DOWN or W/S to adjust, TAB to switch, ENTER to start", 92, 290, 16, LIGHTGRAY);

        DrawText("Controls: WASD / Arrows to move | P to pause", 70, 355, 19, (Color){ 120, 255, 190, 255 });
        DrawText("Boosters: Speed Boost | Size Reduce | Extra Life", 70, 385, 19, (Color){ 255, 120, 220, 255 });
        return;
    }

    int top_bar_h = 68;
    int avail_w = sw - 40;
    int avail_h = sh - top_bar_h - 30;
    if (avail_w < 100) avail_w = 100;
    if (avail_h < 100) avail_h = 100;

    int cell_w = avail_w / state->map.width;
    int cell_h = avail_h / state->map.height;
    int cell_size = (cell_w < cell_h) ? cell_w : cell_h;
    if (cell_size < 10) cell_size = 10;

    int board_w = state->map.width * cell_size;
    int board_h = state->map.height * cell_size;
    int origin_x = (sw - board_w) / 2;
    int origin_y = top_bar_h + (avail_h - board_h) / 2;

    LevelConfig cfg = snake_get_level_config(state->current_level);
    char hud_buf[256];
    snprintf(hud_buf, sizeof(hud_buf),
             "LV %d/%d  |  Score: %d  |  High: %d  |  Len: %d/%d  |  Lives: %d",
             state->current_level, MAX_LEVELS, state->score, state->high_score,
             state->player.length, cfg.target_length, state->player.lives);
    DrawText(hud_buf, 20, 20, 20, RAYWHITE);

    if (state->booster.speed_boost_timer > 0.0f) {
        char b_buf[96];
        snprintf(b_buf, sizeof(b_buf), "SPEED BOOST: %.1fs (1.5x Score)", state->booster.speed_boost_timer);
        DrawText(b_buf, 20, 44, 17, (Color){ 255, 220, 60, 255 });
    } else if (state->booster.active) {
        DrawText("Special Booster spawned on map!", 20, 44, 17, (Color){ 255, 90, 210, 255 });
    } else {
        DrawText("WASD / Arrows: Move   P: Pause", 20, 44, 17, LIGHTGRAY);
    }

    if (state->map.grid) {
        for (int y = 0; y < state->map.height; y++) {
            for (int x = 0; x < state->map.width; x++) {
                Vector2 p = cell_to_px(x, y, origin_x, origin_y, cell_size);
                Rectangle r = { p.x, p.y, (float)cell_size, (float)cell_size };
                CellType c = state->map.grid[y][x];

                if (c == CELL_WALL) {
                    DrawRectangleRec(r, (Color){ 28, 42, 74, 255 });
                    DrawRectangleLinesEx(r, 1.0f, (Color){ 0, 195, 255, 160 });
                } else {
                    DrawRectangleRec(r, (Color){ 15, 21, 36, 255 });
                    DrawRectangleLinesEx(r, 0.5f, (Color){ 32, 44, 70, 110 });
                    if (c == CELL_OBSTACLE) {
                        float pad = (float)cell_size * 0.14f;
                        DrawRectangleRounded((Rectangle){ p.x + pad, p.y + pad, (float)cell_size - pad * 2.0f, (float)cell_size - pad * 2.0f },
                                             0.25f, 6, (Color){ 255, 70, 110, 255 });
                    }
                }
            }
        }
    }

    if (state->map.has_food) {
        Vector2 fp = cell_to_px(state->map.food_pos.x, state->map.food_pos.y, origin_x, origin_y, cell_size);
        float pulse = 0.30f + 0.06f * sinf((float)GetTime() * 7.0f);
        float rad = (float)cell_size * pulse;
        DrawCircleV((Vector2){ fp.x + (float)cell_size * 0.5f, fp.y + (float)cell_size * 0.5f },
                    rad, (Color){ 80, 255, 150, 255 });
    }

    if (state->booster.active) {
        Vector2 bp = cell_to_px(state->booster.pos.x, state->booster.pos.y, origin_x, origin_y, cell_size);
        float pulse = 0.34f + 0.09f * sinf((float)GetTime() * 12.0f);
        float rad = (float)cell_size * pulse;
        DrawCircleV((Vector2){ bp.x + (float)cell_size * 0.5f, bp.y + (float)cell_size * 0.5f },
                    rad, (Color){ 255, 80, 220, 255 });
    }

    for (int i = 0; i < state->active_ai_count; i++) {
        draw_snake_smooth(&state->ai_snakes[i], origin_x, origin_y, cell_size,
                          state->move_progress,
                          (Color){ 255, 110, 220, 255 },
                          (Color){ 185, 55, 175, 255 });
    }

    draw_snake_smooth(&state->player, origin_x, origin_y, cell_size,
                      state->move_progress,
                      (Color){ 0, 255, 240, 255 },
                      (Color){ 0, 155, 220, 255 });

    if (state->screen == SCREEN_PAUSED || state->screen == SCREEN_LEVEL_CLEAR ||
        state->screen == SCREEN_GAME_OVER || state->screen == SCREEN_VICTORY) {
        DrawRectangle(0, 0, sw, sh, (Color){ 5, 8, 16, 175 });
        int box_w = 460, box_h = 210;
        int bx = (sw - box_w) / 2;
        int by = (sh - box_h) / 2;
        DrawRectangle(bx, by, box_w, box_h, (Color){ 20, 28, 48, 255 });
        DrawRectangleLines(bx, by, box_w, box_h, (Color){ 0, 230, 255, 255 });

        if (state->screen == SCREEN_PAUSED) {
            DrawText("PAUSED", bx + 165, by + 35, 34, RAYWHITE);
            DrawText("Press P to resume", bx + 135, by + 100, 22, LIGHTGRAY);
        } else if (state->screen == SCREEN_LEVEL_CLEAR) {
            DrawText("LEVEL CLEAR!", bx + 120, by + 35, 34, (Color){ 90, 255, 170, 255 });
            DrawText("[ENTER / N] Next Level   [R] Restart   [Q] Quit", bx + 42, by + 105, 19, RAYWHITE);
        } else if (state->screen == SCREEN_VICTORY) {
            DrawText("ALL LEVELS CLEARED!", bx + 65, by + 35, 32, (Color){ 255, 225, 80, 255 });
            DrawText("[R / ENTER] Play Again   [Q] Quit", bx + 78, by + 105, 20, RAYWHITE);
        } else {
            DrawText("GAME OVER", bx + 135, by + 35, 34, (Color){ 255, 85, 115, 255 });
            DrawText("[R / ENTER] Restart   [Q] Quit", bx + 85, by + 105, 20, RAYWHITE);
        }
    }
}
