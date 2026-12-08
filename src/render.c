/*
 * render.c - drawing, menu input and audio.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - snake drawing + board drawing.
 *  What changed: snakes are interpolated with their OWN progress via
 *  snake_visual_pos(); dead AI fade out; the board is drawn with one rectangle
 *  plus grid lines instead of 2 draw calls per cell. Audio loading falls back
 *  to .wav / .mp3 and skips missing files. Syntax-checked against the raylib 5.5
 *  headers with -Wall -Wextra -pedantic; the team must run the game and review it.]
 */
#include <stdio.h>
#include <math.h>
#include "raylib.h"
#include "render.h"
#include "snake.h"
#include "map.h"

/* ------------------------------------------------------------------- audio */

static Sound try_load_sound(const char *path, bool *ok) {
    Sound empty = { 0 };
    *ok = false;
    if (!FileExists(path)) return empty;
    Sound s = LoadSound(path);
    if (s.frameCount == 0) return empty;
    *ok = true;
    return s;
}

static const char *first_existing(const char *a, const char *b, const char *c) {
    if (FileExists(a)) return a;
    if (FileExists(b)) return b;
    if (FileExists(c)) return c;
    return NULL;
}

void render_audio_init(RenderAudio *audio) {
    if (!audio) return;
    *audio = (RenderAudio){ 0 };
    InitAudioDevice();
    audio->audio_ready = IsAudioDeviceReady();
    if (!audio->audio_ready) return;

    const char *bgm_path = first_existing("assets/bgm.ogg", "assets/bgm.wav", "assets/bgm.mp3");
    if (bgm_path) {
        audio->bgm = LoadMusicStream(bgm_path);
        audio->has_bgm = (audio->bgm.frameCount > 0);
        if (audio->has_bgm) {
            audio->bgm.looping = true;
            SetMusicVolume(audio->bgm, 0.35f);
            PlayMusicStream(audio->bgm);
        }
    }
    audio->sfx_eat     = try_load_sound("assets/eat.wav", &audio->has_eat);
    audio->sfx_booster = try_load_sound("assets/booster.wav", &audio->has_booster);
    audio->sfx_shield  = try_load_sound("assets/shield.wav", &audio->has_shield);
    audio->sfx_ai_down = try_load_sound("assets/ai_down.wav", &audio->has_ai_down);
    audio->sfx_win     = try_load_sound("assets/win.wav", &audio->has_win);
    audio->sfx_lose    = try_load_sound("assets/lose.wav", &audio->has_lose);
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
    UpdateMusicStream(audio->bgm);                     /* must be called every frame */
    SetMusicVolume(audio->bgm, playing ? 0.35f : 0.15f);
}

void render_play_eat(RenderAudio *a)     { if (a && a->audio_ready && a->has_eat) PlaySound(a->sfx_eat); }
void render_play_booster(RenderAudio *a) { if (a && a->audio_ready && a->has_booster) PlaySound(a->sfx_booster); }
void render_play_shield(RenderAudio *a)  { if (a && a->audio_ready && a->has_shield) PlaySound(a->sfx_shield); }
void render_play_ai_down(RenderAudio *a) { if (a && a->audio_ready && a->has_ai_down) PlaySound(a->sfx_ai_down); }
void render_play_win(RenderAudio *a)     { if (a && a->audio_ready && a->has_win) PlaySound(a->sfx_win); }
void render_play_lose(RenderAudio *a)    { if (a && a->audio_ready && a->has_lose) PlaySound(a->sfx_lose); }

/* ------------------------------------------------------------- menu input */

/* Largest map the menu accepts for each mode. */
static void mode_limits(GameMode mode, int *max_w, int *max_h) {
    *max_w = (mode == MODE_ENDLESS) ? ENDLESS_MAX_WIDTH : MAX_MAP_SIZE;
    *max_h = (mode == MODE_ENDLESS) ? ENDLESS_MAX_HEIGHT : MAX_MAP_SIZE;
}

static void adjust_dimension(int *val, int delta, int max_val) {
    int next = *val + delta;
    if (next < MIN_MAP_SIZE) next = MIN_MAP_SIZE;
    if (next > max_val) next = max_val;
    *val = next;
}

