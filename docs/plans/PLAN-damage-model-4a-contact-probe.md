# PLAN-damage-model-4a-contact-probe: a headless probe for landings, wall hits and terrain runs

Status: ready
Pair: low (tool only, one module subtree, no sim, wire or threading change; every decision written down)
Backlog source: docs/backlog/playtest-findings-11-04.md, "gameplay tuning", and the damage model series decided with the developer (`PLAN-damage-model-handover.md`, part 4). Developer, on the probe process: "Yes, do the extra (a and b)".
Concept sources: none. The tool measures, it decides nothing.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Part 4 moves landings, wall hits and terrain contacts onto the two-body contact rule and adds a ski turn. How much armor and speed a landing really costs depends on things paper cannot settle:
- the ski field's few ticks before touch-down;
- its spring;
- gravity on the way down;
- curved terrain.

This plan adds a deterministic headless probe that measures exactly that, through the real `GameServer::tick()`, and prints it as two tables.

It lands on `main` and measures today's rule. A throwaway branch then runs the same probe with the new rule (plan 4-probe), and plan 4b takes its acceptance limits from the two tables.

## Scope

- In:
  1. `course_dims::Sample` gains the agent's armor.
  2. New library `//tools/course_dims:landings` (`landings.hpp/.cpp`):
     - a landing matrix (floor and wall; suits × speeds × angles × ski held or not);
     - two terrain runs (rolling hills, a constant slope; suits × ski held or not);
     - their TSV text.
  3. New binary `//tools/course_dims:contact_probe` printing both tables.
- Out:
  - Any change to the game, physics, or the existing `course_dims` binary and its JSON.
  - Agent-agent crashes. Their new rule is closed form (contact impulse, no manoeuvre) and needs no probe.
  - Rounds bouncing off terrain.
  - The tutorial courses. `//src/unbound/tutorial:tutorial_map_test` already runs them through `course_dims`.

## Current state

Read on main at `7ecd797`.

**`tools/course_dims/maneuvers.hpp`**
- `Sample` (feet mm, `grounded`, `energy`, velocity mm/s, `ski_locked`, `grapple_attached`, defaulted `operator==`) has no armor. `sampleOf` (`maneuvers.cpp:40-56`) fills it from `agent.live`.
- `Maneuver` with `airborne` (placed feet and velocity, no settle) and `runScripted(map, m, controller)`, where the `Controller` returns a `PlayerInputState` per manoeuvre tick.
- `probeMap()`:
  - flat floor at z 0, 2 km × 2 km centred on the origin, 201 × 201 points at 10 m;
  - one box platform x ∈ [−100 m, 0], y ∈ [−50 m, 50 m], top z = 100 m. Its east face at x = 0 is a vertical wall from z 0 to 100 m.
- `k_climb_spot_x_mm` = 500 m, open floor.
- `runScripted` spawns with `spawn_hold` 0 ns (`maneuvers.cpp:101`), so landing damage is not swallowed by a spawn hold.
- `tools/course_dims/BUILD.bazel`: `:maneuvers` (testonly, public), `:course_dims` (binary), `:maneuvers_test` (medium). `rdeps(:maneuvers)`: `:course_dims`, `:maneuvers_test`, `//src/unbound/tutorial:tutorial_map_test`.

**Physics this probe exercises** (unchanged by this plan):
- `src/unbound/physics/body_contacts.cpp:40-57`: every terrain or structure contact goes through `resolveLandingVelocity` (a face with `|n.z| >= k_structure_wall_max_normal_z` = 0.5) or `resolveLandingWallVelocity` (a steeper face; horizontal velocity only). Each adds its removed squared speed to `removed_speed_squared`.
- `physics_world.cpp:867-868`: `landingHitpoints(armor, removed_speed_squared)` is the tick's armor damage. It is quartic in the approach sine and lethal near 53 m/s head on (`impact_damage.hpp`).
- Ski field range `k_ski_range` 500 mm (`physics/constants.hpp:48`).
- Tick 10 ms (`kinematics/tuning.hpp:17`).
- `ControlState::ski_held` engages the ski field (`state/controls.hpp:27,54`).
- Suit capsule radius: light 300 mm, medium 500 mm, heavy 700 mm. Armor 500 / 1500 / 3500 (`common/suit/suits.hpp`).
- Map layers are row-major, y outer and x inner (`world/map_data.hpp:43-55`), with one height and one unit normal per grid point.

## Design

