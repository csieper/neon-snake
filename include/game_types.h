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
#define MIN_SNAKE_LENGTH       2

/* ---- Power-ups (the three required boosters; the type is rolled with rand()) ---- */
#define SPEED_BOOST_DURATION   5.0f   /* Speed Boost: seconds                               */
#define SPEED_BOOST_FACTOR     0.65f  /* step-interval multiplier while boosted (<1 = faster) */
#define SPEED_SCORE_MULTIPLIER 1.5f   /* Speed Boost: risk / reward, score x1.5             */
#define SIZE_REDUCE_AMOUNT     3      /* Shrink: segments cut off (they drop as small orbs) */
#define SHRINK_MIN_LENGTH      4      /* Shrink never cuts the snake shorter than this      */
#define SHRINK_MIN_USEFUL      7      /* ... and is not offered to a player shorter than this */
#define BOOSTER_WEIGHT_SPEED   40     /* chance in % to roll Speed Boost                    */
#define BOOSTER_WEIGHT_SHRINK  35     /* ... Shrink; Extra Life gets the remaining 25%      */
#define BOOSTER_LIFETIME       12.0f  /* an uncollected power-up disappears after this long */
#define INVINCIBLE_DURATION    2.0f   /* seconds of safety after losing a life */
#define AI_INTERVAL_SCALE      1.15f  /* AI is slightly slower than the player */
#define AI_RESPAWN_COOLDOWN    4.0f
#define AI_DEATH_FADE_TIME     0.45f  /* a dead AI fades out instead of vanishing */
#define MIN_STEP_INTERVAL      0.03f
#define BOOSTER_SPAWN_INTERVAL 6.0f

/* ---- Special food (classic mode only). Chances are per food spawn, in percent;
 *      the remaining chance (80%) is a normal food, so each special food is rarer. */
#define SPECIAL_STAR_CHANCE    10     /* Score Star orb: score x2 for a while      */
#define SPECIAL_FREEZE_CHANCE  10     /* Freeze orb: AI snakes stop for a while    */
#define SCORE_BOOST_DURATION   8.0f   /* seconds of Score Star                     */
#define SCORE_BOOST_MULTIPLIER 2.0f
#define FREEZE_DURATION        3.0f   /* seconds the AI snakes stay frozen         */

/* ---- Growth system: three sizes of energy orb ---- */
#define ORB_VALUE_SMALL        1      /* segments gained from a small orb          */
#define ORB_VALUE_MEDIUM       3      /* ... from a medium orb                     */
#define ORB_VALUE_LARGE        5      /* ... from a large orb                      */
#define ORB_CHANCE_MEDIUM      30     /* percent per spawn; small is the remaining 60% */
#define ORB_CHANCE_LARGE       10     /* percent per spawn (rarest, biggest reward) */
#define ORB_MIN_ON_FIELD       3      /* always at least this many orbs on the map */
#define ORB_MAX_ON_FIELD       12     /* ... and never refill beyond this many     */
#define ORB_CELLS_PER_ORB      60     /* about one orb per this many free cells    */
#define GROWTH_STEP_INTERVAL   0.08f  /* seconds between two new tail segments     */

/* ---- Continuous movement ---- */
#define SEGMENT_SPACING        0.72f  /* distance between body segments (cells)    */
#define PLAYER_TURN_RADIUS     1.0f   /* cells: the player's turning circle stays the same at any speed
                                         (turn rate = speed / radius; a fixed rate made a boosted snake
                                         swing 4.5 cells wide on level 3) */
#define AI_TURN_RADIUS         0.35f  /* cells: AI turns this tightly at any speed (turn rate = speed / radius) */
#define SELF_HIT_FIRST_SEGMENT 4      /* the first segments behind the head can't be "hit": when
                                         turning, they swing right past the head by design */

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

/* Orb effect: normal orbs only feed the snake. The two special orbs add an effect of their own;
 * speed and extra life are NOT repeated here, they are the job of the power-ups. */
typedef enum { FOOD_NORMAL = 0, FOOD_STAR, FOOD_FREEZE, FOOD_AI_DROP } FoodType;

/* Growth orb size: how many segments the snake gains when it eats the orb. */
typedef enum { ORB_SMALL = 0, ORB_MEDIUM, ORB_LARGE } OrbSize;

typedef struct { int x; int y; } Point;

/* Continuous world-space coordinates; independent of grid cells. */
typedef struct {
    float x;
    float y;
} Vec2f;

typedef struct {
    Point pos;
    FoodType type;           /* normal / speed / life special effect              */
    OrbSize size;            /* how much growth it gives (and how it looks)       */
} FoodItem;

/*
 * One snake (player or AI). Every snake owns all of its movement state, so the
 * player and each AI move independently of one another.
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
    float speed_timer;                        /* >0 while a Speed Boost is active */
    float score_timer;                        /* >0 while a Score Star is active  */
    float progress;                           /* 0..1 phase towards the next step */
    float respawn_timer;                      /* AI: time since death */

    int   grow_pending;                       /* segments still to be added (growth system) */
    float grow_timer;                         /* time since the last segment was added      */
    bool  mouse_steer;                        /* player: steering with the mouse right now  */
    Point ai_decision_cell;                   /* AI: cell where it last chose a direction   */
    Point ai_target_cell;                     /* AI: cell centre it is steering towards     */
} Snake;

typedef struct {
    bool  active;            /* a booster is lying on the map */
    Point pos;
    BoosterType spawned_type;/* decided with rand() when it spawns */
    float spawn_timer;
    float life_timer;        /* time left before an uncollected power-up disappears */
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
    float ai_freeze_timer;   /* >0: the AI snakes are frozen (Freeze orb eaten by the player) */
    BoosterManager booster;
} GameState;

#endif /* GAME_TYPES_H */
