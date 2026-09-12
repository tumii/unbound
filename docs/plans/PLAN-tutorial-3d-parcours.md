# PLAN-tutorial-3d-parcours: the bigger base and the half-circle 3D course home

Status: ready (in progress: sequencing steps 1–7 are committed on the coder's worktree branch `worktree-agent-aa159baec9c4a57c9`, `0bfecc0..0bd9bf3`; **what remains is the "Retune pass" section below, then step 9**)
Backlog source: docs/backlog/extend-tutorial-map.md (part 2 of two plans; part 1 is
[PLAN-tutorial-key-setup.md](PLAN-tutorial-key-setup.md), merged 2026-09-10 `70dc5eb`)
Concept sources: `csvs/unbound - progression.csv` rows "core tutorials: all core mechanics (skiing, jetting, inheritance) have dedicated core tutorials that are (kind-of) obligatory", "tutorials / idea: since the experience in this game is radically different from a mainstream fps, people need to be guided climbing the learning cliff"; `csvs/unbound - movement.csv` rows "direction + 2x jet: dash in that direction (short burst, less energy-efficient but more punch)", "on wall: forward + ski (wallrun/-slide (accelerate up to normal run speed, slide above))", "remark: this implicitely enables you to do loopings (also lateral) given e.g. a tunnel structure", "remark: jets are powerful but not overly economic, meaning you have to use terrain for good speeds/heights", "achivable speeds?: on good routes in ctf >300[kp/h] are achievable"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

Draft lines this plan implements, verbatim: "Second: Map extension -> half circle track back to starting zone."; "The map extension can also only be mocked (very simple rolling hills, some walls to grind, some halfpipes, some checkpoints (zones, 3d cubes) to visit to proceed, e.g., to show the user reached a certain height), we will let a human design it in more detail, once the plan for the map-editor has landed."; "We will need a bit more size in general, so you will extend the 2d part (longer, steeper ramp, longer distance to jump) and add two rooms to the base before we meet the boss."

Developer decisions (2026-09-09): the track has **seven stations plus the exit zone** — leave the base, ski the hills, a dash gate, a grind wall, a half-pipe, a speed gate and a height beacon, then home. Checkpoints are drawn through a **new `FrameScene::course_markers`** field (a translucent box in 3D, an outlined rect in 2D), not by reusing deployables or spawn zones. Everything here is **mocked geometry**: the numbers below are a playable skeleton with an explicit retune allowance, to be replaced by a human-authored track once the map editor lands.

## Goal

The tutorial stops being a 2D corridor: after the key walkthrough the player steps out of the base into a 500 m × 480 m world and rides a half-circle track back to where they spawned — hills to ski, a wall to grind, a pipe to ride, a dash gate, a speed gate and a beacon to jet up to — with a visible cube marking each next checkpoint. The 2D half grows with it: a longer, steeper ramp, a 50 m gap and three rooms in the base instead of one, so the course has room to teach before the boss. `csvs/unbound - progression.csv` wants a dedicated core tutorial for skiing, jetting and inheritance; part 1 gave the player their keys, this gives them the ground to use them on.

## Scope

- In:
  - `maps/tutorial_source/gen_tutorial.py`: the map grows to 271 × 241 cells (542 m × 482 m); the 2D chain is retuned (longer/steeper ramp, 50 m gap); the base gains two rooms; a `track` terrain function plus the parcours structures (grind wall, half-pipe, dash wall) are added.
  - `physics/tutorial_course.hpp`: eight new phases; `sectionSpawn` becomes a 3D point; `zoneIndex`; `checkpointForPhase`; every 2D coordinate shifted to the new layout.
  - `ui/tutorial_view.hpp`: `TutorialMarker`, `TutorialView::marker`, `TutorialGates::side_view` and `TutorialGates::attach`.
  - `app/tutorial_input.hpp`: the two new gates.
  - `app/tutorial_director`: the eight phases' completion rules (checkpoint containment, minimum speed, "has dashed", "has ridden a wall"), the new zone-arrival rule, publishing the active marker; completion moves from `k_keys` to `k_p_exit`.
  - `render:api` `FrameScene::course_markers` + `CourseMarker`; the 2D and 3D draws; `main.cpp` filling it.
  - `world/tutorial_map_test.cc` and `physics/tutorial_course_test.cc` reworked for the new layout, plus new parcours invariants.
- Out (non-goals and follow-ups):
  - Authoring the track for real (shapes, sight lines, decoration) — the draft defers that to a human after the map-editor plan.
  - Any new movement mechanic. The parcours teaches only what `physics` already does: ski, jet, dash, structure attach, pipe ride.
  - An off-screen indicator or compass pointing at the next checkpoint (see Out of scope / follow-ups).
  - Teaching attach *properly* (`bind_attach`, `attach_mode`, `attach_with_ski`): the grind station unlocks the action and names the ski-into-the-wall rule, it does not walk through the config surface.
  - Scoring, timing or rating the parcours (`csvs/unbound - progression.csv` "you get ratings on different tutorials" is a later plan).
  - `play_bounds` for the grown map; skybox; networked tutorial.
  - Minimap legibility on the new terrain (ISSUES "Overview/minimap min-max normalisation crushes bimodal terrain" gets worse here, not better).

## Current state

Everything in [PLAN-tutorial-key-setup.md](PLAN-tutorial-key-setup.md)'s "Current state" plus what that plan lands, which this one assumes:

- `Phase` has 21 values: `k_name` … `k_view_first`, `k_keys`, `k_done`. `k_keys` completes on `TutorialAppState::keys_configured` and is where `m_completed` is set today.
- `phaseAdvanceXMm(Phase) -> std::optional<double>` is the only position rule; `k_building` is `x >= -40000`, `k_gap` is `x >= 56000`, and the ad-hoc landmark constants are gone.
- The map has 10 structures: step, house, ledge, `shore_bank` (one solid box x 54..184, z −44.5..10.5), `shore_plate` (x 54..184, top 14), `corridor_roof`, `tunnel_wall`, `corridor_barrier`, `arena_roof`, `arena_wall`. 211 × 41 cells, x ∈ [−210, 210] m, y ∈ [−40, 40] m. `gen_tutorial.py` holds the named knobs `RAMP_FOOT_X_M`, `RAMP_END_X_M/Z_M`, `KICKER_LIP_X_M/Z_M`, `CLIFF_FOOT_X_M`, `VALLEY_FLOOR_Z_M`, `SHORE_X_M`, `FULL_AMPLITUDE_M`, `REDUCED_AMPLITUDE_M`, `BLEND_HALF_WIDTH_M`, `TERRAIN_SEAT_MARGIN_M`, `SHORE_PLATE_OVERLAP_M`, plus `profile_z_m`, `rampCliffWeight`, `undulation_m`, `terrain_z_m`, `box`, `boxFromTopBottomZ`.
- `sectionSpawnXmm`/`sectionSpawnZmm` are separate scalar tables; `zoneStartPhase`/`zoneEndPhase` group phases by equal `sectionSpawnXmm`; `TutorialDirector::afterTick` advances `m_displayed_zone_start` when `xMm(ego) >= sectionSpawnXmm(active_zone)`.
- `app/session.hpp`: `makeSpawnState(map, x, y, loadout, hold)` (resolves `spawnSurfaceHeight`, which takes the *highest* surface, so it is wrong under a roof) and `makeSpawnStateOnSurface(x, y, surface_z, loadout, hold)`.
- `app/tutorial_input.hpp` `applyTutorialGates` forces `k_attach`, `k_melee_attack` (and `k_throw` before `k_grenades`) false while `!completed`.
- `render/renderer_api.hpp` `FrameScene` already carries `spawn_markers`, `deployables`, `show_spawn_zones`; `render/entity_renderer.hpp` has `addOrientedBox` and `addTranslucentOrientedBox`; `render/renderer.cpp` `drawDeployables` (~790) is the 2D pattern for projecting a world box onto the slice.
- `world/map_compile_lib.cpp` accepts `kind: box | wedge | arc`; an `arc` needs `radius_mm`, `length_mm`, `sweep_deg`, and optionally `sweep_start_deg`, `concave`, `thickness_mm`, `edge`. `maps/rolling_hills_source/rolling_hills.json` is the worked example.
- STATUS "Structure-face attach (wall/pipe wall-ride)": the grab needs the ski key held, a non-overhanging face, and `judgeFreshGrab` (heading into the face, normal speed ≤ 12 m/s). `PlayerState::structure_supported` is the authoritative latch. `PlayerState::dash_flash_ticks` is set to 15 on a dash and rides the wire.

## Design

### 1. The map's new frame

`W = 271`, `H = 241`, `CELL_MM = 2000` → 542 m × 482 m, x ∈ [−270, 270] m, y ∈ [−240, 240] m, still centred on the origin. `Z_ZERO_MM = -60000`, `Z_STEP_MM = 2` (the valley floor drops to −49 m and the seat margin to −52.5 m). Everything the 2D course owns still lives on the `y = 0` line with structures spanning `half_mm.y = 40000` unless stated otherwise.

### 2. The 2D chain, retuned (`gen_tutorial.py` knots, metres)

| knot | old | new | why |
|---|---|---|---|
| plateau (x ≤ −150) | 20 | 20 | unchanged |
| bowl (−120, −90) | 12 | 12 | unchanged |
| bowl exit (−70) | 18 | 18 | unchanged |
| `RAMP_FOOT_X_M` | −18 | **−26** | the ramp starts 4 m past the house instead of 12 m |
| `RAMP_END_X_M`, `RAMP_END_Z_M` | 6, 6 | **6, −2** | 32 m long, 20 m drop → **32.0°** (was 24 m / 12 m / 26.6°): the draft's "longer, steeper ramp" |
| `KICKER_LIP_X_M`, `KICKER_LIP_Z_M` | 14, 10 | **16, 3** | 10 m of 26.6° kicker, unchanged in shape |
| `CLIFF_FOOT_X_M` | 22 | **24** | 8 m of cliff, unchanged in shape |
| `VALLEY_FLOOR_Z_M` | −41 | **−49** | 52 m under the lip, as before |
| `SHORE_X_M` | 50 | **66** | valley floor runs x 24..66; **lip-to-shore is 50 m** (was 40): the draft's "longer distance to jump" |
| shore plate top | 14 | **7** | lip + 4 m, the same relation as today |

Structures on the plate, all `half_mm.y = 40000` unless noted (z in metres):

| name | x span | z span | note |
|---|---|---|---|
| `step` | −165..−163 | 17.65..19.65 | unchanged |
| `house` | −50..−30 | 14.5..24 | unchanged |
| `ledge` | 58..66 | 3..7 | the 8 m overhang west of the plate's own edge, so the shore's lip is a lip and not a ramp (was x 46..54) |
| `shore_bank` | 66..168 | −52.5..3.5 | solid; the plate's support and the valley's east face |
| `shore_plate` | 66..168 | 3..7 | the base floor |
| `arena_bank` | 168..256 | −52.5..3.5 | `center_y 11000`, `half_y 51000` — reaches y = +62 for the exit apron |
| `arena_plate` | 168..256 | 3..7 | same y extent as `arena_bank` |
| `tunnel_wall` | 76..78 | 9.2..57 | the base's west face; entry is only under it |
| `room1_ceiling` | 78..106 | 9.2..11.2 | 2.2 m of clearance over the plate — the block puzzle's ceiling, unchanged in relation |
| `base_roof` | 78..166 | 11..13 | the base's outer roof; rooms 2 and 3 get 4 m of clearance |
| `lintel_a` | 106..108 | 9.2..11 | the doorway between room 1 and room 2: 2.2 m of headroom under it |
| `lintel_b` | 136..138 | 9.2..11 | the doorway between room 2 and room 3 |
| `corridor_barrier` | 166..168 | 9.2..53 | the base's east face; the arena is entered under it |
| `arena_roof` | 168..252 | 27..29 | 20 m of clearance, as today |
| `arena_wall` | 252..256 | 7..27 | the arena's east wall |

Rooms: **room 1** x 78..106 (the ball-launcher blocks and the first shielded block), **room 2** x 108..136 (the second shielded block), **room 3** x 138..166 (the lessons room, empty). The draft's "two rooms to the base".

Deployables (`courseDeployables()`, `half_extents (1000, 40000, 1000)`, `center.z 8000` so each box is 7..9 m — 0.2 m under `room1_ceiling`, the same impassable gap as today):

| id order | x (mm) | hp | shield |
|---|---|---|---|
| blocks 1–3 | 82 000, 86 000, 90 000 | 1 | 0 |
| shielded 1 | 98 000 | 60 | 500 |
| shielded 2 | 120 000 | 60 | 500 |

### 3. The track terrain (`gen_tutorial.py`)

The arc: centre `TRACK_CENTER_M = (30, 0)`, `TRACK_RADIUS_M = 220`. `theta(x, y) = atan2(y - 0, x - 30)` clamped to [0°, 180°]; `r(x, y) = hypot(x - 30, y)`.

`TRACK_KNOTS` (θ°, z m), linear between, clamped outside: `(0, 7) (12, 7) (32, -2) (55, -2) (85, -6) (110, -10) (135, -14) (162, 4) (180, 20)`. The 0..12° plateau matches the base plate's top (7 m) so the exit apron joins it flush; 135° is the bottom of the long downhill the speed gate sits at; 180° is the starting plateau's own height, so the track closes onto the spawn.

`bowlRise(r) = 0.0` for `|r - 220| <= 40`, else `min(40, 0.15 * (|r - 220| - 40))` metres — an 80 m wide corridor with rising shoulders on both sides, so a player cannot cut the circle and cannot wander off the map.

**Superseded by "Retune pass" R2 (2026-09-12): the knots and the last term are replaced there; `bowlRise`, `exitApronWeight` and the blend stay.** Original: `track_z_m(x, y) = trackKnot(theta) + bowlRise(r) + exitApronWeight(x, y) * undulation_m(x, y, FULL_AMPLITUDE_M, FULL_WAVELENGTH_X_M, FULL_WAVELENGTH_Y_M)`, where `exitApronWeight` is 0 within 20 m of the exit apron point (250, 62) and smoothsteps to 1 over the next 15 m — the same fade pattern `rampCliffWeight` already uses, so the ground at the arena plate's north edge is flat 7 m and joins it without a step.

Blending the two terrains: `w = smoothstep((abs(y) - 40) / 20)` clamped to [0, 1]; `terrain_z_m(x, y) = (1 - w) * profile2d(x, y) + w * track_z_m(x, y)`. So |y| ≤ 40 is exactly today's 2D terrain, |y| ≥ 60 is pure track terrain, and the 20 m band between them blends. The south side (y < −40) gets the same treatment: θ clamps to 0° or 180°, `bowlRise` raises it, and the result is a ridge framing the course.

### 4. Parcours structures (`gen_tutorial.py`)

All seated `TERRAIN_SEAT_MARGIN_M` (3.5 m) below the local terrain at their own centre, all placed from the arc: `P(θ) = (30 + 220 cos θ, 220 sin θ)` metres, tangent yaw `θ + 90°`.

| group | count | placement | shape |
|---|---|---|---|
| `dash_wall` | 1 | θ = 55° | box, `half_mm (30000, 2000, 5250)`, yaw 145°, top face 7 m above the local terrain |
| `grind_wall_<i>` | 5 | θ = 62, 68, 74, 80, 86° | box, `half_mm (20000, 1000, 8750)`, yaw θ+90°, top face 14 m above the local terrain |
| `pipe_<i>` | 4 | θ = 90, 96, 102, 108° | `arc`, `radius_mm 8000`, `length_mm 40000`, `sweep_deg 180`, `thickness_mm 500`, `edge "rounded"`, yaw θ+90°, `center_mm.z` = local terrain + 8000 (the pipe floor rests on the ground) |

Nothing else is built: the hills, the downhill and the beacon's height are terrain, not structures.

### 5. `physics/tutorial_course.hpp`

Eight new phases, appended before `k_done`; `k_phase_count` 21 → **29**.

```cpp
/// \detail ... k_p_* are the 3D parcours stations (PLAN-tutorial-3d-parcours), reached in order
///   along the half-circle track from the arena back to the player's first spawn: k_p_leave
///   (out of the base, mouselook), k_p_ski (down the first hills), k_p_dash (over the dash
///   wall), k_p_grind (along the grind wall with ski held), k_p_pipe (through the half-pipe),
///   k_p_speed (through the speed gate above k_speed_gate_min_mm_s), k_p_height (up to the
///   beacon) and k_p_exit (the exit zone beside the start spawn, which completes the course).
enum class Phase : std::uint8_t {
    k_name, /* ... */ k_keys,
    k_p_leave, k_p_ski, k_p_dash, k_p_grind, k_p_pipe, k_p_speed, k_p_height, k_p_exit,
    k_done,
};
```

```cpp
/// \brief A point in the course's world frame, millimetres.
struct CoursePoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
    double z_mm = 0.0;
};

/// \brief Where the ego (re)spawns while `phase` is active: the start of the phase's section.
/// \detail Replaces sectionSpawnXmm/sectionSpawnZmm (y was always 0 while the course was 2D).
///   2D sections, unchanged in meaning and shifted to the new layout: k_name..k_step
///   (-190000, 0, 20000); k_ski, k_bowl_exit (-150000, 0, 20000); k_building (-70000, 0, 18000);
///   k_gap (-40000, 0, 24000) -- the house roof; k_fire..k_lessons (70000, 0, 7000) -- 4 m past
///   the shore plate's west edge; k_boss..k_keys (174000, 0, 7000) -- 6 m inside the arena.
///   Parcours stations spawn at the PREVIOUS station's checkpoint, on the ground: k_p_leave
///   (250000, 50000, z) -- north of `arena_roof`'s own y extent (+-40000), so
///   `spawnSurfaceHeight` resolves to `arena_plate`'s top and not to the roof --, k_p_ski
///   (246000, 46000, z), k_p_dash (216000, 116000, z), k_p_grind
///   (156000, 180000, z), k_p_pipe (50000, 220000, z), k_p_speed (-46000, 206000, z),
///   k_p_height (-126000, 156000, z), k_p_exit (-180000, 68000, z); for every one of those
///   `z_mm` is 0 and `sectionSpawnUsesMapSurface` is true (see below). Pure.
[[nodiscard]] constexpr CoursePoint sectionSpawn(Phase phase);

/// \brief Whether `sectionSpawn(phase)`'s `z_mm` must be ignored and the map's own
///   `spawnSurfaceHeight` used instead.
/// \detail True for every parcours station (k_p_leave..k_p_exit): they stand on open terrain
///   with nothing above them, so the highest surface IS the walkable one. False for every 2D
///   phase, whose sections sit under a roof `spawnSurfaceHeight` would resolve to instead --
///   those keep the explicit `z_mm` and go through app/session.hpp's
///   `makeSpawnStateOnSurface`. Pure.
[[nodiscard]] constexpr bool sectionSpawnUsesMapSurface(Phase phase);

/// \brief The checklist zone `phase` belongs to: 0 for k_name..k_step, 1 for k_ski/k_bowl_exit,
///   2 for k_building, 3 for k_gap, 4 for k_fire..k_lessons, 5 for k_boss..k_keys, then one
///   zone per parcours station (6..13) and 13 again for k_done.
/// \detail Phases in one zone share a `sectionSpawn`. Replaces the old rule of comparing
///   `sectionSpawnXmm` values with `==` -- on the half-circle two stations can share an x
///   without sharing a section (ISSUES "zoneStartPhase/zoneEndPhase compare doubles with ==").
///   `zoneStartPhase`/`zoneEndPhase` are rewritten on top of this and keep their contracts.
/// \pre `static_cast<std::uint8_t>(phase) < k_phase_count`.
[[nodiscard]] constexpr std::uint8_t zoneIndex(Phase phase);

/// \brief A checkpoint volume: an axis-aligned box the ego must be inside, optionally while
///   moving at least `min_speed_mm_s`.
struct CourseCheckpoint {
    CoursePoint center;
    CoursePoint half_extents;
    /// Horizontal-and-vertical speed floor, mm/s; 0 means no speed requirement.
    double min_speed_mm_s = 0.0;
};

/// \brief The checkpoint `phase` completes at, or nullopt when it has no checkpoint.
/// \detail Only the eight parcours stations have one; every 2D phase returns nullopt and keeps
///   its own rule (phaseAdvanceXMm or a counter/event). Each box is a 16 m cube
///   (`half_extents` 8000, 8000, 8000) unless noted. Centres, in phase order: k_p_leave
///   (246000, 46000, terrain + 8000); k_p_ski (216000, 116000, terrain + 8000); k_p_dash
///   (156000, 180000, terrain + 8000); k_p_grind (50000, 220000, terrain + 8000); k_p_pipe
///   (-46000, 206000, terrain + 8000); k_p_speed (-126000, 156000, terrain + 8000) with
///   `min_speed_mm_s` = k_speed_gate_min_mm_s; k_p_height (-180000, 68000, terrain + 14000)
///   -- the beacon, whose lower face is 6 m above the ground so a jump alone cannot enter it;
///   k_p_exit (-190000, 8000, terrain + 8000) beside the course's very first spawn. `terrain`
///   is the baked map's height at that (x, y), pinned by world/tutorial_map_test.cc, and is
///   baked into these constants rather than sampled -- the header must stay physics-free. Pure.
[[nodiscard]] std::optional<CourseCheckpoint> checkpointForPhase(Phase phase);

/// \brief Whether `point` is inside `box` (inclusive on every face). Pure.
[[nodiscard]] constexpr bool checkpointContains(CourseCheckpoint const& box, CoursePoint point);

/// \brief The speed the speed gate demands: 25 m/s (90 km/h) -- comfortably past a light suit's
///   10 m/s run, reached by skiing the 32-degree drop into it, so the gate teaches "use the
///   terrain" (`csvs/unbound - movement.csv`: "jets are powerful but not overly economic,
///   meaning you have to use terrain for good speeds/heights").
inline constexpr double k_speed_gate_min_mm_s = 25000.0;

/// \brief How close (mm, horizontally) the ego must come to a zone's own `sectionSpawn` for the
///   checklist to switch to that zone: 30 m. Replaces the old "ego's x reached the zone's spawn
///   x", which has no meaning on a curved track.
inline constexpr double k_zone_arrival_radius_mm = 30000.0;
```

Shifted 2D constants: `k_boss_x_mm` 172 000 → **244 000**, `k_boss_z_mm` 14 000 → **7 000**, `k_valley_x_min_mm` 16 000 → **18 000**, `k_valley_x_max_mm` 50 000 → **66 000**, `k_block_x_mm` → `{82000, 86000, 90000}`, `k_shielded_block_x_mm` → `{98000, 120000}`. `phaseAdvanceXMm`: `k_step` −150 000, `k_bowl_exit` −70 000, `k_building` −40 000, `k_gap` **68 000** (2 m past the shore plate's west edge at 66 000), `k_room` **94 000**, `k_lessons` **178 000**; `nullopt` for every parcours phase (they use checkpoints).

`weaponsForPhase` / `spawnSlotForPhase` / `meleeVisibleForPhase` / `armVisibleForPhase` / `energyBarVisibleForPhase` / `healthBarsVisibleForPhase`: every parcours phase behaves as `k_keys` does (pistol + disc S in hand, everything visible) — the `>=`-style predicates need no edit beyond covering the new enum values in their switches.

### 6. `ui/tutorial_view.hpp`

```cpp
/// \brief A checkpoint cube the shell draws (render/renderer_api.hpp's FrameScene::course_markers).
/// \detail Plain doubles rather than a render or physics type, so this header stays
///   dependency-free. Millimetres, world frame, axis-aligned.
struct TutorialMarker {
    double center_x_mm = 0.0, center_y_mm = 0.0, center_z_mm = 0.0;
    double half_x_mm = 0.0, half_y_mm = 0.0, half_z_mm = 0.0;
};
```
`TutorialView` gains `std::optional<TutorialMarker> marker;` — the ACTIVE phase's checkpoint, or empty when it has none (every 2D phase, and `k_done`). One target on screen at a time, on purpose.

`TutorialGates` gains:
```cpp
    /// \brief Lets the side-view key (bind_toggle_slice_view) through: true for the three view
    ///   phases and k_keys, and once `completed`; FALSE for every parcours station -- dropping
    ///   to the slice view re-clamps the session's movement heading (main.cpp's
    ///   leave_mouselook publishes clampedTo(slice)), which would strand the player on a curved
    ///   track. `view_toggle` (third <-> first person) stays open throughout.
    bool side_view = false;
    /// \brief Lets k_attach through: true from k_p_grind on. The grind station is where the
    ///   course teaches the structure-face ride (`csvs/unbound - movement.csv`: "on wall:
    ///   forward + ski (wallrun/-slide)").
    bool attach = false;
```
`applyTutorialGates` stops forcing `k_attach` false unconditionally and reads `gates.attach` instead; `k_melee_attack` follows `gates.weapon_select` from `k_view_3d` on (melee becomes visible there already). main.cpp's `bind_toggle_slice_view` handler gains `&& (tutorial_view.gates.side_view || tutorial_view.completed)`.

### 7. `app/tutorial_director`

Completion rules for the eight stations, evaluated in `phaseComplete` after the `phaseAdvanceXMm` branch:

| phase | rule |
|---|---|
| `k_p_leave` | inside `checkpointForPhase(k_p_leave)` |
| `k_p_ski` | inside its checkpoint |
| `k_p_dash` | inside its checkpoint **and** `m_dashed_this_phase` |
| `k_p_grind` | inside its checkpoint **and** `m_wall_ridden_this_phase` |
| `k_p_pipe` | inside its checkpoint |
| `k_p_speed` | inside its checkpoint **and** `|velocity| >= min_speed_mm_s` on the same tick |
| `k_p_height` | inside its checkpoint |
| `k_p_exit` | inside its checkpoint → `m_completed = true`, phase `k_done` |

New director members: `bool m_dashed_this_phase` (set whenever `ego->dash_flash_ticks > 0` while `m_phase == k_p_dash`, cleared on phase entry) and `bool m_wall_ridden_this_phase` (set whenever `ego->structure_supported` while `m_phase == k_p_grind`, cleared on phase entry). Both are per-phase, not cumulative, so a dash performed back in the 2D course does not pay for the dash gate.

`advancePhase()`: the `m_completed` special case moves from `k_keys` to `k_p_exit`; `k_keys` now advances to `k_p_leave` like any other phase.

Respawn/spawn: `applyPhaseEntry` and the death respawn build the body from `sectionSpawn(phase)` — `makeSpawnStateOnSurface(p.x_mm, p.y_mm, p.z_mm, …)` when `!sectionSpawnUsesMapSurface(phase)`, else `makeSpawnState(*map, p.x_mm, p.y_mm, …)`. **The director therefore needs the map again**: `TutorialDirector`'s constructor regains a `GameMap const* map` parameter (`\pre map != nullptr && *map outlives the director`), reverting the 2026-09-06 hygiene removal — record that in ISSUES when it lands.

Zone display: `m_displayed_zone_start` advances when `hypot(ego.x - spawn.x, ego.y - spawn.y) <= k_zone_arrival_radius_mm` for the active zone's `sectionSpawn`, replacing the `x >=` test.

Phase table rows (message + task text; the tutor posts each to chat as today):

| phase | task | message |
|---|---|---|
| `k_p_leave` | "Leave the base" | "The way home is a half circle around the valley. Head north out of the arena and fly through the marker." |
| `k_p_ski` | "Ski the hills" | "Hold {down} going downhill -- gravity is your engine out here. Follow the markers." |
| `k_p_dash` | "Dash over the wall" | "That wall is too tall to jump. Tap a direction twice and hold {jet} to dash over it." |
| `k_p_grind` | "Grind the wall" | "Ski into the long wall and keep {down} held to ride its face. Let go and you drop." |
| `k_p_pipe` | "Ride the pipe" | "Drop into the pipe and ride the walls. Keep your speed." |
| `k_p_speed` | "Hit the speed gate" | "Use the whole hill: you need 90 km/h through this one." |
| `k_p_height` | "Reach the beacon" | "The last marker is up in the air. Jet." |
| `k_p_exit` | "Get home" | "There is your spawn. Fly through the last marker and the tutorial is done." |

### 8. Rendering the checkpoints

`render/renderer_api.hpp`:
```cpp
/// \brief A tutorial checkpoint volume drawn as a see-through box the player passes through.
/// \detail Never solid and never in the sim: physics/tutorial_course.hpp's own containment test
///   is the only truth. Axis-aligned, world millimetres.
struct CourseMarker {
    Vec3d center_mm;
    Vec3d half_extents_mm;
    RenderColor color;
};
…
std::vector<CourseMarker> course_markers;
```
- 2D (`render/renderer.cpp`, beside `drawDeployables`): project the box onto the active slice the same way a deployable's `StructurePrimitive` is projected, stroke a 2 px outline in `color` and fill at alpha 40/255.
- 3D (`render/renderer3d_impl.cpp` via `EntityRenderer::addTranslucentOrientedBox`): one translucent box with the world axes as its basis and `color` at alpha 0.28.
- `main.cpp` fills it from `tutorial_view.marker` with `render::teamTinted`-free colour `{0.35f, 0.85f, 1.0f, 1.0f}` (an engineering choice: no team owns it, and it must not read as a spawn zone's green or a deployable's hitpoint tint). `tools/scene_viewer` leaves it empty.

### Numbers

| number | value | source |
|---|---|---|
| map | 271 × 241 cells of 2 m, `z_zero -60000`, `z_step 2` | engineering: 220 m arc radius + 20 m of shoulder needs y ≤ 240; the arena's east wall at 256 m needs x ≤ 270 |
| arc centre / radius | (30, 0) m / 220 m | the chord from the arena's east end (250, 0) to the course's first spawn (−190, 0): θ = 180° lands exactly on the spawn |
| ramp 32 m / 20 m / 32° | see the knot table | draft "longer, steeper ramp" |
| gap lip→shore 50 m | see the knot table | draft "longer distance to jump" |
| room clearance 2.2 m (room 1), 4 m (rooms 2–3), lintel doorway 2.2 m | see the structure table | room 1 keeps the block/ceiling relation the existing sim invariant (d) pins; a 2.2 m doorway passes a light suit and stops nothing else |
| `bowlRise` 0.15 slope, 40 m corridor half-width, 40 m cap | engineering: an 80 m wide track a player cannot leave, with shoulders too steep to be mistaken for the route |
| `k_speed_gate_min_mm_s` 25 000 | engineering off `physics/suit.hpp` (light run 10 m/s) and `csvs/unbound - movement.csv` "achivable speeds >300 kp/h" — 90 km/h is well past running and well under a good route |
| beacon 14 m above the terrain (lower face 6 m) | engineering off the jet budget: a light suit's ground-effect-boosted straight-up jet peaks ≈18.6 m (`PLAN-tutorial-map` orchestrator note 2026-09-05), so 14 m is reachable from rest with margin, while 6 m of clear air under it rules out the 1 m jump |
| checkpoint cube 16 m | engineering: readable at 200 m and forgiving at ski speed |
| `k_zone_arrival_radius_mm` 30 000 | engineering: one checkpoint cube plus a body length either side |
| grind wall 5 × 40 m × 14 m, pipe 4 × 40 m r 8 m sweep 180° | engineering, mirroring `maps/rolling_hills_source`'s NW speed park (STATUS: "a rounded-edge half-pipe, six walls yaw-stepped 0°→90°, and a 6 m pipe run") — the known-good attach/pipe testbed scale |
| dash wall 7 m tall | engineering: past a 1 m jump and past a standing jet hop, cleared by a dash or a run-up |
| marker colour `{0.35, 0.85, 1.0}` | engineering: unused by the team palette, the spawn zones or `deployableColor` |

## Acceptance criteria

- `bazel build //maps:all` bakes `maps/tutorial.fpsmap` at 271 × 241 cells; `world/tutorial_map_test` passes with: every structure in the table above present at the stated centre/half extents/kind (25 structures: 15 course boxes + `dash_wall` + 5 `grind_wall_<i>` boxes + 4 `pipe_<i>` arcs), the 2D profile knots sampled within 1 mm on the `y = 0` line, `terrain_z` at the arena plate's north edge (250 m, 62 m) within 1 m of the plate top (7 m), every parcours structure's base at least 3 m below the local terrain, every `checkpointForPhase` centre's stated `terrain + n` matching the baked map within 1 m, and `bowlRise` raising the ground at least 10 m at 100 m off the arc.
- `physics/tutorial_course_test` sim invariants: (a) a ski-only run off the kicker never reaches x ≥ 68 000; (b) ski + jet from the lip lands on the plate (x in [68 000, 166 000), grounded) within 15 s; (c) a jet from the valley floor at x = 40 000 never lifts the capsule centre above the plate top; (d) with the five deployables placed, walking east from x = 72 000 never passes x = 81 000 and never rises above the room-1 ceiling, and with the three 1-hp blocks removed never passes x = 97 000; **(e)** a light suit standing under the beacon and jetting straight up from rest enters `checkpointForPhase(k_p_height)` within 3 s; **(f)** the same suit jumping without jet does not.
- `k_phase_count == 29`; `zoneIndex` is non-decreasing over the enum and gives every parcours station its own zone; `zoneStartPhase`/`zoneEndPhase` still satisfy their documented contracts on every phase.
- `sectionSpawn`/`sectionSpawnUsesMapSurface` per the tables; every 2D phase keeps `sectionSpawnUsesMapSurface == false`.
- `checkpointForPhase` returns a value for exactly the eight parcours phases; only `k_p_speed` carries a non-zero `min_speed_mm_s`.
- A director run drives all eight stations: teleporting the ego into each checkpoint completes it, except `k_p_dash` (needs a tick with `dash_flash_ticks > 0` during that phase), `k_p_grind` (needs a tick with `structure_supported` during that phase) and `k_p_speed` (needs `|velocity| >= 25 000 mm/s` on the containment tick). `k_p_exit` sets `completed`, moves to `k_done` and opens every gate.
- A dash performed during `k_p_ski` does not satisfy `k_p_dash`; a wall ride during `k_p_pipe` does not satisfy `k_p_grind`.
- `view().marker` holds the active phase's checkpoint and is empty for every 2D phase and `k_done`.
- `gates.side_view` is false for every `k_p_*` phase and true for `k_view_3d`..`k_keys` and once completed; `gates.attach` is false before `k_p_grind` and true from it on; `applyTutorialGates` masks `k_attach` accordingly.
- The ego dying at a station respawns at that station's `sectionSpawn` on the map's own surface, still free-heading.
- `FrameScene::course_markers` draws in both backends; a scene with an empty list draws nothing; `tools/scene_viewer` still builds and runs.
- `scripts/dependency-graph.sh --check` passes; no new package edge (`ui:tutorial_view` stays dependency-free, `render:api` gains only a struct, `app:tutorial` regains a `world` dep it already declares).
- `docs/KEYS.md`'s Tutorial section records that the side-view key is inert during the parcours and that attach unlocks at the grind station.

## Test contract

Do not test: terrain sample bytes, the PNG, message wording, marker colour or alpha, ImGui/GPU output, the exact θ of a structure, tuning constants as literals beyond the boundary cases named below, the `bowlRise` slope value.

- **`sectionSpawn` / `sectionSpawnUsesMapSurface`** — one case per phase (29 phases, 14 classes); every parcours station uses the map surface, no 2D phase does; y is 0 for every 2D phase and non-zero for every station. A map-backed case per station asserts that `spawnSurfaceHeight(map, x, y)` there is the terrain (or `arena_plate` for `k_p_leave`), never a roof — the trap the 2D sections needed `makeSpawnStateOnSurface` for.
- **`zoneIndex` / `zoneStartPhase` / `zoneEndPhase`** — `zoneIndex` non-decreasing across the enum; phases in one zone share a `sectionSpawn` and phases in different zones do not; `zoneStartPhase(p)`/`zoneEndPhase(p)` are the first/last phase of `zoneIndex(p)` for every phase; the pre-existing 2D groupings are unchanged.
- **`checkpointForPhase` / `checkpointContains`** — a value for exactly eight phases; `checkpointContains` at the box centre (in), at each of the six face centres (in, inclusive), 1 mm outside each face (out), and at a corner (in); a zero-half-extent box contains only its centre.
- **`world/tutorial_map_test`** — every acceptance item in the map bullet, each as its own assertion, plus: the map's cell count and extent; the shore/arena plate and bank spans; the two lintels leaving exactly 2.2 m of headroom over the plate; `room1_ceiling` leaving 0.2 m over a placed block.
- **`physics/tutorial_course_test`** — invariants (a)–(f); each drives `stepWorld` on the baked map from a scripted input sequence, and (a) additionally asserts the run reaches the lip (x ≥ 16 000) so a failure reads as "fell short", not "never skied".
- **`TutorialDirector`** (a `GameServer` on `maps/tutorial.fpsmap`, `data = //maps:tutorial_fpsmap`) —
  - each station completed by placing the ego inside its checkpoint with `resetAgent`, in order, from `k_keys` onward;
  - `k_p_dash` not completed by containment alone; completed once a tick with `dash_flash_ticks = 15` is fed during that phase; a dash during `k_p_ski` does not carry over;
  - `k_p_grind` the same with `structure_supported`;
  - `k_p_speed` not completed at `|velocity| = 24 999 mm/s`, completed at 25 000 (the boundary);
  - `k_p_exit` completing sets `completed`, phase `k_done`, all gates true;
  - `view().marker` per phase; `gates.side_view`/`gates.attach` per phase;
  - death at `k_p_pipe` respawns at `sectionSpawn(k_p_pipe)` after `respawn_delay_s`, on the map's own surface (assert z within 1 m of `spawnSurfaceHeight` + `k_spawn_height_above_ground_mm`);
  - the checklist switches to a station's zone once the ego is within `k_zone_arrival_radius_mm` of that station's spawn, and not before (test at radius + 1 mm and radius − 1 mm).
- **`applyTutorialGates`** — `k_attach` false while `gates.attach` is false and passed through while true; the existing cases unchanged.
- **`FrameScene`** — `buildFrameScene` leaves `course_markers` empty (it is a main.cpp-owned overlay field, like `spawn_markers`); nothing else.
- **Smoke** — one test drives a `TutorialDirector` + `GameServer` from `k_keys` through all eight stations to `k_done` with the ego teleported station to station and the three special conditions supplied, asserting the phase sequence, that `completed` arrives exactly once, and that `view().tasks` shows a single-task zone at every station.

## Playtest steps

Setup: `bazel build //... && bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`; move `configs/active.cfg` and personal configs aside; `./play`. (Or `./play --tutorial` on an already-configured install.)

1. **The longer 2D chain.** The ramp is visibly longer and steeper than before and the valley wider. Ski it and take the kicker with jet: you should just make the shore. Without jet you must fall short. If either fails after three or four honest attempts, note the speed the HUD bar shows at the lip and report it — the ramp/kicker knots are the retune knobs.
2. **Three rooms.** Under the base's roof you now pass through three rooms: the low block room, then a taller room with the second shielded block behind a doorway lintel, then an empty room before the arena. Each room's task ticks as its own checklist zone. You must not be able to jet over the base or squeeze past the lintels.
3. **The boss and the exit.** The boss sits at the far end of the longer arena; kill it, do the three view steps and the key setup as before.
4. **Leaving the base.** The first message points north; a blue cube hangs outside the arena's north side. Walking off the plate's north edge must be a step, not a fall — if there is a drop of more than a metre, that is the exit-apron join and it needs retuning.
5. **The seven stations.** Each in turn: the cube for the *next* station is the only one drawn; passing through it ticks the task and the next cube appears.
   - **Ski**: the first hills should carry you downhill without jetting.
   - **Dash**: the wall must be too tall to jump or hop over; a double-tap direction + jet must clear it. Passing through the cube without dashing must not tick the task.
   - **Grind**: ski into the long wall with the ski key held and ride its face to the far end. Releasing ski drops you.
   - **Pipe**: you should be able to ride up both sides of the pipe.
   - **Speed**: the downhill before it must be long enough to reach 90 km/h by skiing alone. If you cannot, say what you did reach.
   - **Beacon**: jetting straight up from underneath must just reach it; jumping must not.
6. **Out of bounds.** Try to leave the track sideways: the ground must rise steeply enough that the route is obvious, and you must not be able to cut the circle across the middle.
7. **Death and respawn.** Kill yourself (`K`) at three different stations: each puts you back at that station's start, still in the mouselook view with free heading, weapons intact.
8. **The side-view key is inert.** Press the side-view key (default X) at any station: nothing happens (the game must not re-clamp your heading). Third/first person (default Z) must still work. Once the course is complete, X works again.
9. **Home.** The last cube sits beside your very first spawn. Passing through it prints the completion line and unlocks free play. Look back down the valley — you should be able to see the whole 2D course from where you started.
10. **The map in 3D.** Screenshot the track from the beacon looking back: the corridor, the grind wall and the pipe should read as a route, not as scattered boxes.

## Sequencing

1. `maps/tutorial_source/gen_tutorial.py`: the new frame (271 × 241, `z_zero`), the retuned 2D knots and the new base structures. `world/tutorial_map_test.cc` updated for the 2D half only. Green tree, 2D course temporarily out of step with `tutorial_course.hpp`'s coordinates — so do step 2 in the same commit.
2. `physics/tutorial_course.hpp`: the shifted 2D constants (`phaseAdvanceXMm`, `sectionSpawn*`, deployables, boss, valley) + `tutorial_course_test` invariants (a)–(d) restated. The 2D course is playable again here; stop and run it once before going on.
3. `gen_tutorial.py`: `track_z_m`, `bowlRise`, `exitApronWeight`, the terrain blend, and the parcours structures. Map test extended.
4. `physics/tutorial_course.hpp`: `CoursePoint`, `sectionSpawn`, `sectionSpawnUsesMapSurface`, `zoneIndex`, `CourseCheckpoint`, `checkpointForPhase`, `checkpointContains`, the eight new phases. Tests. Needs 3 for the terrain-derived checkpoint z values.
5. `ui/tutorial_view.hpp` `TutorialMarker`/`marker`/`side_view`/`attach`; `app/tutorial_input.hpp`. Tests.
6. `app/tutorial_director`: the map pointer back on the constructor, the eight completion rules, the two per-phase latches, the zone-arrival rule, marker publishing, completion moved to `k_p_exit`. Tests + smoke. Needs 4, 5.
7. `render:api` `CourseMarker` + `FrameScene::course_markers`; the 2D and 3D draws; `main.cpp` filling it and gating the side-view key. Needs 5.
8. **Retune pass R1–R3** (section "Retune pass" below): `gen_tutorial.py` fillets + arc rollers + retuned `TRACK_KNOTS`, regenerated PNG/JSON, `checkpointForPhase` z literals re-derived, `tutorial_map_test` track-knot check reworked, invariants (a)–(f) green, four scene_viewer screenshots. One commit.
9. `scripts/dependency-graph.sh --check`; the orchestrator lands STATUS / ISSUES / PLAYTEST (the four retune playtest steps, and the ten original ones under "for the human map maker") / KEYS / MAP.

Steps 1–2 must land together; 3–4 together; 5 is disjoint from 3–4 and may run in parallel; 7 needs only 5. **This plan cannot start before [PLAN-tutorial-key-setup.md](PLAN-tutorial-key-setup.md) has merged** — it builds on `phaseAdvanceXMm`, on `Phase::k_keys` and on the single-`shore_bank` map.

Retune allowance: the `gen_tutorial.py` knobs named in "Current state" plus the new `TRACK_KNOTS`, `bowlRise` and structure θ values may be adjusted to make invariants (a)–(f) and playtest steps 1, 5 and 6 work; any change must be mirrored in `tutorial_course.hpp` and is kept honest by `world/tutorial_map_test.cc`. The station *count*, their order and the checkpoint semantics may not change.

## Retune pass (developer decision 2026-09-12) — the only work left before merge

The developer loaded the worktree's map (free play, not the tutored run) and ruled: "functional but short and with a sharp edge" on the 2D ramp/kicker, and the track terrain "a bit repetitive (did not read as route)". Valley dimensions are fine. **The map will be handed to the first human map maker as their playground once [PLAN-map-editor-web.md](PLAN-map-editor-web.md) lands, so this pass is bounded: the four items below, nothing else, then merge.** Any further polish is that human's job in the editor. The station count, order and checkpoint semantics stay as specified above.

Verification precondition for everyone (coder, orchestrator, developer): the developer's session may have run against a stale bake. Before judging anything: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/` on the worktree branch, and `tools/scene_viewer --map tutorial` from above the arc to confirm every parcours structure stands on the terrain (world/tutorial_map_test's "base ≥ 3 m below local terrain" assertion is the automated form of the same check).

### R1. Fillet the 2D profile's knots (the "sharp edge")

`profile_z_m` stays piecewise linear between `PROFILE_KNOTS` but gains a C¹ fillet at named knots. For an interior knot `k` with fillet half-width `h_k > 0` and `x ∈ [x_k − h_k, x_k + h_k]`: `t = (x − (x_k − h_k)) / (2 h_k)`, `z = (1 − smoothstep(t)) · L_left(x) + smoothstep(t) · L_right(x)`, where `L_left` is the line through knots `k−1, k` and `L_right` the line through `k, k+1`, both extended. Both lines pass through the knot, so `z(x_k)` equals the knot's own z — `TutorialMapTest.ProfileKnotsSampleWithinTheirUndulationBand` is unchanged. Outside every fillet the profile is the existing linear interpolation.

`PROFILE_FILLET_HALF_WIDTH_M`, keyed by knot x: `−150: 6`, `−120: 6`, `−90: 6`, `−70: 6`, `RAMP_FOOT_X_M (−26): 4`, `RAMP_END_X_M (6): 5`, `KICKER_LIP_X_M (16): 0` (the lip must stay an edge to launch from), `CLIFF_FOOT_X_M (24): 0`, `SHORE_X_M: 0`. Fillets must not overlap (assert it in the generator: `x_k + h_k < x_{k+1} − h_{k+1}` for consecutive knots). With these values the ramp keeps 23 m of straight 32° (x −22..1) and the kicker 5 m of straight 26.6° (x 11..16); the ramp/kicker trough at x = 6 becomes a 10 m bowl instead of a 58.6° kink. Engineering numbers: half-widths are the largest that leave each straight span ≥ 5 m.

Ramp length is **not** extended (the house's east face is at x = −30; the ramp foot is 4 m past it and the draft's "longer" was already met by 24 → 32 m).

Retune knobs if `tutorial_course_test` (a) or (b) fail after R1, in this order, one step at a time: `KICKER_LIP_Z_M` in [2, 4] by 1 m (mirror `k_valley_x_min_mm` only if `KICKER_LIP_X_M` moves — it does not), then the x = 6 fillet half-width in [3, 5]. `SHORE_X_M`, `RAMP_FOOT_X_M`, `RAMP_END_*` and `CLIFF_FOOT_X_M` are frozen for this pass (they cascade into `k_valley_x_max_mm`, the ledge, bank and plate spans and `phaseAdvanceXMm(k_gap)`).

### R2. Track rollers along the arc instead of the x/y undulation (the "repetitive" terrain)

Replace the last term of `track_z_m` — `weight * undulation_m(x, y, FULL_*)` (a sin·cos tile in world x/y, the same 80 × 60 m cell everywhere, which is what reads as repetition and not as a route) — with rollers that are a function of the arc coordinate only, so every crest and trough runs straight across the 80 m corridor and the sequence of them *is* the route:

`s_m = TRACK_RADIUS_M · radians(theta)`; `trackRoller_m(theta) = 5.0 · sin(2π s / 110) + 2.0 · sin(2π s / 41 + 1.0)` (amplitudes and wavelengths in metres, an engineering choice: 7 m combined relief at ~110 m spacing is a hill a light suit skis, 41 m is the texture on top; 1.0 rad is an arbitrary phase so the two never align at the apron).

`stationFlatWeight(theta)`: 0 inside each station's own span, smoothstepping to 1 over the 5° beyond it, so the structures still seat flat and the beacon's jet test stays on level ground: dash `[51°, 59°]`, grind `[58°, 90°]`, pipe `[86°, 112°]`, beacon `[158°, 166°]`, home `[174°, 180°]`. (Spans are the structure placements ±3° and ±4° around the beacon/exit checkpoints.)

`track_z_m(x, y) = trackKnot_z_m(theta) + bowlRise_m(r) + exitApronWeight(x, y) · stationFlatWeight(theta) · trackRoller_m(theta)`. `FULL_*` undulation remains in use on the 2D half; nothing else in `terrain_z_m` changes.

`TRACK_KNOTS` retuned so the speed run is a real downhill (the previous −6 → −14 m over 50° of arc is a 5° slope; 25 m/s is not reachable on it by skiing): `(0, 7) (20, 7) (32, −2) (55, −2) (85, −6) (110, −8) (135, −32) (162, 4) (180, 20)`. That is 24 m down over 96 m of arc (14°) into the speed gate at 135°, then 36 m up over 104 m (19°) to the beacon and 16 m over 69 m (13°) home. The lowest track point (−32 m, minus a 7 m trough) stays 20 m above `Z_ZERO_MM`'s −60 m. Retune knob if the speed gate is still not reachable by skiing from the pipe: the 135° knot down to −44 m (the valley floor's own depth), then — last resort — `k_speed_gate_min_mm_s` down to 20 000 (tests take the boundary from the constant, not from a literal).

