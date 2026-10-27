# PLAN-tutorial-course-fixes: respawn loadout, letter colours, two leg-A walls, half-pipe bowls, river canyon, crater-wall teleport

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (map layout, legs A-E, tunnel half pipe) plus the developer's round of 2026-10-27 (quoted under Goal).
Concept sources: none beyond the backlog; this plan changes map layout, presentation and two defects, no game rule.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Runs before PLAN-tutorial-armory-gallery (both edit `maps/tutorial_source/gen_tutorial.py`, its baked outputs, `map_test.cc`, `director.*`, `ui/tutorial_view.hpp` and `shell/frame_assembly.*`; never in parallel).

## Goal

The developer's round, verbatim where it decides something:

- "After respawn, sometimes an all-melee loadout is shown (hud and player model, but the actual projectiles are fired)"
- "The glowing letters are fine, but white does not stand out; let the active one glow blue (like the goal boxes) and dimm the ones already done (black instead of white)"
- "Only do two walls for the A leg: first east, second west, shall have 1m of overlap in their N-S coordinate (i.e. Both are a bit longer than now)"
- "The half pipe in the tunnel shall have a rounded entry/exit, not a straight one."
- "the deep canyon shall extend below the East house, we could even have it start (slightly) from the rim of the volcano and let it be the bottom of the valley and continue from there eastwards (like a river flowing from the top)" -- decided: both, the river from the rim now.
- "There was a bug when riding the inner volcano wall that teleported me to the upper floor" -- "on the wall, not directly close to a platform, at least in the middle upwards".

The tutorial is the first thing a new player sees (TARGET: first impressions); a wrong HUD after a respawn, a teleport and a groove that stops a skier dead read as a broken game, and the canyon and river give the course one continuous ski line from the volcano to the east edge.

## Scope

- In:
  1. Respawn loadout: a predicted client keeps an agent's remembered loadout across full snapshots that lack the agent (root cause below).
  2. Letters: the active course letter glows in the goal box blue; letters of finished legs draw black; the others keep their white.
  3. Leg A: two flying walls (first east, second west) overlapping 1 m in y.
  4. Tunnel half pipe: both ends are bowls (quarter spheres) instead of dead ends, with the floor around them closed.
  5. Canyon: the valley floor continues east under the East house to the east map edge; the house's nine supports reach down to the ground under them.
  6. River: a channel from just below the volcano's rim down its north-east flank, joining the valley floor at its north-west corner.
  7. Crater wall teleport: a reproduction test, the physics fix, a regression test.
- Out (non-goals, follow-ups below): the armory (next plan), water or any river look beyond the terrain cut, the letter A's height, sign rim and tag legibility (issue 26-10-27-10), the leg-C bowl's shape, pinch-depth (issue 26-10-27-02).

## Current state

