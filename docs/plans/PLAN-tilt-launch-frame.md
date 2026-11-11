# PLAN-tilt-launch-frame: the heavy's laser-guided large gun is drawn in its launch frame

Status: ready
Pair: normal
Backlog source: docs/backlog/bugreports.md ("own laser-guided heavy weapon does not tilt anymore, projectile exits not from muzzle")
Concept sources: none. No `guidance/` row or deviation describes the drawn tilt; the behaviour is the one `BallisticTilt` (`src/unbound/render/renderer_api.hpp`) documents and STATUS "Weapons" states ("rounds leave `heldGunMuzzleAnchor`'s muzzle ... in the decide path, the server's judge and the heavy's ballistic solve alike").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

When a heavy's large gravity weapon gets the ballistic aim (wrist laser warm and on a mark), the gun every viewer sees is posed where the simulation fires it from: pitched to the solved launch, the round leaving its muzzle. Today the tilt has no effect on the drawn gun, so the barrel stays on the view line and the round leaves from a point beside the drawn muzzle.

## Scope

- In:
  - `WeaponAim` gets an optional `large_frame`; the large carrier's gun box, its muzzle and its arm's elbow hint are posed in it when set.
  - One kinematics function that builds that aim from a launch aim point.
  - The 3D renderer sets it for every agent listed in `FrameScene::ballistic_tilts` (ego in first and third person, followed and remote agents).
  - Doxygen of `BallisticTilt` and of the touched pose functions.
- Out (non-goals and follow-ups):
  - The simulation: `stepWorld`, `fireLaunchBasis`, `ballisticLaunch` and `app/ballistic_tilt.*` are not edited. The kernel hash does not change.
  - Body, head, human arms' wrist laser and torso: they keep facing the crosshair (`aim.frame`), as `BallisticTilt` documents.
  - The large hold row's own barrel error (about 4 degrees low at a level launch, growing above +30): `PLAN-hold-barrel-aim-arms`.
  - The 2D renderer (`renderer.cpp`): the ballistic aim needs a free-heading session (`ballisticAimApplies`), which the side view is not.
  - A clearance promise for a large gun pitched away from the view (gun against head or pack). It is measured by eye in the playtest step; if it clips, file an issue, do not limit the tilt here.
  - ISSUE 26-09-29-07 (renderer aim wiring has no unit seam) stays open; this plan only adds one tested seam.

## Current state

- `unbound/kinematics/weapon_pose.hpp:254-259`: `struct WeaponAim { Vec3<double> frame; Vec3<Length> target; }`. `firingWeaponPose` (`:611`) and `muzzlePoint` (`:640`) call `heldGunMuzzleAnchor(state, aim.frame, weapon, holdClassForSlot(...))`; nothing in `unbound/kinematics`, `src/unbound/animation` or `src/unbound/render` reads `aim.target` to pose a gun (the only readers are `roundDirection` and a pass-through in `animation/hand_carry.cpp:119`).
- `src/unbound/render/renderer3d_impl.cpp:886-898` `withBallisticTilt(s, agent, aim)`: replaces `aim.target` by the tilt's aim point moved by the sub-tick body offset and keeps `aim.frame`. Its comment says "only the held weapons' barrels (which point at the target) tilt"; since guns are posed by the hold table from `aim.frame` alone, the call changes nothing that is drawn. Callers: `updateDebris` (`:791`), `egoAim` (`:875`), `agentAim` (`:928`), the remote agents' draw loop (`:1594`, `:1605`).
- The simulation fires a ballistic shot from `tickStartLaunchBasis(author, fireLaunchBasis(author, launch.aim_point, id))` (`src/unbound/physics/world_step.cpp:293-299`); `fireLaunchBasis` poses the gun with `weaponAim(author, toLength(aim_target), aimDirFromViewAngles(author), clamp)` (`physics/action_gate.hpp:108-130`), whose frame is the direction from the eye to the launch aim point. That frame differs from the view frame, so the hold table is read at another elevation and the muzzle is another point.
- `src/unbound/animation/arm_ready_pose.cpp:198-235` `armReadyPose`: on side -1 the held gun is `firingWeaponPose(state, aim, largeCarrierSlot(state))` and the elbow hint `railArmHoldHint(state, aim.frame, side, root, chest)`; the torso, the arm root and the via point come from `aim.frame`. Every draw of the large gun and its arm goes through it (`weapon_motion.hpp` `weaponBoxPoses`, `large_arm_pose.cpp`, `view_cover.cpp`).
- `src/unbound/animation/speed_lance_pose.hpp:129` `stateWithLook(state, heading_yaw, view_pitch)`: the ego's state with the frame's look; the renderer already includes it.
- `src/unbound/render/renderer_api.hpp:228-246` `BallisticTilt {agent_id, aim_point_mm, elevation_rad, agent_position_mm}`; filled by `app/ballistic_tilt.hpp` (`ballisticTilts`, `BallisticTiltCache`) in `main.cpp:1863` and `tools/scene_viewer/scene_viewer.cpp:792`.

