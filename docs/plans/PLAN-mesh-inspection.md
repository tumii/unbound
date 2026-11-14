# PLAN-mesh-inspection: wireframe and clay views, triangle counts, a fidelity sheet

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (runway piece VF-00 of `PLAN-RUNWAY-visual-fidelity.md`)
Concept sources: none in `guidance/` (developer tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The mesh fidelity work that follows (quality tiers, round primitives, new heads) is judged from pictures and counts.
Today the scene viewer shows only the shaded suit, and triangle counts come from a throwaway probe.
This plan gives the art coder and the art-critic three things: a wireframe and a clay view of every entity mesh, a checked-in triangle-count tool, and one canned sheet of pictures per faction and suit.

## Scope

- In:
  - `render::MeshView` (`shaded`, `wireframe`, `clay`) as a `FrameScene` field the 3D entity renderer obeys.
  - Scene viewer flag `--mesh-view shaded|wireframe|clay`.
  - `tools/mesh_stats`: a library and a binary printing triangles and vertices per faction, suit and body part.
  - `tools/scene_viewer/scenes/fidelity_sheet.sh`.
- Out:
  - A config key or an in-game switch: the game always draws `shaded`.
  - Terrain and structure wireframe (follow-up for the terrain pieces of the runway).
  - A normals-as-colour view (needs a shader change; `clay` shows creases without one).
  - Hands, arms, pods, the mannequin and flags in `mesh_stats` (follow-up when a plan needs them).
  - Any change to a mesh.

## Current state

- `src/unbound/render/entity_renderer.cpp`: the constructor's `make_pipeline(vertex_shader, translucent, cull_mode)` lambda builds five pipelines, all `SDL_GPU_FILLMODE_FILL`: `m_opaque_pipeline`, `m_translucent_pipeline`, `m_ghost_shell_pipeline`, `m_outline_pipeline`, `m_tube_pipeline`. `render(cmd, pass)` draws the lists `m_opaque`, `m_tubes`, `m_translucent`, `m_outline`, `m_ghost_shell` in that order; the `record` lambda and the tube loop each fill an `EntityFragUniforms` per draw (`setFragLighting(frag_uniforms, draw.lighting)`, `view[3] = skinPatternSwitch(...)`).
- `src/unbound/render/entity_renderer.hpp`: `begin(view_proj, camera_pos_mm, camera_forward, emissive)` resets per-frame settings; `setDetailScale` and `setLighting` hold until the next `begin()`.
- `src/unbound/render/renderer3d_impl.cpp` line 1424: `m_entity->begin(...)`, then `setDetailScale`; line 1896: `m_entity->render(cmd, pass)`.
- `src/unbound/render/renderer_api.hpp`: `FrameScene` carries the viewer-only `bool mesh_armor = true;` ("Scene viewer only ... The game never changes it").
- `tools/scene_viewer/scene_script.cpp` parses `--mesh-armor on|off` (error `"unknown --mesh-armor '<v>'"`); `scene_viewer.cpp` line 732 copies `script.mesh_armor` into the scene. The grammar summary is the comment near `scene_script.hpp` line 625.
- `src/unbound/render/suit_model.hpp` is the form of a render enum leaf with token conversions.
- `src/unbound/render/entity_shader_uniforms.hpp`: `EntityFragUniforms`, `setFragLighting`, `k_unlit_entity_lighting`; a fragment with `view[3] == 0` draws every vertex as its palette tone, no skin pattern.
- SDL (`external/+http_archive+sdl3_src/include/SDL3/SDL_gpu.h` line 1132; `src/gpu/vulkan/SDL_gpu_vulkan.c` lines 1315 to 1327): `SDL_GPU_FILLMODE_LINE` draws polygon edges as lines; on a Vulkan device without `fillModeNonSolid` SDL falls back to `VK_POLYGON_MODE_FILL`.
- Mesh builders: `buildSuitMeshes(suit, style)` returns `std::array<SuitPartMeshes, k_body_part_max>` (`base`, `armor`, `shell` per body part index, `render/suit_mesh.hpp`); `buildHelmetStyleMeshes(suit, style.helmet)` returns `HelmetMeshes { shell, optics }` (`render/helmet_style_mesh.hpp`); `EntityMeshData { vertices, indices }` (`render/entity_vertex.hpp`); `render::factionStyle(faction).mesh` (`render/faction_style.hpp`); `suitBody(suit)` is a `std::span<BodyPart const>` with `kind` and `side` (`unbound/modelling/suit/suit_geometry.hpp`, `body.hpp`); `suit::describe(type).name` is the lowercase suit name.
- `generated/probe/tricount/tricount.cc` (git-ignored) is the throwaway this plan replaces; its totals are in `docs/backlog/MAJOR3-render-mesh-lod.md`.
- `sceneFreeCameraPose` (`tools/scene_viewer/scene_runner.hpp`): `--camera free` with the default body frame maps `--camera-at` and `--look-at` as `(right, forward, up)` mm from the camera agent's feet.
- Eye heights: 1665, 1840, 2015 mm for light, medium, heavy (`suit_geometry.hpp` `.eye_up`).
- `scripts/dependency_rules.txt` lists every allowed package edge; `tools/info_stats` is the model for a tool's block.

## Design

Modules: `render` (two new leaves, `:api`, `entity_renderer`, `renderer3d_impl`), `tools/scene_viewer`, new `tools/mesh_stats`. No sim, wire, config, map or thread change.

**Views.**

| View | Lists drawn | Pipeline | Uniforms per draw |
|---|---|---|---|
| `k_shaded` | all five | as today | as today |
| `k_wireframe` | opaque, tubes, translucent (submission order) | line-fill opaque for opaque and translucent, line-fill tube for tubes | `applyMeshView(..., k_wireframe)` |
| `k_clay` | opaque, tubes | as today | `applyMeshView(..., k_clay)` |

- Wireframe includes the translucent list so translucent shells (the CORE heavy's) show their triangles. Clay leaves it out so the solid surface under a shell shows.
- The outline and ghost-shell lists are effects, not geometry: left out of both.
- Two new pipelines: `m_opaque_wire_pipeline` and `m_tube_wire_pipeline`, equal to the opaque and tube pipelines but `SDL_GPU_FILLMODE_LINE`. `make_pipeline` gains a fill-mode parameter.
- Where the device has no line fill, SDL fills instead: the wireframe view then shows flat pale shapes. Accepted; the header says so.
- `applyMeshView` is pure and holds the whole per-draw override, so the tester can pin it without a GPU.

**Numbers** (all engineering, in `render/mesh_view_uniforms.hpp`):

| Constant | Value | Why |
|---|---|---|
| `k_wireframe_color` | `0.9, 0.9, 0.9, 1` | pale lines against the dark sky and ground |
| `k_clay_color` | `0.7, 0.7, 0.7, 1` | mid grey: facets and creases show in the shading |
| `k_clay_entity_lighting` | `{0.30, 0.55, 0.45, 24, {0.35, 0.35, 0.35, 0.35}}` | the suit's light with a highlight on every tone |

**Dependency edges.** New: `render:api -> render:mesh_view`, `render:entity_renderer -> render:mesh_view_uniforms`, `tools/scene_viewer:scene_script -> render:mesh_view` (all inside existing package edges). New package edges, added to `scripts/dependency_rules.txt` as a `tools/mesh_stats` block: `tools/mesh_stats -> render`, `tools/mesh_stats -> modelling`, `tools/mesh_stats -> common`.

### Public API sketch

`src/unbound/render/mesh_view.hpp` (target `:mesh_view`, no deps):

```cpp
/// \brief How the 3D backend draws entity meshes: `k_shaded` (the game's picture), `k_wireframe`
///   (triangle edges as pale lines, unlit) or `k_clay` (one grey material, lit, no patterns and no
///   glow). Scene viewer only; the game always draws `k_shaded`.
enum class MeshView : std::uint8_t { k_shaded, k_wireframe, k_clay };

/// \brief "shaded" -> k_shaded, "wireframe" -> k_wireframe, "clay" -> k_clay; anything else
///   (case-sensitive, untrimmed, including "") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<MeshView> meshViewFromToken(std::string_view token);

/// \brief The token of `view`; inverse of `meshViewFromToken`. An out-of-range value yields
///   "shaded". Pure.
[[nodiscard]] constexpr std::string_view meshViewToken(MeshView view);
```

`src/unbound/render/mesh_view_uniforms.hpp` (target `:mesh_view_uniforms`, deps `:mesh_view`, `:entity_shader_uniforms`; namespace `unbound::render3d`):

```cpp
/// \brief The colour of every line of the wireframe view.
inline constexpr float k_wireframe_color[4]{0.9f, 0.9f, 0.9f, 1.0f};
/// \brief The colour of every surface of the clay view.
inline constexpr float k_clay_color[4]{0.7f, 0.7f, 0.7f, 1.0f};
/// \brief The clay view's lighting: a sky ambient above the ground ambient, a key light, and the
///   same positive highlight on all four tones.
inline constexpr EntityLighting k_clay_entity_lighting{0.30f, 0.55f, 0.45f, 24.0f,
                                                       {0.35f, 0.35f, 0.35f, 0.35f}};

/// \brief Rewrites one draw's fragment uniforms for `view`.
/// \detail `k_shaded`: nothing changes. `k_wireframe`: `palette` four copies of
///   `k_wireframe_color`; `glow` and `tone_glow` all 0; the lighting fields as
///   `setFragLighting(uniforms, k_unlit_entity_lighting)` writes them; `view` all 0; `clip` kept.
///   `k_clay`: `palette` four copies of `k_clay_color`; `glow` and `tone_glow` all 0; the lighting
///   fields as `setFragLighting(uniforms, k_clay_entity_lighting)` writes them; `view[0..2]` kept
///   and `view[3]` 0 (no skin pattern, so milk shells and glass orbs draw as clay too); `clip`
///   kept. Usable in constant expressions.
constexpr void applyMeshView(EntityFragUniforms& uniforms, render::MeshView view);
```

`src/unbound/render/renderer_api.hpp`, in `FrameScene` after `mesh_armor`:

```cpp
    /// Scene viewer only (`--mesh-view`): how the 3D backend draws entity meshes
    /// (render/mesh_view.hpp). The game never changes it; the 2D backend ignores it.
    render::MeshView mesh_view = render::MeshView::k_shaded;
```

`src/unbound/render/entity_renderer.hpp`:

```cpp
    /// \brief Sets how `render()` draws what is recorded this frame, until the next `begin()`,
    ///   which resets it to `MeshView::k_shaded`.
    /// \detail `k_shaded`: every list, as recorded. `k_wireframe`: the opaque and translucent
    ///   draws (translucent in submission order) through a line-fill copy of the opaque pipeline
    ///   and the tube draws through a line-fill copy of the tube pipeline, each with
    ///   `applyMeshView(uniforms, k_wireframe)`; outline and ghost-shell draws are skipped. On a
    ///   device without line fill SDL fills the triangles instead. `k_clay`: the opaque and tube
    ///   draws through their usual pipelines with `applyMeshView(uniforms, k_clay)`; translucent,
    ///   outline and ghost-shell draws are skipped. The recorded lists are not changed.
    void setMeshView(render::MeshView view);
```

`tools/scene_viewer/scene_script.hpp`, in `SceneScript` after `mesh_armor`, and one clause in the grammar summary comment:

```cpp
    /// `--mesh-view shaded|wireframe|clay`: `FrameScene::mesh_view` (`meshViewFromToken`); any
    ///   other value is the parse error `"unknown --mesh-view '<v>'"`. Repeated: the last wins.
    ///   Default `k_shaded`. 3D only.
    render::MeshView mesh_view = render::MeshView::k_shaded;
```

`tools/mesh_stats/mesh_stats.hpp` (target `//tools/mesh_stats:mesh_stats_lib`; namespace `unbound::mesh_stats`):

```cpp
/// \brief Triangles and vertices of one mesh.
struct MeshCount {
    std::size_t triangles = 0;
    std::size_t vertices = 0;
    constexpr bool operator==(MeshCount const&) const = default;
};

/// \brief `{mesh.indices.size() / 3, mesh.vertices.size()}`. Pure.
[[nodiscard]] MeshCount countMesh(render3d::EntityMeshData const& mesh);

/// \brief One body part's meshes, counted.
struct PartRow {
    BodyPartKind kind;
    BodySide side;
    MeshCount base;
    MeshCount armor;
    MeshCount shell;
};

/// \brief The counted meshes of one suit drawn as one faction.
struct SuitMeshStats {
    render::Faction faction;
    suit::SuitType suit;
    std::vector<PartRow> parts;
    MeshCount optics;
    MeshCount total;
};

/// \brief Builds `suit`'s meshes in `faction`'s style and counts them.
/// \pre `suit` valid; `faction` one of the three enumerators.
/// \detail With `style = render::factionStyle(faction).mesh`, `meshes =
///   render3d::buildSuitMeshes(suit, style)` and `body = suitBody(suit)`: `parts` holds, in index
///   order, one row for every `i < body.size()` whose `meshes[i]` has at least one triangle in
///   `base`, `armor` or `shell`, with `kind` and `side` of `body[i]`. `optics` counts
///   `render3d::buildHelmetStyleMeshes(suit, style.helmet).optics`. `total` is the sum of every
///   row's three counts plus `optics`. Deterministic.
[[nodiscard]] SuitMeshStats suitMeshStats(suit::SuitType suit, render::Faction faction);

/// \brief "merc", "core", "deep" for `k_merc`, `k_core`, `k_deep`.
[[nodiscard]] std::string_view factionName(render::Faction faction);

/// \brief The enumerator of `kind` without its `k_` prefix ("head", "upper_arm", ...).
[[nodiscard]] std::string_view bodyPartKindName(BodyPartKind kind);

/// \brief `stats` as tab-separated text, every line ending in `\n`.
/// \detail First the header `faction\tsuit\tpart\tside\tbase_tris\tarmor_tris\tshell_tris\ttris\tverts`.
///   Then per entry of `stats`, in order: one line per `PartRow` (`factionName`, the suit row's
///   `name` from `suit::describe`, `bodyPartKindName(kind)`, the side as `center`, `left` or
///   `right`, the three triangle counts, their sum, the sum of the three vertex counts); one line
///   with part `optics` and side `-` (`base_tris` the optics' triangles, `armor_tris` and
///   `shell_tris` 0, then its triangles and vertices); one line with part `total` and side `-`
///   (the column sums of that entry's lines above). Numbers are plain decimal. An empty `stats`
///   gives the header alone.
[[nodiscard]] std::string meshStatsTsv(std::span<SuitMeshStats const> stats);
```

Binary `//tools/mesh_stats:mesh_stats` (`main.cpp`): `mesh_stats [--faction merc|core|deep] [--suit light|medium|heavy]`. Without a flag it covers every faction (merc, core, deep) and inside it every suit (light, medium, heavy). It prints `meshStatsTsv` to stdout and, per combination, `# <faction> <suit> <ms> ms` (the wall time of `suitMeshStats`) to stderr. An unknown flag or value prints one line to stderr and exits 2. It needs no GPU and runs in the sandbox.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `renderer_api.hpp` | `//src/unbound/render:api` | 192 |
| `entity_renderer.hpp` | `//src/unbound/render:entity_renderer` | 27 |
| `scene_script.hpp` | `//tools/scene_viewer:scene_script` | 20 |

`renderer_api.hpp` is the wide one: its edit is one field and one include, in a step of its own (step 2). Expected size: 8 changed files, 7 new files (two headers, three `tools/mesh_stats` sources and BUILD, one script), three packages (`render`, `tools/scene_viewer`, `tools/mesh_stats`), about 70 coder turns. The file count is over a dozen only through the new leaf files; no existing shared header changes beyond step 2.

### Derived data

None. No mesh, shader, map, snapshot or kernel change. `docs/MAP.md` gains the two render leaves and `tools/mesh_stats` (the orchestrator's edit).

## Acceptance criteria

1. `render/mesh_view.hpp` and `render/mesh_view_uniforms.hpp` exist with the declarations and Doxygen above, as targets `:mesh_view` and `:mesh_view_uniforms`.
2. `FrameScene::mesh_view` exists with default `k_shaded`; no file under `src/unbound/app`, `src/unbound/shell` or `src/unbound/session` assigns it.
3. `EntityRenderer::setMeshView` exists; `begin()` resets the view to `k_shaded`; `render()` follows the table in "Design" for each view and each of the five lists; the two line-fill pipelines are created with the others, checked for null with them and released in the destructor.
4. `renderer3d_impl.cpp` calls `setMeshView(s.mesh_view)` once per frame, after `begin()` and before the first draw is recorded.
5. `scene_viewer --mesh-view wireframe` and `--mesh-view clay` are accepted and copied into the scene; `--mesh-view foo` fails with `unknown --mesh-view 'foo'`; the grammar summary comment names the flag.
6. `bazel run //tools/mesh_stats` prints the header, then for each of the nine faction and suit combinations its part lines, an `optics` line and a `total` line; `bazel run //tools/mesh_stats -- --faction core --suit heavy` prints that one combination; `--faction x` exits 2.
7. `scripts/dependency_rules.txt` has a `tools/mesh_stats` block with exactly the three edges of "Design"; `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.
8. `tools/scene_viewer/scenes/fidelity_sheet.sh` exists, is executable and follows "Sequencing" step 6.
9. `tools/run_tests.sh` passes.

## Test contract

`meshViewFromToken` / `meshViewToken`: each of the three tokens maps to its enumerator and back; `""`, a capitalised token, a token with a trailing space and an unknown word give nullopt; an out-of-range enum value gives "shaded".

`applyMeshView`, from a uniforms value with every field set to distinct non-zero numbers:
- `k_shaded`: every field unchanged.
- `k_wireframe`: the four palette entries equal `k_wireframe_color`; `glow`, `tone_glow` and `view` are all 0; the lighting fields equal those `setFragLighting` writes for `k_unlit_entity_lighting`; `clip` unchanged.
- `k_clay`: the four palette entries equal `k_clay_color`; `glow` and `tone_glow` all 0; the lighting fields equal those `setFragLighting` writes for `k_clay_entity_lighting`; `view[0..2]` unchanged, `view[3]` 0; `clip` unchanged.
- Relations of the constants, not their values: `k_clay_entity_lighting` has `ambient_ground < ambient_sky`, a positive `diffuse` and four equal positive highlights; both colours have alpha 1 and equal red, green and blue.

`countMesh`: an empty mesh gives `{0, 0}`; a mesh with `3n` indices and `m` vertices gives `{n, m}`.

`suitMeshStats` (build one or two combinations only; each build takes up to seconds):
- For the light MERC suit: `parts` is non-empty, rows are in `suitBody` index order with the `kind` and `side` of their body part, no row has three empty counts, and `total` equals the sum of the rows plus `optics`.
- Every left part's row equals its right twin's counts (left parts are mirrored copies).
- Two calls with the same arguments give equal results.
- Violated precondition (invalid suit or faction): undefined; not tested.

`factionName`, `bodyPartKindName`: every enumerator has a distinct, non-empty lowercase name without a `k_` prefix.

`meshStatsTsv`: an empty span gives the header line alone; a hand-built `SuitMeshStats` with two part rows gives header, two part lines, an `optics` line and a `total` line, tab-separated with nine columns each, the `total` line's numbers being the column sums; two entries give their blocks in order.

Scene script: `--mesh-view` with each token sets `SceneScript::mesh_view`; a bad value gives the documented error text; a repeated flag keeps the last; without the flag the field is `k_shaded`.

Smoke: `parseSceneArgs` with `--mesh-view wireframe`, then the script's `mesh_view` copied as the viewer does, equals `k_wireframe`; and `meshStatsTsv` over `suitMeshStats` of one combination parses back to the same totals.

Must not be tested: any triangle or vertex count of a real suit; the colour and lighting literals; the wall time; pipeline creation or any pixel (no GPU in tests).

## Playtest steps

- P-REN-79 Mesh inspection views. After `bazel build //tools/scene_viewer`, run `tools/scene_viewer/scenes/fidelity_sheet.sh generated/sv/fidelity-sheet core` outside the sandbox.
  - Correct: per suit, fourteen pictures. Shaded ones look like the game. The 3 m wireframe front, side and back shots show the body as a pale silhouette (its edges merge at that distance); the readable wireframes are the 1.2 m front and side shots (`front_1200_wireframe`, `side_1200_wireframe`) and the head shot, which show the suit as pale triangle edges over the normal sky and ground, back faces hidden, no contact shadow, the head visibly denser than the limbs. Clay ones show the suit in one grey with a lit and a shaded side, no stripes, patterns or glow.
  - Wrong: a wireframe picture with filled pale shapes (the device has no line fill: report the GPU); glow lines or scale patterns in a clay picture; a missing picture; the head shot framing the chest or empty sky.

## Sequencing

Each step builds on its own.

1. `render/mesh_view.hpp` and `render/mesh_view_uniforms.hpp` with their two `cc_library` targets in `src/unbound/render/BUILD.bazel`.
2. `renderer_api.hpp`: the `FrameScene::mesh_view` field and its include; `:api` gains the dep `:mesh_view`. Nothing reads it yet. (The wide header: this step alone.)
3. `entity_renderer.hpp` / `.cpp`: `m_mesh_view`, `setMeshView`, the reset in `begin()`, the fill-mode parameter of `make_pipeline`, the two line-fill pipelines with their null check and release, and `render()` by the table; `:entity_renderer` gains the deps `:mesh_view` and `:mesh_view_uniforms`. `renderer3d_impl.cpp`: the `setMeshView(s.mesh_view)` call after `begin()`.
4. `tools/scene_viewer/scene_script.hpp` / `.cpp`: the field, the flag, the summary comment; `:scene_script` gains the dep `//src/unbound/render:mesh_view`. `scene_viewer.cpp`: `scene.mesh_view = script.mesh_view;` beside the `mesh_armor` copy.
5. `tools/mesh_stats/`: `BUILD.bazel` (`mesh_stats_lib` with deps `//src/unbound/render:suit_mesh`, `:helmet_style_mesh`, `:faction_style`, `:entity_vertex`, `//unbound/modelling:suit`, `//unbound/common:suit`; `mesh_stats` binary on it), `mesh_stats.hpp`, `mesh_stats.cpp`, `main.cpp`; the `tools/mesh_stats` block in `scripts/dependency_rules.txt`, modelled on the `tools/info_stats` block. If `scripts/unused_deps.py --check` or the dependency check names a different direct dep, follow the check.
6. `tools/scene_viewer/scenes/fidelity_sheet.sh`, in the form of `faction_a_lineup.sh` (header comment: what it shows, output layout, correct, wrong; `set -euo pipefail`; runs the built binary).
   - Usage: `fidelity_sheet.sh [out] [faction ...]`, factions `merc`, `core`, `deep` (teams 0, 1, 2), default all three.
   - Per faction, per suit (`light`, `medium`, `heavy`), per view (`shaded`, `wireframe`, `clay`), four launches: `--camera front`, `side`, `back` with `--distance 3000`, and the head: `--camera free --camera-at -450,650,<h> --look-at 0,0,<h>` with `<h>` 1615, 1790, 1965 for light, medium, heavy: 50 mm below the eye height 1665, 1840, 2015 (the header comment names `suit_geometry.hpp` `eye_up` as their source). The camera stands on the suit's left so the held gun stays out of the chin and chest.
   - Common flags: `--map flat --spawn-xy 0,0 --suit <suit> --ego-team <team> --size 1280x720 --suit-model mesh --mesh-view <view> --at 100`.
   - Output: `<out>/<faction>_<suit>/<shot>_<view>/100.png` with `<shot>` one of `front`, `side`, `back`, `head`, and for the wireframe view also `front_1200` and `side_1200` (`--camera front|side --distance 1200`). That is 38 launches per faction.

Steps 1 to 4 and step 5 touch disjoint files and can be done in either order. This plan can run in parallel with `PLAN-suit-exposure`: both leave `entity.frag` and `entity_shader_uniforms.hpp` to that plan, and `applyMeshView` goes through `setFragLighting`, so it is correct before and after it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises: the head shot's camera was rendered for the CORE medium (`generated/sv/vf-baseline/core_head_left/100.png`, BASE `283d1e2`): head, chin, neck and chest in frame, gun aside. Light and heavy use the same offsets at their own eye height and were not rendered; P-REN-79 names a mis-framed head shot as wrong.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; the new `tools/mesh_stats` edges are named.
- [x] Blast radius filled in; shared-header edits are a step of their own; size stated.
- [x] Simulation invariants in GUIDELINES.md hold (render and tools only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
