# unbound via ai

This is toy project to test capabilities of AI models in helping me with designing a game.

* game shall be platform independent (utilizing the newest SDL (https://github.com/libsdl-org/SDL) as basis)
* it will become an fps-z (starsiege-tribes-like), i.e., a jetpack shooter
* we will start with simple 2d to set up the framework
* basic thread structure as follows
  * main thread (orchestration): render loop + input polling (SDL) live here today
  * physics thread (100Hz physics simulation, independent from rendering or input)
  * (a dedicated input thread and a separate render thread are still on the roadmap; for now input is sampled and rendering is driven from the main thread)
* important design decisions
  * game shall be deterministically re-computable, i.e.: from inputs and any given game state, we can forward simulate and get the same end result.
    Every state/input has timestamp (ns since map/round start).
    Locally, the game is played forward, but the states can be corrected by updated from the server (ground truth).
  * input and physics have top priority, independent from rendering (this allows portability to any render engine).
    For now, we use SDL for everything, but that might change.
  * game state is saved in fixed-point (millimeter x,y,z, millimeter/s vx,vy, vz per player etc.) and internally is also always rounded to this every n milliseconds (n is a parameter that is initially 10)
* there is a comprehensive write up of the core concept and more ideas in `csvs/` for more context
* game shall be implemented in C++20, main compiler clang, build system bazel

## Status & direction (learned since the above was written)

* The 2D prototype is playable natively: SDL3 + Dear ImGui (via the `SDL_Renderer` 2D
  backend), a single native window at 100 Hz physics on its own thread. Suits
  (light/medium/heavy) and weapons (melee, chaingun, disc launcher, grenade launcher,
  mortar) exist; maps load from `maps/`. Build with bazel, run via the `./play` symlink.
* Physics state is strongly typed via the **mp-units** library (SI quantities, fixed-point
  millimetres) — see `src/fpsz/core/units.hpp`. The render/camera glue stays untyped by
  design and crosses the boundary through explicit helpers.
* Compiler is pinned to **clang-21** (clang-22 has an open mp-units regression) — see `.bazelrc`.
* **Deployment direction:** the game client stays a **native, multithreaded binary**
  (needed for real threads, a real 3D engine later, and real UDP netcode — none of which a
  browser sandbox provides). Configuration/menus (keybindings, resolution, loadout, map
  select; later lobby/matchmaking) move to a **browser UI that the binary itself serves**
  over a local HTTP server it embeds. A web page cannot launch a native process, so the
  relationship is inverted: run the binary → it opens a browser UI → "Start" hands the
  chosen config to the same process → it opens its native game window.
* For agents/contributors: read `project_summary.md` (status + target + conventions) and
  `project_current_plan.md` (concrete steps) before picking up a task.