# PLAN-hover-in-place: jet without a direction brakes smoothly to a standstill and holds it

Status: ready
Pair: normal
Backlog source: docs/backlog/jet-animation-and-hover-in-place.md: "hover-in-place jet: key: jet + no direction means / target: try to hover in place => jets apply force to keep ego steady, energy consumption dependent on required acceleration". The draft's thruster animation and hover fan are `PLAN-thruster-preaim-hover-fan` (draft), which builds on step 1 here.
Concept sources: `guidance/unbound - movement.csv` row ",only jet,apply force that cancels gravity (used to hover)". No deviation: the developer wrote the row and means "lets you hover in place" (planner session 2026-11-29). No `guidance/deviation-*.md` or `under-playtest-*.md` touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Jet held with no move key and no up/down key ("hover") cancels gravity today, so the suit keeps its momentum and glides. After this plan, a hover first cancels gravity and spends the rest of the suit's thrust bringing the velocity smoothly to zero (a first-order, overdamped brake that never overshoots), then holds the suit still. A hover costs energy in proportion to the thrust it uses, so a still hover is cheaper than a full burn. Step 1 also adds the shared steering predicate that the thruster pre-aim plan needs on the render side.

## Scope

- In:
  - `//unbound/kinematics:steer` (new leaf): the move-key resolution and walk direction that `physics/agent_drive.cpp` uses today, and the hover gate. `moveKeys`, `walkDirectionFor` and `jetThrust` call it. No behaviour change.
  - `//unbound/kinematics:jet_hover` (new leaf): `hoverJetAccel` (the brake law) and `hoverDrainShare` (the energy share).
  - `jetThrust`'s hover branch returns `hoverJetAccel` and the share; `stepEnergy` drains a jetting tick by that share; `step()` passes it on.
  - The kernel identity hash, if it moves.
- Out:
  - Any thruster drawing, the hover fan or pre-aim (`PLAN-thruster-preaim-hover-fan`).
  - Holding a point in space. Decided: velocity only, no anchor and no new state. A knock moves the suit, and it settles wherever it stops.
  - Directed jets, dashes, the ground effect, the jet initiate/continue gate (`jetEngaged`), the ski lock assist: unchanged. A directed jet keeps the flat drain.
  - The flag carrier rule: `step()` keeps passing `gravity_carried` 0 under a hover (ISSUE 26-09-02-02 stays open and is not touched).
  - Bot changes. The tutorial's hovering heavy (`tutorial/bots.cpp` `hoverInput`) jets with `thrust_z` 0 only while falling; it now brakes and hovers for longer on the same energy. Its script is not retuned.

## Current state

- `physics/agent_drive.hpp`: `MoveKeys {x, f, z, thrust, view_forward, walk, engaged}`; `moveKeys(PlayerControls, MovementConstraint)` resolves the keys (`agent_drive.cpp:38-56`: left/right only one held gives ±1, else 0; same for forward/back; `z = thrust_z`; `view_forward = (cos h, sin h, 0)`, `h = yawFromQuantum(view_yaw)`; `walk = walkDirectionFor(...)`; `engaged = dot(walk, walk) > 1e-9`). `walkDirectionFor` (`agent_drive.cpp:27-36`): clamped gives `slice.direction * move_x`; free heading gives `view_forward * move_f + (view_forward.y, -view_forward.x, 0) * move_x`. Callers: `agent_drive.cpp`, `physics_world.cpp` (2), `ski_step.hpp` (2), tests `agent_drive_test.cc` (17), `animation/arm_layout_test.cc` (7). The declarations stay.
- `jetThrust` (`agent_drive.cpp:87-95`): `hovers = !keys.engaged && keys.z == 0`; a hover returns `accel = (0, 0, k_gravity)` and `clearance_mm = -1`. `JetThrust {accel, hovers, clearance_mm}`.
- `step()` (`physics_world.cpp:~490-500`): `accel = bearingGravity(normal0, gravityBearing(jetting, ...))` (bearing 0 while jetting, so the full `-k_gravity`), plus `jet.accel`, plus air drag; `new_v = prev_v + accel * k_physics_tick`; velocities below `k_zero_velocity_threshold` (5 mm/s, `physics/constants.hpp:16`) are zeroed. `jet_thrust_dir = toStoredNormal(normalized(jet.accel))` while jetting (`physics_world.cpp:678`).
- `stepEnergy(prev, dash_count, jetting, lock_assist_applied, lock_assist_wanted)` (`physics/vitals_step.hpp:54`): a jetting tick adds `llround(k_energy_drain_per_second * tick * 1000)` (= 10000) milli-energy to `jet_drain_millis`, and its whole thousands leave the pool. The lock assist already charges a share `a / (thrustAccel(suit) * tick)` of that rate.
- Numbers (`unbound/kinematics/suit.hpp`, `tuning.hpp`, `guidance/unbound - numbers - armors.csv`): `thrustAccel = thruster_count * 975 N / mass`: light 2 × 975 / 100 = 19.5 m/s², medium 4 × 975 / 300 = 13.0, heavy 8 × 975 / 700 ≈ 11.14. `k_gravity` = 9810 mm/s². `k_physics_tick` = 0.01 s. `k_energy_drain_per_second` = 1000. Pools 1000 / 2000 / 4000. Every suit's `thrustAccel > k_gravity`.
- `//unbound/kinematics:constraint` holds `effectiveConstraint`; `MovementConstraint`, `clampedTo` and `freeHeading` are in `//unbound/state:rules`; `HeldControls` is in `//unbound/state:held_controls`; `yawFromQuantum` is in `//unbound/common:angle`.
- `docs/status/simulation.md` bullet "Jet with ground effect, dash, jump, ...". The orchestrator rewrites it when this lands.

