/*
 * booster.c - Speed Booster / Size Reducer / Extra Life.
 * The booster TYPE is chosen with rand() when the item spawns on the map.
 */
#include <stdlib.h>
#include "booster.h"
#include "map.h"

static BoosterType roll_random_booster_type(void) {
    int r = rand() % 3;
    if (r == 0) return BOOSTER_SPEED;
    if (r == 1) return BOOSTER_SIZE_REDUCE;
    return BOOSTER_EXTRA_LIFE;
}

static void tick_speed(Snake *s, float dt) {
    if (s->speed_timer > 0.0f) {
        s->speed_timer -= dt;
        if (s->speed_timer < 0.0f) s->speed_timer = 0.0f;
    }
}

void booster_update(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING) return;

    tick_speed(&state->player, dt);
    for (int a = 0; a < state->active_ai_count; a++) tick_speed(&state->ai_snakes[a], dt);

    BoosterManager *b = &state->booster;
    if (b->active) return;

    b->spawn_timer += dt;
    if (b->spawn_timer < BOOSTER_SPAWN_INTERVAL) return;
    b->spawn_timer = 0.0f;

    map_sync_state(state);                  /* so we never spawn on top of a snake */
    Point pos;
    if (map_spawn_booster_pos(&state->map, &pos)) {
        b->pos = pos;
        b->active = true;
        b->spawned_type = roll_random_booster_type();
    }
}

void booster_collect(GameState *state, Snake *snake) {
    if (!state || !snake) return;

    BoosterType type = state->booster.spawned_type;
    state->booster.active = false;
    state->booster.spawned_type = BOOSTER_NONE;

    if (type == BOOSTER_SPEED) {
        snake->speed_timer = SPEED_BOOST_DURATION;
    } else if (type == BOOSTER_SIZE_REDUCE) {
        int reduced = snake->length - SIZE_REDUCE_AMOUNT;
        snake->length = (reduced < MIN_SNAKE_LENGTH) ? MIN_SNAKE_LENGTH : reduced;
    } else if (type == BOOSTER_EXTRA_LIFE) {
        if (snake->lives < MAX_LIVES) snake->lives += 1;
    }
}

void booster_apply_food(Snake *snake, FoodType type) {
    if (!snake) return;
    if (type == FOOD_SPEED) {
        if (snake->speed_timer < SPECIAL_SPEED_DURATION) snake->speed_timer = SPECIAL_SPEED_DURATION;
    } else if (type == FOOD_LIFE) {
        if (snake->lives < MAX_LIVES) snake->lives += 1;
    }
}