- Respawn bug, established by reading the code: local play runs the client path with `k_simulated_ping_ms` 60 (`app/session.cpp`). Each loop the in-process server ticks, then `server.loadoutChanges()` go straight into `GameClient::setAgentLoadout` (no delay), while snapshots travel the `LoopbackLink` with 30 ms one-way latency. `GameClient::applySnapshot(..., full = true)` erases every remembered loadout whose agent is not in that snapshot (`src/unbound/client/game_client.cpp`, the `std::erase_if(m_loadouts, ...)` block; documented in `game_client.hpp` `setAgentLoadout`: "A full snapshot without that id forgets it"; pinned by `client_actions_test.cc` `AFullSnapshotWithoutTheAgentForgetsItsLoadout`). When a full snapshot (every 20 ticks) was taken while the ego was dead and arrives after the director's respawn delivered the new loadout, the loadout is erased; every later snapshot then leaves the ego with a value-initialised `AgentLoadout` (all slots `k_none`: the HUD and model show melee only) while the server fires the real weapons. A joined client has the same race when a full snapshot is reordered behind the reliable `k_agent_loadouts`.
- Letters: `TutorialView::lit_sign` (`src/unbound/ui/tutorial_view.hpp`) = `CourseMap::lit_sign[active]` (`tutorial/course.hpp`), rows k_leg_a..k_leg_e "A".."E", k_pipe and k_armory "F" (`Step::sign`, `tutorial/steps.hpp`). `shell/frame_assembly.cpp` copies it into `FrameOverlays::lit_signs` -> `FrameScene::lit_signs` (`render/renderer_api.hpp`); `drawSigns` (`render/renderer3d_impl.cpp`) draws a listed sign in its own colour with `GlowLevel::k_bright`. Goal box colour: the literal `RenderColor{0.35F, 0.85F, 1.0F, 1.0F}` in `frame_assembly.cpp`. Letter colour `LETTER_COLOR` (`gen_tutorial.py`), near white.
- Leg A: `WALLS` in `gen_tutorial.py`, three boxes (west x 147.5..148 y 21..33, east x 156..156.5 y 37..49, west x 149.5..150 y 53..63), z `WALL_Z`. Tests: `map_test.cc` `ThreeFlyingWallsAlternateAboutTheirMidline`, `EveryLegAWallLocksARiderOfEverySuitDriftingAlongAndTowardIt`, `TheRoofZoneEndsAtTheEastMostLegAWall`, `TheRoofReachesTheEastMostLegAWall`.
- Half pipe: `half_pipe()`, `groove_straight()`, `groove_bend()`, `bend_strip_edges()`, `tunnel_floor()` in `gen_tutorial.py`. The south lane starts at `TUNNEL_Y0` against the end sill, the north lane ends at `TUNNEL_Y1` inside the cap box (issue nit-26-10-27-01 item (c): "skiing north drives a suit into the cap"). The manifest already supports `"bowl_ends": "start" | "end" | "both"` on a level arc whose sweep is centred below the axis and at most 180 degrees (`world/map_compile_lib.hpp` `bowlEndsFor`); the groove's section (`sweep_start_deg` 270, `sweep_deg` 180) qualifies.
- Valley and East site: `valley_z`, `valley_blend`, `terrain_m` (`gen_tutorial.py`): valley floor `VALLEY_FLOOR_Z` -49 m flat for |y| <= `VALLEY_FLAT_Y` 3 within `VALLEY_X` 18..56; the East site is flattened to `LOWLAND_Z` for x in `EAST_SITE_X`, |y| <= `EAST_SITE_HALF_Y`; supports in `east_building()` run from z 0 to `FLOOR_Z - 1`.
- Crater: `crater_wall()` = a mouth piece plus `CRATER_WALL_SECTORS` 24 abutting solid `z_span` polygon regions on the annulus r 15..21 m, z from the crater floor to `RIM_Z - 0.05`; `spiral_platforms()` add 12 solid z_span sectors inside it. Every abutting pair shares a straight radial edge. STATUS "Non-obvious constraints": "A tick may not depenetrate a body further than its own motion plus one body height: fix the face selection, not a clamp."
- Issues: nit-26-10-27-01 item (c) is fixed by step 4 (the orchestrator ticks it); 26-10-26-17 links stay.

## Design

### 1. Respawn loadout (client)

`GameClient` never forgets a remembered loadout while it lives; a new `GameClient` (map change, rebuild) starts from its `initial` world as today. Delete the erase block in `applySnapshot`. No wire, snapshot or session change. Cost: one `AgentLoadout` per agent id ever delivered to this client, bounded by the map's joiners.

### 2. Letter colours (tutorial, shell, render)