/* Pressed now, or held long enough to auto-repeat (so big maps are quick to set up). */
static bool key_step(int key) {
    return IsKeyPressed(key) || IsKeyPressedRepeat(key);
}

MenuAction render_update_menu_input(GameState *state, int *input_w, int *input_h, int *active_field) {
    if (!state) return MENU_ACTION_NONE;

    if (state->screen == SCREEN_MENU) {
        if (IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_Q)) return MENU_ACTION_QUIT;
        if (IsKeyPressed(KEY_TAB)) *active_field = (*active_field == 0) ? 1 : 0;
        int max_w, max_h;
        if (IsKeyPressed(KEY_M)) {                    /* switch mode, keeping each mode's own map size */
            state->setup_w[state->mode] = *input_w;
            state->setup_h[state->mode] = *input_h;
            state->mode = (state->mode == MODE_CLASSIC) ? MODE_ENDLESS : MODE_CLASSIC;
            *input_w = state->setup_w[state->mode];
            *input_h = state->setup_h[state->mode];
        }
        mode_limits(state->mode, &max_w, &max_h);
        int *target = (*active_field == 0) ? input_w : input_h;
        int max_val = (*active_field == 0) ? max_w : max_h;
        int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 5 : 1;   /* SHIFT = big steps */
        if (key_step(KEY_UP) || key_step(KEY_W) || key_step(KEY_RIGHT) || key_step(KEY_D))
            adjust_dimension(target, step, max_val);
        if (key_step(KEY_DOWN) || key_step(KEY_S) || key_step(KEY_LEFT) || key_step(KEY_A))
            adjust_dimension(target, -step, max_val);
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) return MENU_ACTION_START_GAME;
        return MENU_ACTION_NONE;
    }

    /* Leave-game dialog: Q or ESC while playing / paused (works in classic AND endless mode). */
    if (state->screen == SCREEN_PLAYING || state->screen == SCREEN_PAUSED) {
        if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_ESCAPE)) {
            state->screen = SCREEN_CONFIRM_QUIT;
            return MENU_ACTION_NONE;
        }
    }
    if (state->screen == SCREEN_CONFIRM_QUIT) {
        if (IsKeyPressed(KEY_Y) || IsKeyPressed(KEY_ENTER)) return MENU_ACTION_QUIT;
        if (IsKeyPressed(KEY_M)) return MENU_ACTION_BACK_TO_MENU;
        if (IsKeyPressed(KEY_N) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_P)) state->screen = SCREEN_PLAYING;
        return MENU_ACTION_NONE;
    }

    if (state->screen == SCREEN_PLAYING && IsKeyPressed(KEY_P)) {
        state->screen = SCREEN_PAUSED;
        return MENU_ACTION_NONE;
    }
    if (state->screen == SCREEN_PAUSED && IsKeyPressed(KEY_P)) {
        state->screen = SCREEN_PLAYING;
        return MENU_ACTION_NONE;
    }

    if (state->screen == SCREEN_LEVEL_CLEAR) {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_N)) return MENU_ACTION_NEXT_LEVEL;
        if (IsKeyPressed(KEY_R)) return MENU_ACTION_RESTART;
        if (IsKeyPressed(KEY_M)) return MENU_ACTION_BACK_TO_MENU;
        if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_ESCAPE)) return MENU_ACTION_QUIT;
    } else if (state->screen == SCREEN_GAME_OVER || state->screen == SCREEN_VICTORY) {
        if (IsKeyPressed(KEY_R) || IsKeyPressed(KEY_ENTER)) return MENU_ACTION_RESTART;
        if (IsKeyPressed(KEY_M)) return MENU_ACTION_BACK_TO_MENU;
        if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_ESCAPE)) return MENU_ACTION_QUIT;
    }
    return MENU_ACTION_NONE;
}

/* ----------------------------------------------------------------- drawing */

static Vector2 snake_seg_center_px(const Snake *s, int idx, int ox, int oy, int cs) {
    float fx, fy;
    snake_visual_pos(s, idx, &fx, &fy);
    return (Vector2){
        (float)ox + (fx + 0.5f) * (float)cs,
        (float)oy + (fy + 0.5f) * (float)cs
    };
}

