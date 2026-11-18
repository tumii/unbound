# PLAN-step-up: step onto low structure ledges, no edge catapult

Status: ready
Pair: high
Backlog source: docs/backlog/add-stepping-height.md (part 1 of 3: structures and deployables; see "Out of scope / follow-ups")
Concept sources: guidance/unbound - movement.csv row "physics? / general: everything modeled in terms of forces, impulses, friction etc. no bandaids/artificial limits, no ""unphysical"" transitions". The step-up is a deliberate exception the developer asked for in the draft and confirmed in planning (one step height for every suit). No guidance/deviation file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Today a suit that runs or skis into a low structure edge is thrown upward: at 8.3 m/s every suit leaves a 100 or 150 mm box 0.75 to 1.08 m high, and medium and heavy are launched by 300 mm boxes too. This plan makes a structure or deployable edge whose top is at most 150 mm above the feet a step the body is lifted onto, keeping its horizontal speed. A taller edge acts as a vertical wall. Ramp faces keep their slope response, so ski launches off wedges are unchanged. It closes ISSUE 26-10-28-02 and gives the draft's "10 cm short of a ledge" reach when jetting.

Draft (quoted): "currently, small ledges may catapult you. Define a stepping height (10-20cm?) where the ego model can just travers onto by "stepping up" … This shall also help whenever the stepping height makes the difference between reaching a ledge or not (when jetting up, and the player is only 10cm short, he can step up into the ledge). This shall fix the catapult aswell as give some QoL."

## Scope

- In:
  - Classification of every structure/deployable contact of the agent capsule's bottom hemisphere: face, step edge or wall edge (`classifyLedgeContact`).
  - Step edges: lift onto the top, removing only downward velocity. Wall edges: horizontal push-out and horizontal velocity response. Faces: today's rule.
  - The same classification turns the walking-support normal (`classifyStructureSupport`) and the ski field's structure candidates (`skiSurfaceWithin`) ledge-aware.
  - Grounded, airborne, rising and falling bodies alike. A step landing pays its downward closing speed as today's contact demand.
  - `k_step_height_mm = 150` for every suit.
  - Re-pin `k_kernel_identity_hash`; close ISSUE 26-10-28-02.
- Out (non-goals; do not add):
  - Region walls and region tops (tunnel slab edges, z-span pads). They stay exactly as today: blocked; probe step-height-4 pins it.
  - Terrain (a heightfield, no vertical faces).
  - Any first-person eye or drawn-body smoothing of the lift, presentation samples, wire or snapshot changes.
  - Low round solids (a lying pipe, a sphere, a frustum side) classify as faces and keep launching like a ramp; see follow-ups.

## Current state

- `src/unbound/physics/body_contacts.hpp/.cpp` `resolveBodyContacts` runs one tick's contacts in order: integration, play area, region boundaries, structures/deployables in `solids`, layer pinch, ceiling, ground, slice projection.
  - Structures: `sweptStructureContacts` stops a body at its first contact (`hit_t > 0`) and pushes it out of each contact along `c.normal` by `c.penetration`. A body overlapping at tick start moves first and is pushed out at its end pose (`queryStructureContacts`).
  - Each push calls the local `resolve_contact(n)`: `resolveContactVelocity(v, n, k_impact_bounce_fraction)` (0.05, `physics/constants.hpp`), adding the closing speed to `removed_normal_speed` and its `contactHitpoints` to `impact_demand`.
