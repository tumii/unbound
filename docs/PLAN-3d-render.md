# Plan: 3D renderer on SDL_GPU

Proposed, phased. Replaces the 2D slice view with a real 3D render of the same
unchanged simulation — [TARGET.md](TARGET.md) item 5. Engine decision:
**custom renderer on the SDL_GPU API** (built into the SDL3 ≥ 3.2 we already
link; Vulkan backend on Linux). Rationale: zero new hard dependencies, the app
shell / input / bindings / ImGui HUD survive nearly unchanged, everything stays
static-linkable, and the first-milestone rendering needs (heightmap terrain,
capsules, billboards) don't justify an engine. Filament-on-SDL3 remains the
documented upgrade path if hand-rolled lighting ever becomes the bottleneck;
Godot/Unreal were rejected (they invert control over the loop, packaging, and
netcode). raylib was rejected as a dead end that also replaces SDL input.

## How to work on this plan (read first, agents)

Each lettered item below is **one self-contained task**: it names its files,
its tests, and its acceptance check. Do them in order within a phase; phases
after 0 depend on the previous phase. Hard rules (from
[GUIDELINES.md](GUIDELINES.md), enforced):

- **Never touch the sim.** `physics/`, `sync/`, `net/`, `server/` are frozen
  for this plan. The 2D slice still *constrains movement*; 3D is presentation.
  Full-plane movement is a separate future plan.
- **The 2D renderer keeps working until Phase 4.** Everything new goes in
  `src/fpsz/render3d/` behind a config switch; do not modify
  `render/renderer.cpp` beyond what an item explicitly says.
- **Render code stays untyped** (double/float, mm and ns as plain numbers).
  mp-units types do not cross into `render3d/` — convert via the existing
  helpers in `core/units.hpp` at the boundary.
- **Do not launch the binary or screenshot to verify.** Pure math (mesh
  generation, camera transforms, ray casts) gets gtest coverage — that is your
  safety net. Visual acceptance is a **user playtest**; end your task by
  stating what the user should check.
- World convention: **z-up**, x/y horizontal, world units are millimetres
  (`Vec3i`/`Vec3d` in `core/vec3.hpp`); the map is a heightmap grid
  (`world/map_data.hpp`, `sampleGround()` bilinear height+normal). Ground
  truth for sizes/colors: suit dimensions from the suit table,
  projectile colors from `colorForProjectileKind` — one source of truth,
  never re-hardcode.

## Phase 0 — scaffolding (no 3D yet)

**0a. Shader toolchain in Bazel.** A `glsl_shader` Bazel macro
(`tools/shaders/shader.bzl` + `tools/shaders/embed.py`): genrule compiling
GLSL → SPIR-V via the system `glslc` (present: shaderc 2026.2), then a small
Python step emitting a C++ header with a `constexpr unsigned char[]` +
size (name derived from the file stem) so shaders embed in the binary
(self-contained packaging doctrine — no runtime file loads). Prove it with a
trivial `.vert`/`.frag` pair and a gtest that the generated arrays are
non-empty valid SPIR-V (starts with magic `0x07230203`).

**0b. ImGui SDL_GPU backend target.** Add `imgui_sdlgpu3` to
[third_party/imgui/BUILD.imgui.bazel](../third_party/imgui/BUILD.imgui.bazel)
(`backends/imgui_impl_sdlgpu3.{cpp,h}`, same shape as the existing
`imgui_sdlrenderer3` target; the files are already in the imgui 1.92.8
archive). Build-only acceptance.

**0c. GPU device + app-shell switch.** New library `src/fpsz/render3d/`
(`gpu_context.{hpp,cpp}`): create `SDL_GPUDevice`
(`SDL_GPU_SHADERFORMAT_SPIRV`), claim the window, acquire/submit a
command buffer per frame with a clear-color render pass, and drive the
ImGui SDLGPU3 backend. Config: add `render_mode` (`"2d"` | `"3d"`, default
`"2d"`) to `GameConfig` ([config/game_config.hpp](../src/fpsz/config/game_config.hpp),
+ round-trip test like its siblings). In [app/main.cpp](../src/fpsz/app/main.cpp)
branch on it: the 3D path opens the GPU window and renders *only* the HUD
(hud.cpp draws via ImGui, so it comes along free) over the clear color; the 2D
path is byte-for-byte today's behavior. **Playtest:** `render_mode = 3d` shows
HUD + scoreboard over a solid color; `2d` unchanged.

## Phase 1 — terrain, camera, sky

**1a. Terrain mesh builder (pure).** `render3d/terrain_mesh.{hpp,cpp}`:
`buildTerrainChunks(GameMap const&, int cells_per_chunk = 64)` → vertex
(position float3 in **millimetres** — the render3d-wide unit, matching
camera3d.hpp; float32 mm is precise to sub-mm at km map scale — plus normal
float3) + uint32 index buffers per chunk,
from layer 0's `heights_m`/`normals_xyz_m` directly (no re-derivation), CCW
winding viewed from +z. gtest: vertex/index counts, a sampled vertex height
equals `sampleGround`, normals pass through, winding via computed face normal
· stored normal > 0.

