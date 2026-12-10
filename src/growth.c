/*
 * growth.c - the growth system: energy orbs of three sizes and gradual snake growth.
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - new module for the growth-orb feature.
 *  Verified by tests/rules_test.c (orb values, probabilities, refill, gradual growth).]
 */
#include <stdlib.h>
#include "growth.h"
#include "map.h"

int growth_orb_value(OrbSize size) {
    if (size == ORB_LARGE) return ORB_VALUE_LARGE;
    if (size == ORB_MEDIUM) return ORB_VALUE_MEDIUM;
    return ORB_VALUE_SMALL;
}

/* Bigger reward = bigger orb. */
float growth_orb_radius(OrbSize size) {
    if (size == ORB_LARGE) return 0.42f;
    if (size == ORB_MEDIUM) return 0.33f;
    return 0.24f;
}

/* Extra visual cue (besides size and colour): 0 / 1 / 2 outer rings. */
int growth_orb_rings(OrbSize size) {
    if (size == ORB_LARGE) return 2;
    if (size == ORB_MEDIUM) return 1;
    return 0;
}

OrbSize growth_roll_orb_size(void) {
    int r = rand() % 100;
    if (r < ORB_CHANCE_LARGE) return ORB_LARGE;
    if (r < ORB_CHANCE_LARGE + ORB_CHANCE_MEDIUM) return ORB_MEDIUM;
    return ORB_SMALL;
}

/* Roughly one orb per ORB_CELLS_PER_ORB free cells, kept between MIN and MAX. */
int growth_target_orb_count(const GameState *state) {
    int inner = (state->map.width - 2) * (state->map.height - 2);
    int target = inner / ORB_CELLS_PER_ORB;
    if (target < ORB_MIN_ON_FIELD) target = ORB_MIN_ON_FIELD;
    if (target > ORB_MAX_ON_FIELD) target = ORB_MAX_ON_FIELD;
    return target;
}

/*
 * Decide what the next orb will be. Classic mode: 10% Score Star + 10% Freeze (always small),
 * otherwise a normal orb of a random size. Endless: normal only.
 */
static void roll_orb(const GameState *state, FoodType *type, OrbSize *size) {
    *type = FOOD_NORMAL;
    *size = growth_roll_orb_size();
    if (state->mode != MODE_CLASSIC) return;

    int r = rand() % 100;
    if (r < SPECIAL_STAR_CHANCE) { *type = FOOD_STAR; *size = ORB_SMALL; }
    else if (r < SPECIAL_STAR_CHANCE + SPECIAL_FREEZE_CHANCE) { *type = FOOD_FREEZE; *size = ORB_SMALL; }
}

/* Automatic refilling: called whenever orbs may have been eaten or removed. */
void growth_refill_orbs(GameState *state) {
    if (!state || !state->map.grid) return;
    int target = growth_target_orb_count(state);
    if (state->map.food_count >= target) return;     /* nothing to do: cheap */

    map_sync_state(state);                           /* current grid, so we only pick empty cells */
    while (state->map.food_count < target) {
        FoodType type;
        OrbSize size;
        roll_orb(state, &type, &size);
        if (!map_spawn_orb(&state->map, type, size, NULL)) break;   /* board is full */
    }
}

void growth_add(Snake *s, int amount) {
    if (!s || amount <= 0) return;
    s->grow_pending += amount;
    if (s->length + s->grow_pending > MAX_SNAKE_SEGMENTS)
        s->grow_pending = MAX_SNAKE_SEGMENTS - s->length;
    if (s->grow_pending < 0) s->grow_pending = 0;
}

/*
 * Growth is spread over time: one new tail segment every GROWTH_STEP_INTERVAL.
 * The new segment starts on top of the tail and the follow-the-leader movement
 * then pulls the snake's tail out smoothly (instead of popping out all at once).
 */
bool growth_update(Snake *s, float dt) {
    if (!s || !s->alive || s->grow_pending <= 0 || s->length < 1) {
        if (s) s->grow_timer = 0.0f;
        return false;
    }
    s->grow_timer += dt;
    if (s->grow_timer < GROWTH_STEP_INTERVAL) return false;
    s->grow_timer -= GROWTH_STEP_INTERVAL;

    if (s->length >= MAX_SNAKE_SEGMENTS) { s->grow_pending = 0; return false; }

    int t = s->length - 1;                           /* current tail */
    s->position[t + 1] = s->position[t];
    s->previous_position[t + 1] = s->position[t];
    s->segments[t + 1] = s->segments[t];
    s->prev_segments[t + 1] = s->segments[t];
    s->length++;
    s->grow_pending--;
    return true;
}
