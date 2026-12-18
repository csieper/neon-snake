# Presentation & Showcase Guide (Neon Arena v10.0)

This guide maps directly to the two videos required by the 115-1 NCKU Program Design (I) Final Project specification.

## 1. 10-Minute Code Walkthrough Video Outline

| Time | Section | Files to Show | Key Talking Points |
| --- | --- | --- | --- |
| 0:00–1:00 | Overview & 3 Modes | `README.md`, `main.c` | Explain Classic, Endless, and Infinite World; highlight **zero mutable globals** (`GameState` passed by pointer) and clean `main()` loop dispatch. |
| 1:00–3:00 | Map System (Basic + Infinite) | `map.c`, `world.c`, `game_types.h` | Show `malloc`/`calloc` 2D grid (`CellType **`) in `map.c`, then explain signed coordinates (`world_floor_div`/`world_floor_mod`), 16×16 `WorldChunk` hash table, deterministic generation, and snake-body-safe chunk recycling. |
| 3:00–4:30 | Booster & Growth System | `booster.c`, `growth.c`, `icons.c` | Show `rand()` weighted roll (40% Speed, 35% Shrink, 25% Extra Life), expiry timer, Shrink dropping orbs into finite maps or chunks, and energy orb growth (+1/+2/+4/+5). |
| 4:30–6:30 | AI & Continuous Movement | `ai_snake.c`, `snake.c` | Explain `AiWorkspace` BFS + flood fill, how v9.0 added `(origin_x, origin_y)` for a 33×33 local window in Infinite World, unloaded-chunk blocking, and `FOOD_AI_DROP` coordinates. |
| 6:30–8:00 | Rendering & Camera2D | `render.c` | Explain Raylib `Camera2D` tracking `state->camera_target`, `GetScreenToWorld2D` mouse steering, Catmull-Rom ribbon snake mesh, and the `fill_triangle()` winding fix. |
| 8:00–9:30 | **Live Change Demo** | `include/game_types.h` | Make one quick change below, recompile, and run live to show the effect! |
| 9:30–10:00 | Testing & Wrap-Up | `tests/world_test.c`, `tests/integration_test.c` | Briefly show `make test-world` / `make test-integration` passing. |

### Recommended Live-Change Ideas (pick 1)

All tunable values sit at the top of `include/game_types.h`:

1. **Speed Boost multiplier & duration:** Change `SPEED_BOOST_FACTOR` from `0.65f` to `0.35f` (or `SPEED_BOOST_DURATION` from `5.0f` to `10.0f`), recompile, collect a lightning bolt, and show the visibly faster snake.
2. **Infinite World chunk density:** Change `WORLD_CHUNK_OBSTACLE_RATIO` from `0.03f` to `0.08f` (or `WORLD_ACTIVE_RADIUS` from `2` to `3`), recompile, enter Infinite World, and point out the denser obstacles or larger loaded chunk count in the HUD.
3. **Growth rate:** Change `GROWTH_ENERGY_PER_SEGMENT` from `5` to `1`, recompile, eat one orb, and show instant segment growth.

## 2. 1-Minute Gameplay Showcase Storyboard

| Time | Shot | What to Capture |
| --- | --- | --- |
| 0:00–0:08 | Title / Menu | Cycle `M` through **Classic**, **Endless**, and **Infinite World** so the viewer immediately sees all three modes and procedural icons. |
| 0:08–0:22 | Classic Mode | Fast clip of steering smoothly around obstacles, grabbing a **Speed Boost** or **Score Star**, and watching an AI snake freeze (**Freeze** orb). |
| 0:22–0:35 | Endless Mode | Show open arena action, eliminating the AI snake, and collecting the dropped high-value energy orbs. |
| 0:35–0:54 | Infinite World | Cross from chunk `(0,0)` into negative coordinates `(-1,0)` / `(-1,-1)` — highlight `Camera2D` tracking, chunk border labels, HUD `Pos`/`Chunk`/`Loaded` readout, and the AI snake hunting alongside you. |
| 0:54–1:00 | Outro Card | Game title, team IDs, and GitHub / itch.io link. |
