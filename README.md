# Neon Arena: Snake vs. AI

**Version:** 10.0 — Three-Mode Final Integration & Acceptance Release

A neon-styled Snake game written in pure **C11** with **Raylib 5.5**. Race BFS-driven AI snakes for energy orbs, collect randomized power-ups, and play across three distinct modes: **Classic**, **Endless**, and **Infinite World**.

- **Zero mutable global variables:** all runtime state lives in `GameState` (verified with `nm`).
- **Dynamic memory management:** `GameMap` (`CellType **` grid + `FoodItem *` list) and `InfiniteWorld` (hash table of dynamically allocated 16×16 `WorldChunk` nodes) use `malloc`/`calloc` and are cleanly freed on mode switches, restarts, and exit.

## Team

| Student ID | Contribution (parts worked on) |
| --- | --- |
| TODO-ID-1 | TODO e.g. Map system; Infinite World chunk manager (`world.c`); collision detection |
| TODO-ID-2 | TODO e.g. Booster & growth systems; icon rendering; README |
| TODO-ID-3 | TODO e.g. AI pathfinding (BFS / Flood Fill); Camera2D & audio; itch.io upload |

## Links

- **Playable game (itch.io):** TODO
- **10-minute code walkthrough video:** TODO
- **1-minute showcase video:** TODO
- **Presentation & live-change guide:** [`docs/PRESENTATION_GUIDE.md`](docs/PRESENTATION_GUIDE.md)

## Game Modes

1. **Classic (`MODE_CLASSIC`)** — Three escalating levels (target lengths 12 / 18 / 25, faster movement, 1.5% / 3% / 5% obstacles, 1–2 AI snakes). Includes randomized **Score Star** (`x2` score for 8 s) and **Freeze** (stops AI snakes for 3 s) special orbs.
2. **Endless (`MODE_ENDLESS`)** — Large obstacle-free arena (default 40×30, up to 80×50) against 1 AI snake. Dead snakes respawn after a cooldown (3 s player, 4 s AI); eliminated AI snakes drop high-value energy orbs. Ends when snakes cover the entire board.
3. **Infinite World (`MODE_INFINITE`)** — Unbounded signed-coordinate world (`+`, `0`, `-`) partitioned into **16×16 chunks** (`WORLD_CHUNK_SIZE = 16`).
   - Chunks dynamically generate in a 5×5 neighborhood around the player (`WORLD_ACTIVE_RADIUS = 2`) with deterministic seed-based obstacles (~3%), food orbs, and **Score Star** orbs.
   - Chunks beyond `WORLD_UNLOAD_RADIUS = 4` are recycled (`free()`) **only when no player snake segment occupies them**.
   - **Raylib `Camera2D`** smoothly tracks the player's snake head, with `GetScreenToWorld2D` mouse steering.
   - **AI support (v9.0+):** Existing `AiWorkspace` BFS and flood-fill pathfinding run inside a bounded 33×33 local window (`INFINITE_AI_WINDOW_RADIUS = 16`). Unloaded chunks are treated as impassable; eliminated AI snakes drop `FOOD_AI_DROP` orbs into the exact world chunk coordinates (including negative coordinates) and respawn near the player.

## Controls

- **Steer:** `W / A / S / D` or Arrow keys (smooth 360° steering; diagonals supported). Moving the mouse inside the window switches to pointer steering until a keyboard steering key is pressed. Hold **left mouse button** to trade body length for temporary speed boost.
- **Menu:** `UP / DOWN` or `LEFT / RIGHT` adjust map size (`SHIFT` for ±5), `TAB` switches width/height, **`M` cycles Classic / Endless / Infinite World**, `ENTER` / `SPACE` starts.
- **In-game:** `P` pauses/resumes; `Q` or `ESC` opens the quit/menu confirmation dialog (`Y`/`ENTER` quit, `M` main menu, `N`/`ESC` resume).
- **End screens:** `R` / `ENTER` restart, `N` next level (Classic Level Clear), `M` main menu, `Q` / `ESC` quit.

## Project Architecture