## Design

Modules: `//unbound/kinematics` (two new leaf headers) and `//src/unbound/physics` (`agent_drive`, `vitals_step`, `physics_world`). New edges: `physics -> kinematics` already exists. The new leaves read only `state`, `common` and `kinematics:suit`/`:tuning`, which `scripts/dependency_rules.txt` allows (`kinematics -> state`). No wire or map change, so no snapshot bump.

### Hover law (`hoverJetAccel`)

With `v` the tick-start velocity, `T = thrustAccel(suit)`, `g = k_gravity`, `ẑ = (0, 0, 1)`:
- Wanted brake `b0 = -v / k_hover_brake_time` (250 ms, engineering: overdamped and visibly smooth), except when `|v| <= k_hover_settle_speed` (50 mm/s). Then `b0 = -v / k_physics_tick`, which cancels the rest in one tick, so integer mm/s rounding cannot leave a creep.
  - Above the settle speed the per-tick change is `|v| * 0.04 >= 2` mm/s, so rounding never stalls the decay.
  - Inside the band the one-tick brake needs at most 5000 mm/s², below every suit's spare thrust `sqrt(T² - g²)` (light 16853, medium 8530, heavy 5285). A fall inside the band can be capped for a few ticks and still converges.
- Gravity first, then the brake: `a = g ẑ + s b0` with `s` the largest value in `[0, 1]` for which `|a| <= T`. Solving `|g ẑ + s b0|² = T²` gives `s* = (-g b0.z + sqrt(g² b0.z² + |b0|² (T² - g²))) / |b0|²`, so `s = min(1, s*)`, and `a = g ẑ` when `b0 = 0`. Gravity is always cancelled (hard requirement), and the brake gets what is left, keeping its direction. So a level hover from horizontal speed never changes altitude: `a.z = g` exactly.
- Air drag is not compensated; it only adds braking.

Spare horizontal brake `sqrt(T² - g²)`: light 16.85, medium 8.53, heavy 5.29 m/s². Hand computation from a level 5 m/s, drag left out (drag only shortens it):
- light: capped for 0.05 s, then exponential down to 50 mm/s in 1.11 s: at rest after about 1.16 s, about 630 energy;
- medium: 0.34 s + 0.94 s ≈ 1.27 s, about 1090 energy;
- heavy: 0.70 s + 0.82 s ≈ 1.51 s, about 1430 energy.

Every suit stops inside 2 s with energy to spare (pools 1000 / 2000 / 4000).

### Hover energy (`hoverDrainShare`)

`share = |a| / T`, in `[g / T, 1]`. A jetting tick drains `llround(k_energy_drain_per_second * tick * 1000 * share)` milli-energy: a directed jet passes `share = 1` and gives today's 10000. At a standstill the share is `g / T`: light 0.503, medium 0.755, heavy 0.880. So a still hover lasts about 1.99 s, 2.65 s and 4.54 s on a full pool (today 1, 2 and 4 s). This was decided with the developer.

### Steering predicate (step 1)

