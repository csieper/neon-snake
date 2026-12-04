#include <stdlib.h>
#include "ai_snake.h"
#include "booster.h"
#include "snake.h"
#include "map.h"

static void ai_dir_delta(Direction dir, int *dx, int *dy) {
    *dx = 0;
    *dy = 0;
    switch (dir) {
        case DIR_UP:    *dy = -1; break;
        case DIR_DOWN:  *dy =  1; break;
        case DIR_LEFT:  *dx = -1; break;
        case DIR_RIGHT: *dx =  1; break;
    }
}

static bool ai_is_opposite(Direction a, Direction b) {
    return (a == DIR_UP && b == DIR_DOWN) ||
           (a == DIR_DOWN && b == DIR_UP) ||
           (a == DIR_LEFT && b == DIR_RIGHT) ||
           (a == DIR_RIGHT && b == DIR_LEFT);
}

static bool is_blocked_for_ai(const GameState *state, int self_idx, int x, int y) {
    if (!map_is_inside(&state->map, x, y)) return true;

    CellType c = state->map.grid[y][x];
    if (c == CELL_WALL || c == CELL_OBSTACLE) return true;

    if (state->player.alive) {
        for (int i = 0; i < state->player.length; i++) {
            if (state->player.segments[i].x == x && state->player.segments[i].y == y) {
                return true;
            }
        }
    }

    for (int a = 0; a < state->active_ai_count; a++) {
        const Snake *other = &state->ai_snakes[a];
        if (!other->alive) continue;
        int limit = (a == self_idx) ? (other->length - 1) : other->length;
        for (int i = 0; i < limit; i++) {
            if (other->segments[i].x == x && other->segments[i].y == y) {
                return true;
            }
        }
    }

    return false;
}

static int flood_fill_count(const GameState *state, int self_idx, int start_x, int start_y, int max_cells) {
    if (is_blocked_for_ai(state, self_idx, start_x, start_y)) return 0;

    int w = state->map.width;
    int h = state->map.height;
    int cap = w * h;
    if (cap <= 0 || cap > 4096) return 1;

    unsigned char *visited = (unsigned char *)calloc((size_t)cap, sizeof(unsigned char));
    Point *queue = (Point *)malloc((size_t)cap * sizeof(Point));
    if (!visited || !queue) {
        free(visited);
        free(queue);
        return 1;
    }

    int head = 0, tail = 0, count = 0;
    visited[start_y * w + start_x] = 1;
    queue[tail++] = (Point){ start_x, start_y };

    const Direction dirs[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };
    while (head < tail && count < max_cells) {
        Point cur = queue[head++];
        count++;

        for (int i = 0; i < 4; i++) {
            int dx = 0, dy = 0;
            ai_dir_delta(dirs[i], &dx, &dy);
            int nx = cur.x + dx;
            int ny = cur.y + dy;
            if (!map_is_inside(&state->map, nx, ny)) continue;
            int idx = ny * w + nx;
            if (visited[idx]) continue;
            if (is_blocked_for_ai(state, self_idx, nx, ny)) continue;
            visited[idx] = 1;
            queue[tail++] = (Point){ nx, ny };
        }
    }

    free(visited);
    free(queue);
    return count;
}