**1b. Camera math (pure).** `render3d/camera3d.{hpp,cpp}`: `Camera3D`
(position, yaw/pitch, vertical fov, near/far) with `viewMatrix()`,
`projectionMatrix(aspect)` (right-handed, z-up world, depth 0..1), a
`float4x4` type with multiply (no external math lib — keep it small),
and `screenRay(camera, px, py, w, h)` → origin+direction. gtest: hand-checked
lookAt/perspective values, ray through screen center equals view forward,
project→unproject round-trip.

**1c. Terrain on screen.** Terrain pipeline in `render3d/`: shaders via 0a
(vertex: MVP transform; fragment: the birds-eye height/slope shading from
`drawBirdsEyeView` as a starting palette, plus simple distance fog into the
clear color), depth buffer, and a debug **fly camera** (WASD + mouse look,
reusing the existing binding-resolution helpers in main.cpp; active only in
the 3D path). Sky = fog-colored clear for now. **Playtest:** fly over the
rolling-hills map; hills match the birds-eye view's shape.

## Phase 2 — entities and effects

**2a. Primitive meshes (pure).** `render3d/primitives.{hpp,cpp}`: capsule
(radius, cylinder-height, rings/segments), UV sphere, and unit billboard quad
generators, same vertex layout as 1a. gtest: counts, radii of extremal
vertices, normals unit-length and outward.

**2b. Entity draw pass.** One pipeline + per-instance uniform (model matrix,
color): players/bots as capsules (dimensions from the suit table via a
`render3d/`-local untyped helper; ego color vs `k_bot_color` as in 2D),
projectiles as spheres (size/color per `colorForProjectileKind` /
`physicsPropertiesForProjectile`), explosions as expanding translucent
spheres with the same lifetime/curve as `drawExplosions`, trails as fading
translucent spheres per `TrailEntry` (same 1 s fade as 2D; alpha-blended pass
after opaques, back-to-front). Positions come from the same `PlayerState` /
`ProjectileState` the 2D renderer consumes. **Playtest:** bots visible on the
terrain, firing shows projectiles + explosions in place.

**2c. Nameplates + health bars.** `worldToScreen(camera, ...)` helper (gtest:
consistent with 1b's ray round-trip), then draw nameplate/health bar via the
ImGui foreground draw list above each agent — same technique as
`drawDebugVectors` today, so no new text-in-3D machinery.

## Phase 3 — gameplay camera and aiming

**3a. Chase camera + aiming parity.** Replace the fly camera in gameplay: a
chase/shoulder camera following the ego along the slice (positioned off-slice
looking along `slice.direction`, so the 2D "side view" becomes a real 3D
angle; mouse-wheel dolly replaces `applyZoom`). Aiming must stay
semantically identical: mouse → `screenRay` → **intersect the slice plane**
(plane through `slice.origin` with normal ⟂ `slice.direction`, vertical) →
same world point `screenToWorld` returns today; the sim never notices. gtest
the ray/plane intersection against known cases. Keep the fly camera behind a
debug toggle. **Playtest:** movement + aiming feel identical to 2D.

**3b. Respawn map view in 3D.** Replace the birds-eye respawn flow in the 3D
path: top-down/orbit camera over the terrain from Phase 1; spawn-point pick
via `screenRay` + heightfield intersection (raymarch with `sampleGround`,
pure + gtest: hits known cells from straight above and at an angle); slice
direction preview as a 3D line strip on the terrain. Reuses the existing
respawn state machine in session/main untouched.

**3c. Debug vectors.** Port `drawDebugVectors` (force arrows) using 2c's
`worldToScreen` — trivial, but it's the tool the user tunes movement with, so
it must exist before Phase 4.

## Phase 4 — flip the default, retire 2D

Only after the user signs off on 3A/3B parity: default `render_mode = 3d`;
one following change deletes the 2D-only drawing paths (`renderer.cpp` draw
functions, 2D `Camera`, `BirdsEyeCamera`) while **keeping** `sliceCoordinate`
and anything physics/session still references; drop the
`imgui_sdlrenderer3` dependency. `render_mode = 2d` may be removed or left
rejecting with a clear error — user's call at the time.

## Later / out of scope here

- **Full-plane (off-slice) movement** — sim + input change, its own plan.
- **Terrain LOD** (clipmaps/CDLOD) — required when maps outgrow brute-force
  chunks; chunking in 1a is the hook.
- **Lighting/shadows beyond one directional light** — revisit; if it grows
  past a couple of weeks of work, evaluate swapping the backend for Filament
  behind the same `render3d` interface.
- **Asset meshes / skeletal animation** — capsules suffice until then.

## Risks

- SDL_GPU is the newest SDL API; if a driver issue bites, the fallback is the
  Vulkan backend of ImGui + raw Vulkan — costly, so surface any SDL_GPU
  blocker to the user early instead of working around it.
- Alpha-blended effects (trails/explosions) need draw-order care (2b) — keep
  them in one sorted pass; don't add OIT.
- The slice-plane aiming intersection (3a) is the one place 3D can silently
  change gameplay feel; it has tests, but the playtest is the real gate.

## Touch list

`tools/shaders/*` (new), `third_party/imgui/BUILD.imgui.bazel`,
`src/fpsz/render3d/*` (new), `config/game_config.{hpp,cpp}`, `app/main.cpp`
(shell branch), Phase 4 only: `render/renderer.{hpp,cpp}`, `app/session.cpp`.