All new code lives in `tools/course_dims/`, namespace `unbound::course_dims`. New target `:landings` (testonly, visibility public) with the same deps as `:maneuvers` plus `:maneuvers`. Binary `:contact_probe` (testonly, `contact_probe.cpp`, deps `:landings`) whose `main` prints:
- `landingsTsv(probeAllLandings(probeMap()))`;
- one empty line;
- `runsTsv(probeAllRuns())`.

**Landing geometry** (surface distance d, surface normal n pointing away from the surface):
- Floor: `probeMap()`'s floor, n = +z, d = feet z.
  - Start feet (`k_climb_spot_x_mm`, 0, `k_probe_clearance_mm`).
  - Start velocity v·(cos θ, 0, −sin θ).
- Wall: `probeMap()`'s platform east face, n = +x, d = feet x − suit radius.
  - Start feet (`k_probe_clearance_mm` + radius, 0, `k_wall_probe_feet_z_mm`).
  - Start velocity v·(−sin θ, cos θ, 0).
- Both: θ is the angle between the velocity and the surface plane (90 = head on). The start is `airborne`, with `max_ticks` = `k_probe_max_ticks`.
- Controller on every tick:
  - `ski_held` as the case says, every other control and intent off;
  - `view_pitch` 0;
  - `view_yaw` = `yawToQuantum(atan2(vy, vx))` of the start velocity's horizontal part, or 0 when that is zero (the floor at 90°).

**Measures**, with `near` the first sample index whose d ≤ `k_probe_near_mm` and `after` = `near + k_probe_after_ticks`:
- `closing_mm_s` = −v·n at sample `near − 1`, the last one outside the ski range plus margin. It is independent of the rule under test.
- `armor_lost` = armor[0] − armor[after], so a wall hit's later 50 m fall does not count.
- `speed_after_mm_s` = |v| at `after`, rounded to whole mm/s.
- `normal_after_mm_s` = v·n at `after`, rounded to whole mm/s.
- `died`: the run ended before `after` (body lost), or armor[after] == 0. Then `armor_lost` = armor[0], and the speeds are 0.

The wall start height (50 m) keeps the floor out of reach for `k_probe_after_ticks`: the body falls under 0.6 m in 0.3 s plus the approach time.

**Terrain runs** on a map from `probeTerrainMap(terrain)`, 401 × 401 points at 5 m (2 km × 2 km centred on the origin, as `probeMap`), no structures, region index built. Height depends on x only:
- `k_rolling`: z(x) = A·(1 − cos(2πx/λ))/2, with A = `k_rolling_amplitude_m` 6 m and λ = `k_rolling_wavelength_m` 120 m.
  - Crest curvature radius is about 122 m, so a 30 m/s body stays on the ground over a crest (v²/R ≈ 7.4 m/s² < g). Today's energy-redirecting rule is what keeps such a body's speed over crests, and that is what part 4 removes.
  - Start: feet at (−600 m, 0, z(−600 m) = 0), a trough. Velocity (30 m/s, 0, 0).
- `k_slope`: z(x) = (1000 m − x)·tan(`k_slope_deg` 15°), falling toward +x.
  - Start: feet at (−900 m, 0, z(−900 m)), velocity 10 m/s along the slope's downhill direction (cos 15°, 0, −sin 15°).
- Normals: the analytic unit normal (−z′(x), 0, 1)/√(1 + z′²) at each grid point.
- Each run is `airborne` (placed, no settle) for `k_run_ticks` = 1000 ticks (10 s). Controller: `ski_held` as the case says, `view_yaw` 0, `view_pitch` 0, nothing else.
- Measures:
  - `speed_start_mm_s` (sample 0);
  - `speed_end_mm_s` (last sample);
  - `speed_min_mm_s` (over the samples after sample 0);
  - `armor_lost` (armor[0] − armor[last]);
  - `airborne_ticks` (samples after sample 0 with `grounded` false).

**Run time:**
- 300 landing runs × 300 ticks plus 12 terrain runs × 1000 ticks is about 100 k single-agent ticks; with `-c opt` it should finish in under a minute.
- Tests must not run the full matrix more than once (see the test contract).

### Public API sketch