static int bfs_next_step_toward_target(const GameState *state, int self_idx, Point start, Point target, Direction *out_dir) {
    int w = state->map.width;
    int h = state->map.height;
    int cap = w * h;
    if (cap <= 0 || cap > 4096) return -1;

    int *dist = (int *)malloc((size_t)cap * sizeof(int));
    Point *parent = (Point *)malloc((size_t)cap * sizeof(Point));
    Point *queue = (Point *)malloc((size_t)cap * sizeof(Point));
    if (!dist || !parent || !queue) {
        free(dist);
        free(parent);
        free(queue);
        return -1;
    }

    for (int i = 0; i < cap; i++) {
        dist[i] = -1;
        parent[i] = (Point){ -1, -1 };
    }

    int q_head = 0, q_tail = 0;
    dist[start.y * w + start.x] = 0;
    queue[q_tail++] = start;

    const Direction dirs[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };
    bool reached = false;

    while (q_head < q_tail) {
        Point cur = queue[q_head++];
        if (cur.x == target.x && cur.y == target.y) {
            reached = true;
            break;
        }
        int cur_d = dist[cur.y * w + cur.x];

        for (int i = 0; i < 4; i++) {
            int dx = 0, dy = 0;
            ai_dir_delta(dirs[i], &dx, &dy);
            int nx = cur.x + dx;
            int ny = cur.y + dy;
            if (!map_is_inside(&state->map, nx, ny)) continue;
            int n_idx = ny * w + nx;
            if (dist[n_idx] != -1) continue;
            if (!(nx == target.x && ny == target.y) && is_blocked_for_ai(state, self_idx, nx, ny)) continue;

            dist[n_idx] = cur_d + 1;
            parent[n_idx] = cur;
            queue[q_tail++] = (Point){ nx, ny };
        }
    }

    int result_dist = -1;
    if (reached) {
        Point step = target;
        while (!(parent[step.y * w + step.x].x == start.x &&
                 parent[step.y * w + step.x].y == start.y)) {
            Point p = parent[step.y * w + step.x];
            if (p.x < 0 || p.y < 0) break;
            step = p;
        }

        if (step.y < start.y) *out_dir = DIR_UP;
        else if (step.y > start.y) *out_dir = DIR_DOWN;
        else if (step.x < start.x) *out_dir = DIR_LEFT;
        else *out_dir = DIR_RIGHT;

        result_dist = dist[target.y * w + target.x];
    }

    free(dist);
    free(parent);
    free(queue);
    return result_dist;
}

static Direction choose_ai_direction(const GameState *state, int self_idx, const Snake *ai, int level) {
    Point head = ai->segments[0];
    const Direction dirs[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };

    Direction chosen = ai->dir;
    bool found_bfs = false;

    if (level >= 1 && state->map.has_food) {
        Direction bfs_dir = ai->dir;
        int d = bfs_next_step_toward_target(state, self_idx, head, state->map.food_pos, &bfs_dir);
        if (d > 0 && !ai_is_opposite(ai->dir, bfs_dir)) {
            chosen = bfs_dir;
            found_bfs = true;
        }
    }

    if (level >= 2 && state->booster.active) {
        Direction b_dir = ai->dir;
        int bd = bfs_next_step_toward_target(state, self_idx, head, state->booster.pos, &b_dir);
        if (bd > 0 && !ai_is_opposite(ai->dir, b_dir)) {
            if (!found_bfs || bd <= 5) {
                chosen = b_dir;
                found_bfs = true;
            }
        }
    }

    if (level == 1 && (rand() % 100) < 15) {
        Direction candidates[4];
        int cand_count = 0;
        for (int i = 0; i < 4; i++) {
            if (ai_is_opposite(ai->dir, dirs[i])) continue;
            int dx = 0, dy = 0;
            ai_dir_delta(dirs[i], &dx, &dy);
            if (!is_blocked_for_ai(state, self_idx, head.x + dx, head.y + dy)) {
                candidates[cand_count++] = dirs[i];
            }
        }
        if (cand_count > 0) {
            return candidates[rand() % cand_count];
        }
    }

    int chosen_dx = 0, chosen_dy = 0;
    ai_dir_delta(chosen, &chosen_dx, &chosen_dy);
    bool chosen_valid = !ai_is_opposite(ai->dir, chosen) &&
                        !is_blocked_for_ai(state, self_idx, head.x + chosen_dx, head.y + chosen_dy);

    int space_needed = (level >= 3) ? ai->length : 1;
    int chosen_space = chosen_valid ? flood_fill_count(state, self_idx, head.x + chosen_dx, head.y + chosen_dy, space_needed + 4) : 0;

    if (chosen_valid && (level < 3 || chosen_space >= space_needed)) {
        return chosen;
    }

    int best_space = -1;
    Direction best_dir = ai->dir;
    for (int i = 0; i < 4; i++) {
        if (ai_is_opposite(ai->dir, dirs[i])) continue;
        int dx = 0, dy = 0;
        ai_dir_delta(dirs[i], &dx, &dy);
        int nx = head.x + dx;
        int ny = head.y + dy;
        if (is_blocked_for_ai(state, self_idx, nx, ny)) continue;
        int space = flood_fill_count(state, self_idx, nx, ny, ai->length + 8);
        if (space > best_space) {
            best_space = space;
            best_dir = dirs[i];
        }
    }

    return best_dir;
}