/*
 * Draw one snake. Position of every segment comes from snake_visual_pos(), i.e.
 * from THIS snake's own progress, so player and AI each glide smoothly.
 * Adjacent segments are connected with a smooth stroke to avoid choppy blocks;
 * a dead AI fades out over AI_DEATH_FADE_TIME.
 */
static void draw_snake(const Snake *s, int ox, int oy, int cs, Color head_col, Color body_col) {
    if (!s || s->length <= 0) return;

    float alpha = 1.0f;
    if (!s->alive) {
        alpha = 1.0f - s->respawn_timer / AI_DEATH_FADE_TIME;
        if (alpha <= 0.0f) return;
    } else if (s->invincible_timer > 0.0f) {
        if (((int)(s->invincible_timer * 14.0f)) % 2 == 1) return;   /* blink while protected */
    }

    float body_r = (float)cs * 0.34f;
    float head_r = (float)cs * 0.40f;
    if (body_r < 2.0f) body_r = 2.0f;
    if (head_r < 2.5f) head_r = 2.5f;

    for (int i = s->length - 1; i > 0; i--) {
        Vector2 p1 = snake_seg_center_px(s, i, ox, oy, cs);
        Vector2 p2 = snake_seg_center_px(s, i - 1, ox, oy, cs);
        if (fabsf(p1.x - p2.x) <= (float)cs * 2.5f && fabsf(p1.y - p2.y) <= (float)cs * 2.5f) {
            DrawLineEx(p1, p2, body_r * 1.65f, Fade(body_col, alpha));
        }
    }

    for (int i = s->length - 1; i >= 0; i--) {
        Vector2 c = snake_seg_center_px(s, i, ox, oy, cs);
        float r = (i == 0) ? head_r : body_r;
        Color col = (i == 0) ? head_col : body_col;
        DrawCircleV(c, r, Fade(col, alpha));

        if (i == 0) {                                   /* two eyes, looking along dir */
            float ex = 0.0f, ey = 0.0f;
            if (s->dir == DIR_RIGHT) ex = r * 0.35f;
            else if (s->dir == DIR_LEFT) ex = -r * 0.35f;
            else if (s->dir == DIR_DOWN) ey = r * 0.35f;
            else ey = -r * 0.35f;
            float eye_r = r * 0.22f;
            if (eye_r < 1.5f) eye_r = 1.5f;
            DrawCircleV((Vector2){ c.x + ex - ey * 0.65f, c.y + ey - ex * 0.65f }, eye_r, Fade(WHITE, alpha));
            DrawCircleV((Vector2){ c.x + ex + ey * 0.65f, c.y + ey + ex * 0.65f }, eye_r, Fade(WHITE, alpha));
        }
    }
}

