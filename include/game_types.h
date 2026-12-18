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
#define MAX_AI_SNAKES          10
#define MAX_LEVELS             3
#define MAX_LIVES              3
#define INITIAL_LIVES          1
#define SCORE_PER_FOOD         10
#define MIN_SNAKE_LENGTH       2

/* ---- Infinite World mode (v8.0: 16x16 chunk-based world) ---- */
#define WORLD_CHUNK_SIZE            16     /* cells per chunk edge (16x16) */
#define WORLD_ACTIVE_RADIUS         2      /* generate chunks within Chebyshev radius (5x5=25) */
#define WORLD_UNLOAD_RADIUS         4      /* recycle unoccupied chunks strictly beyond this radius */
#define WORLD_HASH_BUCKETS          128    /* hash table bucket count for loaded chunks */
#define WORLD_SPAWN_SAFE_RADIUS     4      /* obstacle-free Manhattan radius around world origin (0,0) */
#define WORLD_CHUNK_OBSTACLE_RATIO  0.03f  /* ~3% obstacle density per chunk */
#define WORLD_CHUNK_FOOD_MIN        2      /* minimum food orbs spawned per new chunk */
#define WORLD_CHUNK_FOOD_MAX        4      /* maximum food orbs spawned per new chunk */
#define WORLD_CHUNK_FOOD_CAP        64     /* food array capacity per chunk (headroom for drops) */
#define INFINITE_DEFAULT_LEVEL      2      /* speed tier used by Infinite World */
#define INFINITE_AI_COUNT          10      /* AI snakes active in Infinite World (v9.0) */
#define INFINITE_AI_WINDOW_RADIUS   16     /* local BFS/flood-fill half-size (33x33 window) */
#define INFINITE_AI_SPAWN_DIST      8      /* preferred cell offset from player when spawning AI */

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

/* ---- Energy orb system ---- */
#define ORB_VALUE_SMALL           1
#define ORB_VALUE_MEDIUM          2
#define ORB_VALUE_LEVEL4          4
#define ORB_VALUE_LARGE           5
#define ORB_CHANCE_MEDIUM        30
#define AI_DROP_LEVEL4_CHANCE    20
#define ORB_COLOR_VARIANTS        7
#define GROWTH_ENERGY_PER_SEGMENT 5
#define ORB_MIN_ON_FIELD          3
#define ORB_MAX_ON_FIELD         12
#define ORB_CELLS_PER_ORB        60
#define GROWTH_STEP_INTERVAL    0.08f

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

typedef enum { MODE_CLASSIC = 0, MODE_ENDLESS, MODE_INFINITE } GameMode;

/* Orb effect: normal orbs only feed the snake. The two special orbs add an effect of their own;
 * speed and extra life are NOT repeated here, they are the job of the power-ups. */
typedef enum { FOOD_NORMAL = 0, FOOD_STAR, FOOD_FREEZE, FOOD_AI_DROP } FoodType;

/* Energy levels represented by orb size: 1, 2, 4 and 5. */
typedef enum { ORB_SMALL = 0, ORB_MEDIUM, ORB_LEVEL4, ORB_LARGE } OrbSize;

typedef struct { int x; int y; } Point;

/* Continuous world-space coordinates; independent of grid cells. */
typedef struct {
    float x;
    float y;
} Vec2f;

typedef struct {
    Point pos;
    FoodType type;           /* normal / speed / life special effect              */
    OrbSize size;            /* energy value and visual size                     */
    unsigned char color_index;/* randomized palette entry (0..6)                 */
} FoodItem;

/*
 * One 16x16 chunk of the Infinite World (allocated dynamically with malloc/calloc).
 * Coordinates (cx, cy) are signed and support negative, zero, and positive values.
 */
typedef struct WorldChunk {
    int cx;
    int cy;
    CellType cells[WORLD_CHUNK_SIZE][WORLD_CHUNK_SIZE]; /* [local_y][local_x]: static terrain */
    FoodItem *foods;                                    /* malloc'd food list (world coordinates) */
    int food_count;
    int food_cap;
    struct WorldChunk *next;                            /* hash bucket chain */
} WorldChunk;

/*
 * Dynamic chunk-based world manager (zero global variables).
 * Stored inside GameState and freed cleanly on session restart or exit.
 */
typedef struct {
    WorldChunk *buckets[WORLD_HASH_BUCKETS];
    int chunk_count;
    unsigned int seed;
    int active_radius;
    int unload_radius;
    int total_chunks_generated;
    int total_chunks_unloaded;
} InfiniteWorld;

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
    int minimum_length;                 /* minimum allowed length for manual boost */
    float manual_boost_timer;           /* accumulates hold duration for manual boost */
    bool manual_boost;                  /* true while manual mouse-hold boost is active */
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

    int   growth_energy;                      /* retained energy, 0..4                     */
    int   grow_pending;                       /* segments still to be added                */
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
    int setup_w[3], setup_h[3];   /* menu map size remembered per mode (index = GameMode) */
    int current_level;
    int score, high_score, foods_eaten;
    GameMap map;
    InfiniteWorld world;          /* used when mode == MODE_INFINITE */
    Vec2f camera_target;          /* world-space cell position tracked by Camera2D */
    Snake player;
    Snake ai_snakes[MAX_AI_SNAKES];
    int active_ai_count;
    float ai_freeze_timer;   /* >0: the AI snakes are frozen (Freeze orb eaten by the player) */
    BoosterManager booster;
} GameState;

#endif /* GAME_TYPES_H */