- `ui::TutorialView` gains `done_signs`; the director fills it in `rebuildView`.
- `FrameScene::lit_signs` is replaced by `FrameScene::sign_tints` (`std::vector<SignTint>`); `FrameOverlays::lit_signs` likewise. The renderer stays generic (any sign, any colour); the tutorial colours live in the shell.
- `shell/frame_assembly.hpp`: `k_course_target_color` {0.35, 0.85, 1.0, 1.0} (the goal box's existing colour, now named; the course marker uses it too) and `k_course_done_sign_color` {0, 0, 0, 1} (developer: "black instead of white").
- Edges: none new (`shell -> render`, `shell -> ui`, `tutorial -> ui` exist).

### 3-6. Map (`maps/tutorial_source/gen_tutorial.py`, re-baked outputs)

Numbers are engineering choices unless named otherwise.

- Leg A: `WALLS = [{"x": (156.0, 156.5), "y": (21.0, 42.5)}, {"x": (147.5, 148.0), "y": (41.5, 63.0)}]`, z `WALL_Z` unchanged. The east wall's east face stays at `ROOF_X[1]` 156.5, so the roof and roof zone still end at the east-most wall. Overlap 42.5 - 41.5 = 1.0 m (developer).
- Half-pipe bowls: `R_OUT = HALF_PIPE_R + HALF_PIPE_T`. The south lane runs from `TUNNEL_Y0 + R_OUT`, its first arc record carries `"bowl_ends": "start"`; the north lane ends at `Y_END - R_OUT`, where `Y_END` is the cavity's last sample row (the `y_end` `tunnel_floor` computes today), and its last arc record carries `"bowl_ends": "end"`. So each bowl's outer surface reaches exactly the sill's north face and the cap's south face. `bend_strip_edges()` becomes `strip_edges(bend_r, cap)`: 0, then each next edge b after a with b^2 - a^2 = (bend_r + R_OUT)^2 - (bend_r + HALF_PIPE_R)^2, capped at `cap`; the bends call `strip_edges(BEND_R, TUNNEL_HALF_W)` (unchanged output), the bowls `strip_edges(0.0, R_OUT)`. `tunnel_floor()` adds, per bowl and per side of its lane (u = |x - lane x|), one box per strip [a, b]: x lane +- [a, b] clipped to the tunnel's inner faces `TUNNEL_X +- TUNNEL_HALF_W` (dropped when empty), z `TUNNEL_FLOOR_Z - PIPE_DEPTH` .. `TUNNEL_FLOOR_Z`, y from the tunnel end (`TUNNEL_Y0`, resp. `Y_END`) to the bowl's outer surface at u = b (bowl centre y -+ sqrt(R_OUT^2 - b^2)), styled `TUNNEL_STYLE`. The walkway boxes beside the lanes keep their x ranges and now also cover the shortened lane ends.
- Canyon: new constants `CANYON_FLAT_HALF = 6.0` (twice the valley's flat half, so the y = 0 row of East supports stands on the floor with 5 m clear on each side), `CANYON_WALL = 6.0`, `CANYON_EASE = 12.0`. `canyon_z(x, y, z)`: for x < `VALLEY_X[0]` return z; else c = lerp(VALLEY_FLOOR_Z, z, smoothstep((|y| - CANYON_FLAT_HALF) / CANYON_WALL)); return min(z, lerp(z, c, smoothstep((x - VALLEY_X[0]) / CANYON_EASE))). It runs to the map's east edge; floor height `VALLEY_FLOOR_Z` throughout.
- River: new constants `RIVER_START_DEG = -30.0` (bearing from `CRATER_C`, degrees from +x), `RIVER_DEPTH = 6.0`, `RIVER_FLAT_HALF = 3.0`, `RIVER_WALL = 6.0`, `RIVER_STEP = 1.0`. `river_path()` = the centreline knots, in order: R0 = `CRATER_C` + (R_FLANK + CELL_M) on bearing `RIVER_START_DEG` (= (-231.48, 211.0)), then (-190, 181), (-146, 151), (-100, 118), (-60, 90), (0, 47), (14, 40), (26, 22), (30, 3). `river_floor_m(s)` for arc length s along that polyline: sample the pre-river terrain T at the centreline every `RIVER_STEP` from R0; floor(s) = max(VALLEY_FLOOR_Z, min over samples s' <= s of (T(s') - RIVER_DEPTH)), linear between samples, so the floor never rises downstream and ends on the valley floor (measured: T(0) 126.1 m, floor 120.1; floor 12-15 m along the belt; T at the last knot -49). `river_z(x, y, z)`: d, s = distance to the polyline and the arc length of the nearest point; when d < RIVER_FLAT_HALF + RIVER_WALL and hypot(x - CRATER_C) > R_FLANK + CELL_M, return min(z, lerp(river_floor_m(s), z, smoothstep((d - RIVER_FLAT_HALF) / RIVER_WALL))); else z. Clearances measured: the polyline stays >= 11.4 m from the strip region (x <= STRIP_X_MAX, |y| <= STRIP_BLEND), 22.6 m from the tunnel's centre line, 125 m from the DEEP stand, 42 m from pillar B's centre; the rim (r <= R_FLANK) is never touched.
- `terrain_m` split: the current body up to and including the East site ease becomes `pre_river_m(x, y)` (lru_cached); `terrain_m` = pre_river_m, then `river_z`, then `canyon_z`, then the crater pit override (unchanged, last). `river_floor_m` reads `pre_river_m` only (no recursion). Docstrings state this order.
- East supports: each support's bottom = the lowest `terrain_m` among its 3 x 3 footprint points (centre +- `SUPPORT_HALF` in x and y) - `PILLAR_SEAT_DEPTH`; top `FLOOR_Z - 1` unchanged.
- The 2D strip, the leg-C bowl (x 30..50), pillars, the C-D band, the tunnel and the crater are unchanged by construction; the gen test `test_the_baked_strip_matches_the_profile_to_the_quantum` guards the strip.