`kinematics/steer.hpp` holds the key resolution and walk direction `moveKeys` and `walkDirectionFor` use today, over `HeldControls` (replicated per agent as `AgentLook::held`), so a renderer resolves another agent's steering with the server's own rule. `walkDirectionFor`'s body becomes `return steerWalkDirection(...)`, and `moveKeys` builds its `x, f, z, view_forward` from `steerAxes(heldOf(controls))` and `steerViewForward(controls.view_yaw)`. `jetThrust`'s gate becomes `jetHovers(keys.walk, keys.z)`. Outputs stay bit for bit the same.

### Public API sketch

`unbound/kinematics/steer.hpp`, target `//unbound/kinematics:steer` (deps `//unbound/state:held_controls`, `//unbound/state:rules`, `//unbound/common:angle`, `//unbound/common:vec3`):

```cpp
/// \brief The held move keys as axes: `x` +1 right only, -1 left only, 0 with neither or both;
///   `f` +1 forward only, -1 back only, 0 with neither or both; `z = held.thrust_z`.
struct SteerAxes {
    double x = 0.0;
    double f = 0.0;
    double z = 0.0;
};

/// \brief The axes of `held` (as `SteerAxes` documents). Reads only the four move keys and
///   `thrust_z`. Pure.
[[nodiscard]] constexpr SteerAxes steerAxes(HeldControls const& held);

/// \brief The horizontal unit view heading of `view_yaw`: `(cos h, sin h, 0)`, `h =
///   yawFromQuantum(view_yaw)`; yaw 0 faces +x, 16384 faces +y. Pure.
[[nodiscard]] Vec3<double> steerViewForward(std::uint16_t view_yaw);

/// \brief The horizontal walk direction of `(move_x, move_f)` under `constraint`.
/// \detail Clamped: `slice.direction * move_x` (`move_f` and `view_forward` ignored). Free
///   heading: `view_forward * move_f + (view_forward.y, -view_forward.x, 0) * move_x`. Not
///   normalised: a free-heading diagonal of unit axes has length sqrt 2. Pure.
[[nodiscard]] Vec3<double> steerWalkDirection(MovementConstraint const& constraint,
                                              Vec3<double> const& view_forward, double move_x,
                                              double move_f);

/// \brief Whether a burning jet with walk direction `walk` and vertical axis `z` is a hover:
///   `dot(walk, walk) <= 1e-9 && z == 0`. Pure.
[[nodiscard]] constexpr bool jetHovers(Vec3<double> const& walk, double z);
```

`unbound/kinematics/jet_hover.hpp`, target `//unbound/kinematics:jet_hover` (deps `:suit`, `:tuning`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:vec3`):

```cpp
/// \brief The time constant of the hover brake: above the settle speed the wanted velocity
///   change per second is `-v / k_hover_brake_time`. Engineering (overdamped, visibly smooth).
inline constexpr SecondF64 k_hover_brake_time = 0.25 * s;

/// \brief At or below this speed the hover brake cancels the whole velocity in one tick.
///   Engineering: above it one tick's brake is at least 2 mm/s, so mm/s rounding cannot stall it.
inline constexpr Speed k_hover_settle_speed = 50.0 * mm / s;

/// \brief The jet acceleration of a hover of `suit` moving at `velocity` (gravity not included):
///   gravity cancelled first, the rest of the suit's thrust braking toward zero velocity.
/// \pre `suit` valid. Every shipped suit has `thrustAccel(suit) > k_gravity` (static_assert).
/// \detail With `T = thrustAccel(suit)`, `g = k_gravity`, `ẑ = (0, 0, 1)`: `b0 = -velocity /
///   k_hover_brake_time` when `|velocity| > k_hover_settle_speed`, else `b0 = -velocity /
///   k_physics_tick`. Result `g ẑ + s b0` with `s = min(1, s*)`, `s*` the positive root of
///   `|g ẑ + s b0| = T`; `g ẑ` when `velocity` is zero. Classes:
///   - zero velocity: exactly `(0, 0, g)`;
///   - uncapped (`|g ẑ + b0| <= T`): exactly `g ẑ + b0`;
///   - capped: magnitude `T` (within 1e-9 relative), horizontal part parallel to the
///     horizontal part of `-velocity`;
///   - always: `z` component of the result minus `g` equals `s b0.z` with `s` in `[0, 1]`, so a
///     level velocity (`velocity.z == 0`) gives `z == g` exactly; `|result| <= T` (within 1e-9
///     relative); `|result| >= g` (within 1e-9 relative). The horizontal part never points
///     along the horizontal velocity (the brake never pushes forward). Pure.
[[nodiscard]] Vec3<Acceleration> hoverJetAccel(suit::SuitType suit, Vec3<Speed> const& velocity);

