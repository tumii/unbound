# PLAN-ski-lock-intent: forward holds a wall lock, the view opens it; ski rules out of step()

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-04.md ("PRIO1: downhill skiing is BROKEN, steep hills lock sideways!")
Concept sources: guidance/unbound - movement.csv rows
",on ground: only ski,""omnidirectional friciton minimization, not as effiecient as directional""",
",on ground: direction + ski,""cancel friction in certain direction, i.e. you can steer at the cost of speed""",
",on wall: forward + ski,""wallrun/-slide (accelerate up to normal run speed, slide above)""".
No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Skiing down or up a steep hill (a terrain face steeper than 60 degrees) works again: plain ski never locks you onto the face's level line.
A wall lock now takes ski **plus forward**, and it forms only while the view looks along the face; once formed, it holds with any view, so aiming at an opponent above or behind never drops it, and releasing forward lets go while you keep skiing.
This follows the concept row "on wall: forward + ski" literally (ski alone is omni ski, row "on ground: only ski").
On the way, the ski field's per-tick rules move out of `step()` into their own header, so `step()` orders the ski phases and `ski_step.hpp` states the rules (GUIDELINES "Architecture": the main loop is only orchestration).

## Scope

- In:
  1. A pure extraction: the ski code of `step()` (tick-start decision, layer acceleration, edge and lock assist, the lock part of a jump, the lock-line lift, the end-of-tick surface) moves into new `src/unbound/physics/ski_step.{hpp,cpp}`; `step()` calls those functions in the same order. Bit-identical: the kernel hash does not move, no test file changes.
  2. The ski-rule text of `step()`'s Doxygen moves to `ski_step.hpp`; `physics_world.hpp` keeps the numbered order and names the function for each ski rule.
  3. Sim entry gate: a lock forms only when `skiLockViewOpens` (new, `ski_field.hpp`) holds; a lock already held is not re-tested (the hysteresis is the existing `ski_locked` state).
  4. Input: with `attach_with_ski`, ski engages attach only while the forward key is held (`KeyMapper`).
- Out (non-goals and follow-ups):
  - Issue 26-10-31-06 (a stopped lock rider swings around the mirror gate): a direct follow-up plan; `skiLockSteeredLine` is not touched here.
  - The playtest note "up/down steering on walls while steering too responsive" (same backlog file): its own follow-up, after this lands.
  - The HUD attach arrow (`skiLockFaceNear`) keeps showing any lock face in reach; showing it only when the view would open a lock is a follow-up idea, not this plan.
  - `attach_with_direction` and the explicit `bind_attach` key: unchanged (no forward needed); the sim's view gate applies to them like to every attach source.
  - Extracting the other systems of `step()` (jets, walk, jump and dash, contacts, energy) is a follow-up of the same architecture finding, not this plan.
  - No change to `skiLockLine`, `skiLockSteer`, `skiLockSteeredLine`, `applySkiEdge`, `skiLockAssist`, the 60-degree lock band or any ski tuning.

## Current state

Read for this plan (paths and lines on `main` at 8041898):

- **Why it locks sideways.** `step()` in `src/unbound/physics/physics_world.cpp:742-753`:
  `attach_held = controls.attach_held || (prev ski_locked && jump_pressed)`;
  `lock_wanted = !clamped && attach_held && ski0.found && isSkiLockFace(ski0.normal, up) && (prev ski_locked || ski0.kind == k_terrain || skiLockBoardClearance(...) >= 0)`;
  `lock = lock_wanted && effective_skiing`. The view is not read. A terrain face is exempt from the clearance, so every terrain face steeper than 60 degrees (`isSkiLockFace`: `dot(n, up) < k_ski_lock_max_up_cos = 0.5`, `physics/constants.hpp:63`) locks on the first tick ski and attach are held.
  While locked, the heading command is `skiLockLine` (`ski_field.cpp:164-174`), the face's level line; with the view straight downhill `|dot(view, line)| = 0 < 0.25`, so the line's sign comes from the heading (continuity) and the rider is turned onto the level line; `applySkiEdge(..., one_sided)` and `skiLockAssist` then take the downhill drift away (lines 940-962). That is the sideways clamp.
