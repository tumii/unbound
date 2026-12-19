# PLAN-suit-mesh-background: build the suit skins on worker threads after start-up (FB-11)

Status: ready
Pair: normal
Backlog source: none. The developer, planning session of 26-12-19: "the faster startup; I guess that one will help startup times in general, if the skins are build after the player is loaded in (first they are on M screen etc. anyway, and if the skins appear on the models within the first few seconds, that is acceptable to me". Runway `docs/plans/PLAN-RUNWAY-female.md`, "Open decisions" (Start-up, FB-7).
Concept sources: none (presentation and start-up only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Branch: `feature/female`. It shares no file with FB-10 (`PLAN-right-arm-bust.md`).

## Goal

Today the game window stays black for about 25 s at start-up while the 3D renderer builds every suit's faction skins. After this plan:
- the loading box shows at once;
- the expensive skins build on worker threads while the map loads and the player sits on the spawn screen;
- until they are ready, every `mesh` suit is drawn as the mannequin (`suit_model = body`);
- the skins then replace it in one frame, about 8 s after start on a 16-core machine.

The scene viewer, the offscreen renderer and capture runs keep today's blocking build, so screenshots and recordings never show the mannequin stand-in.

## Scope

- In:
  - move `SuitMeshUpload` and `buildSuitMeshUpload` out of `renderer3d_impl.cpp` into a new leaf `render/suit_mesh_upload.hpp`;
  - a start upload holding only the cheap meshes;
  - a `SuitMeshBuilder` that builds the full upload on worker threads;
  - `effectiveSuitModel`;
  - a background-building 3D factory;
  - the swap at the top of `drawFrame`;
  - `main.cpp` using the factory for interactive runs.
- Out:
  - making any single mesh build faster (male heavy DEEP alone takes 7.3 s);
  - a process-wide cache that would spare a 2D↔3D swap (X/Z) the rebuild;
  - cancelling an item in flight;
  - any change to the meshes themselves.

## Current state

- `src/unbound/render/renderer3d_impl.cpp`:
  - `:210-219` `struct SuitMeshUpload { meshes; tables; female_tables; flag_mesh; }`, in an anonymous namespace.
  - `:221-387` `buildSuitMeshUpload(render::MeshQuality)`, with its order documented in its Doxygen:
    1. per suit, the male faction builds (`buildSuitMeshes(suit, style, quality)`, optics, the CORE beard warm-up), then the hands, arms, male mannequins, clearance tables and pod;
    2. per suit and faction, the female builds (`buildSuitMeshes(suit, k_female, style, quality, SuitPackBuild::k_skipped)`) and the female mannequins;
    3. the flags.
  - `:401-420`: the `Renderer3d` constructor calls it synchronously and passes `suit_meshes.meshes` to `m_entity.emplace(...)` (`EntityRenderer`, `render/entity_renderer.hpp:139`, which uploads its meshes at construction).
  - `:587` `drawFrame(FrameScene const& s, ...)`: reads `s.suit_model` 35 times. No other render file reads `FrameScene::suit_model`; `grep` finds none.
  - `:2974-2986`: `create3dRenderer` with and without a map; both are declared in `render/renderer_api.hpp:791-804` (target `//src/unbound/render:api`).
- `entity_effects.hpp:119-154` `SuitMeshTable`. Every read of `base_mesh`, `armor_mesh`, `shell_mesh` and `optics_mesh` sits behind `model == SuitModel::k_mesh`: `entity_effects.cpp:2402-2403`, `2481`, `2514-2526` (debris) and `suitMeshDraws`. With `k_body` the renderer reads only `mannequin_mesh`, `hand_mesh`, `arm`, `pod_mesh`, `clearance` and the flag meshes.
- `src/unbound/app/main.cpp:960-988`: `make_renderer` and `make_mapless_renderer` call `create3dRenderer`. `:991` builds the map-less renderer before the staged map load (`:1005-1050`), so the whole suit build happens before the first loading frame. `:755` `capture_mode` (a `--capture` run). The other callers are `app/offscreen_renderer.cpp:51` and the scene viewer.
- Probe `startup-1` (`probes/startup-1/`, BASE 3a50d42a0; `-c opt`, quality high, 16 cores, load 4–8) passed both sanity lines and needed no fixes:
  - **Sequential:** 25.5 s.
    - male faction suits 22.0 s; the slowest are heavy DEEP 7.25 s, heavy MERC 4.89 s and light MERC 4.11 s;
    - female faction suits 3.31 s;
    - mannequins 0.16 s;
    - arms 0.002 s;
    - flags 0.0004 s.
  - **All 30 items on parallel threads:** 7.85 s wall, and every mesh byte-identical to the sequential build (FNV over vertices and indices, 0 mismatches).
  - **One thread per suit:** 17.3 s.
- Probe `startup-2` (`probes/startup-2/`, BASE d21f75269; `-c opt`, quality high, two runs, load about 5) timed the start upload's parts, with no fixes and both sanity lines passing (mannequins 165 ms, arms under 1 ms):

  | Part | Time | Note |
  |---|---|---|
  | clearance tables | 250 ms | 156 ms of it the heavy |
  | mannequins, male and female | 165 ms | |
  | hands | 6 ms | |
  | arms | 1 ms | |
  | orbs | 0.3 ms | |
  | flags | 0.4 ms | from `startup-1` |
  | **total** | **about 0.42 s** | under the 1 s limit, so the start upload stays synchronous as specified |
- `src/unbound/sync/background_worker.hpp` is a one-job worker; it does not fit 18 parallel items.
- SDL frees a GPU buffer "as soon as it is safe to do so" (`SDL_gpu.h:3071`, `SDL_ReleaseGPUBuffer`). So destroying an `EntityRenderer` between frames while earlier frames are still in flight is safe.

## Design

Touches the modules `render` and `app`. New target `//src/unbound/render:suit_mesh_upload`, whose deps are the subset of `:backend_3d`'s deps that the moved code uses. `:backend_3d` gains that dep and its first `hdrs` entry, `renderer3d_background.hpp`. `render/renderer_api.hpp` does not change.

1. **`render/suit_mesh_upload.hpp/.cpp`** (API sketch):
   - `SuitMeshUpload` and `buildSuitMeshUpload` move here verbatim, with today's contract.
   - `buildStartSuitMeshUpload` builds only what the `k_body` and `k_capsule` models read.
   - `SuitMeshBuilder` runs `buildSuitMeshUpload`'s work on `threads` worker threads and assembles the identical upload:
     - Every `buildSuitMeshes` call of the male loop, together with its optics and beard warm-up, is one item (9 items).
     - Every `buildSuitMeshes` call of the female loop is one item (9 items).
     - Everything else is one item.
     - The workers take items in this order: male heavy, male light, male medium, then female heavy, light, medium (factions in `Faction` order), then the rest.
     - The assembly runs on the last worker to finish, or in `take()`; either way it is in today's order.
   - `effectiveSuitModel` and `suitMeshBuildThreads`.
2. **`render/renderer3d_background.hpp`** (new, in `:backend_3d`): `create3dRendererBuildingSuits` with and without a map (API sketch).
   - `Renderer3d`'s constructor gains a `bool background` parameter. The blocking path is today's code, calling the moved `buildSuitMeshUpload`.
   - The background path:
     - constructs `m_entity` with `buildStartSuitMeshUpload(q).meshes` and takes its tables and flag indices;
     - emplaces `std::optional<SuitMeshBuilder> m_suit_builder` with `suitMeshBuildThreads(std::thread::hardware_concurrency())`;
     - sets `m_suit_meshes_ready = false` and stores the start time.
   - `create3dRenderer` (both overloads) passes `false`. The new functions pass `true`; the map overload then runs every map stage, as `create3dRenderer(window, map, ...)` does.
3. **The swap**, the first statements of `drawFrame`: when `m_suit_builder` is set and `ready()`:
   1. take the upload;
   2. `m_entity.reset()`, then `m_entity.emplace(...)` with the same capsule dims and the upload's meshes;
   3. replace `m_suit_meshes`, `m_female_suit_meshes` and `m_flag_meshes`;
   4. set `m_suit_meshes_ready = true` and reset `m_suit_builder`;
   5. print once: `[render] suit meshes ready after <s with one decimal> s (upload <ms, no decimals> ms)`. The first number is measured from the constructor, the second around the re-emplace.

   `drawLoadingFrame` does not draw entities and is unchanged.
4. **The effective model:** `drawFrame` computes `render::SuitModel const suit_model = effectiveSuitModel(s.suit_model, m_suit_meshes_ready)` once and uses it in place of every other `s.suit_model` read in `renderer3d_impl.cpp`; pass it down to helpers that take `s`, or keep it in a member set at the top of `drawFrame`. The blocking path sets `m_suit_meshes_ready = true` in the constructor.
5. **`main.cpp`:** `make_renderer` and `make_mapless_renderer` call `create3dRendererBuildingSuits` when `!capture_mode`, else `create3dRenderer` as today. Include `src/unbound/render/renderer3d_background.hpp` under `#if defined(UNBOUND_HAVE_3D)`.
6. **Threads and ownership:** the builder owns its worker threads (`std::jthread`), its item results and an atomic count of finished items. Only the render thread, the owner of `Renderer3d`, calls `ready()` and `take()`. The builder functions are documented pure. Their function-local statics are `const` magic statics, initialised thread-safely (for example `core_beard.cpp:336-344`, `thruster_root.cpp:231`, `neck_form.cpp:118`), and probe `startup-1` found every parallel result byte-identical. The builder's destructor skips the items not yet started and joins: it waits for the items in flight, at most the longest single item (7.3 s measured). Quitting, or swapping to 2D, during the first seconds therefore waits up to that long. This is accepted: today the same window waits 25 s before it even shows.

Numbers:
- The worker count `hardware > 2 ? hardware - 2 : 1` is an engineering choice: it leaves the main (map load) and render threads a core each. With 16 cores that is 14 workers for 19 items, so the wall time is about the longest item plus scheduling. `startup-1` measured 7.85 s with 30 threads.

### Public API sketch

```cpp
// src/unbound/render/suit_mesh_upload.hpp  (namespace unbound::render, target :suit_mesh_upload)

/// \brief Every suit's generated meshes in one list for the `EntityRenderer`, and per faction the
///   tables that find each part's mesh in it. (Moved from renderer3d_impl.cpp, members unchanged:
///   meshes, tables, female_tables, flag_mesh.)
struct SuitMeshUpload { ... };

/// \brief (Moved verbatim with its Doxygen from renderer3d_impl.cpp.) Pure, deterministic.
[[nodiscard]] SuitMeshUpload buildSuitMeshUpload(MeshQuality quality);

/// \brief The meshes `SuitModel::k_body` and `k_capsule` draw: per suit, `buildHandPartMesh` per
///   `HandPart`, `armMeshSet(suit, quality)`, `buildMannequinMeshes(suit)`,
///   `buildMannequinMeshes(suit, Gender::k_female)`, the clearance tables and the
///   `buildThrusterOrb`; then the flags. In every table of `tables` and `female_tables`,
///   `hand_mesh`, `arm`, `mannequin_mesh` (the female mannequins in `female_tables`), `pod_mesh`,
///   `clearance` and `faction` are set, and each index names a mesh byte-equal (vertices and
///   indices) to the mesh `buildSuitMeshUpload(quality)` has at that table entry, likewise
///   `flag_mesh`. `base_mesh`, `armor_mesh`, `shell_mesh` and `optics_mesh` are unspecified
///   and must not be read: `effectiveSuitModel` keeps `k_mesh` from drawing while only this
///   upload is loaded. Pure, deterministic.
[[nodiscard]] SuitMeshUpload buildStartSuitMeshUpload(MeshQuality quality);

/// \brief The suit model drawn this frame: `k_body` when `configured` is `k_mesh` and the faction
///   meshes are not loaded yet (`!meshes_ready`); `configured` otherwise. Pure.
[[nodiscard]] constexpr SuitModel effectiveSuitModel(SuitModel configured, bool meshes_ready);

/// \brief The worker threads a `SuitMeshBuilder` gets on a machine reporting `hardware` threads
///   (`std::thread::hardware_concurrency()`, 0 when unknown): `hardware - 2` when `hardware > 2`,
///   else 1. Pure.
[[nodiscard]] constexpr unsigned suitMeshBuildThreads(unsigned hardware);

/// \brief Builds `buildSuitMeshUpload(quality)` on `threads` worker threads, started in the
///   constructor.
/// \detail The work is split into items: each `buildSuitMeshes` call of the male loop (with its
///   helmet optics and, for a twin-dome helmet, the beard table warm-up) and each of the female
///   loop is one item; all the rest is one item. Workers take items in a fixed order (male
///   heavy, light, medium; female heavy, light, medium; factions in `Faction` order; the rest
///   last). Once every item has finished the parts are assembled in `buildSuitMeshUpload`'s
///   order, so `take()` equals `buildSuitMeshUpload(quality)` member for member and mesh for
///   mesh. `ready()` and `take()` may be called from any one thread; the workers touch nothing
///   outside the builder. The destructor skips items not yet started and joins every worker,
///   waiting for the items in flight. Not copyable, not movable.
class SuitMeshBuilder {
   public:
    /// \pre `threads >= 1`; `quality` a declared enumerator.
    SuitMeshBuilder(MeshQuality quality, unsigned threads);
    ~SuitMeshBuilder();
    /// \brief Whether every item has finished and `take()` has not been called. Never blocks.
    [[nodiscard]] bool ready() const;
    /// \brief Blocks until `ready()` or `take()` was called.
    void wait() const;
    /// \brief The assembled upload, moved out.
    /// \pre `ready()`; at most one call (a second is undefined).
    [[nodiscard]] SuitMeshUpload take();
};
```

```cpp
// src/unbound/render/renderer3d_background.hpp  (namespace unbound, target :backend_3d)

/// \brief `create3dRenderer(window, width, height, ui_scale_percent, mesh_quality)`, except
///   that the faction suit meshes are built on worker threads (`SuitMeshBuilder` with
///   `suitMeshBuildThreads(std::thread::hardware_concurrency())`): construction builds only
///   `buildStartSuitMeshUpload(mesh_quality)`. Until the builder is ready a `k_mesh` scene is
///   drawn as `k_body` (`effectiveSuitModel`); the first `drawFrame` after it is ready swaps the
///   full upload in and prints `[render] suit meshes ready after <s.s> s (upload <ms> ms)`.
///   From then on every frame draws as `create3dRenderer`'s would.
/// \pre as `create3dRenderer`.
std::unique_ptr<Renderer> create3dRendererBuildingSuits(void* window, int width, int height,
                                                        int ui_scale_percent,
                                                        render::MeshQuality mesh_quality);
/// \brief The same for `map`: then every stage of `mapStages(map)` in order, as
///   `create3dRenderer(window, map, ...)`.
std::unique_ptr<Renderer> create3dRendererBuildingSuits(void* window, GameMap const& map,
                                                        int width, int height,
                                                        int ui_scale_percent,
                                                        render::MeshQuality mesh_quality);
```

### Blast radius

| Changed file | Target | rdeps |
|---|---|---|
| `render/suit_mesh_upload.hpp` (new) | `//src/unbound/render:suit_mesh_upload` | new: `:backend_3d` and its tests |
| `render/renderer3d_background.hpp` (new), `renderer3d_impl.cpp` | `//src/unbound/render:backend_3d` | 17 (`app:main`, `app:offscreen_renderer`, ...) |
| `app/main.cpp` | `//src/unbound/app:main` | the binary |

`render/renderer_api.hpp` (292 rdeps) and `entity_effects.hpp` are untouched. Six files change: two new headers, one new `.cpp`, `renderer3d_impl.cpp`, `render/BUILD.bazel` and `main.cpp`. That is two modules and about 60 coder turns.

### Derived data

None. The meshes, their order and the tables are unchanged (a test pins the equality). No snapshot, wire, kernel hash or table changes.

## Acceptance criteria

- `SuitMeshBuilder(k_high, 3).take()` equals `buildSuitMeshUpload(k_high)`, member for member and mesh for mesh. This is tested.
- `buildStartSuitMeshUpload` meets its sketch contract against `buildSuitMeshUpload`, which is tested.
- `effectiveSuitModel` and `suitMeshBuildThreads` are tested over every input class.
- `renderer3d_impl.cpp` reads `s.suit_model` exactly once (`grep -c 's\.suit_model'` gives 1), inside the `effectiveSuitModel` call.
- The swap sits at the top of `drawFrame`, before any camera or entity call, and prints the ready line once. The reviewer checks this in the diff.
- `main.cpp`: both renderer lambdas use `create3dRendererBuildingSuits` exactly when `!capture_mode`. `app/offscreen_renderer.cpp` and `tools/scene_viewer` are unchanged.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass, and `renderer_api.hpp` is unchanged.

## Test contract

- **`effectiveSuitModel`:** the six combinations; only `(k_mesh, false)` gives `k_body`.
- **`suitMeshBuildThreads`:** 0, 1, 2 give 1; 3 gives 1; 4 gives 2; 16 gives 14.
- **`buildStartSuitMeshUpload(k_high)` against `buildSuitMeshUpload(k_high)`:** for every suit, faction and part, compare `mannequin_mesh` of `tables` and of `female_tables` (female mannequin indices), `hand_mesh`, `pod_mesh`, each `arm` entry (lengths, radii, half extents and meshes), `clearance` (equal) and `faction`. "Equal mesh" means equal vertex and index vectors (`EntityVertex` is 44 bytes with no padding; compare fields or bytes). Check `flag_mesh` per faction the same way. The start upload has fewer meshes than the full one.
- **Cost:** a full suit build takes 25 s sequentially at `-c opt`, and tests run unoptimised, where it takes several times longer.
  - Put every test of this header into one binary, which builds the reference `buildSuitMeshUpload(k_high)` once (a function-local static) and shares it.
  - Give the target `size = "enormous"`.
  - Build no other full upload than the one `SuitMeshBuilder` below.
- **`SuitMeshBuilder`, also the smoke scenario:** `SuitMeshBuilder b(k_high, 3)`, then `b.wait()`.
  - Expect `ready()` to be true and `take()` to equal the reference member for member: every mesh's vertices and indices, every table, every flag index.
  - Then `ready()` is false.
- **Destroying a builder** right after construction (`threads = 2`) returns. Assert completion only, not time.
- **Do not build** a `threads = 1` builder: it runs the same item code as `threads = 3`.
- **Do not test:** timings, thread interleavings, the GPU swap, the log line, or the item order.

## Playtest steps

New step `P-SHELL-12`, which supersedes `P-SHELL-10` (a):
- P-SHELL-12 Start-up with background suit build, 3D, `suit_model = mesh`, `mesh_quality = high`, at 1280x720 and 1920x1080 windowed; `./play` local play with `map_path = maps/dangerous_crossing_t2.map.ubd`.
  - Correct:
    - The window shows the loading box "loading dangerous_crossing_t2 (<mode>)" within 2 s of launch, with a bar and 6 lines ticking from "[ ]" to "[x]".
    - On the spawn screen and in play, suits first show as the plain mannequin, then switch to their faction skins in a single frame.
    - stdout has the `[load]` lines, a total, and one line `[render] suit meshes ready after <s> s (upload <ms> ms)`, with `<s>` at most 15 on an 8-core or larger machine.
    - The one frame of the switch may stutter.
    - Closing the window during the loading box exits 0 within 10 s.
  - Wrong: a black window for more than 5 s before the box; suits that never get their skins; the ready line missing or printed twice; skins flickering between mannequin and mesh.

## Sequencing

1. Add `render/suit_mesh_upload.hpp/.cpp` and the `:suit_mesh_upload` target:
   - move `SuitMeshUpload` and `buildSuitMeshUpload`;
   - make `renderer3d_impl.cpp` include and call them, with `:backend_3d` depending on the new target;
   - add `effectiveSuitModel` and `suitMeshBuildThreads`.

   The tree builds and draws exactly as today.
2. `buildStartSuitMeshUpload` and `SuitMeshBuilder`. They are not called yet; the tree builds.
3. `renderer3d_background.hpp`, the constructor's `background` parameter, the swap and the effective model in `renderer3d_impl.cpp`. `create3dRenderer` passes `false`, so the behaviour is unchanged.
4. `main.cpp` switches the two lambdas to the background factory when `!capture_mode`.

Every step leaves `bazel build //...` and `tools/run_tests.sh` green.

## Open questions

None.

## For the orchestrator at merge

- `docs/status/presentation.md`, the start-up line: suit skins build on worker threads; mannequins show until they are ready; the scene viewer, offscreen and capture runs build blocking.
- PLAYTEST: add P-SHELL-12 and remove P-SHELL-10 (a).
- At the merge into main: the live-capture flag (`--ui-capture`, on main) should build blocking as `--capture` does. Check whether main's `capture_mode` covers it.
- Runway: FB-11.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (`startup-1`, or a stated engineering choice).
- [x] The "Current state" claims are cited from code read on 26-12-19; SDL release semantics from `SDL_gpu.h:3071`.
- [x] The start-upload cost is probed (`startup-2`: 0.42 s).
- [x] Playtest steps are absolute; the plan supersedes P-SHELL-10 (a).
- [x] P-SHELL-12 is free; there are no scene shots; no "with tests".
- [x] No new edge outside `render` → `render` and `app` → `render`.
- [x] Blast radius filled in: two modules, six files.
- [x] Simulation invariants are untouched.
- [x] Criteria and test contract cover every In line.
- [x] Open questions are empty.