/// \brief The share of the full jet drain a hover with jet acceleration `accel` costs:
///   `|accel| / thrustAccel(suit)` clamped to `[0, 1]`. For any `hoverJetAccel` result it lies in
///   `[k_gravity / thrustAccel(suit), 1]`; at zero velocity it is `k_gravity / thrustAccel(suit)`.
/// \pre `suit` valid. Pure.
[[nodiscard]] double hoverDrainShare(suit::SuitType suit, Vec3<Acceleration> const& accel);
```

`src/unbound/physics/agent_drive.hpp` (changed):

```cpp
struct JetThrust {
    /// The jet's own acceleration (gravity not included).
    Vec3<Acceleration> accel{};
    /// `jetHovers(keys.walk, keys.z)` (kinematics/steer.hpp): no walk direction and `thrust_z == 0`.
    bool hovers = false;
    /// The ground-effect cast's hit distance, mm; -1 when it found nothing or the jet hovers.
    double clearance_mm = -1.0;
    /// The share of the full jet drain this tick costs (`stepEnergy`): 1 for a directed jet,
    /// `hoverDrainShare(suit, accel)` for a hover.
    double drain_share = 1.0;
};

/// \brief The jet's acceleration for a burning jet.
/// \pre The jet burns this tick (`jetEngaged`); `volume` is `prev`'s capsule.
/// \detail A hover (`jetHovers(keys.walk, keys.z)`) is `hoverJetAccel(prev.spawn.suit_type,
///   prev.live.body.velocity)` (kinematics/jet_hover.hpp) with `drain_share =
///   hoverDrainShare(suit, accel)`, no ground effect, `clearance_mm = -1`. A directed jet: as
///   today (unit vector of `(keys.walk, keys.z)` times `thrustAccel(suit) *
///   jetGroundEffectGain(d)`), `drain_share = 1`. Pure.
[[nodiscard]] JetThrust jetThrust(PlayerState const& prev, MoveKeys const& keys, GameMap const& map,
                                  Capsule const& volume);
```

`moveKeys` and `walkDirectionFor` keep their declarations. Their Doxygen adds "the rule of `steerAxes`/`steerViewForward`/`steerWalkDirection` (kinematics/steer.hpp)".

`src/unbound/physics/vitals_step.hpp` (changed; the trailing default keeps every existing caller):

```cpp
/// (existing \brief and \detail, step 2 becomes:)
///   2. Jetting: `llround(k_energy_drain_per_second * tick * 1000 * jet_drain_share)`
///      milli-energy is added to `jet_drain_millis`; its whole thousands leave the pool and the
///      remainder carries. `ski_lock_drain_millis` carries unchanged and nothing regenerates.
///      `jet_drain_share` 1 is the full drain (10000 milli-energy per tick).
/// \pre (existing) and `0 <= jet_drain_share <= 1`.
[[nodiscard]] EnergyTick stepEnergy(PlayerState const& prev, std::size_t dash_count, bool jetting,
                                    Speed lock_assist_applied, Speed lock_assist_wanted,
                                    double jet_drain_share = 1.0);
```

`step()` passes `jetting ? jet.drain_share : 1.0`. `physics_world.hpp:167-168` ("every jetting tick drains `k_energy_drain_per_second` per second") becomes "every jetting tick drains `k_energy_drain_per_second` per second times `JetThrust::drain_share` (a hover pays for the thrust it uses)". `jet_thrust_dir` keeps `normalized(jet.accel)`; a hover's `|accel| >= g > 0`, so normalising is safe.

### Blast radius

| changed header | target | rdeps |
|---|---|---|
| `physics/agent_drive.hpp`, `physics/vitals_step.hpp` (+ `agent_drive.cpp`, `vitals_step.cpp`, `physics_world.cpp`, `physics_world.hpp` Doxygen) | `//src/unbound/physics:sim` | 313 |
| `unbound/kinematics/steer.hpp` (new) | `//unbound/kinematics:steer` | 0 today, then `:sim`'s 313 |
| `unbound/kinematics/jet_hover.hpp` (new) | `//unbound/kinematics:jet_hover` | 0 today, then `:sim`'s 313 |