```cpp
// tools/course_dims/maneuvers.hpp: Sample gains, after grapple_attached:
    std::int32_t armor = 0;  ///< the agent's live.vitals.armor

// tools/course_dims/landings.hpp
namespace unbound::course_dims {

/// \brief The surface a landing probe approaches: probeMap()'s floor (normal +z, distance = feet
///   z) or its platform's east face at x = 0 (normal +x, distance = feet x minus the suit radius).
enum class ProbeSurface : std::uint8_t { k_floor, k_wall };

/// \brief Approach speeds of the landing matrix, m/s.
inline constexpr std::array<std::int32_t, 5> k_probe_speeds_m_s = {20, 30, 40, 50, 60};
/// \brief Approach angles between velocity and surface plane, degrees (90 = head on).
inline constexpr std::array<std::int32_t, 5> k_probe_angles_deg = {15, 30, 45, 60, 90};
/// \brief Start distance from the surface, mm.
inline constexpr std::int64_t k_probe_clearance_mm = 3000;
/// \brief Surface distance at or below which a sample counts as at the surface, mm: the ski range
///   (500 mm) plus 100 mm, so `closing_mm_s` is read before the ski field acts.
inline constexpr std::int64_t k_probe_near_mm = 600;
/// \brief Ticks after the first near sample at which armor and speed are read.
inline constexpr std::int32_t k_probe_after_ticks = 30;
/// \brief Ticks a landing run lasts.
inline constexpr std::int32_t k_probe_max_ticks = 300;
/// \brief Feet z of a wall probe's start, mm (halfway up the 100 m face).
inline constexpr std::int64_t k_wall_probe_feet_z_mm = 50000;

/// \brief One landing: suit, approach speed (m/s), angle (degrees), ski held, surface.
struct LandingCase {
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t speed_m_s = 0;
    std::int32_t angle_deg = 0;
    bool ski_held = false;
    ProbeSurface surface = ProbeSurface::k_floor;
    friend bool operator==(LandingCase const&, LandingCase const&) = default;
};

/// \brief A landing's measures (see probeLanding).
struct LandingResult {
    LandingCase landing;
    std::int64_t closing_mm_s = 0;
    std::int32_t armor_lost = 0;
    std::int64_t speed_after_mm_s = 0;
    std::int64_t normal_after_mm_s = 0;
    bool died = false;
    friend bool operator==(LandingResult const&, LandingResult const&) = default;
};

/// \brief Flies `c` on `map` through runScripted and measures it.
/// \pre `map` is probeMap(); 0 < c.speed_m_s <= 100; 0 < c.angle_deg <= 90.
/// \detail Start (airborne, placed): floor: feet (k_climb_spot_x_mm, 0, k_probe_clearance_mm),
///   velocity v·(cos θ, 0, −sin θ); wall: feet (k_probe_clearance_mm + the suit's capsule radius,
///   0, k_wall_probe_feet_z_mm), velocity v·(−sin θ, cos θ, 0); v = speed, θ = angle. Every tick's
///   input: ski_held = c.ski_held, view_yaw = yawToQuantum(atan2(vy, vx)) of the start velocity's
///   horizontal part (0 when it has none), view_pitch 0, nothing else. Runs k_probe_max_ticks.
///   With `near` the first sample whose surface distance is <= k_probe_near_mm and
///   `after = near + k_probe_after_ticks`:
///   - closing_mm_s: −dot(velocity, normal) of sample near − 1, rounded (> 0 for every case of the
///     matrix);
///   - armor_lost: sample 0's armor minus sample after's;
///   - speed_after_mm_s / normal_after_mm_s: |velocity| and dot(velocity, normal) of sample after,
///     rounded;
///   - died: the run has no sample `after` or its armor is 0; then armor_lost is sample 0's armor
///     and both speeds 0.
///   Deterministic: the same case gives an equal result.
[[nodiscard]] LandingResult probeLanding(GameMap const& map, LandingCase const& c);

/// \brief probeLanding over the whole matrix, 300 results in this order (outermost first):
///   surface (floor, wall), suit (light, medium, heavy), ski_held (false, true), angle
///   (k_probe_angles_deg order), speed (k_probe_speeds_m_s order).
/// \pre `map` is probeMap().
[[nodiscard]] std::vector<LandingResult> probeAllLandings(GameMap const& map);

/// \brief The terrain of a run probe.
enum class ProbeTerrain : std::uint8_t { k_rolling, k_slope };

/// \brief Rolling-hill amplitude (crest minus trough), m, and wavelength, m.
inline constexpr double k_rolling_amplitude_m = 6.0;
inline constexpr double k_rolling_wavelength_m = 120.0;
/// \brief The slope's angle, degrees.
inline constexpr double k_slope_deg = 15.0;
/// \brief Ticks a terrain run lasts (10 s).
inline constexpr std::int32_t k_run_ticks = 1000;

/// \brief A 2 km x 2 km map centred on the origin, 401 x 401 points at 5 m, row-major (y outer, x
///   inner), no structures, region index built; height depends on x only:
///   k_rolling: z = A(1 − cos(2πx/λ))/2 (A, λ above); k_slope: z = (1000 m − x)·tan(k_slope_deg).
///   Each point's normal is the analytic unit normal (−z'(x), 0, 1)/sqrt(1 + z'(x)²). Pure.
[[nodiscard]] GameMap probeTerrainMap(ProbeTerrain terrain);

/// \brief One terrain run: suit, terrain, ski held.
struct RunCase {
    suit::SuitType suit = suit::SuitType::k_light;
    ProbeTerrain terrain = ProbeTerrain::k_rolling;
    bool ski_held = false;
    friend bool operator==(RunCase const&, RunCase const&) = default;
};

/// \brief A terrain run's measures, speeds in mm/s rounded.
struct RunResult {
    RunCase run;
    std::int64_t speed_start_mm_s = 0;
    std::int64_t speed_end_mm_s = 0;
    std::int64_t speed_min_mm_s = 0;
    std::int32_t armor_lost = 0;
    std::int32_t airborne_ticks = 0;
    friend bool operator==(RunResult const&, RunResult const&) = default;
};

/// \brief Runs `c` on probeTerrainMap(c.terrain) for k_run_ticks through runScripted.
/// \detail Start (airborne, placed): k_rolling: feet (−600 m, 0, 0), velocity (30 m/s, 0, 0);
///   k_slope: feet (−900 m, 0, z(−900 m)), velocity 10 m/s·(cos 15°, 0, −sin 15°). Input every tick:
///   ski_held = c.ski_held, view_yaw 0, view_pitch 0, nothing else. speed_start / speed_end:
///   |velocity| of the first / last sample; speed_min: the least |velocity| over samples 1..last;
///   armor_lost: first armor minus last; airborne_ticks: samples 1..last with grounded false.
///   Deterministic.
[[nodiscard]] RunResult probeRun(RunCase const& c);

/// \brief probeRun over terrain (rolling, slope) x suit (light, medium, heavy) x ski_held (false,
///   true), 12 results in that order (outermost first).
[[nodiscard]] std::vector<RunResult> probeAllRuns();

/// \brief The landing table as text: one header line
///   "surface\tsuit\tski\tangle_deg\tspeed_m_s\tclosing_mm_s\tarmor_lost\tarmor_lost_pct\t"
///   "speed_after_mm_s\tnormal_after_mm_s\tdied"
///   then one line per result in order, every line ending in '\n'. surface "floor" / "wall"; suit
///   as suit::name; ski and died 0 / 1; armor_lost_pct = llround(100 · armor_lost / the suit's
///   armor); every other field a decimal integer. Pure.
[[nodiscard]] std::string landingsTsv(std::span<LandingResult const> results);

/// \brief The run table as text: one header line
///   "terrain\tsuit\tski\tspeed_start_mm_s\tspeed_end_mm_s\tspeed_min_mm_s\tarmor_lost\t"
///   "airborne_ticks"
///   then one line per result in order, every line ending in '\n'. terrain "rolling" / "slope";
///   suit as suit::name; ski 0 / 1; integers decimal. Pure.
[[nodiscard]] std::string runsTsv(std::span<RunResult const> results);

}  // namespace unbound::course_dims
```