static void draw_menu(const GameState *state, int input_w, int input_h, int active_field) {
    DrawText("NEON ARENA: SNAKE VS. AI", 70, 45, 38, (Color){ 0, 240, 255, 255 });
    DrawText("Pure C11 + Raylib 5.5 | Zero Globals | Dynamic Grid", 70, 92, 20, (Color){ 160, 180, 210, 255 });

    DrawRectangle(70, 135, 520, 170, (Color){ 20, 28, 46, 255 });
    DrawRectangleLines(70, 135, 520, 170, (Color){ 0, 200, 255, 180 });
    int max_w, max_h;
    mode_limits(state->mode, &max_w, &max_h);
    char range_buf[96];
    snprintf(range_buf, sizeof(range_buf), "Map Size Setup (width %d-%d, height %d-%d):",
             MIN_MAP_SIZE, max_w, MIN_MAP_SIZE, max_h);
    DrawText(range_buf, 92, 152, 22, RAYWHITE);

    Color on = { 255, 220, 70, 255 };
    char w_buf[32], h_buf[32];
    snprintf(w_buf, sizeof(w_buf), "%s Width : %2d", (active_field == 0) ? ">" : " ", input_w);
    snprintf(h_buf, sizeof(h_buf), "%s Height: %2d", (active_field == 1) ? ">" : " ", input_h);
    DrawText(w_buf, 95, 192, 24, (active_field == 0) ? on : RAYWHITE);
    DrawText(h_buf, 95, 228, 24, (active_field == 1) ? on : RAYWHITE);
    DrawText("UP/DOWN or LEFT/RIGHT adjust (hold SHIFT: +-5), TAB switches field", 92, 272, 16, LIGHTGRAY);

    bool endless = (state->mode == MODE_ENDLESS);
    DrawRectangle(70, 320, 520, 110, (Color){ 20, 28, 46, 255 });
    DrawRectangleLines(70, 320, 520, 110, endless ? (Color){ 255, 120, 220, 200 } : (Color){ 0, 200, 255, 180 });
    DrawText(endless ? "Mode: ENDLESS   (press M to switch)" : "Mode: CLASSIC   (press M to switch)", 92, 335, 22,
             endless ? (Color){ 255, 140, 230, 255 } : on);
    if (endless) {
        DrawText("You vs. 1 AI, no obstacles. Dead snakes drop energy points.", 92, 372, 17, LIGHTGRAY);
        DrawText("They come back; the game ends when the board is full.", 92, 396, 17, LIGHTGRAY);
    } else {
        DrawText("3 levels, reach the target length. Rare special foods:", 92, 372, 17, LIGHTGRAY);
        DrawText("gold = speed boost (2 s)    red = +1 life", 92, 396, 17, LIGHTGRAY);
    }

    DrawText("ENTER starts  |  WASD / Arrows move  |  P pause  |  Q / ESC leave", 70, 455, 19, (Color){ 120, 255, 190, 255 });
    DrawText("Boosters: Speed Boost | Size Reduce | Extra Life  (pink ? item)", 70, 485, 19, (Color){ 255, 120, 220, 255 });
}

static void draw_board(const GameMap *map, int ox, int oy, int cs) {
    int bw = map->width * cs, bh = map->height * cs;
    Color line = { 32, 44, 70, 140 };

    /* background + grid lines: (w+h) line calls instead of 2 calls per cell */
    DrawRectangle(ox, oy, bw, bh, (Color){ 15, 21, 36, 255 });
    for (int x = 0; x <= map->width; x++) DrawLine(ox + x * cs, oy, ox + x * cs, oy + bh, line);
    for (int y = 0; y <= map->height; y++) DrawLine(ox, oy + y * cs, ox + bw, oy + y * cs, line);

    for (int y = 0; y < map->height; y++) {
        for (int x = 0; x < map->width; x++) {
            CellType c = map->grid[y][x];
            int px = ox + x * cs, py = oy + y * cs;
            if (c == CELL_WALL) {
                DrawRectangle(px, py, cs, cs, (Color){ 28, 42, 74, 255 });
                DrawRectangleLines(px, py, cs, cs, (Color){ 0, 195, 255, 160 });
            } else if (c == CELL_OBSTACLE) {
                float pad = (float)cs * 0.14f;
                DrawRectangleRounded((Rectangle){ (float)px + pad, (float)py + pad, (float)cs - pad * 2.0f,
                                                  (float)cs - pad * 2.0f }, 0.25f, 6, (Color){ 255, 70, 110, 255 });
            }
        }
    }
}

static void draw_pulse_item(Point p, int ox, int oy, int cs, float base, float amp, float speed, Color col) {
    float rad = (float)cs * (base + amp * sinf((float)GetTime() * speed));
    DrawCircleV((Vector2){ (float)(ox + p.x * cs) + (float)cs * 0.5f, (float)(oy + p.y * cs) + (float)cs * 0.5f },
                rad, col);
}

/* Centered label on a cell (skipped when cells are too small to read). */
static void draw_cell_label(Point p, int ox, int oy, int cs, const char *text, Color col) {
    if (cs < 18) return;
    int fs = cs / 2;
    int tw = MeasureText(text, fs);
    DrawText(text, ox + p.x * cs + (cs - tw) / 2, oy + p.y * cs + (cs - fs) / 2, fs, col);
}

