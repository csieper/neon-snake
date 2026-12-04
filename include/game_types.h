#ifndef GAME_TYPES_H
#define GAME_TYPES_H

#include <stdbool.h>
#include <stddef.h>

#define MIN_MAP_SIZE           5
#define DEFAULT_MAP_WIDTH      20
#define DEFAULT_MAP_HEIGHT     15
#define MAX_SNAKE_SEGMENTS     1024
#define MAX_LEVELS             3
#define MAX_LIVES              3
#define INITIAL_LIVES          1

#define SCORE_PER_FOOD         10
#define SPEED_BOOST_DURATION   5.0f
#define SPEED_BOOST_FACTOR     0.65f
#define SPEED_SCORE_MULTIPLIER 1.5f
#define SIZE_REDUCE_AMOUNT     3
#define MIN_SNAKE_LENGTH       2
#define INVINCIBLE_DURATION    2.0f

#define AI_RESPAWN_COOLDOWN    4.0f
#define BOOSTER_SPAWN_INTERVAL 6.0f

typedef enum {
    DIR_UP = 0,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Direction;

typedef enum {
    CELL_EMPTY = 0,
    CELL_WALL,
    CELL_OBSTACLE,
    CELL_FOOD,
    CELL_BOOSTER,
    CELL_PLAYER_HEAD,
    CELL_PLAYER_BODY,
    CELL_AI_HEAD,
    CELL_AI_BODY
} CellType;

typedef enum {
    BOOSTER_NONE = 0,
    BOOSTER_SPEED,
    BOOSTER_SIZE_REDUCE,
    BOOSTER_EXTRA_LIFE
} BoosterType;

typedef enum {
    SCREEN_MENU = 0,
    SCREEN_PLAYING,
    SCREEN_PAUSED,
    SCREEN_LEVEL_CLEAR,
    SCREEN_GAME_OVER,
    SCREEN_VICTORY
} GameScreenState;

typedef struct {
    int x;
    int y;
} Point;

typedef struct {
    Point segments[MAX_SNAKE_SEGMENTS];
    Point prev_segments[MAX_SNAKE_SEGMENTS];
    int length;
    Direction dir;
    Direction next_dir;
    bool alive;
    int lives;
    float invincible_timer;
    float move_timer;
    float respawn_timer;
} Snake;

typedef struct {
    bool active;
    Point pos;
    BoosterType spawned_type;
    float spawn_timer;
    float speed_boost_timer;
    float score_multiplier;
} BoosterManager;

typedef struct {
    int width;
    int height;
    CellType **grid;
    Point food_pos;
    bool has_food;
} GameMap;

typedef struct {
    int level;
    int target_length;
    float base_move_interval;
    float obstacle_ratio;
    int ai_count;
} LevelConfig;

typedef struct {
    GameScreenState screen;
    int current_level;
    int score;
    int high_score;
    int foods_eaten;
    float move_progress;

    GameMap map;
    Snake player;
    Snake ai_snakes[2];
    int active_ai_count;
    BoosterManager booster;
} GameState;

#endif /* GAME_TYPES_H */