Consequences the coder mirrors: every `checkpointForPhase` z literal except `k_p_leave` (`7000`) is re-derived from the regenerated map (`world/tutorial_map_test` pins them within 1 m); `TutorialMapTest`'s track-knot check becomes: at θ = 74°, 99°, 162° (inside station flats) the corridor centre's height is within ±1 m of `trackKnot_z_m`; at θ = 40° and 125° (rollers on) within ±7.1 m. Station spawns (`sectionSpawn`) already resolve z from the map surface and need no change.

### R3. Confirm the parcours structures on the regenerated terrain

After R2 the local terrain under the dash wall, grind wall and pipe moved (rollers are zero there, but the knots changed). `parcoursStructures()` already seats from `terrain_z_m` at the structure's own centre, so only the regenerated JSON changes; the coder confirms with one `tools/scene_viewer --map tutorial` screenshot per station group (dash, grind, pipe, beacon) that nothing floats or is buried past its `TERRAIN_SEAT_MARGIN_M`, and attaches them to the merge for the art critic.

### R4. Land

Tests green (`bazel test //...`), `scripts/dependency-graph.sh --check` green, then sequencing step 9 (docs) by the orchestrator. Do not iterate on look beyond R1–R3.

### Playtest (replaces the ten steps above for this merge; the ten stay as the human map maker's checklist)