/* Normal = green, speed = gold "S", life = red "+". Special foods are drawn a bit larger. */
static void draw_food(const FoodItem *f, int ox, int oy, int cs) {
    if (f->type == FOOD_SPEED) {
        draw_pulse_item(f->pos, ox, oy, cs, 0.38f, 0.05f, 9.0f, (Color){ 255, 205, 40, 255 });
        draw_cell_label(f->pos, ox, oy, cs, "S", (Color){ 60, 40, 0, 255 });
    } else if (f->type == FOOD_LIFE) {
        draw_pulse_item(f->pos, ox, oy, cs, 0.38f, 0.05f, 9.0f, (Color){ 255, 60, 90, 255 });
        draw_cell_label(f->pos, ox, oy, cs, "+", WHITE);
    } else {
        draw_pulse_item(f->pos, ox, oy, cs, 0.30f, 0.06f, 7.0f, (Color){ 80, 255, 150, 255 });
    }
}

static int best_ai_length(const GameState *state) {
    int best = 0;
    for (int i = 0; i < state->active_ai_count; i++)
        if (state->ai_snakes[i].alive && state->ai_snakes[i].length > best) best = state->ai_snakes[i].length;
    return best;
}

static void draw_overlay(const GameState *state, int sw, int sh) {
    DrawRectangle(0, 0, sw, sh, (Color){ 5, 8, 16, 175 });
    int bw = 520, bh = 220, bx = (sw - bw) / 2, by = (sh - bh) / 2;
    DrawRectangle(bx, by, bw, bh, (Color){ 20, 28, 48, 255 });
    DrawRectangleLines(bx, by, bw, bh, (Color){ 0, 230, 255, 255 });

    char buf[128];
    if (state->screen == SCREEN_CONFIRM_QUIT) {
        DrawText("LEAVE THE GAME?", bx + 110, by + 30, 34, (Color){ 255, 190, 70, 255 });
        DrawText("[Y] / ENTER  Quit game", bx + 110, by + 90, 22, RAYWHITE);
        DrawText("[M]  Back to main menu", bx + 110, by + 125, 22, RAYWHITE);
        DrawText("[N] / ESC  Keep playing", bx + 110, by + 160, 22, RAYWHITE);
    } else if (state->screen == SCREEN_PAUSED) {
        DrawText("PAUSED", bx + 200, by + 35, 34, RAYWHITE);
        DrawText("P: resume     Q / ESC: leave game", bx + 100, by + 100, 22, LIGHTGRAY);
    } else if (state->screen == SCREEN_LEVEL_CLEAR) {
        DrawText("LEVEL CLEAR!", bx + 145, by + 35, 34, (Color){ 90, 255, 170, 255 });
        DrawText("[ENTER / N] Next Level   [R] Restart", bx + 75, by + 105, 20, RAYWHITE);
        DrawText("[M] Menu   [Q] Quit", bx + 160, by + 140, 20, RAYWHITE);
    } else if (state->mode == MODE_ENDLESS) {
        bool win = (state->screen == SCREEN_VICTORY);
        DrawText(win ? "BOARD FILLED - YOU WIN!" : "BOARD FILLED - AI WINS", bx + 50, by + 30, 32,
                 win ? (Color){ 255, 225, 80, 255 } : (Color){ 255, 85, 115, 255 });
        snprintf(buf, sizeof(buf), "Your length: %d    Best AI length: %d",
                 state->player.alive ? state->player.length : 0, best_ai_length(state));
        DrawText(buf, bx + 75, by + 85, 20, LIGHTGRAY);
        DrawText("[R / ENTER] Play Again   [M] Menu   [Q] Quit", bx + 40, by + 140, 20, RAYWHITE);
    } else if (state->screen == SCREEN_VICTORY) {
        DrawText("ALL LEVELS CLEARED!", bx + 90, by + 35, 32, (Color){ 255, 225, 80, 255 });
        DrawText("[R / ENTER] Play Again   [M] Menu   [Q] Quit", bx + 40, by + 105, 20, RAYWHITE);
    } else {
        DrawText("GAME OVER", bx + 160, by + 35, 34, (Color){ 255, 85, 115, 255 });
        DrawText("[R / ENTER] Restart   [M] Menu   [Q] Quit", bx + 50, by + 105, 20, RAYWHITE);
    }
}