- Why the catapult happens: the capsule's bottom is a hemisphere, so it meets a box edge below its centre with a slanted normal from the edge to the sphere centre. Its z share is about (r − h)/r at first touch, for radius r and edge height h. Resolving along that normal turns horizontal speed into vertical speed. Probe step-height-1 measured the result per suit, box height and speed.
- Radii (`unbound/common/suit/suits.hpp`, `suitCapsule` in `unbound/kinematics/suit.hpp`): light 300, medium 500, heavy 700 mm. The step height 150 mm is below every radius, so a steppable edge always meets the hemisphere, never the cylinder.
- Walking support: `startSupport` (`physics/agent_drive.cpp`) and the end-of-tick `structure_supported_out` (`physics/physics_world.cpp:596`) both call `classifyFaceSupport` → `classifyStructureSupport` (`physics/surface_contact.hpp/.cpp`). That picks the deepest face with `faceSupportsBody(normal, gap)` (normal.z ≥ `k_walk_support_cos` = 0.5, `unbound/kinematics/tuning.hpp`; gap ≤ `k_ground_epsilon_mm` = 2) and reports that normal. On an edge this is the slanted normal, and the walk drive then accelerates the body up along it.
- Ski field: `skiSurfaceWithin` (`physics/ski_field.cpp`) takes each `queryStructureContacts` contact (capsule inflated by `k_ski_range`) as a `k_structure` candidate with `contact.normal`. It is read by `skiSurfaceAt`, `ski_step.cpp` and `ski_approach.cpp`. A slanted edge normal launches a skier.
- Skiing hovers the feet about 95 mm above the surface on a flat floor. The ski layer gives a one-time 0.37 m/s upward start, measured as the flat-floor sanity line of every probe round. So a skier's feet meet a box edge 95 mm higher than a walker's.
- Region boundary sweep and push-outs (`world/volume_sample.hpp`, `physics/volume_contact.hpp`) only ever give horizontal normals. Map ground supports a body at the column under its centre only (`classifyVolumeContact`). That is why region steps need their own rule and are out of scope.
- `src/unbound/physics/collision.hpp:207` carries `/// \todo ISSUE 26-10-28-02 A 0.1 m box launches a walking suit`. The issue file is `docs/issues/low-26-10-28-02-low-box-launches-walking-suit.md`; its "Done when" is met by this plan's tests.
- STATUS "invariants that bite": "A tick may not depenetrate a body further than its own motion plus one body height". The lift is at most 150 mm plus the tick's own dip, and the wall push at most 2 r (less than every suit's height), so both stay inside it.
- `src/unbound/physics/kernel_identity_test.cc` `k_kernel_identity_hash` (six agents, a 3 m wall box) changes. `k_ski_lock_identity_hash` does not (probe step-height-4).

## Design

