> **Superseded (2026-07-05).** The canonical docs now live in [`docs/`](docs/):
> [TARGET.md](docs/TARGET.md), [STATUS.md](docs/STATUS.md),
> [ISSUES.md](docs/ISSUES.md), [GUIDELINES.md](docs/GUIDELINES.md). This file is
> kept only as historical detail.

# Project summary (for AI agents)

Read this first to get the whole picture without browsing the tree. It is **status + target
+ conventions only** — no history, no step-by-step (those live in `project_current_plan.md`).

## What this is

`fpsz` — a 2D prototype of an fps-z (Starsiege: Tribes-like jetpack shooter). The 2D drawer
is a scaffold to prove out movement, gunplay, and netcode feel before swapping in a real 3D
engine. Design write-ups (the source of truth for game design intent) live in `csvs/`.

## Stack & build

- **C++20**, **Bazel** (bzlmod, `MODULE.bazel`), **clang-21** pinned in `.bazelrc`
  (clang-22 has an open mp-units regression — do not unpin without checking it's fixed).
- **SDL3** (system-linked via `-lSDL3`, `third_party/sdl3`) + **Dear ImGui** (http_archive)
  using the `SDL_Renderer` 2D backend + the SDL3/SDLRenderer3 ImGui backends.
- **mp-units** (http_archive) — strong SI typing for physics.
- Build: `bazel build //...`; run the client via the `./play` symlink (must run from repo
  root — map paths are relative). Tests: `bazel test //...`.
- Lint/format run automatically via the pre-commit hook (`tools/hooks/pre-commit`). **Do
  not** manually run clang-format/clang-tidy after edits.

## Architecture

- **Two threads today:** the main thread runs the render loop + samples input (SDL
  polling); one physics thread runs a fixed **100 Hz** (10 ms) tick. They communicate only
  through `SnapshotBuffer<T>` (`src/fpsz/sync`), a mutex-guarded latest-wins single slot.
- **Determinism is the central invariant:** from an initial state + timestamped inputs the
  sim forward-computes to an identical result. Locally the game runs forward; a server is
  the ground truth that corrects it (filter-based netcode — see `csvs/unbound - netcode.csv`).
- **Fixed-point state:** authoritative positions/velocities are integer millimetres (mm,
  mm/s). Every timestamp is int64 ns from an affine tick origin (`TickPoint`).
- **Suit dispatch is compile-time:** `step<Suit>()` is templated on a concrete suit type
  (CRTP `PhysicsEntity`, no vtables). Runtime `SuitType` is bridged to the right monomorphic
  instantiation with small local switches at each call site (see the dispatch convention below).

## Module map (`src/fpsz/`)

- `core/` — `units.hpp` (mp-units aliases + boundary helpers), `types.hpp`, `vec3.hpp`.
- `physics/` — the deterministic sim: `movement`, `collision`, `projectile`, `explosion`,
  `suit`, `weapon`, `slot`, `volume`, `entity`, `physics_world`, `state`, `constants`.
- `input/` — `input_sampler` (SDL keyboard/mouse → `PlayerInputState`). Keybindings are
  currently **hardcoded scancodes** here and in `app/main.cpp`.
- `render/` — `renderer` (world/camera/2D draw), `hud` (ImGui HUD + menus). ImGui-in-canvas.
- `sync/` — `SnapshotBuffer`.
- `world/` — `map_data` (load/save `.fpsmap`), `gen_rolling_hills` (map generator binary).
- `app/main.cpp` — orchestration: window, physics thread, main loop, mode switching.
- `util/` — `stopwatch`.

## Conventions (enforced or expected)

- **Naming** (clang-tidy `readability-identifier-naming`, `.clang-tidy`): functions
  `camelBack`; classes/structs `CamelCase`; variables/params `snake_case`; global/constexpr
  constants `k_` + `snake_case`; private members `m_` + `snake_case` (rare — most state is
  public plain-struct fields).
- **mp-units:** always use a named `UnitNameRepType` alias (e.g. `MilliMeterF64`,
  `ExactLength`); never spell `mp_units::quantity<...>` inline at a use site. Add a new alias
  in `core/units.hpp` the first time a unit/rep combo is actually needed, not speculatively.
- **Runtime→compile-time dispatch:** prefer a small local `switch` per call site (mapping a
  runtime `SuitType`/`WeaponType`/`ProjectileKind` to the concrete typed call) over a shared
  bridge helper in the lower-level module. Duplicating the small switch across TUs is fine.
- **Render/physics boundary:** the render + camera layer is deliberately untyped (raw mm
  ints, raw ns). Cross the boundary only through the explicit helpers in `units.hpp`
  (`toMillimeters`, `toNanos`, `tickFromNanos`, `exactLengthFromMm`, …). Do not push
  mp-units types into render code.
- **Tuning constants** (balance numbers, windows, coefficients) are hand-edited in the IDE
  between sessions. When touching nearby code, check for stale test pins/comments that
  reference an old value; never silently revert a hand-edited constant.
- **Verification:** do not self-verify visual/gameplay changes by screenshotting or by
  launching the binary — ask the user to check. Unit tests (`*_test.cc`, gtest) are the
  automated safety net; add/adjust them with logic changes.

## Target (end state)

- **Client stays native and multithreaded.** A browser cannot launch a native process and
  its sandbox lacks real threads, native GPU access, and UDP — all of which the client needs
  (100 Hz physics thread now; a real 3D engine and UDP netcode later).
- **Config/menus move to a browser UI the binary serves itself** ("Option 2.2"): the native
  binary embeds a small local HTTP server, serves an HTML/JS config UI (keybindings,
  resolution, loadout, map select; later lobby/matchmaking), and the browser POSTs the
  chosen config back to that same process, which then opens its native game window.
  Entry point is the binary (it opens the browser), never a double-clicked HTML file.
- **In-game rendering stays "standalone like now"** — the world + in-game HUD keep rendering
  in the native window (ImGui-in-canvas); only pre-game configuration is browser-side.
- **Forward path:** real multiplayer. The native core does UDP filter-based netcode against
  a server; the browser handles menus/lobby/loadout. The same C++ core compiles for a
  dedicated server / native client. The config-UI seam generalizes into the lobby seam.
- **Portability:** ship a self-contained native binary (static-link everything except the
  GPU/windowing driver layer); assume 64-bit + a working GPU driver, nothing else.