### Blast radius

| Header | Target | Dependents (of 1217) |
|---|---|---|
| `tools/course_dims/maneuvers.hpp` (one `Sample` member) | `//tools/course_dims:maneuvers` | 4 (itself, `:course_dims`, `:maneuvers_test`, `//src/unbound/tutorial:tutorial_map_test`) |
| `tools/course_dims/landings.hpp` (new) | `//tools/course_dims:landings` | new leaf |

Expected size:
- 6 files: `maneuvers.hpp`, `maneuvers.cpp`, `landings.hpp`, `landings.cpp`, `contact_probe.cpp`, `BUILD.bazel`;
- one module (`tools/course_dims`);
- about 50 coder turns.

### Derived data

None in the game. The kernel hash, snapshot and info page are untouched. The `course_dims` JSON is unchanged (`Sample` is not in it). MAP.md's `tools/course_dims/` entry gains the probe (orchestrator).

## Acceptance criteria

1. `Sample` has `std::int32_t armor` as its last member. `sampleOf` fills it from `live.vitals.armor`.
2. `tools/course_dims/landings.hpp` declares everything in the API sketch with that Doxygen. `:landings` and `:contact_probe` exist in `tools/course_dims/BUILD.bazel`.
3. `bazel run -c opt //tools/course_dims:contact_probe` prints:
   - the landing header and 300 lines;
   - one empty line;
   - the run header and 12 lines.

   Two runs print byte-identical output. The coder pastes the output into the step's commit message body, as today's baseline.
