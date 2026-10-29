# PLAN-ski-terminal-speed: suit air drag as a force, and the ski terminal speed written down and checked

Status: in-progress
Pair: normal (a small, fully specified diff, but it changes the sim, may change the kernel hash, and changes how medium and heavy feel everywhere; the draft expected `high`, and the developer decides)
Backlog source: docs/backlog/playtest-findings-10-28.md, bullet "skiing downhill or down-pipe felt too slow -> double check the math, what are the "terminal" velocities (when we do not accelerate anymore when skiing down a slope of a certain angle), and what SHOULD be the terminal velocities (from physics, assuming no friction/taking the games friction values into account)?"
Concept sources:
- guidance/unbound - numbers - armors.csv rows `mass [kg],100,300,700`, `relative air drag,1,2,4`, `#thrusters,2,4,8`, `heigth [m],1.8,2,2.2`.
- guidance/unbound - movement.csv rows `physics? / general,"everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions"`, `on ground: only ski,"omnidirectional friciton minimization, not as effiecient as directional"`, `on ground: direction + ski,"cancel friction in certain direction, i.e. you can steer at the cost of speed"`, `achivable speeds?,"on good routes in ctf >300[kp/h] are achievable (at cost of health and hard to keep, ofc)"`.
- No `guidance/deviation-*.md` touches these rows (`deviation-jump-min-interval.md` is the only movement deviation and covers the jump). This plan *reads* the `relative air drag` row as a relative drag force, so it needs no new deviation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

The playtest said downhill and down-pipe skiing feels too slow. The analysis in planning (below) found two things. First, the sim has no hidden losses: along a slope it does exactly what gravity, air drag and the omni ski friction predict. Second, the per-suit drag is unphysical. The `relative air drag` 1/2/4 row is applied directly as a *deceleration*, so the 700 kg heavy decelerates 4x as hard as the 100 kg light. A drag *force* (area times drag coefficient) gives a deceleration that falls with mass. This plan makes `relative air drag` a relative force, so deceleration = base x relative x (100 kg / mass). It also lowers the base from 2e-6/mm to 1.5e-6/mm (developer decision), so every suit, the light included, gains about 15 % terminal speed. It also writes the ski terminal speed down as a function, and adds tests that hold the sim to that function on uniform slopes and on the shipped skatepark pipe. TARGET's "fast skiing + jetting movement" needs heavier suits that do not stall at running pace on a 10 degree slope.

## Analysis (the written answer the draft asked for)

Along a uniform slope of angle θ the ski layer bears gravity's normal part. In `step()` item 6, gravity minus `b` times its normal component with `b = 1` at the layer; `skiLayerAccel` acts along the normal only. So the only along-slope terms are:

- gravity's tangential part `g sin θ`;
- air drag `-c v²` (`airDragAccel`, every tick, every mode);
- the omni ski friction `-k_ski_friction_coeff * v` (0.01/s), only with ski held and no direction key (`skiOmnidirectionalAccel`). With a direction key (steered) there is no friction along the ski (`applySkiEdge` removes only the across-heading part).

Terminal speed is where they balance: `c v² + f v = g sin θ`, i.e. `v_t = (-f + sqrt(f² + 4 c g sin θ)) / (2c)` (f = 0.01/s omni, 0 steered). Without drag and friction there is no terminal speed: a frictionless slide reaches `sqrt(2 g h)` after a drop `h`. With drag, 90 % of `v_t` takes `0.83 / c` of slope (553 m for the light after this plan), so on map-sized runs the drop height decides more than the angle.

Terminal speed in m/s, steered (omni in brackets), g = 9.81 m/s². "After" is force/mass at base 1.5e-6/mm:

