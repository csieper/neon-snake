#include <stdlib.h>
#include "growth.h"
#include "map.h"

int growth_orb_value(OrbSize size) {
    switch (size) {
        case ORB_MEDIUM: return ORB_VALUE_MEDIUM;
        case ORB_LEVEL4: return ORB_VALUE_LEVEL4;
        case ORB_LARGE:  return ORB_VALUE_LARGE;
        default:         return ORB_VALUE_SMALL;
    }
}

float growth_orb_radius(OrbSize size) {
    switch (size) {
        case ORB_MEDIUM: return 0.25f;
        case ORB_LEVEL4: return 0.35f;
        case ORB_LARGE:  return 0.42f;
        default:         return 0.19f;
    }
}

int growth_orb_rings(OrbSize size) {
    if (size == ORB_LARGE) return 2;
    if (size == ORB_LEVEL4) return 1;
    return 0;
}

/* ?????????? 1?2 ??? */
OrbSize growth_roll_orb_size(void) {
    return (rand() % 100 < ORB_CHANCE_MEDIUM) ? ORB_MEDIUM : ORB_SMALL;
}

int growth_target_orb_count(const GameState *state) {
    int inner = (state->map.width - 2) * (state->map.height - 2);
    int target = inner / ORB_CELLS_PER_ORB;
    if (target < ORB_MIN_ON_FIELD) target = ORB_MIN_ON_FIELD;
    if (target > ORB_MAX_ON_FIELD) target = ORB_MAX_ON_FIELD;
    return target;
}

static void roll_orb(const GameState *state, FoodType *type, OrbSize *size) {
    *type = FOOD_NORMAL;
    *size = growth_roll_orb_size();
    if (state->mode != MODE_CLASSIC) return;

    int r = rand() % 100;
    if (r < SPECIAL_STAR_CHANCE) *type = FOOD_STAR;
    else if (r < SPECIAL_STAR_CHANCE + SPECIAL_FREEZE_CHANCE) *type = FOOD_FREEZE;
}

void growth_refill_orbs(GameState *state) {
    if (!state || !state->map.grid) return;
    int target = growth_target_orb_count(state);
    if (state->map.food_count >= target) return;

    map_sync_state(state);
    while (state->map.food_count < target) {
        FoodType type;
        OrbSize size;
        roll_orb(state, &type, &size);
        if (!map_spawn_orb(&state->map, type, size, NULL)) break;
    }
}

/* ????????????????? */
void growth_add(Snake *s, int amount) {
    if (!s || amount <= 0 || s->length >= MAX_SNAKE_SEGMENTS) return;

    int total = s->growth_energy + amount;
    int gained = total / GROWTH_ENERGY_PER_SEGMENT;
    int capacity = MAX_SNAKE_SEGMENTS - s->length - s->grow_pending;
    if (capacity < 0) capacity = 0;
    if (gained > capacity) gained = capacity;

    s->grow_pending += gained;
    s->growth_energy = (s->length + s->grow_pending >= MAX_SNAKE_SEGMENTS)
        ? 0 : total % GROWTH_ENERGY_PER_SEGMENT;
}

bool growth_update(Snake *s, float dt) {
    if (!s || !s->alive || s->grow_pending <= 0 || s->length < 1) {
        if (s) s->grow_timer = 0.0f;
        return false;
    }

    s->grow_timer += dt;
    if (s->grow_timer < GROWTH_STEP_INTERVAL) return false;
    s->grow_timer -= GROWTH_STEP_INTERVAL;

    if (s->length >= MAX_SNAKE_SEGMENTS) {
        s->grow_pending = 0;
        s->growth_energy = 0;
        return false;
    }

    int t = s->length - 1;
    s->position[t + 1] = s->position[t];
    s->previous_position[t + 1] = s->position[t];
    s->segments[t + 1] = s->segments[t];
    s->prev_segments[t + 1] = s->segments[t];
    s->length++;
    s->grow_pending--;
    return true;
}
