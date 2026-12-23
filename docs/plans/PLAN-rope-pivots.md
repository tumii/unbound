# PLAN-rope-pivots: a rope bends where the solid is, and does not follow the view

Status: ready
Branch: feature/physics-exact
Pair: high
Backlog source: none; first half of piece PX-9 of `PLAN-RUNWAY-physics-exact.md`, findings R2, R3, R4 and R7 of the physics review, ISSUES 26-10-25-08, 26-11-24-13, 26-12-22-35
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A player who swings on a rope can turn the view beside a wall without losing the rope.
The rope goes over the rim of a half pipe, lies round a pipe and a tapered tower, and bends at the real edges of a tilted block instead of cutting through them or snapping.
It straightens again as soon as the way is free.

## Scope

- In:
  - the rope's owner end in the simulation is the capsule centre (R2, 26-10-25-08);
  - an edge pivot the rope has left at the end of its edge goes away (R3);
  - pipes and bends: rims are edges, the outer shell is round, and a rope anchored on one is tested against it (R4, R7);
  - an attached rope that suddenly lengthens by more than its ends moved snaps instead of pulling;
  - tapered frustums as cones (26-12-22-35), edges of pitched and rolled boxes and wedges (26-11-24-13).
- Out:
  - the deployable as a target (R6): its own plan, the second half of PX-9;
  - thin bars the rope jumps between two ticks (R5); ropes over a tower's rim or a capsule's cap; the exact shape of a bend's shell: see "Issues to file";
  - more than two pivots or a second edge: the budget stays (runway decision: "snaps at the second edge");
  - band, cuts, hook flight, cooldowns and every tuning number; the terrain test along the legs.

## Current state

- `updateRopePivots` (`src/unbound/physics/grapple_step.cpp`) solves the pivots from the launcher muzzle, `grappleOwnerEnd`, which turns with the view. The band is measured from the capsule centre (`agentCenter`, same file) through those pivots. The muzzle stands up to about 0.95 m from the centre and can lie behind a wall (ISSUE 26-10-25-08, and the file comment "Two owner ends" in `grapple_step.hpp`).
- `solvePivot` (`unbound/kinematics/rope.cpp`) clamps an edge's contacts to the edge and always holds while the angle is positive, so the rope hangs on a corner it could leave.
- `classifyContact` gives an arc or a bend a `k_point` at the contact. The next touch gives another point, the third snaps the rope. `wrapAnchorStructure` (step 5) snaps a rope that enters its anchor's pipe, but looks only when the owner is behind the anchor's face plane, so a rope anchored inside a half pipe runs through its wall.
- `frustumSide` takes one radius for a cone, `localToWorld` applies the yaw only.
- The wire carries `kind`, `structure`, `feature`, `winding` and the angle for every pivot, and `checkedRopePivot` (`src/unbound/sync/serialization.cpp`) does not limit `feature`. New features need no format change.
- Both renderers call `ropePath` with the muzzle, and `grappleRopeGeometry` (`src/unbound/animation/grapple_pose.hpp`) replaces the first point by the drawn launcher.

## Design

Modules: `//unbound/kinematics:rope`, `physics:sim`, two call sites in `render/`. One new dependency inside `unbound/`: `kinematics:rope` on the suit table in `unbound/common` (for the capsule height), an allowed direction. No thread, config key, binding, wire or map format change.

### 1. One owner end

`ropeOwnerEnd(agent)` is the capsule centre. `advanceGrappleHook` (wrapping, attach length), `applyGrappleTethers` and both renderers use it.
The hook still leaves the muzzle, and its flight range is still measured from there: the length compared with `Grapple::range` is that of the path from `ropeOwnerEnd` with its first point replaced by `grappleOwnerEnd`. The aim preview measures from the muzzle too, so it and the flight agree, and the reach stays what it is. Measured from the centre the hook reaches 1.0 to 1.2 m less far, and the tutorial's swing from pillar D is out of reach.
The rope that is drawn and cut is another matter: section 6.

### 2. Axes

`RopeAxis` gets `taper`, the radius gained per mm along the direction (0 for all but a frustum); the radius at axial coordinate z is `radius_mm + taper * z`.
`ropePivotAxis` gets `near_mm`, a point near the bend: the contact when a pivot is inserted, the stored `owner_point` afterwards. Only bends read it.