| suit | c now (1/m) | 10° | 20° | 30° | 45° | free fall | c after (1/m) | 10° | 20° | 30° | 45° | free fall |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| light | 0.002 | 29.2 | 41.0 | 49.5 | 58.9 | 70.0 | 0.0015 | 33.7 (30.5) | 47.3 (44.1) | 57.2 (53.9) | 68.0 (64.8) | 80.9 |
| medium | 0.004 | 20.6 | 29.0 | 35.0 | 41.6 | 49.5 | 0.001 | 41.3 (36.6) | 57.9 (53.1) | 70.0 (65.2) | 83.3 (78.4) | 99.0 |
| heavy | 0.008 | 14.6 | 20.5 | 24.8 | 29.4 | 35.0 | 0.000857 | 44.6 (39.1) | 62.6 (57.0) | 75.6 (70.0) | 90.0 (84.3) | 107.0 |

Measured in planning with `scene_trace` (agent 1 placed in the pipe, ski held, no keys), against the closed form:

- pipe_park sloped pipe (1/3 slope = 18.4°, 40 m drop, 126 m), speed at the low end: light 23.8, medium 21.1, heavy 17.8 m/s. Frictionless: 27.9. Drag-only closed form: 24.8 / 22.2 / 18.3. Matches within 4 %, which the omni friction explains.
- skatepark midline pipe (x = 350 m, y 400 to 100 m, floor 300 to 200 m, 1/3 slope, 316 m), today's model: light 32.0 at the exit (integrated with friction: 31.8); heavy goes flat at 18.9 after about 10 s (analytic omni terminal speed 19.1); medium is 25.6 at y = 110 m (analytic 26.6). Frictionless exit: 44.3 m/s. Integrated after this plan (omni): light 33.9, medium 36.2, heavy 36.9 m/s (122 / 130 / 133 km/h).
- Landing rule (`resolveLandingVelocity`, kept fraction `1 - sin⁴`): on straight runs the layer keeps the body off the surface, and the measurements show no loss beyond drag and friction. It is not changed.

So "too slow" has three parts: the heavy and medium drag (fixed here), a base drag the developer wants lower (2e-6 to 1.5e-6/mm, here), and shallow geometry (the tutorial pipe falls 7 m over 76 m, 11.7 m/s frictionless from rest; listed under follow-ups).

Why force/mass: drag force is ½ρ·Cd·A·v², independent of mass; deceleration is force / mass. The suits' frontal areas (height x diameter: 1.08 / 2.0 / 3.08 m²) roughly match 1/2/4, so the row reads as a relative force. Thrusters 2/4/8 are proportional to relative drag 1/2/4, so after this plan every suit has the same level jet top speed, `sqrt(thrustAccel / c)` = 114.0 m/s at the new base. Before it the speeds were 98.7 / 57.0 / 37.3.

## Scope

- In:
  1. `SuitDescription::air_drag` (a deceleration coefficient) is replaced by `relative_air_drag` (the CSV row, an integer drag-force factor) and `suit::airDrag(row)`, which divides by mass. The base is 1.5e-6/mm (was 2e-6/mm). Every reader switches to it.
  2. `skiTerminalSpeed(t, slope_sin, omni)` in `unbound/kinematics/suit.hpp`: the analytic terminal speed above.
  3. Tests: uniform-slope terminal brackets per suit x {10, 20, 30, 45}° x {omni, steered}; a skatepark midline-pipe run per suit (smoke scenario); `airDrag` and `skiTerminalSpeed` contracts.
  4. `tools/info_stats` keeps printing `air_drag_relative` as the CSV factor (1/2/4), so the info page shows the same values.
  5. Kernel identity hash refreshed (every suit's drag changes, the light's included).
- Out (non-goals and follow-ups, do not do):
  - No change to `k_ski_friction_coeff`, the ski layer, the edge rule, the landing rule, landing damage or the jet.
  - No map changes (the tutorial pipe drop, the high-26-10-28-00 bowl exit).
  - No projectile or flag drag change (`physics/projectile.hpp`, `kinematics/flag.hpp` have their own coefficients).
  - No new info-page rows (for example "downhill top speed at 30°"): a follow-up.