static void draw_hud(const GameState *state) {
    char buf[256];
    if (state->mode == MODE_ENDLESS) {
        int occupied, inner;
        snake_board_fill(state, &occupied, &inner);
        snprintf(buf, sizeof(buf), "ENDLESS  |  Score: %d  |  High: %d  |  Len: %d (best AI %d)  |  Lives: %d  |  Board: %d%%",
                 state->score, state->high_score, state->player.alive ? state->player.length : 0,
                 best_ai_length(state), state->player.lives, (inner > 0) ? (occupied * 100 / inner) : 0);
    } else {
        LevelConfig cfg = snake_get_game_config(state);
        snprintf(buf, sizeof(buf), "LV %d/%d  |  Score: %d  |  High: %d  |  Len: %d/%d  |  Lives: %d",
                 state->current_level, MAX_LEVELS, state->score, state->high_score,
                 state->player.length, cfg.target_length, state->player.lives);
    }
    DrawText(buf, 20, 20, 20, RAYWHITE);

    if (state->mode == MODE_ENDLESS && !state->player.alive) {
        snprintf(buf, sizeof(buf), "You crashed! Respawning in %.1fs", ENDLESS_PLAYER_RESPAWN - state->player.respawn_timer);
        DrawText(buf, 20, 44, 17, (Color){ 255, 110, 130, 255 });
    } else if (state->player.speed_timer > 0.0f) {
        snprintf(buf, sizeof(buf), "SPEED BOOST: %.1fs (1.5x Score)", state->player.speed_timer);
        DrawText(buf, 20, 44, 17, (Color){ 255, 220, 60, 255 });
    } else if (state->booster.active) {
        DrawText("Special Booster spawned on map!", 20, 44, 17, (Color){ 255, 90, 210, 255 });
    } else {
        DrawText("WASD / Arrows: Move   P: Pause   Q / ESC: Leave", 20, 44, 17, LIGHTGRAY);
    }
}

void render_draw_frame(const GameState *state, const RenderAudio *audio,
                       int input_w, int input_h, int active_field) {
    (void)audio;
    int sw = GetScreenWidth(), sh = GetScreenHeight();
    ClearBackground((Color){ 10, 14, 24, 255 });
    if (!state) return;

    if (state->screen == SCREEN_MENU) {
        draw_menu(state, input_w, input_h, active_field);
        return;
    }
    if (!state->map.grid) return;

    int top_bar_h = 68;
    int avail_w = sw - 40, avail_h = sh - top_bar_h - 30;
    if (avail_w < 100) avail_w = 100;
    if (avail_h < 100) avail_h = 100;
    int cs = avail_w / state->map.width;
    if (avail_h / state->map.height < cs) cs = avail_h / state->map.height;
    if (cs < 4) cs = 4;                            /* very large maps on a small window */
    int ox = (sw - state->map.width * cs) / 2;
    int oy = top_bar_h + (avail_h - state->map.height * cs) / 2;

    draw_hud(state);
    draw_board(&state->map, ox, oy, cs);

    for (int i = 0; i < state->map.food_count; i++) draw_food(&state->map.foods[i], ox, oy, cs);
    if (state->booster.active) {
        draw_pulse_item(state->booster.pos, ox, oy, cs, 0.34f, 0.09f, 12.0f, (Color){ 255, 80, 220, 255 });
        draw_cell_label(state->booster.pos, ox, oy, cs, "?", WHITE);   /* type is a surprise (rand) */
    }

    for (int i = 0; i < state->active_ai_count; i++)
        draw_snake(&state->ai_snakes[i], ox, oy, cs, (Color){ 255, 110, 220, 255 }, (Color){ 185, 55, 175, 255 });
    draw_snake(&state->player, ox, oy, cs, (Color){ 0, 255, 240, 255 }, (Color){ 0, 155, 220, 255 });

    if (state->screen != SCREEN_PLAYING) draw_overlay(state, sw, sh);
}