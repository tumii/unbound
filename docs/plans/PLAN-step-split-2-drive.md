# PLAN-step-split-2-drive: move keys, support, jet, jump, dash and flag load out of step(); AuthoredActions into a header

Status: ready (starts after PLAN-step-split-1-contacts is merged)
Pair: normal
Backlog source: developer request in planning (split `step()` into phase functions, like the ski extraction); GUIDELINES "Architecture" (the main loop is only orchestration).
Concept sources: none (no behaviour change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Series

Plan 2 of 5 (see `PLAN-step-split-1-contacts.md` "Series"). Same guard: a pure move, expressions verbatim and in their order, `kernel_identity_test` passes with the pinned hash, no `*_test.cc` edited in the move commits, bugs go into the hand-off.

## Goal

The body's own drive (which keys move it, what it stands on at tick start, jet thrust and its ground effect, the gravity share, jump and dash with their authored actions, the carried flag's load) becomes a set of named functions in `agent_drive.hpp`, and the authored-action ledger every later phase needs becomes a reusable header.
`step()`'s movement half then reads as: keys, support, ski start, jet, accelerations, integrate, ski hold, jumps, dashes, flag load, contacts.

## Scope

- In:
  1. `AuthoredActions` and `withEnergy` move unchanged from `physics_world.cpp`'s anonymous namespace into new `src/unbound/physics/authored_actions.{hpp,cpp}` (namespace `unbound`).
  2. New `src/unbound/physics/agent_drive.{hpp,cpp}` with the functions of the API sketch; `step()` calls them.
  3. The drive contract text moves from `physics_world.hpp` to `agent_drive.hpp`.
- Out:
  - `groundModeAccel`, `walkDriveAccel`, `airDragAccel`, the integration line `new_v = prev_v + accel * tick` and the `movement_accel` choice between ground and ski stay as calls in `step()` (they are already functions).
  - Energy accounting (dash cost, jet drain) stays in `step()` until plan 4; this plan only returns the dashes and keeps `late_energy_spent` as a `step()` local passed by pointer.
  - The overcharge decay from dashes stays in the output assembly until plan 4.
  - No folding of the late/in-time pattern (plan 5).

## Current state

At 8041898 (the ski plans move the ski parts first; the coder finds each block by its content):