4. No file outside `tools/course_dims/` changes.
5. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` are green.

## Test contract

Tests sit in `tools/course_dims/landings_test.cc` (`size = "medium"`). Single cases are preferred. At most one test calls `probeAllLandings`, and one calls `probeAllRuns`.

**`Sample::armor`**: the settled sample of a `runManeuver` on `probeMap()` has the suit's full armor (`suit::describe(suit).armor`), for each suit.

**`probeLanding`**
- Determinism: the same case twice gives equal results.
- `closing_mm_s > 0` for every surface, ski held or not.
- Floor, no ski, 90°: `closing_mm_s` is at least the commanded speed in mm/s minus 1 %. Over the 2.4 m to `near`, gravity adds 0.4 to 1.2 m/s, and drag removes at most 0.22 m/s (light at 60 m/s: 1.5e-3/m · v² for 0.04 s).
- For a fixed suit, surface floor, no ski and 90°: `armor_lost` is non-decreasing over the speeds 20 → 60.
- At 60 m/s head on, a light loses armor (`armor_lost > 0` or `died`): both today's rule and the planned one damage there.
- `armor_lost` is between 0 and the suit's armor, and equals it when `died`.
- Wall: the result does not depend on the floor. A wall case's `armor_lost` equals the run's armor at `after` subtracted from its start, and no sample up to `after` has feet z below `k_wall_probe_feet_z_mm − 5000`. The slowest wall approach (20 m/s at 15°) reaches `after` in about 0.76 s and falls about 2.8 m by then.
- Precondition violations (speed 0, angle 0 or above 90, another map): undefined, not tested.

**`probeAllLandings`**: 300 results; the order as documented (check the first, the 151st and the last case); each equals `probeLanding` of its case (spot-check 3).

**`probeTerrainMap`**:
- Grid 401 × 401, cell 5 m.
- Rolling: height 0 at x = 0 and x = −600 m, A at x = λ/2; the normal at a crest is +z.
- Slope: the height falls by 5 m·tan 15° per grid step toward +x, and every normal makes 15° with +z (within float rounding, 1e-5).

**`probeRun`**: determinism; `speed_start_mm_s` equals the commanded start speed within 2 mm/s (rounding of the stored vector); `speed_min_mm_s <= speed_start_mm_s`; `airborne_ticks` within [0, k_run_ticks].

**`landingsTsv` / `runsTsv`**: the header text exactly; one line per result; 11 / 8 tab-separated fields per line; booleans as 0/1; `armor_lost_pct` per the formula (a hand-made result with armor_lost 250 on a light gives 50).

**Smoke**: `probeAllRuns()` gives 12 results whose `runsTsv` has 13 lines.

**Must not be tested**: any measured value of today's rule (armor lost at a given speed, speeds kept, a death threshold). The tool must keep passing when part 4 changes the rule.

## Playtest steps

None: nothing a player sees changes.

## Sequencing

1. `Sample::armor` in `maneuvers.hpp` / `maneuvers.cpp`. Run `bazel test //tools/course_dims/... //src/unbound/tutorial:tutorial_map_test`. Commit "course_dims: samples carry armor".
2. `landings.hpp/.cpp`, `contact_probe.cpp`, the BUILD targets. Run `bazel run -c opt //tools/course_dims:contact_probe` twice and compare. Run `tools/run_tests.sh` and the three gate scripts. Commit "course_dims: landing and terrain-run probe" with the probe output in the commit message body.

Independent of part 5; may run beside it (no shared file).

## Open questions

None.

## Out of scope / follow-ups

The part 4 series:
- **4-probe** (next; written after this lands): a throwaway branch implements the decided part 4 rule (contact rule for landings, walls, crashes and rounds off terrain; the ski turn at 30° per tick; a replacement for the ski lock's attach work) and runs this probe plus the tutorial, ski and half pipe tests. The branch is never merged. Its output and failing tests go to the planner.
- **4b**: the real change, with acceptance limits read off the two tables.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: geometry from `probeMap`, the ski range, suit radii, and the chosen matrix. The rolling crest's ground contact was recomputed (R ≈ 122 m, v²/R ≈ 7.4 m/s² at 30 m/s).
- [x] Every "Current state" claim is cited from code read on `7ecd797`.
- [x] The probe is the deliverable; no premise rests on a measurement this plan does not make. Derived data: none.
- [x] No playtest or issue IDs. No "with tests" in coder steps.
- [x] No new dependency edge outside `tools/course_dims` (same deps as `:maneuvers`).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] No sim change.
- [x] Acceptance criteria and the test contract cover every "In" scope line.
- [x] Open questions empty.
