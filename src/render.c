/*
 * render.c - drawing, menu input and audio.
 *
 * v7.0: continuous ribbon-mesh snake rendering with Catmull-Rom smoothing.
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
#include "growth.h"
#include "icons.h"
#include "map.h"
#include "world.h"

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
            state->mode = (state->mode == MODE_CLASSIC) ? MODE_ENDLESS
                        : (state->mode == MODE_ENDLESS) ? MODE_INFINITE
                        : MODE_CLASSIC;
            *input_w = state->setup_w[state->mode];
            *input_h = state->setup_h[state->mode];
        }
        if (state->mode != MODE_INFINITE) {
            mode_limits(state->mode, &max_w, &max_h);
            int *target = (*active_field == 0) ? input_w : input_h;
            int max_val = (*active_field == 0) ? max_w : max_h;
            int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 5 : 1;   /* SHIFT = big steps */
            if (key_step(KEY_UP) || key_step(KEY_W) || key_step(KEY_RIGHT) || key_step(KEY_D))
                adjust_dimension(target, step, max_val);
            if (key_step(KEY_DOWN) || key_step(KEY_S) || key_step(KEY_LEFT) || key_step(KEY_A))
                adjust_dimension(target, -step, max_val);
        }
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

#define SNAKE_CURVE_STEPS 6
#define SNAKE_CURVE_CAP (MAX_SNAKE_SEGMENTS * SNAKE_CURVE_STEPS + 1)

/* Catmull-Rom interpolation gives a continuous centreline through segment centres. */
static Vector2 snake_catmull(Vector2 p0, Vector2 p1, Vector2 p2, Vector2 p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return (Vector2){
        0.5f * ((2.0f * p1.x) + (-p0.x + p2.x) * t +
                (2.0f*p0.x - 5.0f*p1.x + 4.0f*p2.x - p3.x) * t2 +
                (-p0.x + 3.0f*p1.x - 3.0f*p2.x + p3.x) * t3),
        0.5f * ((2.0f * p1.y) + (-p0.y + p2.y) * t +
                (2.0f*p0.y - 5.0f*p1.y + 4.0f*p2.y - p3.y) * t2 +
                (-p0.y + 3.0f*p1.y - 3.0f*p2.y + p3.y) * t3)
    };
}

static float snake_tail_taper(float u) {
    /* u=0 at head, u=1 at tail; preserve a rounded tip rather than a blunt cut. */
    float start = 0.78f;
    if (u <= start) return 1.0f;
    float t = (u - start) / (1.0f - start);
    if (t > 1.0f) t = 1.0f;
    return 0.12f + 0.88f * (1.0f - t) * (1.0f - t);
}

/* Draw a triangle whichever way round its corners are given (raylib culls the "wrong" winding). */
static void fill_triangle(Vector2 a, Vector2 b, Vector2 c, Color col) {
    DrawTriangle(a, b, c, col);
    DrawTriangle(a, c, b, col);
}

/* Draw a ribbon layer around the sampled centreline. Width is the full ribbon width. */
static void draw_snake_ribbon_layer(const Vector2 *points, int count,
                                    float half_width, Color color) {
    if (count < 2) return;
    for (int i = 0; i < count - 1; ++i) {
        Vector2 before = points[(i > 0) ? i - 1 : i];
        Vector2 after = points[i + 1];
        float dx = after.x - before.x;
        float dy = after.y - before.y;
        float len = sqrtf(dx*dx + dy*dy);
        if (len < 0.0001f) continue;
        float nx = -dy / len, ny = dx / len;
        float u = (float)i / (float)(count - 1);
        float w = half_width * snake_tail_taper(u);
        Vector2 left = { points[i].x + nx*w, points[i].y + ny*w };
        Vector2 right = { points[i].x - nx*w, points[i].y - ny*w };

        Vector2 bafter = points[i + 1];
        float ndx = points[(i + 2 < count) ? i + 2 : i + 1].x - points[i].x;
        float ndy = points[(i + 2 < count) ? i + 2 : i + 1].y - points[i].y;
        float nlen = sqrtf(ndx*ndx + ndy*ndy);
        if (nlen < 0.0001f) continue;
        float nnx = -ndy/nlen, nny = ndx/nlen;
        float u2 = (float)(i+1)/(float)(count-1);
        float w2 = half_width * snake_tail_taper(u2);
        Vector2 left2 = { bafter.x + nnx*w2, bafter.y + nny*w2 };
        Vector2 right2 = { bafter.x - nnx*w2, bafter.y - nny*w2 };
        /* Use fill_triangle to prevent Raylib CCW back-face culling from hiding the snake body. */
        fill_triangle(left, right, left2, color);
        fill_triangle(right, right2, left2, color);
    }
}