- **Box, wedge**: `localToWorld` applies yaw, pitch and roll, R = Rz(yaw) Ry(pitch) Rx(roll), as `structureAxes` (`world/structure_frame.hpp`) does. `kinematics` must not include `world`, so it is written out.
- **Frustum side**: taper = (top radius - bottom radius) / height, radius at the bottom = bottom radius + rope radius * sqrt(1 + taper^2). That is the cone a rope radius off the surface.
- **Pipe rims**, `k_edge` on `k_arc` and `k_bend`, features 0 to 7. With lo and hi the inner and outer shell radius:
  - 0 to 3, the two sweep ends: 2 * end + shell (0 inner, 1 outer). None on a full ring. A rounded lip (`ArcEdge::k_rounded`) has feature 2 * end only: one line at (lo + hi) / 2 with the radius (hi - lo) / 2 + rope radius, so the rope rolls over the lip and uses one edge.
  - 4 to 7, the two open ends: 4 + 2 * end + shell, the end's circle within the sweep. None at a joined end or on a closed bend.
  - A sweep end of an arc is a straight line, sheared by `slope`. All others are circles. A circle's axis is its tangent at the angle where |P - far| + |P - owner| is least, searched by golden section (40 steps) within 0.3 rad of `near_mm`'s angle and inside the circle's range. The tangent is unlimited, except that it ends at the contact where the range ends.
- **Pipe shell**, `k_round` feature 0 on `k_arc` and `k_bend`, radius hi + rope radius: for an arc its axis, sheared by `slope`, over its length; for a bend the tangent of its centreline, found as above.

A cylinder stands in for the shell of a sloped arc and of a bend. On a slope it lies outside the pipe by at most hi * (1 - cos(slope angle)); on a bend see "Issues to file".

### 3. Solving

`solvePivot` with taper 0 is unchanged, bit for bit. With a taper:

- the tangent angle and length at each end use the radius at that end's own z;
- the cone is unrolled: both ends and both contacts in polar coordinates about its apex, the wrapped angle scaled by sin of the half angle. The rope is a straight line there, which gives both contacts. When the unrolled angle between the ends reaches pi, the short way leads over the apex: not holding.

`wrappedLength` gives the length on the cylinder or cone between two contacts. `PivotSolution`, `ropePath` and `pivotArcLength` all use it. `ropePath` draws the arc along the same curve, and also for an edge whose radius is more than 1.5 rope radii (a lip).
`PivotSolution` gets `clamped`: an edge solution whose free contacts lie beyond the edge's end.

### 4. The per-tick rules, by the steps of `updateRopePivots`

- **Step 2.** A clamped edge pivot goes when the straight leg between its neighbours meets no solid. A shell pivot on an arc or bend goes when either contact is off the shell (below), unless a contact has only passed an end of the sweep: then the rope lies on the shell up to that end and goes on over the rim there.
  - The solution must hold. For each contact past an end, by the angle e about the section's centre: turn it back about the pivot's axis by e, its axial coordinate in proportion, and take e off the wrapped angle.
  - Wrapped angle left: the shell pivot stays with these contacts. Beside each contact set back, the rim of that end joins on the same side, unless the neighbouring pivot there already is a `k_edge` of this pipe: the outer rim (2 * end + 1), on a rounded lip its one line (2 * end), by the insertion solve from the set-back contact, with the shell pivot's winding only: the rope goes on turning the same way. When that solve does not hold (the rope has barely passed the end), the shell pivot stays alone; step 3 still tests the leg.
  - No wrapped angle left: the rim alone takes the pivot's place, when its solve from the pivot's two neighbours holds.
  - All of it only within the budget of `admits` (two pivots, one `k_edge`, the pivots not yet solved included). Else, and when a turned contact is not on the sweep, the pivot goes.
- **Step 3, classification on an arc or bend.**
  1. The rims within 1000 mm (plus the axis radius) of the leg, nearest first (ties by feature); the first with a holding insertion solve wins, as on a box.
  2. Else, when the contact lies on the outer shell, the shell; both solved contacts must be on it.
  3. Else, on a bend, `k_point` at the contact as today.
  4. Else snap: the rope would run through the wall from inside.
  "On the shell": the point's distance from the section's centre is at least hi - 100 mm (the contact itself: hi - 1 mm), and its angle lies in the sweep.
