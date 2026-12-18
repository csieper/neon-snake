#ifndef ICONS_H
#define ICONS_H

#include "game_types.h"

/*
 * Power-up icons. Every power-up has its own silhouette AND its own colour, so it can be told
 * apart at a glance (and by people who cannot see all the colours):
 *
 *   Speed Boost  orange lightning bolt        Shrink      cyan arrows pointing inwards
 *   Extra Life   pink heart                   Score Star  yellow five-point star
 *   Freeze       ice-blue snowflake
 *
 * The shapes are plain data (triangles, circles, lines in a -1..1 box), so this file does not
 * depend on raylib: the renderer draws them, and the tests and the preview image read the
 * very same numbers.
 */

typedef enum {
    ICON_NONE = -1,
    ICON_SPEED = 0, ICON_SHRINK, ICON_LIFE, ICON_STAR, ICON_FREEZE, ICON_AI_DROP,
    ICON_COUNT
} ItemIcon;

typedef enum { PRIM_TRIANGLE = 0, PRIM_CIRCLE, PRIM_LINE } PrimKind;

/* TRIANGLE: (x1,y1) (x2,y2) (x3,y3).  CIRCLE: centre (x1,y1), radius r.
 * LINE: from (x1,y1) to (x2,y2), half thickness r.  All coordinates are in a -1..1 box. */
typedef struct {
    PrimKind kind;
    float x1, y1, x2, y2, x3, y3;
    float r;
} IconPrim;

#define ICON_MAX_PRIMS 40

int         icon_get_prims(ItemIcon icon, IconPrim *out, int max_prims);   /* returns how many */
const char *icon_name(ItemIcon icon);
void        icon_rgb(ItemIcon icon, int *r, int *g, int *b);

ItemIcon    icon_for_booster(BoosterType type);   /* ICON_NONE for BOOSTER_NONE        */
ItemIcon    icon_for_food(FoodType type);         /* ICON_NONE for a normal orb         */

#endif /* ICONS_H */