/* One renderer is shared by the player and every AI snake. */
static void draw_snake(const Snake *s, int ox, int oy, int cs, Color head_col, Color body_col) {
    if (!s || s->length <= 0) return;

    float alpha = 1.0f;
    if (!s->alive) {
        alpha = 1.0f - s->respawn_timer / AI_DEATH_FADE_TIME;
        if (alpha <= 0.0f) return;
    } else if (s->invincible_timer > 0.0f) {
        if (((int)(s->invincible_timer * 14.0f)) % 2 == 1) return;
    }

    Vector2 centres[MAX_SNAKE_SEGMENTS];
    Vector2 curve[SNAKE_CURVE_CAP];
    int n = s->length;
    for (int i = 0; i < n; ++i)
        centres[i] = snake_seg_center_px(s, i, ox, oy, cs);

    int curve_count = 0;
    if (n == 1) {
        curve[curve_count++] = centres[0];
    } else {
        for (int i = 0; i < n - 1; ++i) {
            Vector2 p0 = centres[(i > 0) ? i - 1 : i];
            Vector2 p1 = centres[i];
            Vector2 p2 = centres[i + 1];
            Vector2 p3 = centres[(i + 2 < n) ? i + 2 : i + 1];
            for (int step = 0; step < SNAKE_CURVE_STEPS; ++step) {
                float t = (float)step / (float)SNAKE_CURVE_STEPS;
                curve[curve_count++] = snake_catmull(p0, p1, p2, p3, t);
            }
        }
        curve[curve_count++] = centres[n - 1];
    }

    float body_half = (float)cs * 0.29f;
    if (body_half < 1.5f) body_half = 1.5f;
    float head_r = (float)cs * 0.40f;
    if (head_r < 2.5f) head_r = 2.5f;

    /* Broad, soft outer bloom followed by a tighter neon halo and solid core. */
    draw_snake_ribbon_layer(curve, curve_count, body_half * 2.25f,
                            Fade(body_col, alpha * 0.10f));
    draw_snake_ribbon_layer(curve, curve_count, body_half * 1.65f,
                            Fade(body_col, alpha * 0.22f));
    draw_snake_ribbon_layer(curve, curve_count, body_half * 1.28f,
                            Fade(body_col, alpha * 0.42f));
    draw_snake_ribbon_layer(curve, curve_count, body_half,
                            Fade(body_col, alpha));

    /* Speed boost: flowing energy across the entire snake body. */
    if (s->speed_timer > 0.0f || s->manual_boost) {
        float time = (float)GetTime();
        float pulse = 0.5f + 0.5f * sinf(time * 9.0f);

        /* A wider neon aura follows the complete body curve. */
        draw_snake_ribbon_layer(curve, curve_count, body_half * 2.0f,
                                Fade(head_col, alpha * (0.10f + pulse * 0.07f)));
        draw_snake_ribbon_layer(curve, curve_count, body_half * 1.38f,
                                Fade(head_col, alpha * 0.24f));

        /* Energy particles travel from tail toward the head. */
        if (curve_count > 1) {
            float flow = fmodf(time * 0.85f, 1.0f);

            for (int i = 0; i < 8; i++) {
                float u = fmodf((float)i / 8.0f + flow, 1.0f);
                int index = (int)(u * (float)(curve_count - 1));
                Vector2 p = curve[index];

                float size = head_r * (0.12f + 0.08f * pulse);
                float brightness = 0.35f + 0.55f * pulse;

                DrawCircleV(p, size * 2.2f,
                            Fade(head_col, alpha * brightness * 0.22f));
                DrawCircleV(p, size,
                            Fade(WHITE, alpha * brightness));
            }
        }

        /* Pulsing energy rings around the head. */
        float ring_radius = head_r * (1.45f + pulse * 0.22f);
        DrawRing(centres[0], ring_radius, ring_radius + head_r * 0.10f,
                 0.0f, 360.0f, 32,
                 Fade(head_col, alpha * (0.35f + pulse * 0.35f)));
    }

    /* Rounded caps hide mesh ends and blend the head into the body. */
    if (n > 1) {
        DrawCircleV(curve[curve_count - 1], body_half * 0.12f, Fade(body_col, alpha));
        DrawCircleV(curve[0], body_half * 0.96f, Fade(body_col, alpha));
    }
    DrawCircleV(centres[0], head_r * 1.42f, Fade(head_col, alpha * 0.12f));
    DrawCircleV(centres[0], head_r * 1.16f, Fade(head_col, alpha * 0.24f));
    DrawCircleV(centres[0], head_r, Fade(head_col, alpha));


    /* Eyes follow the continuous heading, not the nearest grid direction. */
    float fx, fy;
    if (s->continuous_initialized) { fx = cosf(s->heading); fy = sinf(s->heading); }
    else {
        int idx, idy;
        snake_dir_delta(s->dir, &idx, &idy);
        fx = (float)idx; fy = (float)idy;
    }
    float eye_r = head_r * 0.22f;
    if (eye_r < 1.5f) eye_r = 1.5f;
    float fwd = head_r * 0.35f, side = head_r * 0.30f;
    DrawCircleV((Vector2){ centres[0].x + fx*fwd - fy*side,
                           centres[0].y + fy*fwd + fx*side }, eye_r, Fade(WHITE, alpha));
    DrawCircleV((Vector2){ centres[0].x + fx*fwd + fy*side,
                           centres[0].y + fy*fwd - fx*side }, eye_r, Fade(WHITE, alpha));
}