- **Step 3, a second edge.** When the new pivot is not admitted and the front pivot was clamped in step 2, the rope has passed the end of its edge, as at the joint of two flush blocks. Classify the hit again from the neighbour behind the front pivot. When that gives a `k_edge`, and neither the leg to it nor the leg from it to the owner meets a solid (the anchor's structure left out where that leg starts at the anchor), it replaces the front pivot. Else snap.
- **Step 4.** The last pivot's own structure is left out only when it is convex: not on an arc or bend.
- **Step 5.** For an arc or bend the leg always is swept, from the anchor's surface point raised by one rope radius along its normal, and a hit is classified as in step 3 instead of snapping. The other shapes keep their face-plane test.
  A rope anchored on a frustum's flat top or bottom bends at the point of the rim where it is shortest, among the points the owner's side can see: with y the neighbour on the owner's side, a_y its angle about the tower's axis and rho its distance from the axis, the angles within acos(R_y / rho) of a_y. R_y = rim radius + rope radius + taper * (y.z - the rim point's z) is the tower's radius at y's height; for rho <= R_y only a_y itself (that is today's point). Only the way from a_y towards the anchor's angle, the short way round, is searched: 16 equal steps, then golden section (40 steps) between the neighbours of the best one, and the better of the two results. Golden section alone is wrong here, since the length can have two minima. The pivot stays a `k_point`.

`admits` stays: two pivots, one `k_edge`. A flat rim has two edges, like the top of a wall, so a rope pulled down on the far side snaps at the second one. A rounded lip is one edge and holds.

### 5. A rope that jumps snaps

A taut rope never lengthens by more than its two ends moved. In `applyGrappleTethers`, for an attached rope: before `updateRopePivots`, `bound` = the length of `ropePath` with the stored pivots between last tick's ends (`ropeOwnerEnd` moved back by `position - prev_position`; the stored `anchor`) + how far the owner moved + how far the far end moved + `k_rope_jump_slack_mm`. When the path after the update is longer than `bound`, the rope has been put on a wrong edge: clear it as any other snap (`clearRopeWithArmFloor`), before any impulse. A flying hook has no such test: its length pulls nobody.

### 6. The rope as drawn

The simulation's bends suit a rope from the capsule centre. The launcher is 1.0 to 1.2 m away, so the drawn first stretch needs bends of its own.

- `launcherGrapple(owner, clamp, map)` (new, `grapple_step.hpp`): a copy of the owner's grapple after one `updateRopePivots` from `grappleOwnerEnd` with `SolidSet{map}`, or the stored grapple when that snaps, when a map structure lies within one rope radius (15 mm) of `grappleOwnerEnd` or holds it inside, or when the phase is neither `k_flying` nor `k_attached`. It is never written back to the world, so bends, band and pull stay on the centre.
- **Drawing.** After the `FrameScene` is built (its agents are at their interpolated positions), the app and `tools/scene_viewer` replace `live.grapple` of `ego`, of `follow_state` when `follow_active`, and of every entry of `agents` by `launcherGrapple`, with `clamp` = `FrameScene::aim_clamp`. One helper, `drawRopesFromLaunchers(FrameScene*, GameMap const&)`, in a new target `//src/unbound/app:drawn_ropes`, beside where both already read physics for `ego_attach_face`. `render` and `shell` must not reach physics.
- Both renderers pass the drawn launcher, instead of `ropeOwnerEnd`, to `ropePath` as the owner end. The arm's swing moves the drawn launcher a little off the muzzle; the bends are not solved again for that.
- **Cuts.** `cutRopesByDamage` tests `ropePath(launcherGrapple(...), grappleOwnerEnd(...), anchor)`: a round cuts the rope that is drawn. It is computed only once a round or a burst of this tick passes the payload and time filters.
- The flight range keeps section 1's path: it needs a length only, and solving bends a second time for it buys nothing.
- A launcher in or touching a solid has no steady answer: the update finds a bend in one frame and none in the next. The stored bends hold still, so they are drawn. The rope then ends in the wall the launcher is in; that is the arm's fault, not the rope's (see "Issues to file").

**Arc points.** `ropePath` places an arc's points so that a chord leaves the arc by at most `k_rope_arc_sagitta_mm` = 3: the step is the smaller of 1/16 turn (`k_rope_arc_samples_per_turn`, now the least number) and 2 acos(1 - 3 / r), r the larger radius at the two contacts (a radius under 3 mm counts as 3). That is 41 points a turn at 1 m and 86 at 4.5 m; the cap rises from 64 to 256 points. `length_mm` comes from `wrappedLength` and does not change.

### Numbers

All are engineering choices, beside the code that uses them: `k_rope_jump_slack_mm = 200` (at 500 and 1000 mm, 5 and 6 of the 9 kicks below remain); 1000 mm rim reach (walls of 100, 300 and 1000 mm measured); 100 mm shell slack (a bend's cylinder leaves the shell by 93 mm at 1.5 m along a 12 m bend); 0.3 rad and 40 golden-section steps (interval below 1e-8 rad); 16 steps along a tower's rim; 3 mm of chord, a fifth of the rope's radius, where 16 points a turn leave 20 mm at 1 m and 87 mm at 4.5 m; taper under 1e-6 counts as a cylinder.

### Public API

```cpp
// unbound/kinematics/rope.hpp
/// \brief Where the simulation's rope starts: the agent's capsule centre, `position + (0, 0, suit
///   height / 2)`. Does not turn with the view. Pure.
/// \pre `agent.spawn.suit_type` valid.
[[nodiscard]] Vec3<Length> ropeOwnerEnd(PlayerState const& agent);

struct RopeAxis {
    // ... as today, `radius_mm` now "at t = 0", and:
    double taper = 0.0;  ///< Radius gained per mm along `direction`; 0 on all but a frustum.
};

/// \brief ... as today, with `near_mm` a point near the bend: it picks the place on a bend's circles.
/// \detail ... the shapes and features of Design 2 ...
[[nodiscard]] std::optional<RopeAxis> ropePivotAxis(StructurePrimitive const& structure,
                                                    RopePivotKind kind, std::uint8_t feature,
                                                    Vec3<double> const& far_side_mm,
                                                    Vec3<double> const& owner_side_mm,
                                                    Vec3<double> const& near_mm,
                                                    double rope_radius_mm);

struct PivotSolution {
    // ... as today, and:
    bool clamped = false;  ///< An edge the taut rope would leave past one of its ends.
};

/// \brief The length of a rope lying `wrapped_rad` round `axis` between the axial coordinates
///   `z_far_mm` and `z_owner_mm`.
/// \pre `wrapped_rad >= 0`; both ends on the same side of a cone's apex.
/// \detail Taper 0: the helix, sqrt((radius * wrapped)^2 + dz^2). Else the straight line on the
///   unrolled cone. Pure.
[[nodiscard]] double wrappedLength(RopeAxis const& axis, double wrapped_rad, double z_far_mm,
                                   double z_owner_mm);
```

- `updateRopePivots`: the `\detail` of steps 2 to 5 is rewritten to section 4. The remark on clipping "slightly into its wider part" in step 4 goes.
- `grappleOwnerEnd`: where the hook launches from, where its flight range is measured from, and where the drawn rope and its cuts start.
- `advanceGrappleHook`, `applyGrappleTethers`: the `\detail` names the range's start and the jump rule.
- `launcherGrapple`, `drawRopesFromLaunchers`, `k_rope_arc_sagitta_mm`: section 6. `ropePath`'s `\detail` and both renderers' comments on where the rope starts follow it.
- File comment of `grapple_step.hpp`: one owner end for wrapping and band; the drawn rope and the cuts have their own bends; the ISSUE line goes.
- `unbound/state/rope.hpp`: comments only. `k_edge` also a pipe's rim, `k_round` also a pipe's outer shell, `k_point` a frustum's rim, a capsule's cap, or a bend the rope cannot lie round.

### Evidence

Probe `probes/rope-pivots-1` (`prototype.patch` applies to `d89027a31` with `-p0`; drivers, output). "Today" is that commit's rope. The patch is a measuring aid: its formatting, vectors and repeated clauses are not to be committed.

| | today | this plan |
|---|---|---|
| 5 mm beside a wall, view turned once round, 100 ropes: snapped | 100 | 0 |
| Pole edge 1.1 m away, same turn: band length moves by up to | 99 mm | 0 |
| Owner rises over a box corner, 400 ropes: still bent at the end; longest detour | 203; 1,287 mm | 0; 0 |
| same, box tilted up to 0.4 rad: snapped; still bent | 147; 27 | 26; 11 |
| Over a half pipe's round lip and down outside, walls 100 to 1000 mm, pipe and bend, 720 ropes: snapped | 446 | 0 |
| same, flat rim, anchored outside, 360 ropes: snapped | 0 | 14 |
| same, all rims: most rope inside the wall | 3,283 mm | 0 |
| Along pipe pieces with a round lip, 400 ropes: snapped | 268 | 0 |
| Round seven tapered towers, 1,792 ropes: snapped | 944 | 0 |
| Down across a closed straight pipe at 2 m/s, 400 ropes: snapped | 400 | 18 |
| same at 10 m/s | 255 | 10 |
| same, closed bend, at 2; 10; 30; 60 m/s | 395; 223; 39; 35 | 171; 167; 147; 91 |

12,000 random ropes on eight maps, owner drifting for up to 2 s: 1,227 snapped today, 787 with this plan; 6,787 ticks with over 60 mm of rope in a solid against 274 of about 1.6 million; 70 ropes that lengthen by over 200 mm in a tick against 15.

- **Bends at 30 m/s and more snap more often than today.** Today's rope holds there because its point lies on the shell while the legs run through the wall.
- **Flat rims anchored inside the pipe always snap once the owner is below the rim** (at 34 to 133 mm below, by wall thickness). That is the second edge. Today 32 to 34 of 60 snap, the others run through the wall.
- **Cost of one `updateRopePivots`, least of three runs on a busy machine:** `ubd_rabbit_hole` 23.9 to 31.4 us, `ubd_skatepark` 13.2 to 14.3, `arx_novena_ta` 5.0 to 5.7, `t2_reversion` 2.7 to 2.9, `ubd_drop` 2.1 to 2.2.
- `solvePivot` on 400,000 random axes with taper 0 gives the same bits as today (`same.cc`).
- `grapple_test` and `capsule_solid_test` pass with the prototype (the latter with the new argument).

On the finished branch (`probes/rope-pivots-2`, BASE `66bbddf19`; `world.cc`, 9,600 ropes through `stepWorld` on 12 maps), range from the muzzle, without and with section 5:

| | without | with |
|---|---|---|
| ropes that lengthen by over 200 mm more than their ends moved | 19 | 0 |
| of these, velocity changed by over 5 m/s in that tick (up to 107 m/s) | 9 | 0 |
| snapped | 1,755 | 1,770 |
| ticks with over 60 mm of rope in a solid | 1,187 | 1,066 |

Paying out the extra length instead of snapping leaves 6 of the 9 kicks: the pull changes its direction too.
With the same change loaded, `grapple_step_test` (97), `grapple_test` (26), `tutorial_map_test` (125), `director_test` (164) and both identity tests pass; the main hash stays the branch's `0x7c471a30f5529d14`. Nothing else was run on it.

- The rule for a second edge (step 3) stays: it changes nothing on the probe's flush blocks, but keeps 62 of 9,600 and 50 of 24,089 ropes on real maps (the coder's measurement, `probes/rope-pivots-coder`). Where it picks an edge metres away, section 5 snaps the rope.

A hook on a tower's flat top, owner outside (`probes/rope-pivots-3`, BASE `a33d2601d`, `C.patch` is this plan's step 5):

| | towards the owner (before) | shortest over the whole rim | shortest the owner can see (this plan) |
|---|---|---|---|
| owner sinks past the rim at 5 to 30 m/s, radius 300 to 6000 mm, 6,000 ropes: snapped by section 5 | 677 | 0 | 0 |
| owner anywhere beside or below the top, 92,334 bent ropes: over 60 mm of rope in the tower | 0 | 27,384 (up to 17.9 m) | 0 |
| same: the length moves by over 50 mm more than a 20 mm step of the owner | 0 | 0 (golden section alone: 41) | 0 |
| `world.cc`, 9,600 ropes: snapped; ticks with rope in a solid | 1,770; 1,066 | 1,766; 1,072 | 1,767; 1,065 |
| `trial.cc` on 7 maps, 16,884 ropes: snapped; by section 5 | 2,274; 42 | 2,245; 8 | 2,246; 8 |

The drawn rope (`probes/rope-pivots-4`; launcher at the muzzle, frames with the launcher in a solid left out). Frames with over 60 mm of the drawn rope in a solid:

| | bends of the centre, first point moved | those bends solved again from the launcher | `launcherGrapple` |
|---|---|---|---|
| over the lip of the half pipe and under it, 27 runs, 13,704 frames | 1,644 | 1,136 | 536 |
| `world.cc` ropes on 12 maps, 589,788 frames, launcher within 45 degrees of the rope's direction | 8,803 | 6,524 | 1,678 |
| same, view turning all round, 591,060 frames | 10,298 | 7,876 | 1,872 |

- Solving the stored bends again removes the V beside the launcher, but not the rope in the wall: there the stretch from the launcher needs a bend that the centre's rope does not have.
- What remains: frames where the update from the launcher snaps, so that the stored bends are drawn (2,095 of 69,292 bent frames with the view turning all round). In the nine lip runs that end least far under the pipe there are none left (835 and 452 for the other two).
- With the cuts and the arc points changed too, the six test programs pass with the same counts and both hashes stay. In `rope_test` only `TwoTurnsOnAPoleEmitInteriorArcPointsAtTheAxisRadius` fails: it pins the number of points.
- Flicker (the coder's `drawn.cc` in `probes/rope-pivots-coder`, 12 maps, 2.69 million frames; bends that go and come back within three ticks while the launcher moves under 100 mm, and move the rope over 50 mm): stored bends 0, update always 321, stored bends for a launcher within 15 mm of a solid 31. Frames with over 60 mm of rope in a solid: 57,761, 21,562 and 23,997.
- Frame time (the coder's, without the query for the 15 mm): 16 bent ropes on `ubd_rabbit_hole` 0.20 ms on average, 0.95 ms for the worst set.
- Not measured here: the drawing itself (pictures). One `updateRopePivots` is 2 to 31 us (table above), per rope and frame.

With step 5 alone the six test programs pass with the same counts, and both hashes stay.

From the shell over the rim (`probes/rope-pivots-5`, BASE `fa44a258c`; step 2's rule for a contact past the sweep's end), snapped without and with the rule:

| | without | with |
|---|---|---|
| the coder's `contract.cc`: half pipe, flat and round lip, walls 300 and 1000 mm, 2 to 90 m/s, 400 ropes in each of 16 cells | 177 to 285 per cell | 0 in every cell |
| there and back again (`back.cc`), straight pipe, either end moving, 1,200 ropes | 1,200 | 0; no bend left at the end, length as at the start |
| same on a curved pipe, owner moving, 600 ropes | 199 | 43 |
| same on a curved pipe, far end moving, 600 ropes | 600 | 62 |
| `world.cc`, 13 maps, 10,400 ropes | 1,934 | 1,924, none new; no jump over 200 mm, no kick |
| `trial.cc` with the tether, 13 maps, 21,689 ropes | 3,254 | 3,252 (9 saved, 7 new) |

No rope runs through the wall of the straight pipe. The six test programs pass with it (`grapple_step_test` 120), both hashes stay.

### Blast radius

`bazel query 'rdeps(//..., <target>)'`: `//unbound/kinematics:rope` 483, `physics:sim` 432, `//unbound/state:agent` 966 (comments in `state/rope.hpp`, a step of their own).
About seventeen files: `rope.hpp`, `rope.cpp`, `kinematics/BUILD.bazel`, `state/rope.hpp`, `grapple_step.hpp`, `grapple_step.cpp`, `entity_effects.cpp`, `renderer.cpp`, the pinned hash, three test files; for section 6 also `app/drawn_ropes.hpp` and `.cpp`, `app/BUILD.bazel`, `app/main.cpp`, `scene_viewer.cpp`. Four modules and a tool, about 110 coder turns.

### Derived data

- The main kernel hash moves (its scenario holds a rope). The ski-lock hash has no rope and must not move.
- Snapshot format and version: unchanged. Maps, layouts, hold tables: none.

## Acceptance criteria

- No code in `physics/` calls `updateRopePivots` or measures the band from a point that depends on the view. `grappleOwnerEnd` is used for the hook's start, the hook's flight range and `launcherGrapple` only; no result of `launcherGrapple` reaches the pivots, the band or the pull.
- `//src/unbound/render` and `//src/unbound/shell` do not depend on physics (`check_structural_deps.sh`).
- An attached rope never pulls in a tick in which it lengthened by more than its ends moved plus 200 mm.
- `tutorial_map_test` and `director_test` pass with no expected value changed.
- `solvePivot` and `ropePath` give bit-identical results for every axis with taper 0 that existed before (box and wedge without pitch and roll, cylinder, sphere, capsule).
- On a cone, both contacts lie one rope radius off the surface (within 1 mm after rounding), and neither leg meets the cone.
- The feature numbers of pipes are those of Design 2, and `ropePivotAxis` returns nullopt for every feature Design 2 says does not exist.
- A rope over a round lip holds one `k_edge`. A second edge still snaps.
- The snapshot version is unchanged, the ski-lock hash too; the main hash is pinned again.
- ISSUES 26-10-25-08, 26-11-24-13 and 26-12-22-35 are deleted with their code links.
- `perf_gate.py check dev`: no scope past its threshold (once the `skatepark_rope` baseline exists, see the runway).

## Test contract

- `ropeOwnerEnd`: per suit, half its height above the feet; the same for any view.
- `ropePivotAxis`:
  - tilted box and wedge: the ends of every edge are the corners turned by `structureAxes` of `world/structure_frame.hpp`;
  - cone: radius and taper at both ends; a cylinder as before;
  - arc: flat and rounded sweep ends, open and joined ends, a full ring, a slope; bend: the same, plus a closed one. For a circle: the axis touches it, is tangent to it, and follows `near_mm` to the other side.
- `solvePivot`, `wrappedLength`: on a cone, no sampled path over the surface between the same ends is shorter than the solution (allow the sampling error); a cone of taper 1e-9 agrees with the cylinder; the way over the apex does not hold; `clamped` past either end of an edge and not between them.
- `updateRopePivots`:
  - R3: owner rises over a corner, the pivot goes and the length is the direct distance;
  - round lip: over and down, one edge, legs clear of the pipe; flat rim: the second edge snaps; the same with the anchor inside the pipe, also when the owner is in front of the anchor's face plane;
  - a straight closed pipe between the ends: one `k_round`, legs clear; its joint to the next piece; a half pipe from outside: the shell, then the rim; a leg from the inside through the wall away from every rim snaps;
  - a bend: bends and holds, no exact angle;
  - flush blocks: the owner moves along the top edge past a joint, one edge, no snap; an edge that is not at its end and a second one still snap;
  - tapered towers: one round pivot, contacts off the surface, legs clear. This replaces `expectOneBendWithItsFarContactInTheSolid` and its two tests.
- `stepWorld`: an agent 5 mm beside a wall with an attached rope turns the view once round: rope kept, attach length, band length and velocity equal to those of an agent that does not turn. The same with a pivot.
- Hook flight range: with nothing in the way the hook turns back in the first tick in which the straight distance from `grappleOwnerEnd` passes `Grapple::range`, for every suit; a wall just inside that distance is hooked, and for a resting owner `previewGrappleAim` agrees on both sides of it.
- A hook on a tower's flat top, straight, narrowing and widening upward: the owner sinks past the rim at 5 and 30 m/s, the rope bends and is kept, and its length never grows by more than the owner moved (allow 1 mm). An owner below the top on the side away from the hook: the first bend's legs stay out of the tower. The same under a flat bottom.
- Shell to rim: a rope from outside and below round the shell of a half pipe, the owner coming in over the lip at 2 and 90 m/s, flat and rounded: shell and rim pivot, legs clear of the pipe, no snap; on the way back the rim goes, then the shell, and the length is that of the start. The same with the far end moving. On a pipe of slope 0.1 the rim's winding is the shell's. On a curved pipe: bends, no exact figures.
- The jump rule: an attached rope given a pivot that makes its path over 200 mm longer than the ends moved is cleared, and the owner's velocity shows no pull; the same rope with a detour under the slack stays. An owner or hooked agent at 60 m/s on a clear line keeps the rope.
- `cutRopesByDamage`: a round through the drawn stretch at the muzzle cuts; where the launcher's rope bends and the centre's does not, a round through the launcher's bend cuts.
- `launcherGrapple`: with the launcher at a place where the last bend no longer holds, that bend is gone; with a pipe's shell between the launcher and the lip but not between the centre and the lip, a bend is added and the legs stay out of the pipe; when the update snaps, the stored grapple; with the launcher inside a structure or 10 mm off one, the stored grapple, and 20 mm off one the update's; phases idle and retracting unchanged; the world is not changed.
- `drawRopesFromLaunchers`: ego, followed agent and others changed; an inactive `follow_state` and the withheld agents not.
- `ropePath`: no chord of an arc leaves the arc by more than 3 mm, at radii of 15 mm, 1 m, 4.5 m and on a cone, up to the cap; at least 16 points a turn; `length_mm` equal to the sum of legs and `wrappedLength`.

These tests pin what this plan changes and are rewritten, not kept: `TwoTurnsOnAPoleEmitInteriorArcPointsAtTheAxisRadius` (the number of points), `ConeRadiusIsTakenAtTheNeighboursMeanHeight`, `ConeRadiusClampsToTheTopAndBottom`, `UnsupportedCombinationsAreNullopt` (arc and bend part), `APipeBetweenTheEndsBendsAtAPoint`, `APipeBendBetweenTheEndsBendsAtAPoint`, `APointPivotIsRemovedOnceTheLegIsClear` (use a frustum rim), `AnAnchorOnAPipeWithTheRopeEnteringItSnaps` (it lies round the pipe now).
`DriftingRopesOnTheSkateparkMatchTheGridlessSolids` finds no rope with two bends any more: give it another seed or more casts, keep the check.

Smoke: none new; the existing grapple smokes cover the entry points.
Not to be tested: the rim reach, the shell slack, the search's step count, the bend's stand-in cylinder.

## Playtest steps

- `ubd_rabbit_hole` or `ubd_skatepark`, light, `./play`: hook a wall 20 m away, stand against another wall and turn the view all the way round. Correct: rope and pull stay as they are. Wrong: the rope vanishes or the pull jerks.
- `ubd_tutorial` half pipe with the round lip: hook its inner wall from inside, jet out over the lip and down the outside. Correct: the rope lies over the lip and holds you. Wrong: it cuts through the wall or vanishes at the lip.
- `ubdev_rolling_hills` (`/dev_test_map ubdev_rolling_hills`): swing with the rope across the closed straight pipe from outside. Correct: it bends smoothly round the pipe and comes off again on the way back. Wrong: a sharp kink that sticks, or a rope through the pipe. On a curved pipe (`ubd_skatepark`) it may snap; note how often that disturbs.
- `ubd_drop`: wind the rope round a tower that narrows upward. Correct: turns lie on the surface. Wrong: turns sunk into the tower or hovering off it, or a snap on a clear line.

In P-WPN-20 the words "rope over a pipe bends at a point" become "rope over a pipe lies round it".

## Issues to file (orchestrator, when this lands)

- low, physics: **a rope over a tower's rim or a capsule's cap still bends at points.** The third touch snaps it: at 2 m/s across the rim 383 of 400 (tower) and 342 of 400 (capsule), as today (`probes/rope-pivots-1`, `rim.cc`). A frustum's rim could be an edge like a pipe's open end, a cap a sphere.
- low, physics: **a rope across a curved pipe snaps in up to two of five runs.** Its stand-in cylinder leaves the shell, so the rope takes a point or a second bend. From the shell over the rim and back, 43 of 600 snap with the owner moving and 62 of 600 with the far end moving, and a rope can keep two bends too long (`probes/rope-pivots-5`). Figures in the table above. A rope anchored on a bend can run through its wall, up to 7.5 m for many ticks, and 35 of 24,089 free ropes snap early because the leg is swept from the anchor's surface point (`probes/rope-pivots-coder`).
- low, physics: **a rope snaps at its first touch of a steeply sloped pipe's shell.** The stand-in cylinder lies outside the pipe by up to hi * (1 - cos(slope angle)), about 0.8 m at slope 0.375 and hi 12.5 m, so the first shell pivot lengthens the rope by that much in one tick and the jump rule (Design 5) cuts it. `ubd_skatepark`: 13 of 2,400 ropes on arcs, all hooked on an arc of slope 0.375, 264 to 789 mm; 12 of them snapped before the plan too, 1 to 11 ticks later. `ubdev_pipe_park` (slope 0.333) has it as well. The square section of a sloped pipe is an ellipse (hi across, hi * cos(slope angle) upright): the tangent places follow from the circle by the shear, the length along the shell and the axial places of the contacts do not, so it needs a solver of its own, not another axis.
- low, physics: **a rope jumps over thin bars between two ticks** (R5 of the review). It needs a test of the area the leg swept.
- low, animation: **the held launcher goes through walls.** Beside a wall the drawn launcher stands up to about a metre from the body's centre, inside the wall, and the rope ends there.
- nit, physics: **a rope over the corner of a tilted box can hang there or snap** when the owner rises over it (26 of 400 snap, 11 stay bent, up to 892 mm longer than the straight way).

## Sequencing

1. Comments of `unbound/state/rope.hpp`.
2. `rope.hpp`, `rope.cpp`: taper, tilt, `near_mm`, `clamped`, `wrappedLength`; callers pass the new argument. Everything untilted and untapered stays identical.
3. Pipe rims and shell in `ropePivotAxis`; the rules of Design 4.
4. `ropeOwnerEnd` in the simulation and the renderers; the flight range from the muzzle; the jump rule; the rim point of step 5; the rope as drawn (section 6); the shell pivot past the sweep's end (step 2).
5. Issues, hash.

Nothing else on the branch touches these files; PX-10 can run in parallel. The second half of PX-9 changes `grapple_step` too and comes after.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (`probes/rope-pivots-1`, `BASE`); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
