/*
 * icons.c - shapes, names and colours of the power-up icons (see icons.h).
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - new module for the power-up redesign.
 *  Verified by tests/rules_test.c (shape / colour / name checks) and by rendering the
 *  shapes to docs/power-ups.png to check that they are recognisable.]
 */
#include <math.h>
#include "icons.h"

static IconPrim tri(float x1, float y1, float x2, float y2, float x3, float y3) {
    return (IconPrim){ PRIM_TRIANGLE, x1, y1, x2, y2, x3, y3, 0.0f };
}
static IconPrim circle(float x, float y, float r) {
    return (IconPrim){ PRIM_CIRCLE, x, y, 0.0f, 0.0f, 0.0f, 0.0f, r };
}
static IconPrim line(float x1, float y1, float x2, float y2, float half_thickness) {
    return (IconPrim){ PRIM_LINE, x1, y1, x2, y2, 0.0f, 0.0f, half_thickness };
}

/* Two triangles that overlap in the middle: the zig-zag of a lightning bolt. */
static int bolt(IconPrim *p) {
    p[0] = tri(0.35f, -1.00f, -0.45f, 0.10f, 0.15f, 0.10f);
    p[1] = tri(-0.15f, -0.10f, 0.45f, -0.10f, -0.35f, 1.00f);
    return 2;
}

/* Two arrowheads pointing at each other: "squeeze". */
static int shrink(IconPrim *p) {
    p[0] = tri(-0.98f, -0.58f, -0.98f, 0.58f, -0.10f, 0.0f);
    p[1] = tri(0.98f, -0.58f, 0.98f, 0.58f, 0.10f, 0.0f);
    p[2] = line(0.0f, -0.62f, 0.0f, 0.62f, 0.06f);
    return 3;
}

/* Heart = two circles on top of a triangle. */
static int heart(IconPrim *p) {
    p[0] = circle(-0.30f, -0.28f, 0.42f);
    p[1] = circle(0.30f, -0.28f, 0.42f);
    p[2] = tri(-0.69f, -0.08f, 0.69f, -0.08f, 0.0f, 0.95f);
    return 3;
}

/* Five-point star: ten triangles from the centre, alternating outer and inner points. */
static int star(IconPrim *p) {
    const float PI = 3.14159265f;
    float px[10], py[10];
    for (int i = 0; i < 10; i++) {
        float a = -PI / 2.0f + (float)i * PI / 5.0f;
        float rad = (i % 2 == 0) ? 1.0f : 0.42f;
        px[i] = cosf(a) * rad;
        py[i] = sinf(a) * rad;
    }
    for (int i = 0; i < 10; i++) p[i] = tri(0.0f, 0.0f, px[i], py[i], px[(i + 1) % 10], py[(i + 1) % 10]);
    return 10;
}

/* Crystal energy symbol for defeated AI drops. */
static int ai_energy(IconPrim *p) {
    p[0] = tri(0.0f, -0.95f, -0.72f, -0.12f, 0.0f, 0.18f);
    p[1] = tri(0.0f, -0.95f, 0.72f, -0.12f, 0.0f, 0.18f);
    p[2] = tri(-0.72f, -0.12f, 0.0f, 0.18f, -0.28f, 0.92f);
    p[3] = tri(0.72f, -0.12f, 0.0f, 0.18f, 0.28f, 0.92f);
    p[4] = circle(0.0f, 0.12f, 0.16f);
    return 5;
}

/* Snowflake: three crossing bars plus a small "V" on each of the six arms. */
static int snowflake(IconPrim *p) {
    const float PI = 3.14159265f;
    int n = 0;
    for (int k = 0; k < 3; k++) {
        float a = PI / 2.0f + (float)k * PI / 3.0f;
        p[n++] = line(cosf(a) * -0.95f, sinf(a) * -0.95f, cosf(a) * 0.95f, sinf(a) * 0.95f, 0.085f);
    }
    for (int arm = 0; arm < 6; arm++) {
        float a = PI / 2.0f + (float)arm * PI / 3.0f;
        float bx = cosf(a) * 0.55f, by = sinf(a) * 0.55f;                       /* where the V starts */
        for (int side = -1; side <= 1; side += 2) {
            float b = a + (float)side * PI / 4.0f;
            p[n++] = line(bx, by, bx + cosf(b) * 0.30f, by + sinf(b) * 0.30f, 0.07f);
        }
    }
    p[n++] = circle(0.0f, 0.0f, 0.16f);
    return n;
}

int icon_get_prims(ItemIcon icon, IconPrim *out, int max_prims) {
    IconPrim tmp[ICON_MAX_PRIMS];
    int n = 0;
    if (!out || max_prims <= 0) return 0;
    switch (icon) {
        case ICON_SPEED:  n = bolt(tmp); break;
        case ICON_SHRINK: n = shrink(tmp); break;
        case ICON_LIFE:   n = heart(tmp); break;
        case ICON_STAR:   n = star(tmp); break;
        case ICON_FREEZE:  n = snowflake(tmp); break;
        case ICON_AI_DROP: n = ai_energy(tmp); break;
        default: return 0;
    }
    if (n > max_prims) n = max_prims;
    for (int i = 0; i < n; i++) out[i] = tmp[i];
    return n;
}

const char *icon_name(ItemIcon icon) {
    switch (icon) {
        case ICON_SPEED:  return "Speed Boost";
        case ICON_SHRINK: return "Shrink";
        case ICON_LIFE:   return "Extra Life";
        case ICON_STAR:   return "Score Star";
        case ICON_FREEZE:  return "Freeze";
        case ICON_AI_DROP: return "AI Energy";
        default: return "";
    }
}

void icon_rgb(ItemIcon icon, int *r, int *g, int *b) {
    int cr = 255, cg = 255, cb = 255;
    switch (icon) {
        case ICON_SPEED:  cr = 255; cg = 160; cb = 40;  break;   /* orange */
        case ICON_SHRINK: cr = 60;  cg = 225; cb = 230; break;   /* cyan   */
        case ICON_LIFE:   cr = 255; cg = 85;  cb = 125; break;   /* pink   */
        case ICON_STAR:   cr = 255; cg = 230; cb = 70;  break;   /* yellow */
        case ICON_FREEZE:  cr = 190; cg = 230; cb = 255; break;   /* ice    */
        case ICON_AI_DROP: cr = 155; cg = 100; cb = 255; break;   /* violet energy */
        default: break;
    }
    if (r) *r = cr;
    if (g) *g = cg;
    if (b) *b = cb;
}

ItemIcon icon_for_booster(BoosterType type) {
    if (type == BOOSTER_SPEED) return ICON_SPEED;
    if (type == BOOSTER_SIZE_REDUCE) return ICON_SHRINK;
    if (type == BOOSTER_EXTRA_LIFE) return ICON_LIFE;
    return ICON_NONE;
}

ItemIcon icon_for_food(FoodType type) {
    if (type == FOOD_STAR) return ICON_STAR;
    if (type == FOOD_FREEZE) return ICON_FREEZE;
    if (type == FOOD_AI_DROP) return ICON_AI_DROP;
    return ICON_NONE;
}