### 7. Crater-wall teleport (physics)

Unknown root cause; the developer saw it riding the crater's inner wall, away from platforms, above mid-height. Prime suspect (unverified): a capsule whose footprint crosses the shared radial edge of two abutting solid z_span sectors, where a face between two solid regions is taken as a boundary and the least-penetration choice falls to the region's top (the rim) above mid-height. Order of work is fixed:

1. Reproduce with `tools/course_dims::runScripted` on the tutorial map (sweep in the test contract).
2. Fix the cause in `//src/unbound/world` or `//src/unbound/physics` face selection or depenetration; never a displacement clamp, never a map workaround (merging sectors), per STATUS.
3. Pin the mechanism with a minimal physics test on a map built in the test (no tutorial map).

If the sweep does not reproduce it, the sweep test still lands (it guards the invariant), the coder records the swept ranges in the hand-off, and the orchestrator files an issue; that ends item 7. If the fix changes `k_kernel_identity_hash`, update it in `physics/kernel_identity_test.cc` (snapshot version unchanged: no layout change).

### Public API sketch

```cpp
// src/unbound/client/game_client.hpp
/// \brief Remembers `loadout` for `agent_id` and writes it into that agent now, if present.
/// \detail Every later applySnapshot (full or lean) writes the remembered loadout into the
///   agent with that id before replaying (a snapshot never carries loadouts); an agent with no
///   remembered loadout keeps the snapshot's own value-initialised one. A remembered loadout is
///   kept for this client's lifetime until the next setAgentLoadout for that id: a full
///   snapshot without the agent (dead, departed, or older than this call) does not forget it,
///   so the agent's next appearance in any snapshot carries it.
void setAgentLoadout(std::uint64_t agent_id, AgentLoadout const& loadout);
```

```cpp
// src/unbound/ui/tutorial_view.hpp, TutorialView
/// \brief The map signs drawn as done: indices into the map's signs of CourseMap::lit_sign of
///   every row whose phase precedes the active phase, except the active row's own lit_sign;
///   ascending, each index once. Once completed: every row's lit_sign. Empty before the first
///   lettered row is completed, and outside a tutorial. Never contains lit_sign.
std::vector<std::size_t> done_signs;
```

```cpp
// src/unbound/render/renderer_api.hpp
/// \brief A map sign drawn in another colour this frame (3D only).
struct SignTint {
    /// Index into the map's signs; an index past the map's signs is ignored.
    std::size_t sign_index = 0;
    /// Replaces the sign's own colour for its strokes; alpha ignored (opaque).
    RenderColor color;
    /// True: the strokes glow at GlowLevel::k_bright; false: unlit like an untinted sign.
    bool glow = false;
};
// FrameScene: replaces `lit_signs`.
/// Signs drawn in a tint this frame; a sign not listed draws in its own colour, unlit. When an
/// index is listed more than once the last entry wins. main.cpp-owned like course_markers;
/// buildFrameScene and tools/scene_viewer leave it empty.
std::vector<SignTint> sign_tints;
```