`:sim` is the shared header here. Every edit to it is a small, API-stable step (a defaulted parameter, a struct field with a default, declarations kept), and the new logic sits in the two new leaves. Both `:sim` edits come in one plan, so the tree pays for the 313-target rebuild twice (steps 1 and 3), not in two plans. Size: 9 files (2 new headers, kinematics BUILD, 5 physics files, physics BUILD) plus the kernel hash constant; 2 modules; about 60 to 90 coder turns.

### Derived data

- Kernel identity hash (`physics/kernel_identity_test.cc`, `k_kernel_identity_hash`, `k_ski_lock_identity_hash`): changes if the identity scenario hovers. The coder reruns it and updates whichever constant moves, naming both in the commit message. The orchestrator updates STATUS's version block.
- Snapshot version: unchanged (no field or range change). `k_replay_format_version`: unchanged. Recordings made before this plan that contain a hover diverge on replay; this is accepted (dev format).
- Tests that pin the old hover (accel exactly `(0, 0, g)` while moving, a flat drain while hovering, `FlagCarrierGravityGatingTest` hover velocities, tutorial `HoverInputTest` stage timing, `jet_ground_effect_test` hover cases): the tester adjusts them to the new contract. Relation tests of body geometry: none touched.
- `docs/status/simulation.md` jet bullet, STATUS version block: orchestrator.

## Acceptance criteria

1. `unbound/kinematics/steer.hpp` and `jet_hover.hpp` exist with the API above. `physics/agent_drive.cpp` contains no move-key resolution or walk-direction formula of its own (it calls `steerAxes`, `steerViewForward`, `steerWalkDirection`, `jetHovers`).
2. After step 1 alone, `bazel test //...` passes with the old kernel hash unchanged (no behaviour change).
3. `jetThrust`'s hover branch returns `hoverJetAccel(suit, prev velocity)` and `drain_share = hoverDrainShare(...)`. A directed jet's result is unchanged and its `drain_share` is 1.
4. `stepEnergy` with `jet_drain_share` 1 equals today's result for every input. `step()` passes the jet's share on a jetting tick.
5. On every suit, a hover from rest in free air (no ground within reach, full pool) keeps position and velocity exactly unchanged tick after tick, and drains `llround(10000 * k_gravity / thrustAccel(suit))` milli-energy per tick.
6. On every suit, a hover started level at 5 m/s horizontal in free air with a full pool: speed is non-increasing every tick, altitude never changes, the velocity is exactly zero within 2 s (200 ticks), and the pool never reaches 0 on the way.
7. On every suit, a hover started falling at 1 m/s with a full pool: vertical speed rises monotonically to 0 with no overshoot upward (no tick with `velocity.z > 0`), within 2 s. By hand: light 0.75 s (uncapped), medium 0.75 s, heavy 0.97 s. The heavy's upward spare is only `T - g` = 1.33 m/s², so a 5 m/s fall takes it about 3.5 s; that is why the bound uses 1 m/s.
8. `thrustAccel(t) > k_gravity` is a `static_assert` for every shipped suit.
9. The commit that changes the kernel hash names the old and new values in its message.

## Test contract

- `steerAxes`: each move key alone gives ±1 on its axis; opposite pairs held together give 0; none gives 0; `z` equals `thrust_z` for -1, 0 and +1; the other held fields (jet, ski, fire, ...) do not change the result.
- `steerViewForward`: yaw 0 gives (1, 0, 0); 16384 gives (0, 1, 0) within 1e-12; unit length for any yaw; z 0.
- `steerWalkDirection`: free heading: forward only gives `view_forward`; right only gives `view_forward` turned 90° clockwise seen from +z; a diagonal has length sqrt 2. Clamped: `slice.direction * move_x` whatever `move_f` and `view_forward`. Equivalence with physics: for every combination of the four move keys, two yaws and both constraint kinds, `moveKeys(controls, c).walk == steerWalkDirection(c, steerViewForward(yaw), axes.x, axes.f)` and `moveKeys(...).engaged == !jetHovers(walk, 0)`.
- `jetHovers`: zero walk and z 0 gives true; zero walk and z ±1 gives false; a unit walk with z 0 gives false; a walk with squared length exactly 1e-9 gives true, and one just above gives false.
- `hoverJetAccel`, per suit:
  - zero velocity gives exactly `(0, 0, g)`;
  - uncapped: a small velocity above the settle speed (e.g. 100 mm/s along an axis on light) gives exactly `g ẑ - v / k_hover_brake_time`;
  - settle band: `|v|` at the settle speed and 1 mm/s below it gives `g ẑ - v / k_physics_tick` while uncapped; 1 mm/s above it gives the `k_hover_brake_time` rule;
  - capped (e.g. 30 m/s horizontal): `|result| = T` within 1e-9 relative, `z == g` exactly, horizontal part antiparallel to `v`;
  - falling fast (e.g. -30 m/s vertical): result vertical, magnitude `T`;
  - for every tested velocity: `g <= |result| <= T` (relative 1e-9), and the horizontal part has a non-positive dot product with the horizontal velocity.
