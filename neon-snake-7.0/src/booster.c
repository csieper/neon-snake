/*
 * booster.c - the power-ups and special orbs (see booster.h for the list).
 *
 * [AI-assisted: Claude (Anthropic), Dec 2026 - redesign of the special items: no duplicated
 *  effects, power-ups can expire, the type roll avoids useless items, Shrink drops orbs.
 *  Verified by tests/rules_test.c.]
 */
#include <stdlib.h>
#include "booster.h"
#include "map.h"
#include "snake.h"

static void tick(float *timer, float dt) {
    if (*timer > 0.0f) {
        *timer -= dt;
        if (*timer < 0.0f) *timer = 0.0f;
    }
}

/*
 * The type is chosen with rand() (weights 40 / 35 / 25), but an item that would be wasted on the
 * player right now is re-rolled: no Extra Life when the lives are already full, no Shrink for a
 * snake that is too short to lose anything.
 */
static BoosterType roll_booster_type(const GameState *state) {
    for (int attempt = 0; attempt < 6; attempt++) {
        int r = rand() % 100;
        BoosterType type = (r < BOOSTER_WEIGHT_SPEED) ? BOOSTER_SPEED
                         : (r < BOOSTER_WEIGHT_SPEED + BOOSTER_WEIGHT_SHRINK) ? BOOSTER_SIZE_REDUCE
                         : BOOSTER_EXTRA_LIFE;
        bool wasted = (type == BOOSTER_EXTRA_LIFE && state->player.lives >= MAX_LIVES) ||
                      (type == BOOSTER_SIZE_REDUCE && state->player.length < SHRINK_MIN_USEFUL);
        if (!wasted) return type;
    }
    return BOOSTER_SPEED;
}

void booster_update(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING) return;

    tick(&state->player.speed_timer, dt);
    tick(&state->player.score_timer, dt);
    for (int a = 0; a < state->active_ai_count; a++) {
        tick(&state->ai_snakes[a].speed_timer, dt);
        tick(&state->ai_snakes[a].score_timer, dt);
    }
    tick(&state->ai_freeze_timer, dt);

    BoosterManager *b = &state->booster;
    if (b->active) {                               /* nobody took it: it fades away, a new one follows */
        b->life_timer -= dt;
        if (b->life_timer <= 0.0f) {
            b->active = false;
            b->spawned_type = BOOSTER_NONE;
            b->spawn_timer = 0.0f;
        }
        return;
    }

    b->spawn_timer += dt;
    if (b->spawn_timer < BOOSTER_SPAWN_INTERVAL) return;
    b->spawn_timer = 0.0f;

    map_sync_state(state);                         /* so we never spawn on top of a snake */
    Point pos;
    if (map_spawn_booster_pos(&state->map, &pos)) {
        b->pos = pos;
        b->active = true;
        b->spawned_type = roll_booster_type(state);
        b->life_timer = BOOSTER_LIFETIME;
    }
}

void booster_collect(GameState *state, Snake *snake) {
    if (!state || !snake) return;

    BoosterType type = state->booster.spawned_type;
    state->booster.active = false;
    state->booster.spawned_type = BOOSTER_NONE;
    state->booster.spawn_timer = 0.0f;

    if (type == BOOSTER_SPEED) {
        snake->speed_timer = SPEED_BOOST_DURATION;
    } else if (type == BOOSTER_SIZE_REDUCE) {
        /* Cut up to 3 segments off the tail, never going below SHRINK_MIN_LENGTH. The cut-off
         * part is not lost: it drops as small orbs, so shrinking trades length for room, not progress. */
        int keep = snake->length - SIZE_REDUCE_AMOUNT;
        if (keep < SHRINK_MIN_LENGTH) keep = SHRINK_MIN_LENGTH;
        if (keep < snake->length) {
            int old_length = snake->length;
            snake->length = keep;
            snake_drop_segments(state, snake, keep, old_length, true);
        }
    } else if (type == BOOSTER_EXTRA_LIFE) {
        if (snake->lives < MAX_LIVES) snake->lives += 1;
    }
}

void booster_apply_food(GameState *state, Snake *snake, FoodType type) {
    if (!state || !snake) return;
    if (type == FOOD_STAR) {
        if (snake->score_timer < SCORE_BOOST_DURATION) snake->score_timer = SCORE_BOOST_DURATION;
    } else if (type == FOOD_FREEZE) {
        /* Freezing the AI helps the player; an AI snake that eats one just gets a normal +1. */
        if (snake == &state->player && state->ai_freeze_timer < FREEZE_DURATION)
            state->ai_freeze_timer = FREEZE_DURATION;
    }
}

float booster_score_multiplier(const Snake *snake) {
    float mult = 1.0f;
    if (snake->speed_timer > 0.0f) mult = SPEED_SCORE_MULTIPLIER;
    if (snake->score_timer > 0.0f && SCORE_BOOST_MULTIPLIER > mult) mult = SCORE_BOOST_MULTIPLIER;
    return mult;
}