- **Why it started now.** `KeyMapper::map` (`src/unbound/input/keymap.cpp:77`): `engage = attach_key || (settings.attach_with_ski && ski) || facing_engage`; `attach_held = level && !m_rearm_block` (line 92). The shipped `configs/default.input.cfg:50-52` sets `attach_with_ski = true`, `attach_mode = hold` (commit 1d6fae4, Space skis and attaches). The former `k_side` mode, which latched only with ski plus forward (not leading away from the face) or a side key toward it, was removed in 7ff30d7. P-MOV-19 names this outcome as the "over-corrected" result.
- **Re-arm block** (`keymap.hpp:155-161`): set by a lost lock or a jump while attached; lifts on a rising engage, a changed face or no face. Unchanged by this plan; with the new engage, pressing forward again is a rising engage.
- **Ski code inside `step()`** (`physics_world.cpp`): `up = skiUp(prev)` (666, read only by ski code); surface, engagement, lock, heading (736-802); bearing share (845-852); layer and omni acceleration (915-921); edge and assist (940-962); the lock part of each jump (1003-1008); lock-line lift, rule 11b (1306-1313); end-of-tick surface, `skiing`, `ski_locked`, `ski_preparing` (1326-1335); outputs (1909-1928, 2025-2028). The energy block (1338-1370) reads `lock_assist_applied`/`lock_assist_wanted` and stays in `step()`.
- **Rules text.** `physics_world.hpp:343-457`, rules 1-14 of `step()`'s Doxygen; rules 1, 2, 3 (ski part), 4, 5, 6 (ski part), 8, 9, 10 (lock part), 11b, 12 (ski fields) are ski rules.
- **Existing tests.** `src/unbound/physics/ski_step_test.cc` (73 tests; 73 `skiAttach(k_yaw_py)` along a +y wall line, 4 `skiAttach(k_yaw_px)` looking into the wall, 1 `k_yaw_ny`); fixtures `steepTerrainFace(deg)` (a plane rising along +x, downhill is -x, line ±y) and `terrainHalfPipe()`; `SkiLockLineTest.ASteepTerrainFace*` and `ATerrainHalfPipe*` pass on `main` (run for this plan). Keymap: `src/unbound/input/keymap_test.cc` (about 15 attach tests engage by ski alone). Smoke: `src/unbound/app/ski_lock_steer_smoke_test.cc` rides a wall with default keys (ski only) through `KeyMapper`, `egoContextFrom` and `stepWorld`.
- **Tutorial.** The wall step's text already reads "hold {down} and {forward} along the wall" (`src/unbound/tutorial/steps.hpp:486`; `{down}` is the ski key, `shell/hud_weapon_keys.hpp:47`). No change.
- **Trajectory preview** (`preview/trajectory.cpp:54`): `attach_held = ski_locked`, no move keys while skiing. A held lock is not re-tested, so the preview keeps it.
- **Kernel identity** (`physics/kernel_identity_test.cc:297-298`): agents set `attach_held = ski_held` on staggered cycles with arbitrary yaw beside a structure; the entry gate may move the hash.
- Issues: `high-26-10-31-06-ski-lock-mirror-gate-cycle.md` (follow-up, untouched), `low-26-10-01-07-ski-lock-behaviour.md` (untouched). No issue is closed by this plan.

Probe results:
- The bug premise is read off the code above: `lock_wanted` reads no view and no move key, so ski held on a terrain face with `dot(n, up) < 0.5` locks for every view.
- The gate's premise is exact algebra: the level line is `normalized(cross(up, n))`, perpendicular to the face's horizontal out direction `o`; a view straight downhill is `+o` and straight uphill `-o`, so `dot(view, line) = 0` on every face, at every steepness, and never opens a lock.
- Playtest site, measured on `maps/skatepark_source/skatepark_layer4.png` (4 m cells, 10 mm steps): the corner hill at (+350 m, +440 m) has a plateau at z 300 m from x 304 m east; along y = 424 m its west flank falls from x 288 m (z 289 m) to x 216 m (z 100 m), steeper than 60 degrees from x about 226 m to 284 m (74 degrees at most). About 5000 cells of the upper floor are steeper than 60 degrees; `rolling_hills` has none.

## Design

### Modules and files

- `src/unbound/physics/ski_step.hpp` / `ski_step.cpp` (new, in `:sim` `hdrs`/`srcs`): the ski field's per-tick rules. Includes `ski_field.hpp`, `movement.hpp` (`skiOmnidirectionalAccel`), `unbound/state/agent.hpp`, `unbound/state/controls.hpp`, `unbound/state/rules.hpp` (`MovementConstraint`), `unbound/kinematics/suit.hpp`, `unbound/kinematics/tuning.hpp`, `src/unbound/world/map_data.hpp`, `unbound/structure/structure_primitive.hpp`. Every one is already a dep of `:sim`; no new edge, `scripts/dependency_rules.txt` unchanged.
- `src/unbound/physics/ski_field.hpp/.cpp`: `k_ski_lock_entry_view_cos`, `skiLockViewOpens`.
- `src/unbound/physics/physics_world.cpp`: `step()` calls the new functions; the ski code and `up` leave it. It keeps the order, the walk/jet/jump/contact code, the energy block and the output assignments.
- `src/unbound/physics/physics_world.hpp`: step()'s rules 1-14 keep their numbers; each ski rule body becomes a one-line pointer to its `ski_step.hpp` function (text below).
- `src/unbound/input/keymap.hpp/.cpp`, `src/unbound/config/game_config.hpp` (comment of `attach_with_ski` only).
- No wire, snapshot, replay or map format change; `PlayerControls` is unchanged.