- `hoverDrainShare`: at `(0, 0, g)` gives `g / T`; at magnitude `T` gives 1; above `T` clamps to 1; zero vector gives 0.
- `stepEnergy`: share 1 (and the defaulted call) equals the old result; share `g / T` over many ticks drains `llround(10000 * share)` per tick with the remainder carried (the pool reaches exactly 0 eventually); share 0 drains nothing and still blocks regen while jetting.
- `jetThrust`: hover cases as `hoverJetAccel` (`clearance_mm` -1); directed jet `drain_share == 1`.
- Smoke (stepWorld, flat test map, each suit, agent at 20 m above the floor, full pool): criteria 5, 6 and 7 through `stepWorld` with `jet_held` and no move keys.
- Do not test: the values of `k_hover_brake_time` and `k_hover_settle_speed` themselves, exact stop times, exact energy left after braking, or the kernel hash value beyond the identity test itself.

## Playtest steps

- P-MOV-33 Hover in place (`./play --host`, any open map, light, medium and heavy, default settings).
  1. Run or ski at speed, take off, then hold jet alone (no WASD, no up/down). Correct: the suit stops climbing or falling at once and slows smoothly to a stop over one or two seconds, then hangs still. Wrong: a jolt to a dead stop, a sink while braking, or drifting on. Over-corrected: it overshoots and swings back, or brakes so softly that it reads like the old glide.
  2. Hover still and watch the energy bar. Correct: it empties in about 2 s (light), 2.6 s (medium) and 4.5 s (heavy), then the suit falls. Judge whether that is too generous.
  3. Hover still and take a disc hit. Correct: knocked away, then braked smoothly to a stop where it ends up, with no return to the old spot.
  4. Jet with a direction, then release the direction but keep jet held. Correct: the suit eases out of the move into a hover; the change of feel is acceptable.

## Sequencing

1. Steering leaf (no behaviour change): add `unbound/kinematics/steer.hpp` and `//unbound/kinematics:steer`; add the dep to `//src/unbound/physics:sim`; make `walkDirectionFor`, `moveKeys` and `jetThrust`'s gate call it; update their Doxygen. `bazel test //...` is green with the old kernel hash. Commit.
2. Hover leaf: add `unbound/kinematics/jet_hover.hpp` (inline or constexpr bodies; header-only) with the `static_assert` and `//unbound/kinematics:jet_hover`. Nothing calls it yet. Commit.
3. Wire it: the `JetThrust::drain_share` field, the hover branch of `jetThrust`, the `stepEnergy` defaulted parameter and body, `step()` passing `jet.drain_share`, the `physics_world.hpp` sentence, the `:sim` dep on `:jet_hover`. Run `bazel test //...`, update the kernel identity constant(s) that moved, and name old and new in the commit message. Commit.
4. Run `tools/run_tests.sh` and the merge-gate scripts.

Parallel: touches only `unbound/kinematics/` and `src/unbound/physics/`. Disjoint from the backside plans (render, animation) and the scene-viewer lane. `PLAN-thruster-preaim-hover-fan` needs step 1 merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (stop times and energies by hand from the law, drag left out, which only shortens them).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [ ] Manoeuvre premise probed: not run. Criteria 5 to 7 follow analytically from the law (gravity-first allocation gives `a.z = g` exactly on a level start; the settle band is under every suit's spare thrust; the per-tick brake is ≥ 2 mm/s above the band). The 2 s bounds have at least 0.49 s margin on the heavy without drag (criterion 6: 1.51 s; criterion 7: 0.97 s).
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (pure `stepWorld`, fixed-point state, affine time; the law is pure double math rounded at the existing boundary).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