/* ---------------------------------------------------------------- power-up icons */

/*
 * One power-up icon (shapes, names and colours come from icons.c).
 *   detailed: dark badge + coloured ring + glyph, for normal cell sizes.
 *   otherwise: just a bigger glyph on a soft glow, so it stays readable on a crowded big map.
 * r is the badge radius in pixels.
 */
static void draw_item_icon(ItemIcon icon, Vector2 c, float r, bool detailed) {
    if (icon == ICON_NONE) return;
    int cr, cg, cb;
    icon_rgb(icon, &cr, &cg, &cb);
    Color col = { (unsigned char)cr, (unsigned char)cg, (unsigned char)cb, 255 };
    float scale;

    if (detailed) {
        DrawCircleV(c, r * 1.45f, Fade(col, 0.14f));                          /* glow    */
        DrawCircleV(c, r * 1.08f, (Color){ 10, 14, 24, 235 });                /* badge   */
        DrawRing(c, r * 1.02f, r * 1.14f, 0.0f, 360.0f, 28, Fade(col, 0.95f)); /* ring    */
        scale = r * 0.80f;
    } else {
        DrawCircleV(c, r * 1.15f, Fade(col, 0.18f));
        scale = r * 1.05f;
    }

    IconPrim prims[ICON_MAX_PRIMS];
    int n = icon_get_prims(icon, prims, ICON_MAX_PRIMS);
    for (int i = 0; i < n; i++) {
        const IconPrim *p = &prims[i];
        if (p->kind == PRIM_TRIANGLE) {
            fill_triangle((Vector2){ c.x + p->x1 * scale, c.y + p->y1 * scale },
                          (Vector2){ c.x + p->x2 * scale, c.y + p->y2 * scale },
                          (Vector2){ c.x + p->x3 * scale, c.y + p->y3 * scale }, col);
        } else if (p->kind == PRIM_CIRCLE) {
            DrawCircleV((Vector2){ c.x + p->x1 * scale, c.y + p->y1 * scale }, p->r * scale, col);
        } else {
            float thick = 2.0f * p->r * scale;
            if (thick < 1.0f) thick = 1.0f;
            DrawLineEx((Vector2){ c.x + p->x1 * scale, c.y + p->y1 * scale },
                       (Vector2){ c.x + p->x2 * scale, c.y + p->y2 * scale }, thick, col);
        }
    }
}

static Vector2 cell_center(Point p, int ox, int oy, int cs) {
    return (Vector2){ (float)(ox + p.x * cs) + (float)cs * 0.5f, (float)(oy + p.y * cs) + (float)cs * 0.5f };
}