## Current state

- `unbound/common/suit/suit_description.hpp`: `PerMilliMeterF64 air_drag; ///< times speed times velocity gives the drag deceleration`. `unbound/common/suit/suits.hpp` rows: light `2e-6 / mm` ("relative air drag 1x the 2e-6/mm base"), medium `4e-6 / mm`, heavy `8e-6 / mm`; the table invariants static_assert includes `d.air_drag <= 0.0 / mm` as a failure.
- Readers of the field (all of them):
  - `src/unbound/physics/physics_world.cpp:913` `airDragAccel(suit_row.air_drag, prev_v)` (every agent, every tick);
  - `unbound/kinematics/suit.hpp` `groundFrictionCoeff` (`(k_run_accel - air_drag * k_run_top_speed²) / k_run_top_speed`, so a flat run still tops out at `k_run_top_speed`);
  - `tools/info_stats/info_stats.cpp:112` `air_drag_relative = row.air_drag / k_suits.front().air_drag` (read by `src/unbound/serve/info_page/make_info_page.py:322`, printed with a `×` suffix);
  - tests `src/unbound/physics/suit_test.cc` (lines 153, 167, 182, 217, 226) and `unbound/common/suit/suits_test.cc:29`.
- `src/unbound/physics/entity.hpp` `airDragAccel(air_drag, v) = -air_drag * |v| * v`: unchanged.
- `src/unbound/physics/physics_world.hpp` `step()` doc item 6 says "plus air drag": it gets the reader's name.
- `unbound/kinematics/suit.hpp`: `k_ski_friction_coeff = 0.01 / s`; `unbound/kinematics/tuning.hpp`: `k_gravity = 9810 mm/s²`, `k_ski_layer = 100 mm`.
- `src/unbound/physics/kernel_identity_test.cc` `k_kernel_identity_hash`: a plan that intends to change sim behaviour may edit it and names the change in its commit message.
- STATUS "Movement" and "Simulation core" describe skiing and contacts; no issue file is closed by this plan.

## Design

- Modules: `//unbound/common:suit` (field and `airDrag`), `//unbound/kinematics:suit` (`groundFrictionCoeff` reader, new `skiTerminalSpeed`), `//src/unbound/physics:sim` (one call site, one doc line), `tools/info_stats` (one readout). No new dependency edge: `kinematics:suit` already depends on `//unbound/common:suit` and `:tuning`. The new test target depends on `:sim`, `:types`, `//src/unbound/world`, `//unbound/common:suit`, `//unbound/kinematics:suit`, `//unbound/kinematics:tuning`, `//unbound/state:*`, `//src/unbound/testing:map_fixtures` (whatever the slope fixture uses) and `data = ["//maps:skatepark_fpsmap"]`, as `cave_sim_test` does with `//maps:cave_fpsmap`.
- No threads, config keys, bindings, wire or map format change. `SuitDescription` is a compiled table and never serialized.
- Numbers:
  - `k_air_drag_per_relative = 1.5e-6 / mm`: developer decision, lowered from the old 2e-6/mm. It is the deceleration coefficient of relative drag 1 at the reference mass: free-fall terminal speed 80.9 m/s (Cd·A ≈ 0.245 m² at ρ 1.225 kg/m³ for 100 kg).
  - `k_air_drag_reference_mass = 100.0 * kg`: the armors CSV light `mass [kg]` (the row whose relative drag is 1).
  - `relative_air_drag`: light 1, medium 2, heavy 4 (armors CSV `relative air drag`).
  - Computing `k_air_drag_per_relative * (relative * mass_ratio)` gives light's coefficient exactly `1.5e-6 / mm` (`1 * (100 kg / 100 kg) = 1.0` exactly).