```cpp
// src/unbound/shell/frame_assembly.hpp
/// \brief The colour of the tutorial's goal box edges and of the active course letter.
inline constexpr RenderColor k_course_target_color{0.35F, 0.85F, 1.0F, 1.0F};
/// \brief The colour of a course letter whose leg is done.
inline constexpr RenderColor k_course_done_sign_color{0.0F, 0.0F, 0.0F, 1.0F};
// FrameOverlays: replaces `lit_signs`.
/// The sign tints of a tutorial frame, in this order: one {i, k_course_done_sign_color, false}
/// per TutorialView::done_signs entry i (in its order), then {lit_sign,
/// k_course_target_color, true} when the view sets lit_sign. Empty without a tutorial view.
std::vector<SignTint> sign_tints;
// The course marker (FrameOverlays::course_markers) takes k_course_target_color.
```

`drawSigns`' Doxygen: "drawn in `SignTint::color`, glowing when `glow`, when its index is in `s.sign_tints` (last entry wins), else in the sign's own colour, unlit"; the rim stays black either way.

Map generator (`gen_tutorial.py`, docstrings carry these contracts; `gen_tutorial_test.py` tests them):

```python
def strip_edges(bend_r, cap):
    """u edges of the floor strips beside a groove curve of centre radius bend_r: 0, then each
    next edge b after a with b^2 - a^2 = (bend_r + R_OUT)^2 - (bend_r + HALF_PIPE_R)^2, the last
    capped at cap. A strip [a, b] whose top meets the shell's outer face at u = b stays outside
    the groove's inner face at u = a."""

def river_path():
    """The river's centreline knots (x, y), metres, from R0 (R_FLANK + CELL_M from CRATER_C on
    bearing RIVER_START_DEG) to the valley floor's north-west part."""

def river_floor_m(s):
    """The river floor at arc length s (metres from R0, clamped to the path): max(VALLEY_FLOOR_Z,
    running minimum of pre_river_m - RIVER_DEPTH sampled every RIVER_STEP along the path up to
    s), linear between samples. Never increases with s; equals VALLEY_FLOOR_Z at the last knot."""

def river_z(x, y, z):
    """z with the river cut in: min(z, lerp(floor, z, smoothstep((d - RIVER_FLAT_HALF) /
    RIVER_WALL))) for d < RIVER_FLAT_HALF + RIVER_WALL from the path and more than R_FLANK +
    CELL_M from CRATER_C, floor = river_floor_m at the nearest point; z elsewhere. Never raises z."""

def canyon_z(x, y, z):
    """z with the canyon cut in, for x >= VALLEY_X[0]: c = lerp(VALLEY_FLOOR_Z, z,
    smoothstep((|y| - CANYON_FLAT_HALF) / CANYON_WALL)), eased in over CANYON_EASE from
    VALLEY_X[0]: min(z, lerp(z, c, smoothstep((x - VALLEY_X[0]) / CANYON_EASE))). z for x <
    VALLEY_X[0]. Never raises z."""
```

## Acceptance criteria

1. `GameClient`: after `setAgentLoadout(id, L)`, applying a full snapshot without `id` and then any snapshot with `id` leaves that agent with `L`.
2. Local play: after any number of tutorial respawns (death or K), the HUD weapon rows and the drawn model match the weapons the ego fires (playtest P-MOD-27 step 1).
3. `TutorialView::done_signs` holds exactly the letters of finished legs per its Doxygen in every phase and once completed; `lit_sign` is unchanged.
4. A tutorial frame tints the active letter `k_course_target_color` glowing and every done letter `k_course_done_sign_color` unlit; the goal box keeps the same blue; outside the tutorial no sign is tinted.
5. Leg A has exactly two flying walls; the south one lies east of the north one; the south wall's north end lies 1 m north of the north wall's south end; the roof and roof zone still end at the east-most wall's east face; every suit locks onto each wall (existing physics test, two walls).
6. Both half-pipe ends are bowls; the tunnel floor is closed across the tunnel's width at every point outside the groove's outer surface, bowls included; a rider of every suit skiing along a lane into either end leaves the groove over the bowl without a dead stop.
7. The terrain at y = 0 lies at the valley floor height from `VALLEY_X[0]` to the east map edge; across the canyon east of the valley it is flat for |y| <= `CANYON_FLAT_HALF` and rises monotonically to the surroundings by |y| = `CANYON_FLAT_HALF + CANYON_WALL`.
8. Every East support reaches from at or below the terrain under its whole footprint up to the slab; the slab, rooms, roof and every East test hold.
9. Along the river centreline the terrain never rises downstream (within one height quantum) from R0 to the valley floor; the river starts outside the flat rim; the rim, the strip profile, the tunnel, pillars A-D and the leg-C bowl's ski line (x 40) are unchanged.
10. Crater wall: no tick of a rider riding the crater's inner wall moves its feet vertically by more than its own vertical motion that tick plus one capsule height (test contract), for every suit, both directions, the swept heights and bearings; plus the minimal physics test of the mechanism found.
11. `bazel build //...`, `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`, `gen_tutorial.py --check` all pass.