- `AuthoredActions` class and `withEnergy` (`physics_world.cpp:505-609`, anonymous namespace).
- Tick-start support (`physics_world.cpp:668-697`): `contact0 = classifyVolumeContact(...)`, `normal0`, `ground0_height_mm`, `walk_grounded`, `face0 = classifyFaceSupport(start_feet, volume, solids)` overriding `normal0`/`walk_grounded`.
- Jet gate (`678-686`): `jetting` with the initiate/continue split (`jet_initiate_threshold`).
- Move keys (`697-735`): `dir_x`, `dir_f`, `dir_z`, `slice_dir`, `view_heading`/`view_forward`, the lambda `walk_direction_for`, `walk_direction`, `walk_direction_engaged`; `thrust` (`806-808`).
- Dashes (`804-838`): late/in-time/decided, `late_energy_spent`, `dashGate`, `dash_triggered`.
- Gravity share (`844-852`): `ski_bearing`, `gravity_bearing`, `gravity_accel_for_mode`.
- Jump gate (`855-865`): `decayed_jump_cooldown`, the first `jump_rising_edge`, read by nothing before the jump block (checked: lines 864, 979, 994-995, 1328, 2046).
- Jet thrust (`866-904`): hover or vectoring with the ground-effect cast (`clearanceAlong`, `jetGroundEffectGain`), `jet_clearance_mm`, `jet_hovers`, `// ISSUE 26-09-03-03`.
- Jumps (`964-1010`): the cooldown comment, late/in-time/decided, the impulse loop with the lock part (ski plan: `skiLockJump`) and `jumpImpulse`.
- Dash impulses (`1011-1018`), flag-carry load (`1020-1033`, `// ISSUE 26-09-02-02`).
- Contract text in `physics_world.hpp` (five-argument `step`'s `\detail`): "Jetting is a hard on/off gate ..." through "... one tank's worth of burn."; "Jump (`grounded`, ..." through "... suit.hpp's `k_jump_min_interval`."; the authored-actions sentence "every dash and jump impulse is applied at `now`, in performed order; each dash adds `dashImpulse(suit, up)` along its `dash_dir` ... (after the projection)."; "While `prev.live.arm.item == ArmItem::k_flag`, `flagCarryVelocityCorrection` ..." through "... although `grounded` reads true."; the eight-argument overload's `\todo ISSUE 26-09-02-02`. The CLAMPED/UNCLAMPED paragraph stays on `step()` (it is the mode contract).

## Design

- `authored_actions.hpp/.cpp` and `agent_drive.hpp/.cpp` in `:sim` (`hdrs`, `srcs`); no new dependency edge.
- `step()` order after the move (the ski calls from PLAN-ski-lock-intent shown for orientation):
  `keys = moveKeys(controls, constraint)` -> `support = startSupport(prev, map, solids, volume)` -> `jetting = jetEngaged(prev, controls.jet_held)` -> `ski = skiTickStart(..., SkiDirections{keys.view_forward, keys.walk, walkDirectionFor(constraint, keys.view_forward, keys.x, 0.0), keys.x}, ...)` -> `normal0`/`grounded` as today -> `dashes = takeDashes(...)` -> `overcharged` -> `bearing = gravityBearing(jetting, ski, support.walk_grounded)`, `gravity_accel_for_mode = bearingGravity(normal0, bearing)` -> `jet = jetThrust(...)` while jetting -> ground or ski accel, drag, integrate -> `skiHold` -> `jumps = takeJumps(...)` -> `new_v = applyJumps(...)` -> `new_v = applyDashes(...)` -> `new_v = flagCarryLoad(...)` -> `resolveBodyContacts`.
- The authored kinds are taken in the same order as today (dash, then jump, then everything after); `takeDashes` runs where the dash block runs, `takeJumps` where the jump block runs.
- `physics_world.hpp`: the moved paragraphs become one sentence each naming the function ("Jet: `jetEngaged` and `jetThrust` (agent_drive.hpp)."; "Jump: `takeJumps`, `applyJumps`."; "Dash: `takeDashes`, `applyDashes`."; "Carried flag: `flagCarryLoad`."). The `\detail` paragraph on authored actions (evaluation order, late before in-time, refusals) stays on `step()`.

### Public API sketch

```cpp
// src/unbound/physics/authored_actions.hpp
// The authored-action ledger one apply-mode step() works through: per kind, late actions in tick
// order, then the first in-time action, each admitted or refused on step()'s running state.

/// \brief `state` with its vitals' energy replaced by `energy`: the running state an in-time gate
///   reads after this tick's late actions have spent energy. Pure.
[[nodiscard]] PlayerState withEnergy(PlayerState state, std::int32_t energy);

/// \brief One apply-mode step's authored action list: hands out each kind's late actions (in tick
///   order) and its first in-time action, records the ones performed, in that order, and the ones
///   refused. Inert (`applying()` false) for a deciding step.
/// \pre `actions`, when not null, outlives the object.
class AuthoredActions {
   public:
    AuthoredActions(std::vector<AgentAction> const* actions, TickPoint now, std::uint64_t agent_id);
    /// \brief Whether this step applies an authored list.
    [[nodiscard]] bool applying() const;
    /// \brief Every untaken late action (`tick < now`) whose kind is `kind` or `other_kind`, now
    ///   taken, ordered by tick (list order among equal ticks); empty for a deciding step.
    std::vector<AgentAction const*> takeLate(ActionKind kind, ActionKind other_kind);
    /// \brief `takeLate(kind, kind)`.
    std::vector<AgentAction const*> takeLate(ActionKind kind);
    /// \brief The first untaken in-time action (`tick == now`) of `kind`, now taken; nullptr when
    ///   there is none (always for a deciding step).
    AgentAction const* takeInTime(ActionKind kind);
    /// \brief Whether `action` is late: authored for a tick before `now`.
    [[nodiscard]] bool late(AgentAction const& action) const;
    /// \brief `now - action->tick`; 0 for nullptr or an in-time action.
    [[nodiscard]] NanosecondI64 lagOf(AgentAction const* action) const;
    /// \brief Records `action` performed when `passes`, else refused with `k_gate_closed`; returns
    ///   `passes`. nullptr records nothing and returns false.
    bool admit(AgentAction const* action, bool passes);
    /// \brief The performed actions, in admission order.
    [[nodiscard]] std::vector<AgentAction> const& performed() const;
    /// \brief Refuses every action never taken with `k_gate_closed`, then returns every refusal
    ///   (admission refusals first, in order, then the untaken in list order).
    std::vector<RejectedAction> refuseRest();
    // private members as today
};
```

```cpp
// src/unbound/physics/agent_drive.hpp
// An agent's own drive for one tick, in the order step() runs it: the move keys, the support at
// tick start, the jet, the gravity share, dashes, jumps and the carried flag's load.

/// \brief The tick's move keys resolved once.
struct MoveKeys {
    /// Side axis: +1 right only, -1 left only, 0 none or both.
    double x = 0.0;
    /// Forward axis: +1 forward only, -1 back only, 0 none or both.
    double f = 0.0;
    /// `controls.thrust_z`.
    double z = 0.0;
    /// `{x, f, z}` as int8: a decided dash's or jump's `thrust`.
    std::array<std::int8_t, 3> thrust{};
    /// The horizontal unit vector of `controls.view_yaw`.
    Vec3<double> view_forward{1.0, 0.0, 0.0};
    /// `walkDirectionFor(constraint, view_forward, x, f)`.
    Vec3<double> walk{};
    /// `dot(walk, walk) > 1e-9`.
    bool engaged = false;
};

/// \brief The horizontal walk direction of `(move_x, move_f)`.
/// \detail Clamped: `slice.direction * move_x` (move_f and the view ignored). Unclamped: `view_forward
///   * move_f + right * move_x` with `right = (view_forward.y, -view_forward.x, 0)`. Not normalized:
///   a diagonal has length sqrt(2). Pure.
[[nodiscard]] Vec3<double> walkDirectionFor(MovementConstraint const& constraint,
                                            Vec3<double> const& view_forward, double move_x,
                                            double move_f);

/// \brief The tick's move keys from `controls`. Pure.
[[nodiscard]] MoveKeys moveKeys(PlayerControls const& controls,
                                MovementConstraint const& constraint);

/// \brief What bears the body at tick start.
struct StartSupport {
    /// `classifyVolumeContact` at the start feet (`contact0`).
    VolumeContact contact;
    /// `classifyFaceSupport(start feet, volume, solids)`.
    FaceSupport face;
    /// The bearing normal before the ski field's override: the walkable structure top's when it
    /// supports at or above the terrain, else the ground's, else +z.
    Vec3<double> normal{0.0, 0.0, 1.0};
    /// Feet within `k_ground_epsilon_mm` of the bearing ground, or a walkable structure top in
    /// contact.
    bool walk_grounded = false;
};

/// \brief The support at `prev`'s feet. \pre `volume` is `prev`'s capsule. Pure.
[[nodiscard]] StartSupport startSupport(PlayerState const& prev, GameMap const& map,
                                        std::span<StructurePrimitive const> solids,
                                        Capsule const& volume);

/// \brief Whether the jet burns this tick.
/// \detail [The "Jetting is a hard on/off gate ..." paragraph moves here: a running burn needs
///   energy > 0, a fresh press `k_energy_drain_per_second * k_jet_initiate_ms / 1000`.] False
///   whenever `jet_held` is false. Pure.
[[nodiscard]] bool jetEngaged(PlayerState const& prev, bool jet_held);

/// \brief A burning jet's acceleration.
struct JetThrust {
    Vec3<Acceleration> accel{};
    /// No walk direction and `thrust_z == 0`: the jet cancels gravity exactly.
    bool hovers = false;
    /// The ground-effect cast's hit distance, mm; -1 when it found nothing or the jet hovers.
    double clearance_mm = -1.0;
};

/// \brief The jet's acceleration for a burning jet.
/// \pre The jet burns this tick (`jetEngaged`).
/// \detail A hover adds `+k_gravity` along z. A directed jet accelerates along the unit vector of
///   `(keys.walk, keys.z)` by `thrustAccel(suit) * jetGroundEffectGain(d)`, `d` the clearance
///   cast from the capsule surface opposite the thrust (`clearanceAlong`), gain 1 with no hit.
///   Pure.
[[nodiscard]] JetThrust jetThrust(PlayerState const& prev, MoveKeys const& keys, GameMap const& map,
                                  Capsule const& volume);

/// \brief The share of gravity's normal component the bearing surface takes: 0 while jetting,
///   `skiBearingShare(ski.surface.distance)` while the ski field is engaged, 1 when walk-grounded,
///   else 0. Pure.
[[nodiscard]] double gravityBearing(bool jetting, SkiStart const& ski, bool walk_grounded);

/// \brief Gravity less `bearing` times its component along `normal`. Pure.
[[nodiscard]] Vec3<Acceleration> bearingGravity(Vec3<double> const& normal, double bearing);

/// \brief This tick's dashes: late authored dashes, then the in-time one, or the decided one.
/// \detail Late: admitted when not `held`, `thrust` has a direction and the energy left
///   (`prev` energy minus `*late_energy_spent`) covers `dash_energy_cost`, which is then added to
///   `*late_energy_spent`. In time: `dashGate` on `withEnergy(prev, energy - *late_energy_spent)`.
///   Deciding: `input.intents.dash_pressed && dashGate(prev, thrust)` gives one dash at `now` with
///   `thrust`. Performed order. Not pure: takes and admits on `authored`.
[[nodiscard]] std::vector<AgentAction> takeDashes(PlayerState const& prev,
                                                  PlayerInputState const& input, TickPoint now,
                                                  bool held, std::array<std::int8_t, 3> const& thrust,
                                                  AuthoredActions& authored,
                                                  std::int32_t* late_energy_spent);

/// \brief This tick's jumps and the jump cooldown after them.
struct JumpTake {
    std::vector<AgentAction> jumps;
    NanosecondI64 cooldown{};
    /// A jump happens this tick (`!jumps.empty()`).
    bool rising_edge = false;
};

/// \brief This tick's jumps. [The "Jump (`grounded`, ..." paragraph's gate and cooldown rule
///   moves here: decayed cooldown, `jumpGate`, `k_jump_min_interval`, late jumps raise the
///   cooldown to `max(current, k_jump_min_interval - lag)`.] Takes and admits on `authored`.
[[nodiscard]] JumpTake takeJumps(PlayerState const& prev, PlayerInputState const& input,
                                 TickPoint now, bool held, bool grounded,
                                 std::array<std::int8_t, 3> const& thrust,
                                 AuthoredActions& authored);

/// \brief `velocity` after every jump's impulse, in order: each jump's direction is
///   `walkDirectionFor(constraint, view_forward, thrust[0], thrust[1])`, passed with the velocity
///   through `skiLockJump(ski, ...)`, then `jumpImpulse(suit, velocity, normal, direction)` is
///   added. [The impulse half of the "Jump" paragraph moves here.] Pure.
[[nodiscard]] Vec3<Speed> applyJumps(std::span<AgentAction const> jumps, SkiStart const& ski,
                                     Vec3<double> const& normal,
                                     MovementConstraint const& constraint,
                                     Vec3<double> const& view_forward, suit::SuitType suit,
                                     Vec3<Speed> const& velocity);

/// \brief `velocity` after every dash's impulse, in order: [the dash sentence moves here: the unit
///   vector of (walk direction of thrust[0], thrust[1]; thrust[2]), projected onto the ground
///   plane `normal` and renormalised when `grounded`, times `dashImpulse(suit, its z)`]. Pure.
[[nodiscard]] Vec3<Speed> applyDashes(std::span<AgentAction const> dashes, bool grounded,
                                      Vec3<double> const& normal,
                                      MovementConstraint const& constraint,
                                      Vec3<double> const& view_forward, suit::SuitType suit,
                                      Vec3<Speed> const& velocity);

/// \brief `velocity` with the carried flag's load. [The "While `prev.live.arm.item ==
///   ArmItem::k_flag` ..." paragraph moves here.] Unchanged when the arm item is not the flag.
///   `gravity_carried` is 0 under a hover and `1 - bearing` otherwise. Pure.
/// \todo ISSUE 26-09-02-02 Jet gravity gating: record it once, document it, test it
[[nodiscard]] Vec3<Speed> flagCarryLoad(PlayerState const& prev, Vec3<Speed> const& prev_velocity,
                                        Vec3<Speed> const& velocity, double gravity_carried);
```

Bit identity: `jetThrust` keeps the cast geometry expressions (`cast_surface_offset_mm`, `capsule_center_mm`) verbatim; `takeJumps` computes `decayed_jump_cooldown` and the decided `jump_rising_edge` exactly as today, at the jump block's position; `walkDirectionFor` is today's lambda body (the lambda is deleted, callers use the function).

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/authored_actions.hpp`, `physics/agent_drive.hpp` (new) | `//src/unbound/physics:sim` | 203 |
| `physics/physics_world.hpp` (doc only) | `//src/unbound/physics:types` | 210 |

Files: `authored_actions.hpp/.cpp`, `agent_drive.hpp/.cpp`, `physics_world.cpp`, `physics_world.hpp`, `physics/BUILD.bazel` (7), one module. About 70 coder turns.

### Derived data

- Kernel hash unchanged (the acceptance). Snapshot, replay, wire, maps: none.
- `// ISSUE 26-09-03-03` and `// ISSUE 26-09-02-02` move into `agent_drive.cpp`; the `\todo ISSUE 26-09-02-02` moves to `flagCarryLoad`. The orchestrator updates the "Where:" lines of `low-26-09-03-03-jet-physics-features.md`, `low-26-09-02-02-jet-gravity-gating-cleanup.md`, `nit-26-10-29-20-step-direction-contract-gaps.md` and `low-26-10-19-13-late-action-back-dating.md` where they name this code in `physics_world.cpp`, and MAP's `:sim` header list.

## Acceptance criteria

1. `physics_world.cpp` no longer defines `AuthoredActions`, `withEnergy` or the `walk_direction_for` lambda, and the body of `step()` no longer calls `classifyFaceSupport`, `clearanceAlong`, `jetGroundEffectGain`, `dashGate`, `jumpGate`, `jumpImpulse`, `dashImpulse` or `flagCarryVelocityCorrection` (grep).
2. The move commit edits no `*_test.cc`; `kernel_identity_test` passes with the pinned hash; `tools/run_tests.sh` is green.
3. `agent_drive.hpp` and `authored_actions.hpp` carry the moved contract text; `step()`'s Doxygen names the functions.
4. The three merge-gate scripts pass.

## Test contract

New `authored_actions_ledger_test.cc` (the existing `authored_actions_test.cc` tests `step()`'s apply mode end to end and stays unchanged) and new `agent_drive_test.cc`:
- `AuthoredActions`: a null list is inert (`applying()` false, `takeLate` empty, `takeInTime` null, `admit(nullptr, …)` false, `refuseRest` empty); `takeLate` returns late actions of the kind(s) by tick, list order among equal ticks, and never returns one twice; `takeInTime` returns the first in-time action of the kind once; `admit` records performed in admission order and refusals with `k_gate_closed`; `refuseRest` refuses every untaken action; `lagOf` is `now - tick`, 0 for in-time and null.
- `moveKeys`: opposed keys give 0 on that axis; clamped walk is the slice direction times x; unclamped walk follows the yaw (forward along `view_forward`, right 90 degrees clockwise seen from +z); `engaged` false with no key.
- `jetEngaged`: false without `jet_held`; a running burn continues at energy 1 and stops at 0; a fresh press needs the initiate amount (one unit below refuses, at it engages; derive from the constants).
- `jetThrust`: a hover is exactly `+k_gravity` along z with `clearance_mm == -1`; a directed jet far from any surface has magnitude `thrustAccel(suit)`; an upward jet with the ground within `k_jet_ground_effect_range_mm` below is stronger than the same jet far above any surface, and reports a `clearance_mm >= 0`.
- `gravityBearing`: the four classes (jetting, ski engaged at and beyond the ramp, walk-grounded, airborne).
- `takeDashes` / `takeJumps`: deciding classes (pressed and gated, pressed and refused, not pressed); a held body refuses late and in-time; a late dash spends energy so a second late dash with too little left is refused; a late jump sets the cooldown to `k_jump_min_interval - lag`.
- `applyJumps`: with a lock, a direction into the face loses that part; without, the impulse equals `jumpImpulse`'s. `applyDashes`: grounded projects onto the plane; airborne keeps the world direction.
- `flagCarryLoad`: unchanged without the flag; with it, differs from the input when the non-gravity change is nonzero.
Must not be tested: tuning values, the clearance cast's step sizes.

No smoke scenario: behaviour unchanged; the suite and the kernel hash are the end-to-end check.

## Playtest steps

None: no behaviour change.

## Sequencing

1. Add `authored_actions.hpp/.cpp` (the class and `withEnergy` moved verbatim); `physics_world.cpp` includes it and its anonymous-namespace copy is deleted. Build, `kernel_identity_test` unchanged. Commit.
2. Add `agent_drive.hpp/.cpp` with every function of the sketch, bodies copied from `step()`; add to `:sim`. Nothing calls them yet. Commit.
3. Switch `step()` to the calls in the order of the Design; move the contract text and issue links. `kernel_identity_test` must pass unchanged (a failure is fixed in the move, never re-pinned); no test edited. Commit "physics: agent drive out of step() into agent_drive".

Not in parallel with any plan that edits `physics_world.*`, `ski_step.*` or `physics/BUILD.bazel`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No premise: a pure move.)
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