### The rule (decided with the developer)

- **Opens:** a lock forms on a tick where the body is not already locked only if, in addition to today's conditions (attach, ski surface found, lock face, unclamped, board clearance for structure and region faces), the view's yaw lies within 60 degrees of the face's level line, either way along it: `|dot(view_forward, normalized(cross(up, n)))| >= k_ski_lock_entry_view_cos`.
- **Holds:** a body whose `prev` is `ski_locked` skips the view gate (as it already skips the clearance): turning the view to the wall, away from it, down the face or up at an opponent never drops a held lock.
- **Input:** with `attach_with_ski`, the ski key engages attach only while the forward key is held (`k_move_forward`'s level, whatever the back key does). So ski alone is omni ski and never locks; ski + forward along a face locks; releasing forward drops the lock (the end-of-tick rule already needs `controls.attach_held`) and the body keeps skiing. W + S with ski keeps the lock and reverses the line as today (`skiLockLine`'s `reverse`); S alone releases it.
- Pitch is not read: `view_forward` is the yaw's horizontal unit vector, as everywhere in movement.

Numbers:
- `k_ski_lock_entry_view_cos = 0.5` (60 degrees): engineering choice, the same 60 degrees as the lock band (`k_ski_lock_max_up_cos`) and the re-arm face limit (`k_rearm_face_min_cos`). Lives in `ski_field.hpp` beside `k_ski_lock_steer_angle`.
- Nothing else changes.

### physics_world.hpp after the move