## Test contract

- `GameClient::setAgentLoadout` (client_actions_test): classes: agent present / absent at the call; later snapshots full / lean, with / without the agent. Replace `AFullSnapshotWithoutTheAgentForgetsItsLoadout` with: remember L for a remote agent, apply a full snapshot without it, then a full and a lean snapshot with it: it carries L. The race itself: remember L after a snapshot S0 (agent absent) was captured, apply S0 after the call, then a snapshot with the agent: it carries L. A newer `setAgentLoadout` replaces L. Do not test the map's internals or memory.
- `done_signs` (director_test): drive the course through every phase (the existing per-phase harness of the `lit_sign` test): `done_signs` equals the union of `CourseMap::lit_sign` of earlier rows minus the active row's, ascending, unique; never contains `lit_sign`; empty before k_leg_a completes; during k_armory it holds A-E and not F; once completed it holds every lettered row's sign. Relations only, no sign index literals.
- `FrameOverlays::sign_tints` (frame_assembly_test): view with `lit_sign` only -> one glowing entry in `k_course_target_color`; with `done_signs` {i, j} and `lit_sign` k -> done entries in order, then the lit one; no tutorial view -> empty; the course marker's colour equals `k_course_target_color`. Do not test the renderer's draw calls.
- `strip_edges` (gen_tutorial_test): starts at 0, strictly increasing, last equals `cap`, every consecutive pair keeps the slack relation; `strip_edges(BEND_R, TUNNEL_HALF_W)` equals today's `bend_strip_edges()` output.
- `river_floor_m`: non-increasing over s; equals `VALLEY_FLOOR_Z` at the path's end; at every sample at least `RIVER_DEPTH` below `pre_river_m` at the centreline or equal to `VALLEY_FLOOR_Z`. `river_z` / `canyon_z`: never raise z (random points, a fixed list); identity outside their reach (beyond the wall, inside R_FLANK + CELL_M of the crater, x < VALLEY_X[0]).
- Map (map_test.cc, from the baked map; read constants from the map or relations, never restate generator literals):
  - Leg A: replace `ThreeFlyingWallsAlternateAboutTheirMidline` with two walls, south one east of the north one, 1 m y overlap; keep the lock test for both walls and the roof tests.
  - Half pipe: both bowl ends present (the baked structures hold the two bowl bends `bowlEndsFor` adds); extend `TheTunnelFloorIsClosedAcrossItsWidth` to sample the bowl ends' surroundings densely (0.25 m) and every point inside a bowl's inner radius is open above the bowl surface. Physics: for every suit, a rider placed on the north lane's axis 20 m before its end, skiing north at 15 m/s with ski held, within 3 s has its feet above `TUNNEL_FLOOR_Z` and never has a tick whose horizontal speed falls below a third of the previous tick's; same for the south lane heading south.
  - Canyon: terrain (top layer, not structures) at y = 0 equals the valley floor from `VALLEY_X[0]` to the east edge every 2 m; at x in {70, 110, 200, 260} it is flat across |y| <= `CANYON_FLAT_HALF` and non-decreasing outward to |y| = flat + wall; `TheValleyFloorLiesBetweenWallsOverFiftyMetresHigh` keeps its kicker side and reads the East slab, not terrain, on its east side (adjust if it sampled terrain).
  - Supports: every box under the slab reaches the slab's underside and its bottom lies at or below the terrain at its footprint's 3 x 3 points.
  - River (gen_tutorial_test.py, which can read the baked layer through `read_png16`): the baked top layer, bilinearly sampled every `CELL_M` along `river_path()` from R0 to the last knot, never rises downstream by more than one `Z_STEP_MM` quantum, and lies at least `RIVER_DEPTH` minus one quantum below `pre_river_m` wherever `river_floor_m` is above `VALLEY_FLOOR_Z`. map_test.cc keeps `TheCraterIsARoundPitInsideAFlatRim` and the strip tests unchanged and passing (they guard rim and strip).