static void eliminate_ai_snake(GameState *state, int idx) {
    Snake *ai = &state->ai_snakes[idx];
    ai->alive = false;
    ai->respawn_timer = 0.0f;

    int drops = ai->length / 2;
    if (drops > 3) drops = 3;
    for (int i = 0; i < drops; i++) {
        Point seg = ai->segments[1 + i * 2];
        if (map_is_inside(&state->map, seg.x, seg.y) &&
            state->map.grid[seg.y][seg.x] == CELL_EMPTY) {
            state->map.grid[seg.y][seg.x] = CELL_FOOD;
            if (!state->map.has_food) {
                state->map.food_pos = seg;
                state->map.has_food = true;
            }
        }
    }
}

void ai_snake_update(GameState *state, float dt) {
    if (!state || state->screen != SCREEN_PLAYING) return;

    LevelConfig cfg = snake_get_level_config(state->current_level);
    float interval = cfg.base_move_interval * 1.15f;
    if (interval < 0.05f) interval = 0.05f;

    for (int a = 0; a < state->active_ai_count; a++) {
        Snake *ai = &state->ai_snakes[a];
        if (!ai->alive) continue;

        ai->move_timer += dt;
        if (ai->move_timer < interval) continue;
        ai->move_timer -= interval;

        for (int i = 0; i < ai->length; i++) {
            ai->prev_segments[i] = ai->segments[i];
        }

        ai->dir = choose_ai_direction(state, a, ai, state->current_level);
        int dx = 0, dy = 0;
        ai_dir_delta(ai->dir, &dx, &dy);

        Point next_head = {
            ai->segments[0].x + dx,
            ai->segments[0].y + dy
        };

        if (!map_is_inside(&state->map, next_head.x, next_head.y) ||
            state->map.grid[next_head.y][next_head.x] == CELL_WALL ||
            state->map.grid[next_head.y][next_head.x] == CELL_OBSTACLE) {
            eliminate_ai_snake(state, a);
            continue;
        }

        bool self_hit = false;
        for (int i = 0; i < ai->length - 1; i++) {
            if (ai->segments[i].x == next_head.x && ai->segments[i].y == next_head.y) {
                self_hit = true;
                break;
            }
        }
        if (self_hit) {
            eliminate_ai_snake(state, a);
            continue;
        }

        bool hit_player = false;
        if (state->player.alive) {
            for (int i = 0; i < state->player.length; i++) {
                if (state->player.segments[i].x == next_head.x &&
                    state->player.segments[i].y == next_head.y) {
                    hit_player = true;
                    break;
                }
            }
        }
        if (hit_player) {
            eliminate_ai_snake(state, a);
            continue;
        }

        bool ate_food = (state->map.has_food &&
                         next_head.x == state->map.food_pos.x &&
                         next_head.y == state->map.food_pos.y);

        bool ate_booster = (state->booster.active &&
                            next_head.x == state->booster.pos.x &&
                            next_head.y == state->booster.pos.y);

        int new_len = ai->length + (ate_food ? 1 : 0);
        if (new_len > MAX_SNAKE_SEGMENTS) new_len = MAX_SNAKE_SEGMENTS;

        for (int i = new_len - 1; i > 0; i--) {
            ai->segments[i] = ai->segments[i - 1];
        }
        ai->segments[0] = next_head;
        ai->length = new_len;

        if (ate_food) {
            map_spawn_food(&state->map, NULL);
        }
        if (ate_booster) {
            booster_apply_random_effect(state, ai);
        }
    }
}
