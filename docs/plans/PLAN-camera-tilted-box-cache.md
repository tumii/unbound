# PLAN-camera-tilted-box-cache: camera booms test tilted boxes with cached axes

Status: ready
Pair: low (one .cpp, one header struct, one BUILD dep; the arithmetic is given verbatim; no sim, wire or threading change)
Depends on: nothing. Independent of `PLAN-classic-ta-more-maps` (no shared file).
Backlog source: none (developer request via the orchestrator, 26-12-15: "investigate and, if possible, fix the Drydock frame-cost regression (issue docs/issues/high-26-12-15-20-*.md) … write a plan that restores the dgpu gate on both Drydock scenes"; series runway `docs/plans/PLAN-RUNWAY-classic-extract.md`, section CX-6c)
Concept sources: none (render performance)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The dGPU perf gate passes again on `drydock_top` and `drydock_third` with the regenerated Drydock kept as it is (solid rocks included). The regression is CPU work in the camera booms on one tilted rock. Every camera that gathers `cameraObstacles` gets cheaper on every map with tilted boxes, and every camera position stays bit for bit what it is today.

## Scope

- In: `CameraObstacle` carries the structure's axes when it is an untapered tilted box; the boom's point test uses them instead of recomputing the rotation per point.
- Out (follow-ups, see the last section):
  - back-face culling of feature meshes;
  - a cached-axes path for tapered tilted boxes and wedges;
  - a world-level containment API with precomputed frames;
  - re-recording perf baselines (not needed: the gate is to pass against today's baselines).

## Current state

- **The regression** (ISSUE 26-12-15-20): after the Drydock regeneration (merge `bfaad82`), `python3 tools/bench/perf_gate.py check dev --render dgpu` fails: `drydock_top` frame mean 1.61 → 2.05 ms, `drydock_third` +20-24 %, `render.cameras` +55-75 %. The gate threshold is 20 % (`RENDER_THRESHOLD_PERCENT`, `tools/bench/perf_gate.py` l.39); baselines in `tools/bench/baselines/dev-dgpu/`, `drydock_top` frame mean 1611.95 µs, `render.cameras` 112.3 µs.
- **Cause, measured:**
  - **Split by map list** (`probes/drydock-perf-1`, BASE `4ce22e2`): the new `features` list alone carries the regression; the new `structures` list adds nothing measurable.
  - **Split by rock** (`probes/drydock-perf-2`, BASE `2f3420e`, n=3): feature 177 alone (the rock under the bench ego at (0,0); 60 boxes, all tilted 7.2°/7.1°, half sizes up to 54 × 38 m) carries 90-99 % of every delta. Per 684 booms of a bench run:
    - kept obstacles 1711 → 3414-3755;
    - AABB passes, each an exact `structureContainsPoint`, 273k-301k → 728k-935k;
    - boom points unchanged (255,758 vs 255,754).

    So the extra time is rejection work: about 1,300-1,800 more exact tests per frame. Each recomputes the rotation (`structureLocalPoint` calls `structureAxes`, six trig calls).
  - **Fix measured** (`probes/drydock-perf-3`, BASE `b0d2760`, n=3, load under 4; the probe patch is in that folder): the fast path of this plan on the regenerated map.
    - Mismatches against `structureContainsPoint`: 0 of 728,043 (third) and 0 of 935,371 (top).

    | Scene | Variant | `render.cameras` µs | frame mean µs |
    |---|---|---|---|
    | third | old map, today's code | 98.9 | 1600.3 |
    | third | new map, today's code | 167.7 | 1688.3 |
    | third | new map, fast path | 78.8 | 1551.5 |
    | top | old map, today's code | 102.7 | 1590.6 |
    | top | new map, today's code | 205.2 | 1794.1 |
    | top | new map, fast path | 79.2 | 1585.3 |

    With the fast path, the new map's frame mean is below the old map's in both scenes, and both are below the recorded baseline. The old map's run in the same session (1590.6 µs top) matches the baseline (1611.95 µs), so the session is comparable to the gate.
- **Code** (`src/unbound/render/camera_arm.hpp`, `camera_arm.cpp`):
  - `struct CameraObstacle { StructurePrimitive const* structure; StructureBounds bounds; }` (hpp l.78).
  - `cameraObstacles` (public) and the private `boomObstacles` (cpp l.77-99) gather obstacles through the `keep` lambda (`out.push_back({&s, b});`).
  - `boomPointSolid` (cpp l.41-54) rejects by `o.bounds`, then calls `structureContainsPoint(*o.structure, …)`.
  - Callers of `cameraObstacles`: `resolveCameraBoom` (chase and third cameras), `cameraPointClear`, `src/unbound/ui/spectator_camera.cpp` l.257.
- **World functions the fast path mirrors:**
  - `structureLocalPoint(s, p)` (`src/unbound/world/structure_frame.cpp` l.42-49) = `a = structureAxes(s)`, `d = p - centre`, local = `(a.x.x*dx + a.x.y*dy + a.x.z*dz, a.y.x*dx + a.y.y*dy + a.y.z*dz, a.z.x*dx + a.z.y*dy + a.z.z*dz)`.
  - `structureContainsPoint` (`structure_contains.cpp` l.166-172) takes, for `structureTilted(s)` and `k_box`, `boxContains(s, local)`; for an untapered box (`!boxIsTapered(s)`, `world/box_section.hpp`) that is `|l.x| <= half_x_mm && |l.y| <= half_y_mm && |l.z| <= half_z_mm` (l.44-46).
- **Blast radius of a shared-header alternative:** `//src/unbound/world:structure_contains` has 519 dependents and `:structure_frame` 675 (`bazel query 'rdeps(//..., …)'`), so the cached path lives in `render/camera_arm` (63 dependents).
- **Related issues:**
  - ISSUE 26-12-15-20: closed by the orchestrator when the gate passes. Its link is `maps/tools/ta_rocks.py` l.114.
  - ISSUE 26-07-31-02 (b) (camera-arm cost unmeasured): this plan's probe numbers measure it for the booms.

## Design

### Public API sketch (`src/unbound/render/camera_arm.hpp`)

```cpp
#include "src/unbound/world/structure_frame.hpp"

/// \brief A structure of the map a camera test may meet, with its `structureBounds`.
/// \detail `tilted_box` is true iff `structure->kind == StructureKind::k_box`,
///   `structureTilted(*structure)` and `!boxIsTapered(*structure)`; then `axes` equals
///   `structureAxes(*structure)` exactly (each component), and a camera point test against this
///   obstacle uses those axes instead of recomputing them, with the arithmetic of
///   `structureLocalPoint` and the untapered branch of the box test, so it answers exactly as
///   `structureContainsPoint` does. When `tilted_box` is false, `axes` is unspecified.
struct CameraObstacle {
    StructurePrimitive const* structure = nullptr;
    StructureBounds bounds;
    StructureAxes axes{};
    bool tilted_box = false;
};

/// \brief (unchanged text) … in `map.structures` order …
/// \detail Gathering once lets a caller test many points of one box without visiting the map's
///   structures per point. Every obstacle's `tilted_box` and `axes` follow CameraObstacle. Pure.
[[nodiscard]] std::vector<CameraObstacle> cameraObstacles(GameMap const& map, Vec3 const& lo,
                                                          Vec3 const& hi, double clearance_mm);
```

`cameraPointClear` (both overloads) and `resolveCameraBoom` keep their contracts word for word. Their results do not change for any input.

### Implementation (`src/unbound/render/camera_arm.cpp`)

1. **`keep` lambda in `boomObstacles`:** replace `out.push_back({&s, b});` with: build `CameraObstacle o{&s, b}`; when `s.kind == StructureKind::k_box && structureTilted(s) && !boxIsTapered(s)`, set `o.axes = structureAxes(s)` and `o.tilted_box = true`; push `o`.
2. **New private helper in the anonymous namespace**, before `boomPointSolid`:
   ```cpp
   /// \brief Whether `q` lies inside `o`'s structure, surface inclusive: structureContainsPoint,
   ///   with the axes cached on a tilted untapered box.
   /// \detail For `o.tilted_box` the local point is structureLocalPoint's sum, written term for
   ///   term in its order with `o.axes`, and the test is boxContains's untapered branch, so the
   ///   answer equals structureContainsPoint(*o.structure, q) bit for bit.
   bool obstacleContains(CameraObstacle const& o, Vec3 const& q) {
       if (!o.tilted_box) {
           return structureContainsPoint(*o.structure, unbound::Vec3<double>{q.x, q.y, q.z});
       }
       StructurePrimitive const& s = *o.structure;
       double const dx = q.x - s.center_x_mm;
       double const dy = q.y - s.center_y_mm;
       double const dz = q.z - s.center_z_mm;
       StructureAxes const& a = o.axes;
       double const lx = a.x.x * dx + a.x.y * dy + a.x.z * dz;
       double const ly = a.y.x * dx + a.y.y * dy + a.y.z * dz;
       double const lz = a.z.x * dx + a.z.y * dy + a.z.z * dz;
       return std::abs(lx) <= s.half_x_mm && std::abs(ly) <= s.half_y_mm &&
              std::abs(lz) <= s.half_z_mm;
   }
   ```
3. **`boomPointSolid`:** replace the `structureContainsPoint(*o.structure, …)` call with `obstacleContains(o, q)`.
4. **Includes:** `camera_arm.cpp` adds `src/unbound/world/box_section.hpp` and `src/unbound/world/structure_frame.hpp`; `camera_arm.hpp` adds `src/unbound/world/structure_frame.hpp`.
5. **BUILD:** `//src/unbound/render:camera_arm` deps add `//src/unbound/world:structure_frame` (`box_section.hpp` comes with the existing `//src/unbound/world:map_data`).
   - The edge is allowed: `scripts/dependency_rules.txt` l.222 holds `render:camera_arm -> world` (package granularity), so `scripts/dependency-graph.sh --check` needs no new rule.
   - `python3 scripts/unused_deps.py --check` must pass.
6. **Comment discipline:** the helper's comment names the two world functions it mirrors; no history in comments.

### Blast radius

- `camera_arm.hpp` changes: 63 dependents of `//src/unbound/render:camera_arm` (`bazel query 'rdeps(//..., //src/unbound/render:camera_arm)'`) recompile. No change to `world/` headers.
- **Files:**
  - coder: `src/unbound/render/camera_arm.hpp`, `src/unbound/render/camera_arm.cpp`, `src/unbound/render/BUILD.bazel`;
  - tester: `src/unbound/render/camera_arm_test.cc` and its BUILD deps.

  About 15-30 coder turns.

### Derived data

None: no map, kernel hash, snapshot version or baseline changes. The perf baselines stay as recorded, because the gate is meant to pass against them.

## Acceptance criteria

- `CameraObstacle` and `cameraObstacles` match the API sketch; `boomPointSolid` tests through `obstacleContains`.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
- **Before merge, the orchestrator** runs `python3 tools/bench/perf_gate.py check dev --render dgpu` and `--render igpu`, outside the sandbox, with no other build or probe running:
  - both pass on `drydock_top` and `drydock_third`;
  - the dGPU `render.cameras` mean of each Drydock scene is at most that scene's baseline `render.cameras` mean (`tools/bench/baselines/dev-dgpu/<scene>/summary.json`; 112.3 µs for `drydock_top`) plus 15 µs.

  On a pass the orchestrator closes ISSUE 26-12-15-20: it deletes the file and the `# ISSUE 26-12-15-20` link in `maps/tools/ta_rocks.py`. It records the boom measurement under ISSUE 26-07-31-02 (b).

## Test contract (`src/unbound/render/camera_arm_test.cc`)

- **`cameraObstacles` classification**, on a hand-built map with one of each:
  - inputs: an untilted box; a yawed-only box; a box tilted in pitch only, roll only, and both; a tapered tilted box; a tilted wedge; a frustum and a capsule with non-zero pitch_rad;
  - `tilted_box` is true exactly for the three untapered tilted boxes;
  - for those, each of the nine axis components equals `structureAxes(s)`'s exactly (`EXPECT_EQ`, not near).
- **Point test equals the brute oracle:**
  - Oracle: no stencil point (the 15 points of `cameraPointClear`'s contract) lies in `pointInSolidColumn` or in any `map.structures` entry by `structureContainsPoint`, written in the test.
  - On a map of tilted untapered boxes (pitch and roll in (−30°, 30°), yaw any, sizes 0.5-60 m), plus one tapered tilted box and one tilted wedge, with the grid built: both `cameraPointClear` overloads equal the oracle for every point of a quasi-random sample of at least 2,000 points of a box around them.
  - Add points placed exactly on faces, edges and corners of the tilted boxes: each face centre, each edge midpoint and each corner, via `structureWorldPoint` of the local corner, with clearance 0. Surface-inclusive: both equal the oracle.
- **Boom unchanged:** on the same map, `resolveCameraBoom` from 32 bases and headings (pivot 2 m above base, desired 6 m out, clearance and step of the existing tests) returns bit for bit the position a test-local leg march gives with the oracle.
  - The march follows the contract's \detail: samples at k·step, then `b`, and `k_camera_arm_refine_iterations` bisections.
  - At least one boom must be blocked by a tilted box and one must stay clear.
- **Existing cases** stay as they are (`AListGatheredForABoxAnswersLikeThePerPointTest`, `TheStructureGridGivesTheSameBoomAsTheFullScan`, …).
- **Not tested:** timings, the perf gate (the orchestrator runs it), counts of obstacles.
- Smoke scenario: the existing `//:smoke` suite runs the scene viewer and the client on maps with tilted features; no new smoke test.

## Playtest steps

None. Camera positions are unchanged bit for bit (test contract). The frame cost is checked by the perf gate, which the orchestrator runs.

## Sequencing

1. `camera_arm.hpp` struct fields and include, BUILD dep, `boomObstacles` fill. This builds on its own: nothing reads the new fields yet.
2. `obstacleContains` and its use in `boomPointSolid`.

## Out of scope / follow-ups

- **Back-face culling of feature meshes in the main colour pass** (`probes/drydock-perf-3`).
  - Pixel-identical to today: 0 of 2,073,600 pixels differ in both scenes, and culling the front instead differs in 26-30 %, so the winding is outward counter-clockwise.
  - It saved only 31 µs (third) and 65 µs (top) of frame mean on top of the fast path, under the 50 µs bar fixed before the run. Worth a plan if a later map is GPU-bound on rocks.
- **Cached axes for tapered tilted boxes and wedges:** not measured on any map; they keep `structureContainsPoint`.
- **A world-level `structureContainsPoint` with precomputed frames for every caller:** laser and trajectory marches spend ~45 % of instructions there per ISSUE 26-07-31-02. It touches headers with 519-675 dependents, so it is a plan of its own with its own first step.
- **The Drydock centre rock's cover itself** (60 boxes of up to 108 × 76 m tilted 7°): kept; the converter's column fill is not changed by this plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Public API sketched with Doxygen; the equivalence the tester pins is stated in it.
- [x] Every number has a source (`probes/drydock-perf-1` to `-3`; sanity lines passed, no prober fix; round 3's third-scene base delta was below its own window, and its verdicts rest on in-session medians).
- [x] "Current state" claims are cited from files read for this plan.
- [x] Derived data: none.
- [x] No playtest step (nothing a human must judge).
- [x] Issue IDs named exist (`ls docs/issues`).
- [x] No new dependency rule: `render:camera_arm -> world` is already allowed.
- [x] Blast radius filled in (63 dependents); fits the size limit.
- [x] Simulation invariants untouched (render-side only).
- [x] Open questions empty.