- Field order: `relative_air_drag` (`U8`) takes `air_drag`'s place in `SuitDescription` (after `thruster_count`). The rows' designated initializers follow it. `U8` matches `thruster_count` and keeps a new float out of `//unbound/common` (ISSUE 26-09-28-15).
- Consequences the developer accepted with the choice (no code acts on them; playtest checks them):
  - every suit's terminal speed rises (table): light by 15 %, medium and heavy by 2x to 3x;
  - every suit's level jet top speed becomes 114.0 m/s;
  - every suit falling from a given height lands faster than before, the heavy most, so landing damage (`armor * (removed v² / k_landing_lethal_speed²)²`) and ram damage rise.

### Public API sketch

`unbound/common/suit/suit_description.hpp`:

```cpp
    U8 thruster_count;
    /// The suit's air drag force relative to the light suit's (armors CSV "relative air drag");
    /// the drag deceleration it causes is `airDrag` (suits.hpp), which divides by mass. > 0.
    U8 relative_air_drag;
```

`unbound/common/suit/suits.hpp` (namespace `unbound::common::suit`, after the table and its static_asserts; the invariant check replaces `d.air_drag <= 0.0 / mm` with `d.relative_air_drag == 0`):

```cpp
/// \brief The drag deceleration coefficient of relative drag 1 at `k_air_drag_reference_mass`:
///   times speed times velocity it gives the drag deceleration.
inline constexpr PerMilliMeterF64 k_air_drag_per_relative = 1.5e-6 / mm;

/// \brief The mass at which relative drag 1 decelerates by exactly `k_air_drag_per_relative`
///   (the light suit's mass).
inline constexpr KilogramF64 k_air_drag_reference_mass = 100.0 * kg;

/// \brief The drag deceleration coefficient of `row`:
///   `k_air_drag_per_relative * (row.relative_air_drag * (k_air_drag_reference_mass / row.mass))`;
///   `airDragAccel(airDrag(row), v)` (physics/entity.hpp) is the drag deceleration at `v`.
/// \pre `row.mass > 0` and `row.relative_air_drag > 0` (table invariants).
/// \detail `relative_air_drag` scales the drag *force* (area times drag coefficient); the
///   deceleration is that force over the mass. So:
///   - it is proportional to `relative_air_drag` at a fixed mass;
///   - it is inversely proportional to `mass` at a fixed relative drag;
///   - `airDrag(row) * row.mass / row.relative_air_drag` is the same for every row
///     (`k_air_drag_per_relative * k_air_drag_reference_mass`);
///   - a row of relative drag 1 at the reference mass gets exactly `k_air_drag_per_relative`
///     (bit for bit).
///   Always > 0. Pure, constexpr.
[[nodiscard]] constexpr PerMilliMeterF64 airDrag(SuitDescription const& row);
```