Rules 1-14 stay numbered in the same order. The ski rule bodies are replaced by pointers of this shape (the coder writes them; the rule text itself moves into `ski_step.hpp` below):
- 1, 2, 4, 5: "`skiTickStart` (ski_step.hpp): surface `s0`, engagement, lock and heading."
- 3: "Grounded (tick start): the terrain/walk-support test ... or `start.bears`." (the walk part stays as written).
- 6: the gravity-bearing sentence names `skiBearingShare`; the ski acceleration names `skiMovementAccel`; the walking part stays.
- 8, 9: "`skiHold`." 10: the lock part names `skiLockJump`. 11b: "`skiLiftToLockLine`." 12: the ski fields name `skiTickEnd` (`ski_normal`, `ski_heading`, `ski_axis`, `grounded`'s ski term, `attach_work_mm_s` stay described where they are, reading `SkiEnd`/`SkiHold`).
No sentence of the moved text may mention where it came from (`scripts/check_docs_refs.py`).

### Public API sketch

`src/unbound/physics/ski_field.hpp` (added beside `skiLockLine`):

```cpp
/// \brief The least `|cos|` between the view's horizontal direction and a lock face's level line
///   for the view to open a lock (60 degrees, engineering choice: the lock band's and the re-arm
///   face limit's 60 degrees).
inline constexpr double k_ski_lock_entry_view_cos = 0.5;

/// \brief Whether the view opens a lock on the face with outward normal `normal`: it looks along
///   the face, not into it, away from it, or straight down or up it.
/// \pre `isSkiLockFace(normal, up)`; `up` unit; `view_forward` a horizontal unit vector.
/// \detail With `line = normalized(cross(up, normal))` (`skiLockLine`'s level line), true iff
///   `|dot(view_forward, line)| >= k_ski_lock_entry_view_cos`, i.e. the view's yaw is within 60
///   degrees of the line, either way along it. Symmetric in the line's sign: `view_forward` and
///   its reflection across the face's horizontal out direction give the same result. A view along
///   the face's horizontal out direction `o` (`(normal.x, normal.y, 0)` normalized: straight down a
///   sloped face, away from a wall) or along `-o` (up the face, into the wall) gives 0 and is
///   false. Depends only on the plan direction of `normal`, not on the face's steepness: two lock
///   faces with the same `o` give the same result for every view. Pure.
[[nodiscard]] bool skiLockViewOpens(Vec3<double> const& normal, Vec3<double> const& up,
                                    Vec3<double> const& view_forward);
```

`src/unbound/physics/ski_step.hpp` (new). Header comment (no history):
"The ski field's per-tick rules, in the order `step()` calls them: the tick-start decision (surface, engagement, lock, heading), the bearing share and layer acceleration, the edge and lock assist after integration, the lock part of a jump, the lock-line lift after contacts, and the end-of-tick surface. `step()` orders the phases; the rules are stated here."

```cpp
/// \brief The tick's movement directions as step() resolved them from the controls (its heading
///   and slice rule), which the ski rules read.
struct SkiDirections {
    /// The horizontal unit vector of `controls.view_yaw`.
    Vec3<double> view_forward{1.0, 0.0, 0.0};
    /// The walk direction of the held move keys (step()'s `walkDirectionFor(move_x, move_f)`);
    /// zero with no key, or with only opposed keys.
    Vec3<double> walk{};
    /// The walk direction of the side keys alone (`walkDirectionFor(move_x, 0)`); zero with none
    /// or both.
    Vec3<double> side_walk{};
    /// The side axis: -1 left, +1 right, 0 none or both.
    double side = 0.0;
};

/// \brief The ski field's decision at tick start (step() rules 1, 2, 4, 5).
struct SkiStart {
    /// `skiUp(prev)`; every later ski function reads it from here.
    Vec3<double> up{0.0, 0.0, 1.0};
    /// `s0`; not `found` while `controls.ski_held` is false.
    SkiSurface surface;
    /// `effective_skiing`.
    bool engaged = false;
    /// The lock holds this tick.
    bool lock = false;
    /// `engaged && surface.distance <= k_ski_layer + k_ski_layer_ramp` (the ski term of rule 3).
    bool bears = false;
    /// `h`; `prev.live.body.ski_heading` while not engaged.
    Vec3<double> heading{};
    /// A command applied and `h` is nonzero.
    bool steered = false;
    /// `skiLockSteer`'s value while `lock`, else 0.
    double lock_steer = 0.0;
};

/// \brief The ski field's surface, engagement, lock and heading at tick start.
/// \pre `directions.view_forward` horizontal unit; `walk` and `side_walk` horizontal, unit or zero.
/// \detail With `up = skiUp(prev)`, `feet` = prev position, `v` = prev velocity, `n = s0.normal`,
///   `D` = `directions.walk` nonzero (`dot > 1e-9`) and the capsule `suitCapsule(prev suit)`:
///   1. Surface: while `input.controls.ski_held`, `s0 = skiSurface(map, solids, feet, capsule,
///      up)`; otherwise none.
///   2. Engaged: `engaged = s0.found && !(D && |v_t| < k_ski_min_speed && !lock_wanted)`, `v_t` =
///      `v` minus its `n` component. Below the speed gate ski plus a direction runs on the legs.
///   4. Lock: `lock = lock_wanted && engaged` with `lock_wanted = !constraint.clamped() && attach
///      && s0.found && isSkiLockFace(n, up) && (prev.live.body.ski_locked || (skiLockViewOpens(n,
///      up, directions.view_forward) && (s0.kind == k_terrain || skiLockBoardClearance(map, feet,
///      n, capsule radius) >= 0)))`, where `attach` is `input.controls.attach_held` or, on a tick
///      whose `prev` is `ski_locked`, `input.intents.jump_pressed`. So a lock opens only while the
///      view looks along the face (and, on a structure or region face, the leaned board fits);
///      a lock that holds is re-tested for neither, whatever the view does.
///      [the remaining rule-4 text of physics_world.hpp moves here unchanged: terrain exemption,
///      half pipe, height held while the assist is funded, rim and bore ends, edge-of-band bound]
///   5. Heading: [rule 5 of physics_world.hpp moves here unchanged: clamped slice rule; unclamped
///      `skiLockLine` / `skiLockSteer` / `skiLockSteeredLine` command while `lock`, else the
///      projected walk direction; `base`; `stepSkiHeading`; the one-tick reversal; the stored
///      heading grid note.]
///   `bears`, `steered`, `lock_steer` as in `SkiStart`. Pure.
[[nodiscard]] SkiStart skiTickStart(PlayerState const& prev, PlayerInputState const& input,
                                    SkiDirections const& directions,
                                    MovementConstraint const& constraint, GameMap const& map,
                                    std::span<StructurePrimitive const> solids);

/// \brief The share of gravity's normal component the ski layer bears at `distance`:
///   `clamp((k_ski_layer + k_ski_layer_ramp - distance) / k_ski_layer_ramp, 0, 1)` -- all of it at
///   or below `k_ski_layer`, none at or above `k_ski_layer + k_ski_layer_ramp`, linear between.
///   step() applies it while engaged and not jetting. Pure.
[[nodiscard]] double skiBearingShare(Length distance);

/// \brief The ski field's acceleration while engaged: `n * skiLayerAccel(s0.distance, dot(v, n))`,
///   plus `skiOmnidirectionalAccel(suit, v, n)` when no command applied (`!start.steered`).
/// \pre `start.engaged`. Pure.
[[nodiscard]] Vec3<Acceleration> skiMovementAccel(SkiStart const& start, suit::SuitType suit,
                                                  Vec3<Speed> const& velocity);

/// \brief The edge and the lock assist after integration (step() rules 8, 9).
struct SkiHold {
    Vec3<Speed> velocity;
    /// The magnitude of the edge's velocity change, mm/s, as `sqrt(dx^2 + dy^2 + dz^2)` over the
    /// mm/s components; 0 when no command applied.
    double edge_change_mm_s = 0.0;
    /// Speed the assist added (`SkiLockAssist::applied` at the funded share).
    Speed assist_applied{};
    /// What the assist would add fully funded; 0 when the assist does not run.
    Speed assist_wanted{};
};

/// \brief `velocity` after the edge and the lock assist.
/// \pre `energy >= 0`.
/// \detail 8. Edge: while `start.steered`, `applySkiEdge(velocity, n, h, up, start.lock &&
///   start.lock_steer >= 0)`. 9. Assist: while `start.lock && start.steered && !jetting`, with
///   `funded = min(1, energy / (k_energy_drain_per_second * tick))`, `assist_wanted =
///   skiLockAssist(v, n, h, up, thrustAccel(suit), 1).applied` and the velocity and
///   `assist_applied` from the same call at `funded`. [rule 9's text on "wanted", regen and the
///   empty pool moves here.] Otherwise the velocity is unchanged and both speeds are 0. Pure.
[[nodiscard]] SkiHold skiHold(SkiStart const& start, Vec3<Speed> const& velocity,
                              suit::SuitType suit, bool jetting, std::int32_t energy);

/// \brief A jump's direction and the velocity it lands on, after the lock's part of rule 10.
struct SkiJumpStart {
    Vec3<double> direction;
    Vec3<Speed> velocity;
};

/// \brief The lock's part of a jump: off the face, never into it.
/// \detail While `start.lock`, with `o` the face's horizontal out direction: a `direction` part
///   into the face (`dot(direction, o) < 0`) is removed, and a velocity component toward the face
///   (`dot(velocity, n) < 0`) is removed; parts along or away from the face are kept. Without a
///   lock both are returned unchanged. Pure.
[[nodiscard]] SkiJumpStart skiLockJump(SkiStart const& start, Vec3<double> const& direction,
                                       Vec3<Speed> const& velocity);

/// \brief Feet and velocity of the body.
struct SkiMotion {
    Vec3<Length> feet;
    Vec3<Speed> velocity;
};

/// \brief The lock line after contacts (step() rule 11b).
/// \detail While `start.lock` on a face that is not terrain (`s0.kind != k_terrain`), with `c =
///   skiLockBoardClearance(map, motion.feet, n, radius)` (`n` the tick-start `s0.normal`): when
///   `c < 0` the feet rise by `-c` along world z and a downward velocity z component becomes 0.
///   Otherwise `motion` is returned unchanged. [rule 11b's remaining text moves here.] Pure.
[[nodiscard]] SkiMotion skiLiftToLockLine(SkiStart const& start, GameMap const& map,
                                          Length radius, SkiMotion const& motion);

/// \brief The ski field at the end of the tick (step() rule 12's ski fields and rule 14's
///   `ski_preparing`).
struct SkiEnd {
    /// `s1`; not `found` while `controls.ski_held` is false.
    SkiSurface surface;
    bool skiing = false;
    bool locked = false;
    /// `skiing && surface.distance <= k_ski_layer + k_ski_layer_ramp`.
    bool bears = false;
    bool preparing = false;
};

/// \brief The end-of-tick ski surface at `feet` and what it means.
/// \detail `s1 = skiSurface(map, solids, feet, suitCapsule(suit), start.up)` while
///   `input.controls.ski_held`; `skiing = start.engaged && s1.found`; `locked = start.lock &&
///   !jumped && s1.found && isSkiLockFace(s1.normal, up) && input.controls.attach_held`;
///   `preparing` = ski held, not `skiing`, and `skiSurfaceWithin(..., k_ski_prepare_range)` finds a
///   surface whose normal `velocity` approaches (`dot(velocity, normal) < 0`). [rule 12's bore and
///   half-pipe text moves here.] Pure.
[[nodiscard]] SkiEnd skiTickEnd(SkiStart const& start, PlayerInputState const& input, bool jumped,
                                suit::SuitType suit, GameMap const& map,
                                std::span<StructurePrimitive const> solids,
                                Vec3<Length> const& feet, Vec3<Speed> const& velocity);
```

`step()` passes `jumped` = its `jump_rising_edge` after the authored-action block (the value line 1328 reads today), `feet`/`velocity` after rule 11b and the zero-velocity snap (today's order), and `radius = suitCapsule(suit).radiusMm()`.

Bit identity (step 1b): each function evaluates the same expressions in the same order as the code it replaces; `edge_change_mm_s` uses step()'s `magnitude_mm_s` formula, not `magnitude()`; `full_tick_cost` is `k_energy_drain_per_second * k_physics_tick.numerical_value_in(s)`. The `kernel_identity_test` hash is the arbiter.

`src/unbound/input/keymap.hpp`:
- `KeymapSettings::attach_with_ski` gets a doc line: "The ski key (`k_ski` or `k_ski_down`) engages attach while `k_move_forward` is held."
- `KeyMapper` Doxygen, the attach sentence becomes: "Attach engages by `k_attach`, by `k_ski`/`k_ski_down` together with a held `k_move_forward` when `attach_with_ski` (the forward key's level, whatever `k_move_back` does), or by a movement direction (rotated by `view`'s yaw) into `ego.facing_face_normal` when `attach_with_direction`; ..." The re-arm block text is unchanged: releasing forward while attached is a lost lock on the next frame the ego reports `attached == false`, and pressing forward again with ski held is a rising engage.

`src/unbound/config/game_config.hpp:464-465` comment: "The ski action (bind_ski, or bind_ski_down) with forward held also engages attachment, so ski and forward ride a wall; ski alone never attaches."

### Blast radius

| Changed header | Target | Reverse deps (of 1160) |
|---|---|---|
| `physics/ski_step.hpp` (new), `physics/ski_field.hpp` | `//src/unbound/physics:sim` | 203 |
| `physics/physics_world.hpp` (doc only, step 1b, once) | `//src/unbound/physics:types` | 210 |
| `input/keymap.hpp` | `//src/unbound/input:keymap` | 48 |
| `config/game_config.hpp` (one comment, step 4) | `//src/unbound/config:config` | 86 |

`:sim`/`:types` are included by most of the tree; that cost is unavoidable for a sim change. Containment: `physics_world.hpp` is edited once (step 1b); the behaviour change (step 3) touches `ski_step.cpp`, `ski_field.cpp` and `ski_step.hpp`'s doc only.
Size: 4 new or changed sources in physics plus BUILD, 2 in input, 1 comment in config: 10 non-test files, 3 modules (config is one comment line). Existing tests adapted by the coder: `ski_step_test.cc`, `keymap_test.cc`, `ski_lock_steer_smoke_test.cc`, and whichever others the suite names. Expected about 100 coder turns.

### Derived data

- Kernel hash: unchanged by steps 1a-2 (that is their acceptance). Step 3 may move it (the identity scenario attaches at arbitrary yaw beside a structure): run `kernel_identity_test`, re-pin only on failure, both values in that commit message.
- Snapshot version, replay format, wire layout, maps, hold tables, layouts: none (no data shape changes).
- Docs the orchestrator updates on landing: `docs/KEYS.md` rows "Ski" and "Attach" (text under Playtest steps), `docs/STATUS.md` Movement line ("Wall lock on steep faces: ski + forward, opened while looking along the face"), `docs/PLAYTEST.md` P-MOV-05, P-MOV-13, P-MOV-19 rewritten (below), and `docs/MAP.md`'s physics `:sim` list gains `ski_step.hpp`.

## Acceptance criteria

1. After step 1b, `physics_world.cpp` calls none of `skiSurface`, `skiSurfaceWithin`, `isSkiLockFace`, `skiLockBoardClearance`, `skiLayerAccel`, `skiOmnidirectionalAccel`, `stepSkiHeading`, `skiLockLine`, `skiLockSteer`, `skiLockSteeredLine`, `applySkiEdge`, `skiLockAssist`, `skiUp` (grep).
2. The step-1b commit edits no `*_test.cc` file and `kernel_identity_test` passes with the pinned `k_kernel_identity_hash`; `tools/run_tests.sh` is green at that commit.
3. `ski_step.hpp` carries the moved rule text; `physics_world.hpp`'s rules 1-14 keep their numbers and name the `ski_step.hpp` function for every ski rule.
4. For every suit, on a terrain face steeper than 60 degrees, with ski and attach held and `view_forward` straight down or straight up the face, no tick ends `ski_locked` (step-level test; the bug).
5. For every suit, on the same face, with `view_forward` along the level line (either sign), the lock forms on the first tick at the layer, as today (`SkiLockLineTest.ASteepTerrainFace*` and `ATerrainHalfPipe*` keep passing, view along the line).
6. For every suit, a body that is `ski_locked` keeps the lock for one second while `view_forward` turns to the face's out direction, to its in direction, and back, with ski and attach held (the latch).
7. On a plumb structure wall with board clearance, ski and attach held, a view into the wall does not open a lock, and a view along it does.
8. `KeyMapper`, default settings (`attach_with_ski`, `k_hold`): ski alone gives `attach_held == false`; ski with forward gives `true`; ski with forward and back gives `true`; the attach key alone gives `true`; with `attach_with_ski == false`, ski with forward gives `false`.
9. Smoke (below) passes for light, medium and heavy.
10. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`skiLockViewOpens(normal, up, view_forward)` (unit, `ski_field_test.cc`):
- Classes: view along the line (both signs) is true; view along `o` (out of the face) and `-o` (into it) is false; on faces of 60.5, 75 and 90 degrees with the same plan direction, every tested view gives the same result (steepness independence); two plan directions of the face (e.g. normals facing -x and +y) give the rule rotated with them.
- Boundary: views at 60 degrees from the line minus and plus 1e-6 rad are true and false respectively, each on both sides of the line.
- Preconditions: a non-lock face or a non-horizontal view is undefined; not tested.

`skiTickStart` / `step()` lock entry (`ski_step_test.cc`, the fixtures `steepTerrainFace(70)`, `terrainHalfPipe()`, `flatWithWall()`):
- Not locked before, ski and attach held, at the layer: view along the line locks; view along `o` or `-o` does not; view one `view_yaw` quantum inside and outside 60 degrees of the line locks and does not (quantum = 2 pi / 65536; compute the boundary quantum from `k_ski_lock_entry_view_cos`, do not hard-code it).
- Locked before (`prev.live.body.ski_locked`): every view keeps the lock while attach is held and the face stays a lock face; releasing attach ends it on that tick.
- Without the lock, the body skis: from rest at the layer on the 70-degree face with view along `o`, after 1 s the velocity's component along the line is at most a tenth of its tangential speed and z has fallen (the fall line, not the level line).
- Clamped constraint: never locks for any view (unchanged rule, one case).
- `view_pitch` does not change the result (pitch +80 and -80 degree cases equal the pitch-0 case).
- Every case for light, medium and heavy.

Extracted functions (unit, optional beyond these classes; step-level behaviour is already covered):
- `skiBearingShare`: 1 at `k_ski_layer` and below, 0 at `k_ski_layer + k_ski_layer_ramp` and above, strictly between in between, non-increasing.
- `skiHold`: `steered == false` returns the velocity unchanged with all three numbers 0; `jetting` gives `assist_applied == assist_wanted == 0`; `energy == 0` on a drifting lock gives `assist_applied == 0` and `assist_wanted > 0`.
- `skiLockJump`: no lock is the identity; with a lock, a direction into the face loses that part, one along or away keeps it; a velocity toward the face loses that component, one away keeps it.
- `skiLiftToLockLine`: no lock, or a terrain lock, is the identity; a structure lock below the line rises to clearance 0 (within 1 mm) and a downward vz becomes 0 while an upward one is kept.
- `skiTickEnd`: ski not held gives nothing found and all flags false; `locked` false when `jumped`, when `attach_held` is false, or when `s1` is not a lock face.

`KeyMapper` (`keymap_test.cc`): the cases of acceptance 8; toggle mode toggles on the rising edge of ski-with-forward (forward pressed while ski is held is a rising edge); in hold mode, a frame where the ego was attached and forward is released, then a frame reporting `attached == false`, sets the re-arm block, and pressing forward again with ski held lifts it and engages on that frame.

Smoke (`src/unbound/app/ski_lock_intent_smoke_test.cc`, the pattern of `ski_lock_steer_smoke_test.cc`: `KeyMapper` with default `KeymapSettings`, `EgoContext` from `egoContextFrom` each tick, `stepWorld`; a 70-degree terrain plane built with `map_fixtures_detail::buildTiltedLayer`), each suit:
1. Space only, view straight downhill, from rest at the layer high on the face: no tick in 2 s ends `ski_locked`; z falls; the along-line velocity stays at most a tenth of the tangential speed.
2. Space only, view along the line, moving up the fall line at 15 m/s: no tick in 1 s ends `ski_locked`.
3. Space + forward, view along the line, at the layer: locked within 2 ticks; then, forward still held, the view turns to straight downhill over 0.5 s and stays there 0.5 s: locked on every tick.
4. Forward released (Space held): the first tick after release ends unlocked; forward pressed again with the view still downhill: no lock forms in 0.5 s.

Must not be tested: the value 0.5 or 60 degrees as a literal (derive from `k_ski_lock_entry_view_cos`), exact speeds, exact assist amounts, tuning constants, internal state of `KeyMapper` beyond its outputs.

## Playtest steps

New step P-MOV-21 (next free MOV ID; P-MOV-20 is the highest in use):

- P-MOV-21 Steep hill ski (`./play --host`, map `skatepark`, 3D first person, `speed_unit kmh`, default keys, light then heavy): jet to the corner hill's plateau at about x 320 m, y 424 m (z 300 m; the hill centred at (+350 m, +440 m)), face west (-x).
  - Hold Space only, no keys, and drop over the west flank (steeper than 60 degrees from x 284 m down to 226 m): you ski straight down the face and run out at its foot (x about 216 m, z about 100 m), gaining speed. Wrong: you swing north or south and hang on the face, or you slow on it.
  - Repeat looking north (along the face) without W: still straight down, no clamp.
  - From the foot, ski up the flank at speed holding Space only, view anywhere: you ride up and fall back, never clamped. Over: you climb higher than your speed allows.
  - On the flank, hold Space + W looking north along it: you lock and ride level. Now look down the face and up at the plateau with W still held: the lock holds. Release W: you drop off the lock and ski down. Wrong: the lock drops when you look away, or it does not form while looking along.

Rewrites the orchestrator applies on landing:
- P-MOV-05, first bullet: "Hold ski and W beside each of the six walls, looking along it: it locks and runs level ..."; edge-case bullet "S press ... while locked at rest" becomes "W+S while locked at rest".
- P-MOV-13: "Fly at a wall with ski and W held, looking along it: you lock on contact (Wrong: nothing until you re-press). Looking straight at the wall: no lock until you turn along it." The other bullets keep ski + W.
- P-MOV-19 is replaced by P-MOV-21 and this check: "Skiing through the half pipe or a corridor with Space held and no W never snaps onto a side wall; with W and the view along a wall it locks."
- KEYS.md "Ski" row: "(elemental; with `attach_mode = hold` and `attach_with_ski`, ski with forward held also holds the attach)". "Attach" row: "... in the default `hold` mode, hold ski and forward (with `attach_with_ski`) or this key near a face of 60 degrees or more within reach, looking along it; once locked the view is free; releasing forward, ski or a jump lets go ..."

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1a. Add `src/unbound/physics/ski_step.hpp` and `ski_step.cpp` with every type and function of the API sketch except the view gate, the bodies copied from `step()`'s ski code; add both to `:sim` (`hdrs`, `srcs`). Nothing calls them yet. Commit.
1b. In `step()`: build `SkiDirections` from `view_forward`, `walk_direction`, `walk_direction_for(dir_x, 0.0)` and `dir_x`; replace the ski code with `skiTickStart`, `skiBearingShare`, `skiMovementAccel`, `skiHold`, `skiLockJump` (inside the jumps loop, before `jumpImpulse`), `skiLiftToLockLine`, `skiTickEnd`, in today's positions; `normal0 = start.surface.normal` while `start.engaged`; drop `up`. Move the ski rule text from `physics_world.hpp` into `ski_step.hpp` and leave the pointers. Run `kernel_identity_test`: it must pass unchanged; a failure means the extraction is not exact and is fixed, never re-pinned. No test file edited. Commit "physics: ski rules out of step() into ski_step".
2. Add `k_ski_lock_entry_view_cos` and `skiLockViewOpens` to `ski_field.hpp/.cpp` (unused). Commit.
3. In `skiTickStart`, use the view gate in `lock_wanted` as in the sketch; update rule 4's text in `ski_step.hpp`. Run the suite; adapt the existing tests that open a lock with a view off the line (the `skiAttach(k_yaw_px)` cases in `ski_step_test.cc` and any other the suite names) by looking along the line, or by starting locked where the test is about a held lock, keeping each test's intent; list them under "Tests I rewrote or deleted". Run `kernel_identity_test`; re-pin only on failure, with both hash values in the commit message. Commit.
4. `KeyMapper`: `engage = attach_key || (settings.attach_with_ski && ski && out.controls.move_forward) || facing_engage`; update `keymap.hpp`'s Doxygen and `game_config.hpp`'s comment. Adapt `keymap_test.cc` and `ski_lock_steer_smoke_test.cc` (default-key wall rides hold forward too) and any other test the suite names; list them. Commit.

Steps 1a-3 touch `physics/` only and step 4 touches `input/` and one comment in `config/`. The plan cannot run in parallel with another plan that edits `physics_world.cpp`, `physics_world.hpp` or `ski_field.*`.

## Open questions

None. Decided with the developer: rule B (forward holds the lock, the view opens it, the lock latches on the view); the mirror gate (issue 26-10-31-06) and the steering responsiveness are direct follow-ups; the ski code moves out of `step()` in this plan, as its first steps.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
