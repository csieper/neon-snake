#include <stdlib.h>
#include "booster.h"
#include "map.h"

static BoosterType roll_random_booster_type(void) {
    int r = rand() % 3;
    if (r == 0) return BOOSTER_SPEED;
    if (r == 1) return BOOSTER_SIZE_REDUCE;
    return BOOSTER_EXTRA_LIFE;
}

void booster_update(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING) return;

    BoosterManager *b = &state->booster;

    if (b->speed_boost_timer > 0.0f) {
        b->speed_boost_timer -= dt;
        if (b->speed_boost_timer <= 0.0f) {
            b->speed_boost_timer = 0.0f;
            b->score_multiplier = 1.0f;
        }
    }

    if (!b->active) {
        b->spawn_timer += dt;
        if (b->spawn_timer >= BOOSTER_SPAWN_INTERVAL) {
            b->spawn_timer = 0.0f;
            Point pos = { -1, -1 };
            if (map_spawn_booster_pos(&state->map, &pos)) {
                b->pos = pos;
                b->active = true;
                b->spawned_type = roll_random_booster_type();
            }
        }
    }
}

void booster_apply_random_effect(GameState *state, Snake *snake) {
    if (!state || !snake) return;

    BoosterType type = roll_random_booster_type();
    state->booster.active = false;
    state->booster.spawned_type = BOOSTER_NONE;

    if (type == BOOSTER_SPEED) {
        state->booster.speed_boost_timer = SPEED_BOOST_DURATION;
        state->booster.score_multiplier = SPEED_SCORE_MULTIPLIER;
    } else if (type == BOOSTER_SIZE_REDUCE) {
        int reduced = snake->length - SIZE_REDUCE_AMOUNT;
        if (reduced < MIN_SNAKE_LENGTH) reduced = MIN_SNAKE_LENGTH;
        snake->length = reduced;
    } else if (type == BOOSTER_EXTRA_LIFE) {
        if (snake->lives < MAX_LIVES) {
            snake->lives += 1;
        }
    }
}