`unbound/kinematics/suit.hpp` (beside `groundFrictionCoeff`; `groundFrictionCoeff`'s formula and doc read `suit::airDrag(suit::describe(t))` in place of `air_drag`):

```cpp
/// \brief The speed at which `t`, skiing straight down a uniform slope whose angle has sine
///   `slope_sin`, stops accelerating: the non-negative root of
///   `a * v² + f * v = k_gravity * slope_sin`, with `a = suit::airDrag(suit::describe(t))` and
///   `f = k_ski_friction_coeff` when `omni` (ski held, no direction key) or `f = 0` when not
///   (steered along the fall line: no friction along the ski).
/// \pre `t` valid; `0 <= slope_sin <= 1`. Values outside are undefined (not checked).
/// \detail On the ski layer `step()` cancels gravity's normal part and `skiLayerAccel` acts
///   along the normal only, so along the slope only gravity's tangential part, air drag and
///   (omni) the ski friction act. Below the result the body speeds up along the fall line, above
///   it the body slows down. Properties:
///   - 0 at `slope_sin == 0`, for both values of `omni`;
///   - strictly increasing in `slope_sin`;
///   - for `slope_sin > 0` the omni value is strictly below the steered one;
///   - steered at `slope_sin == 1` it is the free-fall terminal speed `sqrt(k_gravity / a)`;
///   - of two suits, the one with the smaller `airDrag` has the greater result at every
///     `slope_sin > 0`.
///   Pure (not constexpr: it takes a square root).
[[nodiscard]] Speed skiTerminalSpeed(suit::SuitType t, double slope_sin, bool omni);
```

`tools/info_stats/info_stats.cpp` `printSuit`: `air_drag_relative` prints `row.relative_air_drag` (same key, same values 1/2/4); its doc line reads "`air_drag_relative` the suit's relative air drag force (`SuitDescription::relative_air_drag`)".

`src/unbound/physics/physics_world.hpp` `step()` item 6: "plus air drag" becomes "plus `airDragAccel(suit::airDrag(row), prev velocity)`".

## Acceptance criteria

1. `SuitDescription` has no `air_drag` member; `relative_air_drag` is 1 / 2 / 4 for light / medium / heavy; `grep -rn '\.air_drag\b' src unbound tools` finds only projectile and flag bodies (`physics.air_drag`, `body.air_drag`).
2. `airDrag(describe(k_light)) == 1.5e-6 / mm` bit for bit; medium is `1.5e-6 * 2 * 100/300`, heavy `1.5e-6 * 4 * 100/700` per mm (within 1e-12 relative).
3. `physics_world.cpp` and `groundFrictionCoeff` read `suit::airDrag`; a flat run of every suit still tops out at `k_run_top_speed` (`FrictionPlusDragAtTopSpeedBalancesRunAccel` holds, rewritten to `airDrag`).
4. `skiTerminalSpeed` exists with the documented properties.
5. For every suit, every slope in {10, 20, 30, 45}°, omni and steered: on the ski layer of a uniform slope, moving down the fall line, the body speeds up from `0.95 x skiTerminalSpeed` and slows down from `1.05 x skiTerminalSpeed` (same `omni` flag as the mode).
6. For every suit, on the shipped skatepark midline pipe (omni, from rest at the high end), the speed at the low end lies in `[0.90, 1.01] x` the drag-only closed form over the travelled path (Test contract), and below `sqrt(2 g Δz)`; `skiing` stays true from the first skiing tick to the low end.
7. `tools/info_stats` output for `air_drag_relative` is unchanged (1, 2, 4).
8. `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check` pass. `k_kernel_identity_hash` is refreshed in step 3 to the value `kernel_identity_test` then reports (every agent's drag changes), and the step-3 commit message names "suit air drag divides by mass, base 1.5e-6/mm".

## Test contract

Tests live in `src/unbound/physics/ski_terminal_test.cc` (new target `ski_terminal_test`, `data = ["//maps:skatepark_fpsmap"]`), `src/unbound/physics/suit_test.cc` and `unbound/common/suit/suits_test.cc`. Seeds and table values are never restated: compute from `suit::describe`, `suit::airDrag`, `k_gravity`, `k_ski_friction_coeff`, `k_ski_layer`.

`suit::airDrag(row)`, over `k_suits`:
- Formula: equals `k_air_drag_per_relative * relative_air_drag * (k_air_drag_reference_mass / mass)` within 1e-12 relative, every row.
- Relation: `airDrag(row) * mass / relative_air_drag` equal across rows (1e-12 relative).
- Mass scaling: a hand-built `SuitDescription` copy of a row with doubled mass gets half the coefficient; with doubled `relative_air_drag`, double.
- Reference: a row of relative drag 1 and mass `k_air_drag_reference_mass` gets exactly `k_air_drag_per_relative` (`EXPECT_EQ` on the value).
- Precondition violations (mass 0, relative 0): undefined; not tested.

`skiTerminalSpeed(t, slope_sin, omni)`, every suit:
- Classes: `slope_sin == 0`, interior (sines of 10, 20, 30, 45°), `slope_sin == 1`.
- `slope_sin == 0` gives 0 for both `omni`.
- Residual: `airDrag * v² + f * v - k_gravity * slope_sin` within 1e-9 relative of `k_gravity * slope_sin`, f per `omni`.
- Monotone in `slope_sin`; omni strictly below steered for `slope_sin > 0`; steered at 1 equals `sqrt(k_gravity / airDrag)` (1e-9 relative).
- Ordering by drag: for each slope, suits sorted by `airDrag` descending have strictly increasing results.
- Out-of-range `slope_sin`: undefined; not tested.

`step()` on a uniform slope (acceptance criterion 5):
- Fixture: a terrain plane descending along +x at θ, at least 200 m along the fall line (`map_fixtures_detail::buildTiltedLayer`, as `ski_step_test.cc`'s `bigSlopeDownX`, but larger), one agent per run.
- Start: feet `k_ski_layer / cos θ` above the plane (on the layer), near the high end, velocity `k * skiTerminalSpeed(t, sin θ, omni)` along the fall line (`(cos θ, 0, -sin θ)`), `ski_held`, view yaw along +x.
- Modes:
  - omni: no direction key;
  - steered: forward held. The start speed is far above `k_ski_min_speed`, so the ski field stays engaged.
- Step 50 ticks; speed = magnitude of velocity.
- Assert, for every suit x θ x mode: k = 0.95 gives a final speed above the initial one; k = 1.05 gives a final speed below it; `skiing` is true on every tick.
- Must not assert exact speeds or a tolerance tighter than the bracket.

Smoke scenario, skatepark midline pipe (acceptance criterion 6):
- Load `maps/skatepark.fpsmap` (like `cave_sim_test.cc` `loadMap`).
- One agent per suit, feet at (350000, 395000, 300400) mm. That is just inside the high end of the pipe at x = +350 m, whose floor falls from z = 300 m at y = 400 m to z = 200 m at y = 100 m.
- View yaw toward -y, ski held, no keys, from rest; `worldSolids` as `step()` receives them. Step until feet y ≤ 100000 mm (cap 3000 ticks; failing to arrive fails the test).
- Let `p0` be the feet at the first tick with `skiing` true and `p1` the feet at arrival; `s = |p1 - p0|`, `sin θ = (p0.z - p1.z) / s`, `c = airDrag(describe(t))`, `v_t = skiTerminalSpeed(t, sin θ, false)`, and the drag-only closed form `v_d = sqrt(v0² e^(-2cs) + v_t² (1 - e^(-2cs)))` with `v0` the speed at `p0`.
- Assert:
  - the arrival speed is in `[0.90 v_d, 1.01 v_d]` (omni friction accounts for the lower margin, about 5 %);
  - the arrival speed is below `sqrt(v0² + 2 k_gravity (p0.z - p1.z))`;
  - `skiing` is true on every tick from `p0` to arrival.
- Must not assert the planning numbers (33.9 / 36.2 / 36.9 m/s) or that one suit beats another here.

Existing tests:
- `suit_test.cc` drag tests take their coefficient from `suit::airDrag(describe(t))`.
- `suits_test.cc:29` checks `relative_air_drag > 0`.
- Any other test that fails after step 3 because medium or heavy now go faster or farther: re-express it as the relation it meant, computed from `airDrag`. If it only pinned a literal outcome of the old drag, delete it (tests enforce behaviour, not tuning). Name every such test in the handover journal.

Never test: the values of `k_air_drag_per_relative`, `k_air_drag_reference_mass`, the 1/2/4 row, or the planning table.

## Playtest steps

Settings: `./play --host`, map `skatepark`, `speed_unit kmh`, no bots needed.

1. **Down-pipe, each suit.** Spawn light, then medium, then heavy. Jet to a midline pipe's high end (the four sloped pipes at x = ±350 m; their high end is at y = ±400 m, floor 300 m), drop in, hold ski, no direction keys, no jets.
   - Correct: at the low end all three read roughly 115 to 140 km/h, the heavy no slower than the light.
   - Wrong (as before): the heavy flattens out near 68 km/h halfway down.
   - Over-corrected: any suit above 160 km/h (the frictionless limit of the 100 m drop).
2. **Steered vs omni.** Repeat step 1 with the heavy holding forward along the pipe.
   - Correct: a little faster than omni.
   - Wrong: slower than omni (that would be a loss in the edge rule).
3. **Open slope feel, heavy.** Ski down any long hill on the upper floor.
   - Correct: the speed keeps building well past running pace (36 km/h) on a 10° slope.
   - Wrong: it stalls near running pace.
4. **Heavy flight.** Heavy, flat ground, dash then jet forward until empty.
   - Correct: it carries speed like a light glide rather than braking hard.
   - Judge whether heavy flight is now too fast for its role (a tuning call, not a defect).
5. **Landing cost.** Drop light and heavy from the same skatepark tower roof onto the upper floor, ski released, no jets.
   - Expected now: both land harder than before. The heavy lands faster and loses a larger share of its armor than the light (before this change it lost a smaller share).
   - Judge whether that is acceptable; the fix, if any, is a separate plan.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. **Add the factor (no behaviour change).**
   - `suit_description.hpp`: add `U8 relative_air_drag;` directly after `air_drag` (keep `air_drag` for now).
   - `suits.hpp`: rows set `.relative_air_drag = 1 / 2 / 4` after `.air_drag`; add `k_air_drag_per_relative`, `k_air_drag_reference_mass` and `airDrag` after the table; extend the invariant static_assert with `d.relative_air_drag == 0` as a failure.
   - Nothing reads `airDrag` yet.
2. **Add `skiTerminalSpeed`** to `unbound/kinematics/suit.hpp`, reading `suit::airDrag` (no behaviour change; deps already present).
3. **Switch the readers and remove the field (the behaviour change).**
   - `physics_world.cpp:913`, `groundFrictionCoeff`, `info_stats.cpp` (`air_drag_relative` from `relative_air_drag`), `physics_world.hpp` item 6 doc, `suit_test.cc`, `suits_test.cc`;
   - delete `air_drag` from `SuitDescription` and from the rows, along with the rows' "relative air drag 1x the 2e-6/mm base" comments;
   - run `tools/run_tests.sh`; fix or re-express failing tests per the Test contract (the light changes too, so light-only tests can fail as well); refresh `k_kernel_identity_hash` and name the change in the commit message.
4. **Tests** (tester, from headers and this plan): `ski_terminal_test` target and file; `airDrag` and `skiTerminalSpeed` contract tests. These can be written in parallel with step 3, against the step-2 headers.

Disjoint from the other open plans in `docs/plans/` except anything that edits `unbound/common/suit/` or `kinematics/suit.hpp`. At the time of writing, none of them does.

Docs at landing (orchestrator):
- STATUS "Movement" gets a line: suit drag deceleration = `airDrag` (1.5e-6/mm x relative 1/2/4 x 100 kg / mass), and the ski terminal speed `skiTerminalSpeed` (`c v² + f v = g sin θ`, f only for omni).
- STATUS "Suits and loadouts": equal level jet top speed.
- PLAYTEST: the steps above as `P-MOV-14` onward.

## Out of scope / follow-ups

- Tutorial leaky pipe (`maps/tutorial_source/gen_tutorial.py` `PIPE_A` (70, -12, 39) to `PIPE_B` (-5, -22.5, 32)): 7 m over 76 m, so 11.7 m/s at most from rest under any drag model. Steepening it is a map change for a backlog item.
- Info page row for the ski terminal speed at a reference slope (`skiTerminalSpeed` makes it one line in `info_stats`).
- Landing and ram damage for faster heavies (playtest step 5 decides whether this is needed).
- Curved-pipe losses (bends, bowls) were not measured beyond high-26-10-28-00; if playtest step 1 passes on straights but corners feel slow, measure the pipe_park U chain the same way.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