Setup as above. Report after each with the HUD speed where asked.

1. **The ramp is a curve.** From the house, ski the ramp: there is no visible kink at the bottom; the lip still launches. Jet + ski makes the shore; ski-only falls short (say the speed at the lip both times).
2. **The track reads as a route.** Leaving the base, the corridor ahead shows crests running across it, not a tiled bump pattern; the shoulders on both sides rise visibly. You should never be unsure which way the course goes.
3. **The speed gate is honest.** From the pipe's end, ski the downhill without jet: the gate at the bottom ticks (say the speed if it does not).
4. **Completion.** One full run `k_p_leave` → `k_done` with the three special conditions (dash, ski-held grind, speed) — "Part 2 complete" prints and free play unlocks. Death at one station respawns at that station.

## Out of scope / follow-ups

- **Course sections as regions with linked spawn zones (developer 2026-09-12, for a backlog draft — `docs/backlog/` is human-owned).** The tutorial's zones (`zoneIndex` + `sectionSpawn`) are an ad-hoc form of a general map concept: a *region* of the map with its own spawn zone(s), entered/captured to become spawnable. The developer wants it generalised for conquest-like modes (a play field that extends as territories are captured, outposts on large CTF maps), representable and editable in the map editor, and the current `play_bounds` folded into it as a per-face "walled off at this face" attribute on region cuboids (which also builds complex regions from several boxes). Touches `world/map_data.hpp` (map format), `server/spawn_select`, `world/play_bounds`, the editor's model, and would let `tutorial_course.hpp`'s zone tables come from the map instead of a constexpr table.
- **Finding the next checkpoint.** A 16 m cube 200 m away is a few pixels. A screen-edge indicator (the `spawn_markers` screen-space path is the closest existing machinery) or a beam of light is the obvious follow-up if the playtest says players get lost.
- **Minimap and map overview on this terrain.** ISSUES already records that min-max normalisation crushes `tutorial`'s bimodal heights; a −52 m valley beside a +60 m shoulder makes it worse.
- **Interior lighting and value separation.** ISSUES "The valley renders near-black" and "Tutorial map reads flat head-on" both apply to the enlarged map; the three-room base is more interior, not less.
- **Rating the run.** `csvs/unbound - progression.csv` wants tutorials to "give a certain rating + unlock cosmetics"; the stations are already timed by tick, so a later plan can score them without new geometry.
- **`play_bounds`.** The grown map has no inset play area; the `bowlRise` shoulders are the only thing keeping a player on the track.
- **The director needs the map again**, undoing the 2026-09-06 hygiene change recorded in ISSUES "Tutorial leftovers (pass 2 + findings pass)". Note it there rather than silently.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (Numbers table; the mocked-geometry choices are named as engineering choices with their reason).
- [x] No new dependency edge violates MAP.md: `ui:tutorial_view` stays dependency-free, `render:api` gains a plain struct, `app:tutorial` re-uses its existing `world` dependency, and no renderer gains an `app` or `ui` edge.
- [x] Simulation invariants hold: `stepWorld` is untouched; the director stays a between-ticks caller of `GameServer`; `checkpointContains` and the course tables are pure constexpr; markers never enter the sim (the containment test on the director side is the only truth); the checkpoint volumes are compared in millimetre doubles on the director side, never inside the fixed-point kernel.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
- Not checked by the planner: nothing was built, baked or measured in this session (planner is read-only). Three numbers carry real retune risk and are called out with their allowance — the ramp/kicker/gap chain (invariants a and b), the speed gate's 25 m/s against the actual downhill, and the beacon's 14 m against the jet budget (invariants e and f). The terrain blend's join at the arena plate's north edge is reasoned from the knot table, not sampled.