Module: `physics` only (`:sim`, plus a doc edit in `:types`' `surface_contact.hpp`). No new package edge. `:sim` gains a dep on `//src/unbound/world:structure_contains` (physics → world is allowed).

Files:
- new `src/unbound/physics/step_up.hpp`, `step_up.cpp` (in `:sim`: `srcs` += `step_up.cpp`, `hdrs` += `step_up.hpp`, `deps` += `//src/unbound/world:structure_contains`; `//unbound/kinematics:tuning` is already a dep);
- `body_contacts.cpp` and the `resolveBodyContacts` Doxygen in `body_contacts.hpp`;
- `surface_contact.cpp` and the `classifyStructureSupport` Doxygen in `surface_contact.hpp`;
- `ski_field.cpp` and the `skiSurfaceWithin` Doxygen in `ski_field.hpp`;
- `kernel_identity_test.cc` (hash constant only);
- `collision.hpp` (issue link removed); the issue file is deleted.

Numbers (all in `step_up.hpp`; engineering choices, recorded here):
- `k_step_height_mm = 150.0`: the draft's 10–20 cm range, one value for every suit (developer decision). At 150 mm (= light radius / 2) the light's edge normal stays at n.z ≥ 0.5 through the whole ride over a step edge.
- `k_ledge_probe_inset_mm = 0.001` and `k_ledge_normal_gap = 1e-4`: the edge test (below). A coarser test (z-share gap 0.05 at 1 mm inset) took the near-vertical edge normal at the end of an edge ride for a face. That still kicked the heavy up at 2.1 m/s walking and the light at 7.3 m/s skiing (probe step-height-3).

Contact rule for a structure contact `c` (solid `s`, unit `c.normal`, point `c.point`) of the capsule with feet `f`:
1. `c.point.z ≥ f.z + radius` (not the bottom hemisphere), or `hypot(n.x, n.y) < 1e-6` → **face**.
2. `q` = `c.point` moved `k_ledge_probe_inset_mm` horizontally against the normal's horizontal part. If `q` is outside `s` (`structureContainsPoint`) → **face**. If `q` lifted to the head height `f.z + capsule height` is inside `s` → **wall**.
3. Otherwise bisect the top `t` of `s` in `q`'s column between `c.point.z` and the head height (60 iterations). `m` = `nearestStructureSurface({s}, (q.x, q.y, t + inset), 10·inset).normal`. Not found → **face**. If `|m − c.normal| < k_ledge_normal_gap`, or `m.z < k_walk_support_cos` → **face** (the contact is on the face itself, e.g. a wedge slope: gap 0.0000 for every suit at 15/30/45°).
4. `t ≤ f.z + k_step_height_mm` → **step**, else **wall**.

Resolution in `resolveBodyContacts` step (4). The base feet for classification are the pose the contacts were found at, with z raised to `max(pose z, start_feet.z)`. A grounded body's integrated z dips about 1 mm below the floor before the ground clamp; without the raise, a 150 mm top reads out of reach.
- Mid-sweep hit (`hit_t > 0`) whose contacts are all **step** at the hit pose: if `steppedSweepLift(solids, start_feet, new_pos, volume)` has a value, keep the full move (no stop at `hit_t`), lift by it, and call `resolve_contact((0,0,1))` when the lift is > 0. Otherwise stop at the hit pose and resolve the contacts by kind as below.
- Contacts resolved by kind (hit pose, or end pose for a body overlapping at tick start), in `solids` order:
  - **face**: today's push along `c.normal` by `c.penetration` and `resolve_contact(c.normal)`.
  - **wall**: `out` = the unit horizontal part of `c.normal`; push by `wallSeparation(s, new_pos, volume, out)` along `out`; `resolve_contact(out)`.
  - **step**: deferred. After the loop, if any step contact was seen: lift = `stepLift(solids, new_pos, volume, k_step_height_mm + max(start_feet.z − new_pos.z, 0))`. With a value: lift by it and call `resolve_contact((0,0,1))` when it is > 0. Without one (no headroom): resolve every step contact as a wall.
- `resolve_contact((0,0,1))` removes downward speed only, adds it to the contact demand as any landing does, and honours rubber patches as every contact does. Horizontal velocity is never touched by a step.

Support and ski field: `ledgeAwareNormal` returns (0,0,1) for a step contact, the unit horizontal part for a wall contact, and `c.normal` for a face.
- `classifyStructureSupport` judges `faceSupportsBody` on it and reports it. Feet are `capsule_bottom − radius·ẑ`; height is `capsule_top.z + radius − feet.z`.
- `skiSurfaceWithin` gives its structure candidates that normal instead of `contact.normal`. Feet are the query's `feet`; the capsule is `volume`.

Determinism: all new code is pure double arithmetic on (solids, poses) inside `step()`. It uses no containers with unordered iteration, and its bisection counts are fixed. Bots, client prediction, preview trajectories and replays use the same `step()`. No wire, snapshot or map format change.

### Public API sketch

`src/unbound/physics/step_up.hpp` (namespace `unbound`):

```cpp
/// \brief Height (mm) of the highest structure ledge a body is lifted onto instead of being stopped,
///   the same for every suit.
inline constexpr double k_step_height_mm = 150.0;
/// \brief Horizontal inset (mm) into a solid at which classifyLedgeContact reads the top above a
///   contact.
inline constexpr double k_ledge_probe_inset_mm = 0.001;
/// \brief Least distance between a contact normal and the top's normal for the contact to count as
///   an edge.
inline constexpr double k_ledge_normal_gap = 1e-4;

/// \brief How one structure contact of an upright capsule resolves.
/// \detail `k_face`: on a face of the solid (wedge slope, box top, curved pipe side) or not in the
///   bottom hemisphere: today's contact rule. `k_step`: on an edge or side whose walkable top lies
///   at most k_step_height_mm above the feet: the body is lifted onto it. `k_wall`: on an edge or
///   side whose top is higher: a vertical wall.
enum class LedgeContact : std::uint8_t { k_face, k_step, k_wall };

/// \brief Classifies `contact` (a contact of the upright capsule of `radius` and total `height`
///   whose feet are at `feet` against `solid`).
/// \pre `contact` came from queryStructureContacts / sweptStructureContacts against `solid` (unit
///   outward normal, point on the solid's surface); radius > 0; height > 2 * radius.
/// \detail With n = contact.normal and p = contact.point:
///   k_face when p.z >= feet.z + radius, or hypot(n.x, n.y) < 1e-6.
///   q = p moved k_ledge_probe_inset_mm along -(n.x, n.y, 0)/hypot(n.x, n.y). k_face when q is not
///   inside `solid` (structureContainsPoint). k_wall when (q.x, q.y, feet.z + height) is inside
///   `solid`. Otherwise t = the top of `solid` in q's column, bisected between p.z and feet.z +
///   height; m = the normal of nearestStructureSurface({solid}, (q.x, q.y, t +
///   k_ledge_probe_inset_mm), 10 * k_ledge_probe_inset_mm). k_face when none is found, when |m - n| <
///   k_ledge_normal_gap, or when m.z < k_walk_support_cos. Else k_step when t <= feet.z +
///   k_step_height_mm, k_wall otherwise.
///   Examples: a box edge whose top is feet + 149 mm is k_step, at feet + 151 mm k_wall; a box side
///   touched by the cylinder part is k_face; a wedge's slope face is k_face; a lying round pipe's
///   side is k_face. Pure.
[[nodiscard]] LedgeContact classifyLedgeContact(StructurePrimitive const& solid,
                                                SurfaceContact const& contact,
                                                Vec3<Length> const& feet, Length radius,
                                                Length height);

/// \brief classifyLedgeContact with `volume`'s radius and height.
[[nodiscard]] LedgeContact classifyLedgeContact(StructurePrimitive const& solid,
                                                SurfaceContact const& contact,
                                                Vec3<Length> const& feet, Capsule const& volume);

/// \brief The normal a support or ski query uses for `contact`: (0, 0, 1) for k_step, the unit
///   horizontal part of contact.normal for k_wall, contact.normal for k_face
///   (classifyLedgeContact with the same arguments).
/// \pre as classifyLedgeContact.
[[nodiscard]] Vec3<double> ledgeAwareNormal(StructurePrimitive const& solid,
                                            SurfaceContact const& contact,
                                            Vec3<Length> const& feet, Length radius,
                                            Length height);

/// \brief Whether the upright capsule `volume` with feet at `feet` touches none of `solids`
///   (queryStructureContacts is empty). An empty span is always clear. Pure.
[[nodiscard]] bool capsuleClearOf(std::span<StructurePrimitive const> solids,
                                  Vec3<Length> const& feet, Capsule const& volume);

/// \brief The least upward lift in [0, max_lift] after which the capsule is clear of every solid.
/// \pre max_lift >= 0.
/// \detail 0 when the capsule at `feet` is already clear. std::nullopt when it is not clear even at
///   feet + max_lift (no headroom). Otherwise the result L is bisected (30 iterations) such that
///   capsuleClearOf at feet + L holds and L lies within max_lift / 2^30 of the least such lift. Pure.
[[nodiscard]] std::optional<Length> stepLift(std::span<StructurePrimitive const> solids,
                                             Vec3<Length> const& feet, Capsule const& volume,
                                             Length max_lift);

/// \brief The step lift at `end_feet` for a tick that moved the capsule from `start_feet` to
///   `end_feet`, or std::nullopt when the path raised by k_step_height_mm is not clear.
/// \detail std::nullopt when sweptStructureContacts of the capsule from start_feet + (0, 0,
///   k_step_height_mm) to end_feet + (0, 0, k_step_height_mm) finds any contact. Otherwise
///   stepLift(solids, end_feet, volume, k_step_height_mm + max(start_feet.z - end_feet.z, 0)).
///   Pure.
[[nodiscard]] std::optional<Length> steppedSweepLift(std::span<StructurePrimitive const> solids,
                                                     Vec3<Length> const& start_feet,
                                                     Vec3<Length> const& end_feet,
                                                     Capsule const& volume);

/// \brief The least shift along the unit horizontal `direction` after which the capsule no longer
///   touches `solid`.
/// \pre direction is a unit vector with direction.z == 0.
/// \detail 0 when it is already clear. 2 * radius when it is still not clear at 2 * radius.
///   Otherwise the shift S is bisected (30 iterations) such that the capsule at feet + direction * S
///   is clear of `solid`, within 2 * radius / 2^30 of the least such shift. Pure.
[[nodiscard]] Length wallSeparation(StructurePrimitive const& solid, Vec3<Length> const& feet,
                                    Capsule const& volume, Vec3<double> const& direction);
```

Changed Doxygen (behaviour contract; the tester reads it):
- `resolveBodyContacts` (`body_contacts.hpp`) `\detail`, step (4): add the ledge rule exactly as in "Resolution" above. Name the base feet (the pose's z raised to `start_feet.z`), the mid-sweep pass-through via `steppedSweepLift`, the per-kind push and velocity response, the deferred step lift with its `max_lift`, and the no-headroom fallback to wall. Add: "a step contact's response is `resolveContactVelocity` along (0, 0, 1): it removes only downward speed and adds to `impact_demand` and `removed_normal_speed` like any contact. A wall contact's response is along the horizontal unit normal. Horizontal velocity is unchanged by a step."
- `classifyStructureSupport` (`surface_contact.hpp`): "the face test and the reported normal use `ledgeAwareNormal(s, contact, feet, radius, capsule_top.z + radius − feet.z)` with feet = `capsule_bottom − radius·ẑ`: a step edge supports with normal (0, 0, 1), a wall edge never supports."
- `skiSurfaceWithin` (`ski_field.hpp`), structures candidate: "with the normal `ledgeAwareNormal(solids[i], contact, feet, radius, height)` of the capsule `volume`".

### Blast radius

- `//src/unbound/physics:sim`: 277 reverse deps (`bazel query 'rdeps(//..., //src/unbound/physics:sim)' | wc -l`). Every change in this plan lands in `:sim` sources or new `:sim` headers.
- `//src/unbound/physics:types`: 285 reverse deps. Only the Doxygen of `surface_contact.hpp` changes (no declaration). That is in sequencing step 3, after the behaviour exists.
- No header outside `physics` changes. Size: 12 files (2 new, 9 edited, 1 issue deleted), one module, about 80–120 coder turns.

### Derived data

- `k_kernel_identity_hash` in `kernel_identity_test.cc`: changes (first divergence at tick 59; the scenario still places its mine, at tick 648 instead of 437; probe step-height-4). In scope: the coder copies the hash the test prints after each behaviour step. `k_ski_lock_identity_hash`: unchanged.
- Snapshot version, wire format, maps, hold tables: unchanged (no serialized field).
- Recorded replays in `replays/`: they re-simulate inputs, so paths near low structures play differently. Replays are one-binary deterministic already (STATUS), so this is out of scope.
- Relation tests on body numbers: none (no body or placement number changes).

## Acceptance criteria

- `src/unbound/physics/step_up.hpp/.cpp` exist with the API above; `:sim` lists them and depends on `//src/unbound/world:structure_contains`; `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.
- On a flat floor with a box whose top is 100 or 150 mm, each suit (light, medium, heavy) walking in at run speed ends grounded on the box top. Its z never exceeds the top, and its final x speed equals the same run without the box.
- Skiing in at 30 m/s with `ski_held`, each suit's max z exceeds the top by no more than the same suit's flat-floor ski run's max z. Its final x speed equals that flat-floor run's.
- A box whose top is 300 or 500 mm stops every suit walking at run speed with z never above 0. Skiing at 30 m/s into it, no suit's max upward speed exceeds its flat-floor ski run's. No launch for any suit.
- A wedge of 15, 30 or 45° keeps the slope response: the velocity after the first slope contact equals `resolveContactVelocity(v, slope normal, k_impact_bounce_fraction)`.
- An airborne body moving 4 m/s horizontally toward a 2 m box, feet 50 or 100 mm below the top, ends grounded at a z within 2 mm below the top, for each suit. With feet 200 or 300 mm below the top it does not end on the box.
- Region pads are unchanged: a 150 mm `k_solid` `k_z_span` pad still stops a walking body at its edge.
- `kernel_identity_test` passes with the re-pinned `k_kernel_identity_hash`; `k_ski_lock_identity_hash` is unchanged in the diff.
- `docs/issues/low-26-10-28-02-low-box-launches-walking-suit.md` is deleted, and `grep -rn 'ISSUE 26-10-28-02'` finds nothing.
- `tools/run_tests.sh` is green.

## Test contract

Fixtures: `testing::wideFlatFloor()` (80 m flat at z = 0). Boxes long enough that a run ends on them (e.g. 40 m along the run). Each suit via `suitCapsule`. Runs through `step(prev, input, now, map, freeHeading(), solids)` with `view_yaw` 0 (+x). Relations only; no tuning literals except the documented `k_step_height_mm` boundary.

- `classifyLedgeContact` (via a real contact from `queryStructureContacts`):
  - box edge, top at feet + 149 mm → `k_step`; feet + 151 mm → `k_wall` (one mm inside and outside the documented boundary);
  - box side met by the cylinder part (top above `feet + radius`) → `k_face`;
  - wedge slope (15/30/45°) → `k_face`;
  - box top met from straight above (horizontal normal part < 1e-6) → `k_face`;
  - lying convex pipe of the same top height as a step box → `k_face`.
  - Every suit for the box cases.
- `ledgeAwareNormal`: equals (0,0,1) for a step contact, has z == 0 and unit length for a wall contact, and equals `contact.normal` for a face contact.
- `capsuleClearOf`: empty span → true; a capsule standing beside a box → true; one overlapping it → false.
- `stepLift`:
  - clear start → 0;
  - capsule overlapping a box edge with top ≤ max_lift above the feet → a value L with `capsuleClearOf(feet + L)` true and `capsuleClearOf(feet + L − 0.01 mm)` false;
  - a second box above leaving less headroom than max_lift needs → `std::nullopt`;
  - max_lift 0 on an overlapping pose → `std::nullopt`.
- `steppedSweepLift`: a raised path blocked by a box higher up → `std::nullopt`; an open raised path over a step box → equals `stepLift(solids, end, volume, k_step_height_mm + dip)`.
- `wallSeparation`: clear pose → 0; an overlapping pose → S with the shifted capsule clear and the capsule at S − 0.01 mm not clear; a pose still overlapping at 2 r → 2 r.
- `resolveBodyContacts`:
  - a step contact never increases `velocity.z` and leaves `velocity.x`/`.y` unchanged;
  - a falling body stepping onto a ledge reports `removed_normal_speed` equal to its downward closing speed;
  - a wall contact's resulting velocity has no added z component;
  - with no solids the result is identical to today's (an empty span, as in the existing tests).
- `classifyStructureSupport`: a capsule perched on a step edge is supported with normal (0,0,1); a capsule touching a wall edge (top > step height) is not supported.
- `skiSurfaceWithin`: near a step edge the structure candidate's normal is (0,0,1).
- Smoke (one scenario through `step()`): each suit walks at run speed onto a 150 mm box and ends grounded on top, with z never above the top and its run speed kept. Then it skis at 30 m/s into a 300 mm box and its max upward speed does not exceed its flat-floor ski run's.
- Do not test: the values of `k_ledge_probe_inset_mm` / `k_ledge_normal_gap`, bisection counts, exact lift or separation values beyond the stated relations, the ski hover height, the exact kernel hash (the existing test pins it).

## Playtest steps

- P-MOV-30: `./play --host` on a map with low structures (tutorial pads, any crate or platform edge; e.g. an editor test map with boxes of 0.1, 0.15, 0.3 and 0.5 m on flat ground). Do each of the following with light, medium and heavy, at walk, at run, and skiing in from a slope:
  1. Run onto a 0.1 m and a 0.15 m box: the body rises onto it without a hop and keeps its speed. Wrong: a hop or launch, or getting stuck at the edge. Over-corrected: the view pops up with no sense of a step. That pop is expected until the dip plan lands, so judge only the motion.
  2. Run into a 0.3 m and a 0.5 m box: the body stops at it like a wall. Wrong: thrown upward. Over-corrected: sliding sideways along it far more than along a tall wall.
  3. Jet up beside a 2 m ledge and drift onto it when the feet are about 10 cm short: you end up on top. About 20 cm short: you do not.
  4. Ski onto a wedge ramp: launches off the lip feel exactly as before.

## Sequencing

1. Add `step_up.hpp/.cpp` with the API and Doxygen above. Add them to `:sim` with the `structure_contains` dep. No call sites yet: the tree builds and every test is unchanged.
2. `body_contacts.cpp`: the structure block per "Resolution" (mid-sweep pass-through, per-kind resolution, deferred step lift, base-feet raise), plus the `resolveBodyContacts` Doxygen in `body_contacts.hpp`. Run `bazel test //src/unbound/physics:kernel_identity_test` and re-pin `k_kernel_identity_hash` to the printed value. Green.
3. `surface_contact.cpp` (`classifyStructureSupport` via `ledgeAwareNormal`) and `ski_field.cpp` (`skiSurfaceWithin` structure candidates), with their header Doxygen. Re-pin `k_kernel_identity_hash` again if it moved (the final value after this step is the one probe step-height-4 measured: 14885406982707851775). Green.
4. Remove the ISSUE 26-10-28-02 link from `collision.hpp`, delete the issue file, and run `python3 scripts/check_docs_refs.py --check`.

Steps 2 and 3 both touch `physics:sim`, so they cannot run in parallel with another plan editing `body_contacts.cpp`, `surface_contact.cpp` or `ski_field.cpp`. They are disjoint from render, animation and net work.

## Probe record

Every row comes from the walk at run speed (8.3 m/s) and ski at 30 m/s runs. The sanity lines passed in each cited round. Round 1's ski rows reached the map edge, so only its walk rows and the premise are cited.
- step-height-1 (`generated/probe/step-height-1/`, BASE bc3119f), today's behaviour:
  - walk onto 100/150 mm boxes: max z 755–1078 mm, max vz 3.8–4.5 m/s, every suit;
  - 300 mm: medium 669 / heavy 1071 mm;
  - 500 mm: heavy 555 mm.
  - Edge test premise: z-share gap between the top normal and the contact normal ≥ 0.14 on every box edge, 0.0000 on every wedge face, 0.012–0.026 on lying pipes.
- step-height-3 (`generated/probe/step-height-3/`, BASE 16a1c76): with the coarse edge test, the heavy walk kicks 2.1 m/s up and the light ski 7.3 m/s at the end of the edge ride. That is why `k_ledge_normal_gap` compares full normals at a 0.001 mm inset.
- step-height-4 (`generated/probe/step-height-4/`, BASE f17195f), this plan's rule, structures only:
  - walk onto 100/150 mm boxes: every suit ends on top, overshoot 0, final speed 8333 mm/s (equal to flat floor);
  - ski onto them: max z = top + 95 and final speed identical to each suit's flat-floor ski run;
  - 300/500 mm: walk blocked at z 0, ski max vz 320–342 mm/s (flat-floor ski 367);
  - wedges: max z / max vz identical to round 1 for all nine suit × slope rows;
  - airborne 50/100 mm short: on top (heavy at 100 short perched 1 mm low, 39 mm outside the edge); 200/300 short: not on top;
  - region pads unchanged;
  - physics package: 91/92 pass; only the kernel identity hash differs.
  - A ski at 30 m/s into a 160 mm box steps up, because the 95 mm hover puts the top within 150 mm of the feet. That follows from the rule as designed.

## Out of scope / follow-ups

- PLAN 2 (next): region steps. Region tops are supported at the body's centre column only, so a step from outside lifts, falls back and lifts again (probe step-height-3, rows `region150`: blocked at the edge for every suit). That plan needs a footprint ground rule for region tops in `volume_contact` / `body_contacts`. It also touches ISSUE 26-08-03-01 (b).
- PLAN 3: the gentle lift the draft asks for ("deeper into the knees -> normal", 100–200 ms). The sim reports each step-up as a presentation sample, and the first-person eye and the drawn body sink by the rise and recover. Remote agents on a joined client get no step flag (no wire change).
- Low round solids (lying pipes, spheres, frustum sides) classify as faces and still launch like ramps (probe step-height-4 `pipe150`: max z 894–1076 mm). The orchestrator files this as a low issue for the developer to decide.
- Design source: the movement row's "no bandaids … no unphysical transitions" against this step-up. Whether to record it as `guidance/deviation-step-height.md` is the developer's call (human-owned).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples (none used); no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`surface_contact.cpp` and `ski_field.cpp` include `step_up.hpp`, which includes `surface_contact.hpp`; no header includes back).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
