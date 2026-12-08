#ifndef GAME_TYPES_H
#define GAME_TYPES_H

#include <stdbool.h>
#include <stddef.h>

/* ---- Tunable gameplay constants (edit these for the live-change demo) ---- */
#define MIN_MAP_SIZE           5
#define MAX_MAP_SIZE           50     /* classic mode: width and height up to 50 */
#define DEFAULT_MAP_WIDTH      20
#define DEFAULT_MAP_HEIGHT     15
#define ENDLESS_MAX_WIDTH      80     /* endless mode: a bigger arena is allowed */
#define ENDLESS_MAX_HEIGHT     50
#define ENDLESS_DEFAULT_WIDTH  40
#define ENDLESS_DEFAULT_HEIGHT 30
#define MAX_SNAKE_SEGMENTS     1024
#define MAX_AI_SNAKES          2
#define MAX_LEVELS             3
#define MAX_LIVES              3
#define INITIAL_LIVES          1
#define SCORE_PER_FOOD         10
#define SPEED_BOOST_DURATION   5.0f   /* seconds */
#define SPEED_BOOST_FACTOR     0.65f  /* step-interval multiplier while boosted (<1 = faster) */
#define SPEED_SCORE_MULTIPLIER 1.5f
#define SIZE_REDUCE_AMOUNT     3      /* segments removed by a Size Reducer */
#define MIN_SNAKE_LENGTH       2
#define INVINCIBLE_DURATION    2.0f   /* seconds of safety after losing a life */
#define AI_INTERVAL_SCALE      1.15f  /* AI is slightly slower than the player */
#define AI_RESPAWN_COOLDOWN    4.0f
#define AI_DEATH_FADE_TIME     0.45f  /* a dead AI fades out instead of vanishing */
#define MIN_STEP_INTERVAL      0.03f
#define BOOSTER_SPAWN_INTERVAL 6.0f

/* ---- Special food (classic mode only). Chances are per food spawn, in percent;
 *      the remaining chance (80%) is a normal food, so each special food is rarer. */
#define SPECIAL_SPEED_CHANCE   12     /* gold food: speed boost                    */
#define SPECIAL_LIFE_CHANCE     8     /* red food:  +1 life                        */
#define SPECIAL_SPEED_DURATION 2.0f   /* seconds of speed from a gold food         */

/* ---- Endless mode ---- */
#define ENDLESS_LEVEL          2      /* speed / AI skill used by endless mode     */
#define ENDLESS_PLAYER_RESPAWN 3.0f   /* seconds before the player comes back      */
#define MIN_CELLS_FOR_TWO_AI   60     /* smaller boards only get one AI snake      */

typedef enum { DIR_UP = 0, DIR_DOWN, DIR_LEFT, DIR_RIGHT } Direction;

typedef enum {
    CELL_EMPTY = 0, CELL_WALL, CELL_OBSTACLE, CELL_FOOD, CELL_BOOSTER,
    CELL_PLAYER_HEAD, CELL_PLAYER_BODY, CELL_AI_HEAD, CELL_AI_BODY
} CellType;

typedef enum {
    BOOSTER_NONE = 0, BOOSTER_SPEED, BOOSTER_SIZE_REDUCE, BOOSTER_EXTRA_LIFE
} BoosterType;

typedef enum {
    SCREEN_MENU = 0, SCREEN_PLAYING, SCREEN_PAUSED,
    SCREEN_LEVEL_CLEAR, SCREEN_GAME_OVER, SCREEN_VICTORY,
    SCREEN_CONFIRM_QUIT          /* "leave the game?" dialog, game is frozen */
} GameScreenState;

typedef enum { MODE_CLASSIC = 0, MODE_ENDLESS } GameMode;

typedef enum { FOOD_NORMAL = 0, FOOD_SPEED, FOOD_LIFE } FoodType;

typedef struct { int x; int y; } Point;

/* Continuous world-space coordinates; independent of grid cells. */
typedef struct {
    float x;
    float y;
} Vec2f;

typedef struct {
    Point pos;
    FoodType type;
} FoodItem;

/*
 * One snake (player or AI).
 * `progress` is the snake's OWN animation phase (0..1) between its previous
 * logical cell and its current one. Every snake owns its progress, because
 * every snake moves on its own clock. Sharing one value between snakes was
 * what made the AI look like it was stuttering.
 */
typedef struct {
    Point segments[MAX_SNAKE_SEGMENTS];       /* logical cells, [0] = head */
    Point prev_segments[MAX_SNAKE_SEGMENTS];  /* legacy compatibility only */

    /* Continuous movement state: position[0] is the head. */
    Vec2f position[MAX_SNAKE_SEGMENTS];
    Vec2f previous_position[MAX_SNAKE_SEGMENTS];
    float heading;
    float target_heading;
    float move_speed;
    bool continuous_initialized;
    int   length;
    Direction dir;                            /* direction of the last step */
    Direction next_dir;                       /* direction requested for the next step */
    bool  alive;
    int   lives;
    float invincible_timer;
    float speed_timer;                        /* >0 while a Speed Booster is active */
    float progress;                           /* 0..1 phase towards the next step */
    float respawn_timer;                      /* AI: time since death */
} Snake;

typedef struct {
    bool  active;            /* a booster is lying on the map */
    Point pos;
    BoosterType spawned_type;/* decided with rand() when it spawns */
    float spawn_timer;
} BoosterManager;

typedef struct {
    int width, height;
    CellType **grid;         /* grid[y][x], allocated with malloc/calloc */
    FoodItem *foods;         /* every food on the map, malloc'd (capacity = width * height) */
    int food_count, food_cap;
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
    GameMode mode;
    int setup_w[2], setup_h[2];   /* menu map size remembered per mode (index = GameMode) */
    int current_level;
    int score, high_score, foods_eaten;
    GameMap map;
    Snake player;
    Snake ai_snakes[MAX_AI_SNAKES];
    int active_ai_count;
    BoosterManager booster;
} GameState;

#endif /* GAME_TYPES_H */