```text
include/
  game_types.h   Core constants, enums, Snake, GameMap, WorldChunk, InfiniteWorld, GameState
  map.h          Finite 2D grid (Classic / Endless) allocation and entity sync
  world.h        Infinite World 16x16 chunk hash table and signed-coordinate math
  snake.h        Movement (continuous 360° + steering), spawning, collision, drops, timers
  ai_snake.h     AI pathfinding (BFS) and safety flood-fill API
  booster.h      Power-ups (Speed Boost, Shrink, Extra Life) and special-orb effects
  growth.h       Energy orb values, spawning, and gradual tail growth
  icons.h        Vector shape primitives, colors, and names for all item icons
  render.h       Raylib audio, menu input, Camera2D helper, and frame rendering
src/
  main.c         Window lifecycle, high-score persistence, clean main loop & mode dispatch
  map.c          malloc/calloc 2D grid and dynamic food list
  world.c        Floor-div/mod signed coords, deterministic chunk gen, snake-safe recycling
  snake.c        Player/AI spawning, movement core, collision, AI drops, Infinite World hooks
  ai_snake.c     Shared AiWorkspace BFS + flood-fill (finite maps and local 33x33 world window)
  booster.c      Booster spawning (finite + Infinite), expiry, collection, score multipliers
  growth.c       Energy orb system (+1 / +2 / +4 / +5)
  icons.c        Procedural vector icon definitions
  render.c       Two-sided fill_triangle Catmull-Rom neon ribbon snake, icons, HUD, Camera2D
tests/
  rules_test.c        Headless rules tests (Classic & Endless)
  world_test.c        Headless Infinite World & AI-in-Infinite-World tests
  integration_test.c  Headless 3-mode lifecycle & 3,000-frame stress test
tools/
  gen_assets.py       Synthesizes assets/*.wav (optional; files are pre-generated)
docs/
  power-ups.png           Preview of procedural item icons
  PRESENTATION_GUIDE.md   10-minute code walkthrough & 1-minute showcase video guide
```

## How to Build and Run

- **Language:** C11
- **Library:** [Raylib 5.5](https://github.com/raysan5/raylib/releases/tag/5.5)
- **Compiler:** `gcc` (MinGW-w64 on Windows)

**Windows (MinGW-w64):** Place `raylib-5.5_win64_mingw-w64` in `libs/raylib-5.5_win64_mingw-w64/`, then run `run.bat` or:

```bash
mingw32-make clean
mingw32-make
neon_snake.exe
```

**Linux / macOS:**

```bash
make clean && make
./neon_snake
```

**Headless tests (require `gcc` + `raylib.h`):**

```bash
make test-world        # Infinite World chunks, signed coords, recycling, and AI
make test-integration  # 3-mode init/switch/restart + 3,000-frame stress test
make test              # runs world_test, integration_test, and rules_test
```

## Release Highlights (v7.0 → v10.0)

- **v10.0:** Three-mode integration test suite (`tests/integration_test.c`, 3,000-frame stress test), updated `Makefile`, finalized English `README.md`, and course presentation guide (`docs/PRESENTATION_GUIDE.md`).
- **v9.0:** Enabled existing BFS/flood-fill AI in **Infinite World** using a local 33×33 world window (`AiWorkspace.origin_x/y`), unloaded-chunk avoidance, exact negative-coordinate `FOOD_AI_DROP` drops, `INT_MIN` replan sentinel fix, and AI-body avoidance when spawning Infinite World boosters.
- **v8.0:** Added **Infinite World** (`world.c`/`world.h`, 16×16 chunks, signed coords, `Camera2D`), fixed v7.0's back-face culled snake ribbon (`fill_triangle()`), enabled Infinite World boosters/Score Stars, and cleaned up unused-function warnings.
- **v7.0:** Continuous Catmull-Rom ribbon-mesh snake rendering.

## Use of Generative AI

TODO (team must confirm and rewrite in its own words before submission). Draft disclosure:
- **Claude (Anthropic)** was used in earlier versions (up to v7.0) to assist with AI workspace optimization, booster redesign, procedural icons, growth system, `render.c`, `Makefile`, `tools/gen_assets.py`, and `tests/rules_test.c`.
- **Gemini (Google)** was used in v8.0–v10.0 to design and implement the Infinite World chunk system (`world.c`/`world.h`), Raylib `Camera2D` integration, the snake ribbon winding fix (`fill_triangle`), AI local-window pathfinding support in `ai_snake.c`, headless tests (`tests/world_test.c`, `tests/integration_test.c`), `README.md`, and `docs/PRESENTATION_GUIDE.md`.
- Every module was audited for zero global variables, compiled with `-std=c11 -O2 -Wall -Wextra -Werror`, and tested headlessly under AddressSanitizer/UBSan (`world_test.c`, `integration_test.c`). Team members should review every file and verify GUI/audio behavior locally before recording the walkthrough video.