/* A power-up lying on the map: gently pulsing; blinks during its last 3 seconds before it fades. */
static void draw_item_on_map(ItemIcon icon, Point pos, int ox, int oy, int cs, float time_left) {
    if (time_left >= 0.0f && time_left < 3.0f && ((int)((float)GetTime() * 6.0f)) % 2 == 0) return;
    float pulse = 1.0f + 0.06f * sinf((float)GetTime() * 6.0f);
    draw_item_icon(icon, cell_center(pos, ox, oy, cs), (float)cs * 0.46f * pulse, cs >= 20);
}

/* One legend entry (icon + name) for the menu. */
static void draw_legend_entry(ItemIcon icon, int x, int y) {
    int cr, cg, cb;
    icon_rgb(icon, &cr, &cg, &cb);
    draw_item_icon(icon, (Vector2){ (float)x + 14.0f, (float)y + 11.0f }, 13.0f, true);
    DrawText(icon_name(icon), x + 34, y + 2, 18, (Color){ (unsigned char)cr, (unsigned char)cg, (unsigned char)cb, 255 });
}

static void draw_menu(const GameState *state, int input_w, int input_h, int active_field) {
    DrawText("NEON ARENA: SNAKE VS. AI", 70, 45, 38, (Color){ 0, 240, 255, 255 });
    DrawText("v9.0 | Pure C11 + Raylib 5.5 | Zero Globals | Infinite World + AI", 70, 92, 20, (Color){ 160, 180, 210, 255 });

    bool endless = (state->mode == MODE_ENDLESS);
    bool infinite = (state->mode == MODE_INFINITE);
    Color on = { 255, 220, 70, 255 };

    DrawRectangle(70, 135, 520, 170, (Color){ 20, 28, 46, 255 });
    DrawRectangleLines(70, 135, 520, 170, infinite ? (Color){ 90, 255, 175, 200 } : (Color){ 0, 200, 255, 180 });
    if (infinite) {
        DrawText("Infinite World (16x16 Chunks):", 92, 152, 22, RAYWHITE);
        DrawText("Unbounded +/- world coordinates", 95, 194, 22, (Color){ 90, 255, 175, 255 });
        DrawText("Camera2D tracks the snake head", 95, 228, 22, (Color){ 90, 255, 175, 255 });
        DrawText("Chunks generate nearby & recycle when far and unoccupied", 92, 272, 16, LIGHTGRAY);
    } else {
        int max_w, max_h;
        mode_limits(state->mode, &max_w, &max_h);
        char range_buf[96];
        snprintf(range_buf, sizeof(range_buf), "Map Size Setup (width %d-%d, height %d-%d):",
                 MIN_MAP_SIZE, max_w, MIN_MAP_SIZE, max_h);
        DrawText(range_buf, 92, 152, 22, RAYWHITE);

        char w_buf[32], h_buf[32];
        snprintf(w_buf, sizeof(w_buf), "%s Width : %2d", (active_field == 0) ? ">" : " ", input_w);
        snprintf(h_buf, sizeof(h_buf), "%s Height: %2d", (active_field == 1) ? ">" : " ", input_h);
        DrawText(w_buf, 95, 192, 24, (active_field == 0) ? on : RAYWHITE);
        DrawText(h_buf, 95, 228, 24, (active_field == 1) ? on : RAYWHITE);
        DrawText("UP/DOWN or LEFT/RIGHT adjust (hold SHIFT: +-5), TAB switches field", 92, 272, 16, LIGHTGRAY);
    }

    DrawRectangle(70, 320, 520, 110, (Color){ 20, 28, 46, 255 });
    Color mode_border = infinite ? (Color){ 90, 255, 175, 200 }
                      : endless  ? (Color){ 255, 120, 220, 200 }
                                 : (Color){ 0, 200, 255, 180 };
    Color mode_title = infinite ? (Color){ 90, 255, 175, 255 }
                     : endless  ? (Color){ 255, 140, 230, 255 }
                                : on;
    DrawRectangleLines(70, 320, 520, 110, mode_border);
    DrawText(infinite ? "Mode: INFINITE WORLD   (press M to switch)"
           : endless  ? "Mode: ENDLESS   (press M to switch)"
                      : "Mode: CLASSIC   (press M to switch)",
             92, 335, 22, mode_title);
    if (infinite) {
        DrawText("Explore an endless 16x16 chunked world with +/- coords.", 92, 372, 17, LIGHTGRAY);
        DrawText("Dynamic food & obstacles; camera follows your snake head.", 92, 396, 17, LIGHTGRAY);
    } else if (endless) {
        DrawText("You vs. 1 AI, no obstacles. Dead snakes drop orbs (+1 each).", 92, 372, 17, LIGHTGRAY);
        DrawText("They come back; the game ends when the board is full.", 92, 396, 17, LIGHTGRAY);
    } else {
        DrawText("Orbs: green +1, blue +3, purple +5 growth. Reach the target length.", 92, 372, 17, LIGHTGRAY);
        DrawText("Rare special orbs: Score Star and Freeze (see the icons below).", 92, 396, 17, LIGHTGRAY);
    }

    DrawText("ENTER starts  |  WASD / Arrows move  |  P pause  |  Q / ESC leave", 70, 455, 19, (Color){ 120, 255, 190, 255 });

    /* Legend: every power-up has its own icon; the type that appears next is chosen at random. */
    bool classic = (state->mode == MODE_CLASSIC);
    int count = classic ? 5 : (state->mode == MODE_INFINITE ? 4 : 3);
    int sw = GetScreenWidth();
    int spacing = (sw - 140) / count;
    if (spacing > 190) spacing = 190;
    DrawText(classic ? "Power-ups and special orbs (what appears next is random):"
                     : "Power-ups (what appears next is random):", 70, 485, 19, (Color){ 255, 205, 120, 255 });
    for (int i = 0; i < count; i++) draw_legend_entry((ItemIcon)i, 70 + i * spacing, 520);
    DrawText("Speed Boost: faster for 5 s, score x1.5     Shrink: cuts 3 tail segments (they drop as orbs)     Extra Life: +1 life",
             70, 560, 15, LIGHTGRAY);
    if (classic)
        DrawText("Score Star: score x2 for 8 s     Freeze: the AI snakes stop for 3 s", 70, 582, 15, LIGHTGRAY);
    else if (state->mode == MODE_INFINITE)
        DrawText("Score Star: score x2 for 8 s", 70, 582, 15, LIGHTGRAY);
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

/* ?????????????????? */
static Color orb_color(const FoodItem *f) {
    static const Color palette[ORB_COLOR_VARIANTS] = {
        { 255, 95, 95, 255 }, { 255, 170, 65, 255 }, { 245, 225, 75, 255 },
        { 100, 225, 125, 255 }, { 70, 195, 245, 255 }, { 125, 125, 255, 255 },
        { 220, 115, 245, 255 }
    };
    return palette[f->color_index % ORB_COLOR_VARIANTS];
}

static void draw_food(const FoodItem *f, int ox, int oy, int cs) {
    float t = (float)GetTime();
    Vector2 c = {
        (float)(ox + f->pos.x * cs) + (float)cs * 0.5f,
        (float)(oy + f->pos.y * cs) + (float)cs * 0.5f
    };

    ItemIcon special = icon_for_food(f->type);
    if (special != ICON_NONE) {
        draw_item_on_map(special, f->pos, ox, oy, cs, -1.0f);
        return;
    }

    Color col = orb_color(f);
    float pulse = 1.0f + 0.08f * sinf(t * (6.0f + 1.2f * (float)growth_orb_value(f->size)));
    float r = (float)cs * growth_orb_radius(f->size) * pulse;

    if (growth_orb_value(f->size) >= 4)
        DrawCircleV(c, r * 1.55f, Fade(col, 0.16f));
    for (int ring = 1; ring <= growth_orb_rings(f->size); ring++)
        DrawCircleLinesV(c, r + (float)cs * 0.06f * (float)ring, Fade(col, 0.8f));

    DrawCircleV(c, r, col);
    DrawCircleV((Vector2){ c.x - r * 0.30f, c.y - r * 0.30f },
                r * 0.28f, Fade(WHITE, 0.55f));
}

static int best_ai_length(const GameState *state) {
    int best = 0;
    for (int i = 0; i < state->active_ai_count; i++)
        if (state->ai_snakes[i].alive && state->ai_snakes[i].length > best) best = state->ai_snakes[i].length;
    return best;
}


typedef struct {
    const char *name;
    int length;
    bool is_player;
    bool alive;
} LeaderEntry;

static void draw_infinite_leaderboard(const GameState *state) {
    LeaderEntry entries[MAX_AI_SNAKES + 1];
    int count = 0;

    entries[count++] = (LeaderEntry){
        "YOU", state->player.alive ? state->player.length : 0,
        true, state->player.alive
    };

    int ai_count = state->active_ai_count;
    if (ai_count > MAX_AI_SNAKES) ai_count = MAX_AI_SNAKES;

    for (int i = 0; i < ai_count; i++) {
        const Snake *ai = &state->ai_snakes[i];
        if (!ai->alive) continue;

        static char names[MAX_AI_SNAKES][16];
        snprintf(names[i], sizeof(names[i]), "AI-%02d", i + 1);

        entries[count++] = (LeaderEntry){
            names[i], ai->length, false, true
        };
    }

    for (int i = 0; i < count - 1; i++) {
        for (int j = i + 1; j < count; j++) {
            if (entries[j].length > entries[i].length) {
                LeaderEntry temp = entries[i];
                entries[i] = entries[j];
                entries[j] = temp;
            }
        }
    }

    int x = 16, y = 84, w = 190;
    int row_h = 27;
    int h = 42 + count * row_h + 10;

    DrawRectangleRounded(
        (Rectangle){ (float)x, (float)y, (float)w, (float)h },
        0.12f, 8, (Color){ 12, 20, 38, 225 }
    );
    DrawRectangleRoundedLines(
        (Rectangle){ (float)x, (float)y, (float)w, (float)h },
        0.12f, 8, (Color){ 0, 210, 220, 180 }
    );

    DrawText("LEADERBOARD", x + 12, y + 10, 17,
             (Color){ 0, 235, 240, 255 });

    for (int i = 0; i < count; i++) {
        int ry = y + 39 + i * row_h;
        Color rank_color = RAYWHITE;

        if (i == 0) rank_color = (Color){ 255, 210, 65, 255 };
        else if (i == 1) rank_color = (Color){ 205, 215, 230, 255 };
        else if (i == 2) rank_color = (Color){ 210, 145, 95, 255 };

        if (entries[i].is_player) {
            DrawRectangle(x + 5, ry - 2, w - 10, row_h - 1,
                          (Color){ 0, 115, 145, 100 });
            rank_color = (Color){ 0, 245, 255, 255 };
        }

        char rank[12], length[24];
        snprintf(rank, sizeof(rank), "#%d", i + 1);
        snprintf(length, sizeof(length), "%d", entries[i].length);

        DrawText(rank, x + 10, ry + 3, 16, rank_color);
        DrawText(entries[i].name, x + 43, ry + 3, 16, rank_color);
        DrawText(length, x + 145, ry + 3, 16, RAYWHITE);

        if (!entries[i].alive) {
            DrawText("DEAD", x + 43, ry + 3, 16,
                     (Color){ 255, 100, 120, 255 });
        }
    }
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
    if (state->mode == MODE_INFINITE) {
        int hx = state->player.continuous_initialized
            ? (int)lroundf(state->player.position[0].x) : state->player.segments[0].x;
        int hy = state->player.continuous_initialized
            ? (int)lroundf(state->player.position[0].y) : state->player.segments[0].y;
        int cx, cy;
        world_cell_to_chunk(hx, hy, &cx, &cy);
        char grow[16] = "";
        if (state->player.grow_pending > 0) snprintf(grow, sizeof(grow), " (+%d)", state->player.grow_pending);
        snprintf(buf, sizeof(buf),
                 "INFINITE  |  Score: %d  |  High: %d  |  Len: %d%s  |  Pos: (%d,%d)  |  Chunk: (%d,%d)  |  Loaded: %d",
                 state->score, state->high_score, state->player.length, grow,
                 hx, hy, cx, cy, state->world.chunk_count);
    } else if (state->mode == MODE_ENDLESS) {
        int occupied, inner;
        snake_board_fill(state, &occupied, &inner);
        snprintf(buf, sizeof(buf), "ENDLESS  |  Score: %d  |  High: %d  |  Len: %d (best AI %d)  |  Lives: %d  |  Board: %d%%",
                 state->score, state->high_score, state->player.alive ? state->player.length : 0,
                 best_ai_length(state), state->player.lives, (inner > 0) ? (occupied * 100 / inner) : 0);
    } else {
        LevelConfig cfg = snake_get_game_config(state);
        char grow[16] = "";
        if (state->player.grow_pending > 0) snprintf(grow, sizeof(grow), " (+%d)", state->player.grow_pending);
        snprintf(buf, sizeof(buf), "LV %d/%d  |  Score: %d  |  High: %d  |  Len: %d%s/%d  |  Lives: %d",
                 state->current_level, MAX_LEVELS, state->score, state->high_score,
                 state->player.length, grow, cfg.target_length, state->player.lives);
    }
    DrawText(buf, 20, 20, 20, RAYWHITE);

    if (state->mode == MODE_ENDLESS && !state->player.alive) {
        snprintf(buf, sizeof(buf), "You crashed! Respawning in %.1fs", ENDLESS_PLAYER_RESPAWN - state->player.respawn_timer);
        DrawText(buf, 20, 44, 17, (Color){ 255, 110, 130, 255 });
        return;
    }

    /* Second line: every running effect as icon + countdown; otherwise what lies on the map. */
    int x = 20, y = 44;
    const struct { ItemIcon icon; float time; const char *what; } effects[3] = {
        { ICON_SPEED,  state->player.speed_timer, "faster, score x1.5" },
        { ICON_STAR,   state->player.score_timer, "score x2" },
        { ICON_FREEZE, state->ai_freeze_timer,    "AI frozen" },
    };
    int shown = 0;
    for (int k = 0; k < 3; k++) {
        if (effects[k].time <= 0.0f) continue;
        int cr, cg, cb;
        icon_rgb(effects[k].icon, &cr, &cg, &cb);
        draw_item_icon(effects[k].icon, (Vector2){ (float)x + 11.0f, (float)y + 9.0f }, 10.0f, true);
        snprintf(buf, sizeof(buf), "%s %.1fs", effects[k].what, effects[k].time);
        DrawText(buf, x + 28, y, 17, (Color){ (unsigned char)cr, (unsigned char)cg, (unsigned char)cb, 255 });
        x += 28 + MeasureText(buf, 17) + 22;
        shown++;
    }
    if (shown > 0) return;

    if (state->booster.active) {
        ItemIcon icon = icon_for_booster(state->booster.spawned_type);
        int cr, cg, cb;
        icon_rgb(icon, &cr, &cg, &cb);
        draw_item_icon(icon, (Vector2){ (float)x + 11.0f, (float)y + 9.0f }, 10.0f, true);
        snprintf(buf, sizeof(buf), "Power-up on the map: %s (%.0fs left)", icon_name(icon), state->booster.life_timer);
        DrawText(buf, x + 28, y, 17, (Color){ (unsigned char)cr, (unsigned char)cg, (unsigned char)cb, 255 });
    } else {
        DrawText("WASD / Arrows: Move   P: Pause   Q / ESC: Leave", 20, 44, 17, LIGHTGRAY);
    }
}

Camera2D render_build_infinite_camera(const GameState *state, int sw, int sh) {
    int top_bar_h = 68;
    float cs = (float)INFINITE_CELL_SIZE;
    Camera2D cam = { 0 };
    cam.offset = (Vector2){ (float)sw * 0.5f, (float)top_bar_h + (float)(sh - top_bar_h) * 0.5f };
    cam.target = (Vector2){
        (state->camera_target.x + 0.5f) * cs,
        (state->camera_target.y + 0.5f) * cs
    };
    cam.rotation = 0.0f;
    cam.zoom = 1.0f;
    return cam;
}

typedef struct {
    int cs;
    Color grid_line;
    Color chunk_border;
    Color chunk_bg;
} WorldDrawCtx;

static void draw_single_chunk(const WorldChunk *chunk, void *user_data) {
    const WorldDrawCtx *ctx = (const WorldDrawCtx *)user_data;
    int cs = ctx->cs;
    int ox, oy;
    world_chunk_origin(chunk->cx, chunk->cy, &ox, &oy);
    int px = ox * cs;
    int py = oy * cs;
    int size_px = WORLD_CHUNK_SIZE * cs;

    DrawRectangle(px, py, size_px, size_px, ctx->chunk_bg);

    for (int i = 0; i <= WORLD_CHUNK_SIZE; i++) {
        DrawLine(px + i * cs, py, px + i * cs, py + size_px, ctx->grid_line);
        DrawLine(px, py + i * cs, px + size_px, py + i * cs, ctx->grid_line);
    }
    DrawRectangleLines(px, py, size_px, size_px, ctx->chunk_border);

    /* Subtle chunk coordinate label in the top-left corner of each 16x16 chunk. */
    char cbuf[32];
    snprintf(cbuf, sizeof(cbuf), "(%d,%d)", chunk->cx, chunk->cy);
    DrawText(cbuf, px + 5, py + 4, 12, (Color){ 90, 140, 180, 140 });

    /* Static obstacles in this chunk. */
    for (int ly = 0; ly < WORLD_CHUNK_SIZE; ly++) {
        for (int lx = 0; lx < WORLD_CHUNK_SIZE; lx++) {
            if (chunk->cells[ly][lx] == CELL_OBSTACLE) {
                float pad = (float)cs * 0.14f;
                int cxp = (ox + lx) * cs;
                int cyp = (oy + ly) * cs;
                DrawRectangleRounded(
                    (Rectangle){ (float)cxp + pad, (float)cyp + pad,
                                 (float)cs - pad * 2.0f, (float)cs - pad * 2.0f },
                    0.25f, 6, (Color){ 255, 70, 110, 255 });
            }
        }
    }

    /* Dynamic food orbs belonging to this chunk. */
    for (int i = 0; i < chunk->food_count; i++) {
        draw_food(&chunk->foods[i], 0, 0, cs);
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
    if (state->mode == MODE_INFINITE) {
        Camera2D cam = render_build_infinite_camera(state, sw, sh);
        WorldDrawCtx ctx = {
            INFINITE_CELL_SIZE,
            (Color){ 32, 44, 70, 115 },
            (Color){ 0, 210, 195, 110 },
            (Color){ 15, 21, 36, 255 }
        };

        BeginMode2D(cam);
        world_for_each_chunk(&state->world, draw_single_chunk, &ctx);
        if (state->booster.active) {
            draw_item_on_map(icon_for_booster(state->booster.spawned_type),
                             state->booster.pos, 0, 0, INFINITE_CELL_SIZE,
                             state->booster.life_timer);
        }
        bool frozen = (state->ai_freeze_timer > 0.0f);
        Color ai_head = frozen ? (Color){ 200, 235, 255, 255 } : (Color){ 255, 110, 220, 255 };
        Color ai_body = frozen ? (Color){ 120, 170, 215, 255 } : (Color){ 185, 55, 175, 255 };
        for (int i = 0; i < state->active_ai_count; i++) {
            draw_snake(&state->ai_snakes[i], 0, 0, INFINITE_CELL_SIZE, ai_head, ai_body);
        }
        draw_snake(&state->player, 0, 0, INFINITE_CELL_SIZE,
                   (Color){ 0, 255, 240, 255 }, (Color){ 0, 155, 220, 255 });
        EndMode2D();

        /* Draw HUD on top in screen space. */
        DrawRectangle(0, 0, sw, 68, (Color){ 10, 14, 24, 235 });
        draw_hud(state);
        draw_infinite_leaderboard(state);
        if (state->screen != SCREEN_PLAYING) draw_overlay(state, sw, sh);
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
    if (state->booster.active)
        draw_item_on_map(icon_for_booster(state->booster.spawned_type), state->booster.pos, ox, oy, cs,
                         state->booster.life_timer);

    /* Frozen AI snakes turn ice-blue so it is obvious why they stopped. */
    bool frozen = (state->ai_freeze_timer > 0.0f);
    Color ai_head = frozen ? (Color){ 200, 235, 255, 255 } : (Color){ 255, 110, 220, 255 };
    Color ai_body = frozen ? (Color){ 120, 170, 215, 255 } : (Color){ 185, 55, 175, 255 };
    for (int i = 0; i < state->active_ai_count; i++)
        draw_snake(&state->ai_snakes[i], ox, oy, cs, ai_head, ai_body);
    draw_snake(&state->player, ox, oy, cs, (Color){ 0, 255, 240, 255 }, (Color){ 0, 155, 220, 255 });

    if (state->screen != SCREEN_PLAYING) draw_overlay(state, sw, sh);
}

