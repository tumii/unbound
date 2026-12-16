# PLAN-structure-floor-slide: a body pressed onto a structure top keeps its whole move

Status: ready
Pair: normal (a simulation change; small, but `low` is reserved for plans without a sim change)
Backlog source: developer report in planning: replay `replays/20261215-231945-dangerous_crossing_ta-server-low.replay.ubd` (git-ignored, local), "while skiing on the bridge the player got stuck and then accelerated rather than skiing smoothly forward", at about 8 s, 17 s and 19 s, in the middle of the bridge.
Concept sources: guidance/unbound - movement.csv rows "on ground: only ski","omnidirectional friciton minimization, not as effiecient as directional" and "down, aka. ski","if jetting: jet downwards, if not: ski". No `guidance/deviation-*.md` or `under-playtest-*.md` touches movement contacts.

## Goal

A suit that jets while skiing along a structure top (bridge deck, platform, crate top) moves at its velocity. Today it moves at a quarter of it for the light suit and at half of it for the medium and heavy suits whenever it is faster than about 15 m/s: on screen it stalls although its speed reads 50 m/s, and it "accelerates" again when the jet stops. Movement on structures must read as movement on terrain (TARGET: skiing is the core mechanic, structures are the maps' main features).

## Scope

- In: `resolveBodyContacts` step (4): a mid-sweep structure hit whose contacts are only floor faces and steps no longer stops the body at the hit pose; the floor faces resolve there and the rest of the move, without its into-floor part, is swept once more under the existing rules.
- In: the step (4) contract in `body_contacts.hpp` states the floor slide.
- Out: the ski field choosing a steep face beside the floor (the bridge rail; see follow-ups), the lock's board clearance ignoring structure floors (follow-ups), any change to the substep rule `chooseSweepSubstepCount`, terrain and region contacts, the ski field, jets.

## Current state

- Root cause, measured from the replay (probes below). The light suit at 50 m/s skis along the `dangerous_crossing_ta` bridge deck (a map box, top z = 75000 mm). While the jet is held, `gravityBearing` (`src/unbound/physics/agent_drive.hpp`: "0 while jetting") lets full gravity act, the ski layer no longer carries the body, and its feet sink onto the deck (`z = 75000`). Every tick after that the integrated move dips about 1 mm into the top, `sweptStructureContacts` (`src/unbound/physics/surface_contact.hpp`, "returns the contacts at the FIRST substep that touches any solid") reports the top at the first substep, and `resolveBodyContacts` (`src/unbound/physics/body_contacts.cpp`, the block after `// Solid structures/deployables`) sets `new_pos = contact_pos`: the body keeps only `hit_t` of the move. The velocity is not reduced (the top's normal is vertical), so the next tick repeats it.
- `chooseSweepSubstepCount(d, r)` (`src/unbound/physics/collision.cpp`) is `clamp(ceil(d / (r / 2)), 1, 64)`. Suit radii (`unbound/common/suit/suits.hpp`): light 300, medium 500, heavy 700 mm. At v·tick = 500 mm (50 m/s): 4 substeps light (kept 1/4), 2 medium (1/2), 2 heavy (1/2). At or below r/2 per tick (15 / 25 / 35 m/s) there is one substep, `hit_t = 1`, and nothing is lost: slow skiers never see it.
- Walking does not show it (walk-grounded bears gravity, `gravityBearing` = 1), terrain does not (the ground clamp of step (6) is not a sweep), and a skier who does not jet hovers at the ski layer above the top.
- Tie-breaks used below: `classifyLedgeContact` (`src/unbound/physics/step_up.hpp`) gives `k_face` for a box top; `k_walk_support_cos` = 0.5 (`unbound/kinematics/tuning.hpp`) is the walk-support rule `faceSupportsBody` (`volume_contact.hpp`) and `classifyStructureSupport` use.
- The overlap-at-start branch (`hit_t == 0`) already lets the move proceed and resolves the end pose; it is unchanged.
- Issues: none open for this defect (`grep -l 'body_contacts\|sweptStructure' docs/issues/*` finds only `low-26-08-03-02-capsule-projectile-solid-backstop.md`, unrelated: projectile ordering).

Probe results (BASE `5974e0cd04a2a1c631ae49da65e2e7026ec8f2ae` for all three):
- `probes/bridge-stuck-1/`: the replay's 50 ms samples. At 7.80 to 7.90 s and 17.30 to 17.70 s the feet are at z 75000, the jet is on, the velocity is 45 to 53 m/s and the position advances 570 to 650 mm per 50 ms (11 to 13 m/s).
- `probes/bridge-stuck-2/`: re-stepping the recorded world with the recorded held controls reproduces the recording (drift 0 mm on the first four 50 ms checkpoints).
- `probes/bridge-stuck-3/`: the same re-step at 7.50 to 8.05 s and 17.05 to 17.85 s. Baseline (sanity: Δy 7800 to 7850 = -638 mm, recorded about -630): ratio |Δy| / (|v_y| · 0.05 s) = 0.25 on every jetting checkpoint on the deck. With the floor slide below: 0.99 on every one (1.00 off the jet). `bazel test //...` with the fix: 1061 of 1061 pass, `kernel_identity_test` unchanged.

## Design

One file of logic, one header contract. Module `physics` only; no new dependency edge, no new header, no constant.

`resolveBodyContacts` step (4) becomes a loop of at most two passes over the existing step (4) rules, with `sweep_from` (initially `start_feet`) in every place the block used `start_feet` (the sweep start, `contact_pos`, `base_feet`, `steppedSweepLift`'s start, the step `dip`):

1. Sweep from `sweep_from` to `new_pos`, classify the contacts as today, compute `all_steps` and `pass_lift` as today.
2. `floor_slide` holds on the first pass only, for a mid-sweep hit (`hit_t > 0`) that is not `all_steps`, when every contact is either `k_step` or a `k_face` whose `normal.z >= k_walk_support_cos`.
3. Order: `pass_lift` first (unchanged), then `floor_slide`, then the existing stop-at-hit resolution.
4. Floor slide: `rest = (new_pos - sweep_from) * (1 - hit_t)`; from `contact_pos`, for each `k_face` contact in contact order: move along its normal by its penetration, set `new_pos` there, `resolve_contact(normal)` (so rubber patches, impact demand and the removed normal speed apply as for every contact), and when `dot(rest, normal) < 0` remove that part from `rest`. `k_step` contacts are skipped: the second sweep meets them again and the step rules apply. Then `sweep_from` = that pose, `new_pos = sweep_from + rest`, and the second pass runs.
5. The second pass never slides: a second floor hit stops at its hit pose as today.

So a wall, a too-high edge or a non-walkable face ahead still stops the sweep (no tunnelling), a step ahead still lifts, and the body pressed onto a flat top keeps its full horizontal move. The code that implements this is in `probes/bridge-stuck-3/probe.patch` (`body_contacts.cpp` hunk only; the `replay/` files in that patch are probe tooling and must not be copied).

### Public API sketch

No signature changes. `resolveBodyContacts` (`src/unbound/physics/body_contacts.hpp`) keeps its declaration; its `\detail` paragraph "Structure ledges (step 4)" is replaced by:

```cpp
///   Structure ledges (step 4): every structure contact is classified by classifyLedgeContact
///   (step_up.hpp) against `volume`, with base feet = the pose the contacts were found at (the
///   hit pose of a mid-sweep hit, else the end pose) with z raised to max(that z, the sweep's
///   start z). Step 4 sweeps at most twice; the first sweep runs from `start_feet` to the
///   integrated feet.
///   (a) A mid-sweep hit (sweptStructureContacts `hit_t > 0`) whose contacts are all k_step, and
///   for which `steppedSweepLift(solids, sweep start, sweep end, volume)` has a value, keeps the
///   whole move (no stop at the hit), lifts the feet by that value and resolves a contact along
///   (0, 0, 1) when it is > 0.
///   (b) Floor slide, first sweep only: a mid-sweep hit that is not (a), whose contacts are each
///   k_step or a k_face with `normal.z >= k_walk_support_cos`, does not stop the body. From the
///   hit pose, each k_face contact in contact order pushes the feet along its normal by its
///   penetration and resolves along that normal; the rest of the move, `(1 - hit_t)` of it, loses
///   its component into each of those normals (only where `dot(rest, normal) < 0`). A second
///   sweep then runs from the pushed pose over that rest under (a), (b) excluded, and (c). So a
///   body pressed onto a walkable top keeps its whole move along it, at any speed and for every
///   suit, while a wall, a too-high edge or a steeper face met later in the same tick still stops
///   it and a step met later still lifts it.
///   (c) Otherwise the body stops at the hit pose (or stays at the end pose when it overlapped at
///   the sweep's start) and the contacts resolve in `solids` order by kind:
///   k_face pushes along the contact normal by its penetration and resolves along that normal;
///   k_wall pushes along the unit horizontal part `out` of the normal by
///   `wallSeparation(solid, feet, volume, out)` and resolves along `out`; k_step is deferred.
///   After them, when any k_step contact was seen, the feet are lifted by
///   `stepLift(solids, feet, volume, k_step_height_mm + max(sweep start z - feet.z, 0))` with a
///   contact along (0, 0, 1) when the lift is > 0; when stepLift gives std::nullopt (no
///   headroom), every k_step contact resolves as a k_wall instead.
```

The sentences after it ("A step contact's response is ... Horizontal velocity is unchanged by a step.") stay as they are.

### Blast radius

- `src/unbound/physics/body_contacts.cpp` (target `//src/unbound/physics:sim`, 416 reverse deps; a `.cpp` edit recompiles one file and relinks).
- `src/unbound/physics/body_contacts.hpp` (comment only; in `:sim`; included by `physics_world.hpp`, which 79 sources include; target `:types` has 429 reverse deps). A comment edit recompiles those sources once; it is in the same single step, because the step is two files.
- Size: 2 changed files, 1 module, about 20 coder turns.

### Derived data

- Kernel hashes: unchanged in the probe (`kernel_identity_test` passed with the fix). The fix is an intended simulation change, so if a coder's final diff moves either hash, the coder updates the constant and names it in the commit message (the test file's edit rule).
- Snapshot version, wire, replay format, maps, layouts: none. Replays recorded before the change still load; a re-simulation from them diverges wherever a body jetted along a structure top (replays are one-binary deterministic, nothing re-simulates old files).
- Route search results (`routes/`, `tools/route_search`) may find faster routes over structure tops; existing route files stay valid inputs and are not regenerated by this plan.

## Acceptance criteria

1. `src/unbound/physics/body_contacts.cpp` step (4) implements (a), (b), (c) of the sketch; `body_contacts.hpp` carries the sketch's paragraph verbatim.
2. For each suit capsule (light, medium, heavy) with feet exactly on a flat box top and velocity `(v, 0, -w)`, `v` such that `v · k_physics_tick` exceeds half the capsule radius by at least a factor 3 (several substeps), `w` > 0 small (one tick of gravity): `resolveBodyContacts` returns feet whose x advanced by `v · k_physics_tick` within 1 mm, feet z at the top within 1 mm, `velocity.x == v`, `velocity.z >= 0`. (Before the fix the light suit keeps a quarter of the advance, the others a half.)
3. The existing `body_contacts_test`, `step_up_test`, `step_up_run_test` and the whole `bazel test //...` pass unchanged.
4. A thin wall standing on a box top, met by a body pressed onto that top at ski speed, still stops the body on the near side (no tunnelling through the second sweep).

## Test contract

Through `resolveBodyContacts` (public header) on `flatFloor()`-style maps with box solids, as `body_contacts_test.cc` builds them; free heading; every case for the three suit capsules unless it says otherwise.

- Floor slide on a flat top (classes: speed with one substep vs several; each suit): feet on the top, velocity `(v, 0, -w)`. Assert the x advance equals `v · k_physics_tick` within 1 mm, z equals the top within 1 mm, `velocity.x` unchanged, `velocity.z >= 0`. Boundary: `v · tick` just above and just below `r / 2` (one unit either side) give the same full advance.
- Impact accounting of the slide: `removed_normal_speed` equals `w` (the floor contact's closing speed) within `k_speed_tol`, and `impact_demand` equals `contactHitpoints(mass, k_impact_bounce_fraction, w)` (0 below the safe closing speed): the floor contact is resolved exactly once.
- Wall after the floor (light, then heavy): a box top with a thin wall box on it (taller than `k_step_height_mm`) inside the tick's path. The body ends with its capsule on the near side of the wall's face (as `ThinStructureWallAtSkiSpeedStopsOnTheNearSide` asserts) and `velocity.x <= k_speed_tol`.
- Step after the floor: a box top with a second box whose top is above the first by less than `k_step_height_mm` (e.g. half of it) inside the path. The body ends on the higher top (feet z = higher top within 1 mm), `velocity.x` unchanged, `step_lift > 0`.
- Walkable slope: a wedge whose slope normal has `z >= k_walk_support_cos`, body pressed onto its face moving down the slope at several substeps per tick: the move along the face is kept (the advance along the slope's horizontal direction is at least 0.99 of the free advance's), the feet end on the face within 1 mm.
- Not a floor: a face with `normal.z < k_walk_support_cos` (a steep wedge face) hit mid-sweep stops the body at the hit pose as today: the advance is less than the free advance by at least the capsule's travel after the hit.
- Smoke (stepWorld): a flat map with one large box (top well above the floor), a light agent with feet on its top, velocity 50 m/s along the box, controls `ski_held`, `jet_held`, `move_forward`, view along the motion. Over 20 ticks, every tick's horizontal advance is at least 0.9 of `|v_horizontal| · k_physics_tick` of that tick's start velocity. Repeat with the heavy agent.
- Do not test: the substep count, the number of sweep passes, any private helper, exact impact numbers beyond the stated relation, tuning constants.

## Playtest steps

- P-MOV-41 Jet along a structure top (`./play --host`, map `dangerous_crossing_ta`, `bots 0`, 3D, HUD `speed_unit kmh`; light, then heavy): ski onto the bridge deck from either end ramp, then hold ski + forward + jet along the middle of the deck until the energy is empty, release the jet, keep skiing. Correct: the deck and the rail posts stream past at a rate that matches the HUD speed throughout, with one continuous rise in speed while jetting and no change in motion at the moment the jet ends. Wrong: the scenery slows to running pace while the HUD still shows well over 100 km/h, then lurches forward when the jet ends.
- Supersedes: none.

## Sequencing

1. `src/unbound/physics/body_contacts.cpp`: step (4) as in Design (the `body_contacts.cpp` hunk of `probes/bridge-stuck-3/probe.patch`); `src/unbound/physics/body_contacts.hpp`: the `\detail` paragraph of the sketch. Build `//src/unbound/physics/...`, then `bazel test //...`. One commit. Disjoint from plans that do not touch `body_contacts.*`.

## Out of scope / follow-ups

For the orchestrator to file as issues (Area: movement), found in the same replay at 100.5 to 102.6 s:
- Ski field picks a steep face beside the floor: `skiSurfaceWithin` (`src/unbound/physics/ski_field.cpp`) takes the nearest surface; a skier hovering about 95 mm over the deck within about 95 mm of the 1 m bridge rail's inner face flips between deck and rail every one to three ticks (`probes/bridge-stuck-2/restep.txt`, 101540 to 102420), loses the layer's support on every rail tick and grinds on the deck. Proposed rule for its plan: a floor-like candidate (`dot(n, up) >= k_ski_lock_max_up_cos`) within `k_ski_layer + k_ski_layer_ramp` beats any lock face.
- Lock opens on a structure wall from a structure floor: `skiLockBoardClearance` reads only terrain under the board edge (documented "Structures are not consulted"), so on the bridge it measures to the valley floor and a lock opens on the 1 m rail with the feet on the deck (replay 102.43 s).
- Architecture note for the developer: `//src/unbound/physics:sim` holds the whole kernel (416 reverse deps), so any contact or ski fix relinks most of the tree.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (contract paragraph only; declaration unchanged).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