- Crater wall (map_test.cc, `TutorialMapPhysicsTest`): for each suit, both directions, feet heights {60, 90, 120} m above the crater floor, start bearings straddling three sector joints of `crater_wall()` (joint bearings derived from the baked regions, not literals), placed airborne 0.05 m off the inner face with 25 m/s tangential velocity, controller: forward + ski + attach + the side key toward the wall + jet, 300 ticks: for every consecutive sample pair, |dz| <= max(|vz before|, |vz after|) * tick + capsule height of the suit. Plus the minimal physics test of the mechanism (physics or world test target, a hand-built map). Do not pin exact positions or speeds the fix produces.
- Smoke: a local-play-shaped GameClient scenario: a server-side respawn delivers the loadout before an older full snapshot arrives through a `LoopbackLink` with latency; the predicted ego carries the loadout afterwards.
- Not tested: tint colours as literals beyond `k_course_target_color`/`k_course_done_sign_color` identity, canyon/river constants, the river's exact floor heights, render output.

## Playtest steps

- P-MOD-27 Tutorial course fixes (`./play --tutorial`, 3D, 1280x720 and 1920x1080):
  1. From leg B on, die 10 times (fall, K). After each respawn the HUD weapon rows and the held weapons match what fires (Wrong: melee-only rows and empty hands while rounds fly).
  2. Letters: on the roof the A glows the goal box blue; at pillar A the A turns black, B glows blue, C-F stay white; after the armory every letter is black (Wrong: white glow, done letters still white; Over: black letters invisible against the sky -- report whether they still read as letters at night).
  3. Leg A: two walls, first on the east, second on the west, overlapping; light, then medium and heavy (M): chain them to pillar A (Wrong: a gap you cannot bridge; report whether the overlap feels long enough).
- P-MAP-30 Canyon, river, half pipe and crater wall (`/map tutorial`, roam, 3D, light then heavy):
  1. From the volcano rim's south-east edge drop into the river: one channel down the flank and across the belt into the valley's north-west corner, then east along the canyon under the East house between the middle support row and the walls, out to the east edge (Wrong: steps or humps in the bed, a dead end; Over: a cut so deep the flank reads as split).
  2. Tunnel: ski north along the half pipe into its north end: you ride up a rounded bowl and out onto the floor; same southward (Wrong: hard stop or bump at either end).
  3. Crater: ride the inner wall all the way round at about 60, 90 and 120 m in both directions, light and heavy: never lifted onto the rim or a ledge without flying there (Wrong: any teleport).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. Client loadout fix: delete the erase in `applySnapshot`, update the Doxygen, replace the test, add the race test.
2. Letters: `TutorialView::done_signs` + director `rebuildView` + director_test; then `SignTint`/`sign_tints` in renderer_api.hpp, `drawSigns`, frame_assembly (constants, overlays) and their tests in one commit (the renderer field and its producer change together).
3. Leg A walls: generator, re-bake (`python3 maps/tutorial_source/gen_tutorial.py`), map tests.
4. Half-pipe bowls: `strip_edges`, `half_pipe`, `tunnel_floor`, re-bake, tests.
5. Canyon + supports: `pre_river_m` split, `canyon_z`, support bottoms, re-bake, tests.
6. River: `river_path`, `river_floor_m`, `river_z`, re-bake, tests.
7. Crater wall: write the reproduction sweep locally first; commit it together with the physics fix and the minimal physics test (a failing test never lands alone), plus the kernel hash if it moved.

Steps 1, 2 and 7 touch disjoint files from 3-6 and could run in either order; 3-6 are sequential (one generator, one baked output).

## Open questions

None.

## Out of scope / follow-ups

- A river look (water surface, flow), and whether the river's head should hold a flag route; the river is also a ski/jet route to the CORE flag that bypasses the spiral (accepted by the developer).
- Lowering letter A now that leg A has two walls (issue 26-10-27-10 (g)).
- A 0.1 m box (the booth pads) launches a walking suit: a physics defect the next plan hides by removing the pads; worth its own issue.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