Probe results (BASE `82ff3d39825bc926f80e4edd2dbf9cb729c6f690`, sanity lines passed):

- `generated/probe/muzzle-tilt-1/`: a still heavy on a flat floor, laser on the floor 10, 20, 30, 60, 100 m ahead. Mortar: the muzzle of the gun posed in the view frame (today's draw) is 13.2, 12.0, 14.1, 25.3, 52.5 mm from the fired origin, and its barrel 3.05 to 7.70 degrees off the round's direction; posed with `weaponAim(heavy, launch.aim_point, view)` the muzzle is within 0.34 to 0.65 mm of the fired origin and the barrel 2.42 to 3.81 degrees off (that rest is the hold row's barrel error). Chaingun L (also gets the ballistic aim): 0.7 to 3.7 mm today, at most 0.80 mm in the launch frame. View elevation against launch elevation for the mortar at 100 m: -1.15 against +2.71 degrees, so on flat ground the tilt is a few degrees and grows with range and target height.
- `generated/probe/muzzle-tilt-2/` (the edits of steps 1 and 2 below, verbatim): with `large_frame` equal to `frame`, `armReadyPose`'s gun and joints and `muzzlePoint` are bit-identical to an aim without it (difference 0 over 14 guns and three pitches). With the body posed for view pitches -40 to +20 and the gun for launch elevations from the view up to +85 in 5 degree steps, all 14 large-carrier guns: the gap between the arm's effector and the claw anchor on the gun's rail is 0.000 mm in every one of 150 rows, and the root-to-anchor distance is at most 0.927 of the arm's length (worst: view 0 to 20, launch 30). The whole tree builds with the new field and no call site edited; every test passes, `kernel_identity_test` included (two render tests timed out under a parallel build and passed when rerun alone). The probe's guns were placed with `placedOn(k_heavy, gun, weapon::WeaponCategoryType::k_large)` (`animation/held_arm_model.hpp`): a medium-category gun alone in a slot rides the medium carrier, not the large one.

## Design

Modules: `//unbound/kinematics` (data field and two pure functions, step 1), `//src/unbound/animation` (one line, step 2), `//src/unbound/render` (wiring and Doxygen, step 3). No new file, target or dependency edge (`render -> animation -> kinematics` exists). Presentation only: the simulation never sets `large_frame`, so no sim, wire, snapshot or thread change.

### Kinematics (`unbound/kinematics/weapon_pose.hpp`)

- `WeaponAim` gains `std::optional<Vec3<double>> large_frame{}` as its last member. Existing `WeaponAim{frame, target}` and designated initialisations stay valid.
- `holdAimFrame(aim, cls)`: `*aim.large_frame` when it has a value and `cls == HoldClass::k_large`, else `aim.frame`.
- `firingWeaponPose` and `muzzlePoint` compute `cls = holdClassForSlot(...)` once and pass `holdAimFrame(aim, cls)` to `heldGunMuzzleAnchor`. Every caller (weapon boxes, human arms, view cover, the arm's held gun) follows without an edit.
- `withLaunchFrame(aim, look_state, launch_aim_point, clamp)`: `aim` with `large_frame = weaponAim(look_state, launch_aim_point, aimDirFromViewAngles(look_state), clamp).frame`; `frame` and `target` unchanged. This is the frame `fireLaunchBasis` poses the gun with, so the drawn muzzle is the fired origin.

### Animation (`src/unbound/animation/arm_ready_pose.cpp`)

In `armReadyPose` the elbow hint becomes `railArmHoldHint(state, side > 0.0 ? aim.frame : holdAimFrame(aim, HoldClass::k_large), side, root, chest)`. Torso, root, hang and via keep `aim.frame` (the body faces the view). Update the function's Doxygen in `arm_ready_pose.hpp` (`B1` and `h1` on side -1 read `holdAimFrame(aim, k_large)`).

### Renderer (`src/unbound/render/renderer3d_impl.cpp`, `renderer_api.hpp`)

`withBallisticTilt` becomes `withBallisticTilt(FrameScene const& s, PlayerState const& look_state, WeaponAim aim)`: for the first entry of `s.ballistic_tilts` whose `agent_id` is `look_state.spawn.agent_id`, with `T = roundedAimPoint(tilt.aim_point_mm + (look_state's feet in mm - tilt.agent_position_mm))` (the existing sub-tick shift), return `withLaunchFrame(aim, look_state, T, s.aim_clamp)`; no entry: `aim` unchanged. It no longer replaces `aim.target`.

- Remote and followed agents (`updateDebris`, `agentAim`, both places in the draw loop): `look_state` is the agent's state, as today.
- `egoAim` (first and third person): `look_state = stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`, the look the ego's aim is already built from (`weaponAimForLook`), so the launch frame is measured from the same eye as `aim.frame`. The side-view branch stays without tilt.

`BallisticTilt`'s `\detail` is rewritten as in the sketch.

### Public API sketch

```cpp
// unbound/kinematics/weapon_pose.hpp

/// \brief An agent's aim for posing and firing: `frame` is the unit direction the suit's firing
///   positions are rigid in, `target` the world point rounds converge on, `large_frame` the unit
///   frame the large carrier's gun is held in when that differs from `frame` (a presentation's
///   ballistic tilt; empty everywhere in the simulation).
struct WeaponAim {
    Vec3<double> frame;
    Vec3<Length> target;
    std::optional<Vec3<double>> large_frame{};
};

/// \brief The frame a gun of hold class `cls` is held in for `aim`: `*aim.large_frame` when it
///   has a value and `cls == HoldClass::k_large`, else `aim.frame`. Pure.
/// \pre `cls != HoldClass::k_count`.
[[nodiscard]] inline Vec3<double> holdAimFrame(WeaponAim const& aim, HoldClass cls);

/// \brief `aim` with `large_frame` set to the frame the simulation holds the large carrier's gun
///   in for a shot launched toward `launch_aim_point`: `weaponAim(look_state, launch_aim_point,
///   aimDirFromViewAngles(look_state), clamp).frame`. `frame` and `target` are returned as given.
///   Pure.
/// \pre as `weaponAim` (`look_state.spawn.suit_type` valid; with a clamp, as
///   `detail::steepBlendYaw`).
/// \detail `look_state` supplies the eye (`eyePoint(look_state)`: body position and committed
///   look) and the view yaw of the steep band. With the tick's state and `launch_aim_point =
///   toLength(ballisticLaunch(...)->aim_point)`, `muzzlePoint(look_state, result, n)` is the
///   origin `fireLaunchBasis(look_state, aim_point, id)` fires from, within its 1 mm rounding
///   (`n` the low half of `id`), whenever the current slot is the large carrier's. Applies to
///   every suit and weapon; an aim whose current slot is not on the large carrier is posed
///   exactly as without `large_frame`. Translating `look_state`'s body and `launch_aim_point` by
///   the same vector leaves `large_frame` unchanged.
[[nodiscard]] inline WeaponAim withLaunchFrame(WeaponAim aim, PlayerState const& look_state,
                                               Vec3<Length> const& launch_aim_point,
                                               std::optional<Slice> const& clamp = std::nullopt);
```

Changed Doxygen, same signatures:

- `firingWeaponPose`: "... `detail::heldGunBox(heldGunMuzzleAnchor(state, holdAimFrame(aim, c), w, c), w)` with `c = holdClassForSlot(...)`. Reads `aim` only through `holdAimFrame(aim, c)`: `aim.frame` for every hold class but `k_large`, which reads `aim.large_frame` when set." Its clearance paragraph gets one sentence: "The clearance statement is for an aim without `large_frame`."
- `muzzlePoint`: "`G = heldGunMuzzleAnchor(state, holdAimFrame(aim, c), w, c)` ... Reads `aim` only through `holdAimFrame(aim, c)`."
- `armReadyPose` (`arm_ready_pose.hpp`): on side -1 `B1 = firingWeaponPose(state, aim, s)` (so in `holdAimFrame(aim, k_large)`) and `h1 = railArmHoldHint(state, holdAimFrame(aim, k_large), side, R, Q)`; `T`, `R`, `J`, `B0`, `V`, `hv` read `aim.frame`.

```cpp
// src/unbound/render/renderer_api.hpp

/// \brief One agent whose large weapon is drawn tilted onto its ballistic launch (the solve its
///   next shot would fire along, `ballisticLaunch` in physics/ballistic_aim.hpp).
/// \detail The renderer poses the agent with its usual aim (`frame` and `target` unchanged: body,
///   arms and laser keep facing the crosshair) and `large_frame` from `withLaunchFrame` toward
///   `aim_point_mm + (drawn feet - agent_position_mm)`, so the large carrier's gun, its muzzle
///   and its arm are posed where the simulation fires the shot from.
struct BallisticTilt { /* fields unchanged */ };
```

### Blast radius

- `//unbound/kinematics:weapon_pose` (`weapon_pose.hpp`): 415 dependents, 297 of them tests. Step 1 is this header alone, additive (one defaulted member, two new functions, two bodies that behave as before while the member is empty); the tree is rebuilt once there.
- `//src/unbound/animation:arm_ready` (`arm_ready_pose.hpp`, `.cpp`): 145 dependents; the header change is Doxygen only.
- `//src/unbound/render:api` (`renderer_api.hpp`): 186 dependents; Doxygen only.
- `//src/unbound/render:backend_3d` (`renderer3d_impl.cpp`): the two binaries and the scene viewer.
- Size: 5 files, 3 modules, about 40 coder turns. Three modules is the split limit; it stays one plan because steps 2 and 3 are a few lines each and useless apart.

### Derived data

- Kernel identity hashes, snapshot version, hold table, layouts: unchanged (no simulation code path sets or reads `large_frame`; `fireLaunchBasis` builds its aim with `weaponAim`, which leaves it empty).
- Relation tests: none of the existing reach, clearance or cover tests sets `large_frame`, so their margins are untouched. The new relation, the large arm against a gun in a launch frame, has the probe's margin above (gap 0, at most 0.927 of the arm's length).

## Acceptance criteria

- `WeaponAim` has the member `large_frame` (last, defaulted empty); no existing construction site of `WeaponAim` is edited outside `renderer3d_impl.cpp`.
- `holdAimFrame`, `withLaunchFrame`, `firingWeaponPose`, `muzzlePoint`, `armReadyPose` and `BallisticTilt` carry the Doxygen of the sketch.
- With `large_frame` empty or equal to `frame`, `firingWeaponPose`, `muzzlePoint` and `armReadyPose` return what they return today, bit for bit, for every suit, slot and side.
- With `large_frame` set to another frame, `firingWeaponPose` and `muzzlePoint` of a slot whose hold class is not `k_large` (every slot of the light and medium suit, the heavy's hand-held and arm slots) are unchanged, and those of the large carrier's slot equal the result for an aim whose `frame` is that `large_frame`.
- `renderer3d_impl.cpp`: `withBallisticTilt` sets `large_frame` through `withLaunchFrame` and no longer assigns `aim.target`; `egoAim` passes `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`; the four other call sites pass the agent's state.
- `src/unbound/physics/kernel_identity_test.cc` is not edited and passes; no file under `src/unbound/physics` or `src/unbound/app` is edited.
- `tools/run_tests.sh` passes.

## Test contract

- `holdAimFrame(aim, cls)`: `large_frame` empty: `aim.frame` for all five classes. Set: `*large_frame` for `k_large`, `aim.frame` for the other four.
- Set-up note for every case with a large-carrier gun: build the loadout with `placedOn(k_heavy, gun, weapon::WeaponCategoryType::k_large)` (`animation/held_arm_model.hpp`) and make its slot current; a medium-category gun put alone into a slot is on the medium carrier and its hold class is not `k_large`.
- `firingWeaponPose` / `muzzlePoint` (all three suits; the large carrier exists on the heavy only):
  - `large_frame` set equal to `frame`: bit-identical to the same aim without it.
  - Heavy, large carrier's slot current, `large_frame = F2` different from `frame = F1`: equal to the result for `WeaponAim{F2, target}`; a hand-held slot or the arm slot of the same heavy, and any slot of a light or medium: equal to the result for `WeaponAim{F1, target}`.
- `withLaunchFrame`:
  - returns `frame` and `target` as given; `large_frame` is unit;
  - a `launch_aim_point` on the view ray of `look_state` (1 m or more out, pitch within +-75 degrees) gives `large_frame` within 2e-3 rad of `aim.frame` when `aim` is `weaponAimOf(look_state)`;
  - translation: moving `look_state`'s body and the point by one vector leaves `large_frame` unchanged up to rounding;
  - degenerate: a point within `k_degenerate_aim_from_spawn_mm` of the eye gives the view direction (as `weaponAim`).
- `armReadyPose` on side -1 at `tau = 1`, heavy with a large-carrier gun: with `large_frame = F2`, `gun` equals `firingWeaponPose` of the large slot for that aim, and the root joint (`joint[0]`) equals the one for the aim without `large_frame` (the body does not follow the tilt). Side +1 (arm slot): unchanged by `large_frame`.
- Smoke scenario (entry points of the app, as `ballistic_tilt_test.cc` sets a heavy up): a still heavy with a mortar on its large carrier, laser warm, looking at the floor 30 m ahead on a flat map, free heading; `L = app::drawnBallisticLaunch(agents, map, constraint, heavy)` has a value; `A = withLaunchFrame(weaponAimOf(heavy), heavy, toLength(L->aim_point))`; then `muzzlePoint(heavy, A, n)` is within 1.5 mm of `fireLaunchBasis(heavy, L->aim_point, id).origin`, and `heldWeaponPose(heavy, A).forward` has a higher elevation than `heldWeaponPose(heavy, weaponAimOf(heavy)).forward` exactly when `A.large_frame` has a higher elevation than the view frame.
- Must not be tested: the tilt's size in degrees or millimetres at any mark, launch speeds, hold-row values, the renderer's private `withBallisticTilt` (no seam; covered by the playtest), any clearance of the tilted gun against the body.

## Playtest steps

- **P-WPN-75** (large gun tilts onto its launch). PLAY LOCAL, free-heading map with long sight lines and a hill (rabbit_hole), heavy suit, mortar on the large carrier, `self_view` high.
  1. First person, laser on (wait for it to warm), aim at ground about 30 m away, then at ground 150 m away, then at a hilltop above you. Correct: the large gun's barrel pitches above the view line, more for the far and the high mark, and settles without jitter; fired shells leave the barrel tip and land on the laser dot. Wrong: the barrel stays on the view line and shells appear beside or above the muzzle (the old look). Over-corrected: the whole body, the head or the laser arm pitches with the gun, or the gun swings into the helmet or pack.
  2. Third person, same three marks: the large arm stays on the gun's grip at every tilt (no gap between claws and gun), the body keeps facing the crosshair.
  3. Switch the laser off (dumb fire): the gun returns to the view line and shells fly along it.
  4. Watch a heavy bot or a second client do the same: its gun tilts for you as well.

## Sequencing

1. `unbound/kinematics/weapon_pose.hpp`: the member, `holdAimFrame`, the two bodies, `withLaunchFrame`, Doxygen. Builds and passes alone (nothing sets the member). One commit; expect a full rebuild.
2. `src/unbound/animation/arm_ready_pose.cpp` (the hint line) and `arm_ready_pose.hpp` (Doxygen). Builds and passes alone.
3. `src/unbound/render/renderer3d_impl.cpp` (`withBallisticTilt`, its five callers, its comment) and `src/unbound/render/renderer_api.hpp` (`BallisticTilt` Doxygen). The behaviour change lands here.

Parallelism: files are disjoint from `PLAN-hold-barrel-aim`; land that plan first. Not in parallel with any plan that edits `weapon_pose.hpp` or `renderer3d_impl.cpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
