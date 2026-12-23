# PLAN-agent-path: an agent stops at the first surface on its path and slides on along it

Status: ready
Branch: feature/physics-exact
Pair: high
Backlog source: none; piece PX-8b of `PLAN-RUNWAY-physics-exact.md`, findings E4 and X3 of the physics review
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A player who runs or skis on a pipe can no longer pass through a wall that stands on it, and one who slides along a wall or in a corner built of several blocks keeps speed and direction across the joints.
Both follow from one rule: the body moves to the first surface on its exact path, loses the part of its motion that leads into it, and goes on with the rest in the same tick.
A step up to 150 mm high is climbed where the body meets it, also while it falls, and several of them in one tick.

## Scope

- In: step (4) of `resolveBodyContacts` (structures and deployables), also in the clamped side view; the end of `steppedSweepLift`; `physics/touched_solids` for an upright capsule; the ski query's choice between two surfaces the body overlaps; the removal of the sampled sweep.
- Out:
  - regions, play area, pinch, ceiling and ground: steps (2), (3), (5) to (7) stay as they are, and the terrain keeps the last word;
  - rounds and ropes: their results must not change;
  - two idle agents level across a slot (ISSUE 26-12-22-50), a bowl's axis (-51), a round's damage while it slides (-43), a round part at a joint (-42);
  - step height, ledge kinds, bounce fraction and every other tuning number.

## Current state

- Step (4) (`src/unbound/physics/body_contacts.cpp`) sweeps the body with `sweptStructureContacts`, which tests sample poses. A body that touches a wall, an arc or a bend at the start of a tick is not swept: it takes the end pose and the contacts found there (ISSUE 26-12-16-06). One floor slide per tick is allowed in mid-sweep (ISSUE 26-12-16-04), and the rest of the motion is projected on the floor faces one after the other (ISSUE 26-12-16-05).
- `steppedSweepLift` (`step_up.cpp`) uses the same sampled sweep for the path raised by one step. That path keeps the fall: a body that sinks onto an edge is lifted today only because the sampled sweep ends a little inside the solid.
- In the clamped side view step (4) moves the body along the full normals, off the slice plane, and the projection at the end of the function moves it back, at worst into the solid.
- `worktree-agent-a5a1244a5eca1011d` holds steps 1 and 2 of the sequencing (`e6eb8252e`, `cf3d42cf7`), which stand, and a step (4) with the raised path (`63df0ff65`), which this design replaces.
- `touchedSolids` and `sweepPastTouched` (`touched_solids.hpp`) do this job exactly for rounds, with `\pre body.axis_mm == 0`. `firstSolidHit` (`first_hit.hpp`) already takes an upright capsule.
- `touchedSolids` reports as `slides` only the faces the motion leads into. A touched face the motion runs along is left out of the sweep and not reported.
- `resolveAgentCollisions` pushes agents through `resolveBodyContacts`, so pushed agents get the new path too. ISSUE 26-12-22-52 is what is left there.
- `skiSurfaceWithin` (`ski_field.cpp`) floors each candidate's distance at 0 before it compares them. A body up to 1 mm inside two flush pipe pieces makes a tie, and the tie goes to the greater `dot(normal, up)`. The covered end edge of the piece behind counts as a step with the normal (0, 0, 1), so it wins over the face.

## Design

No new module, package edge, thread, config key, wire or map format. All files are in `physics:sim`.

### Touched solids, for a capsule

1. Every helper takes the body's `axis_mm`: the overlap queries run from `bottom` to `bottom + axis`, and `setBack` builds its test body with the axis. With `axis_mm == 0` every result stays bit-identical.
2. `SolidSlide` gets the contact point. `TouchedSolids` gets `rests`: the touched faces that are no slide (a face the body leaves or runs along, a face it leaves the solid through, a candidate judged again and not led into). A solid whose surface the centre lies on has no reliable face and is in neither list. `motion_mm` is computed from `slides` alone, as today, so rounds do not change.
3. `slideAlong` becomes public.

One face per solid is enough here. A body that touches a pipe with foot and side meets the second place in the end pose's contacts; the trials show no crossing from it.

### Step (4)

The body moves in at most four legs. `from` is the start of the leg, `rest` the motion left, `climb` the sum of the lifts onto steps so far. In the clamped view "in plane" means: a normal loses its part across the slice and is made a unit vector again; one shorter than 1e-6 after that is no face. Otherwise it means nothing.

Each leg:

1. `touchedSolids` for the capsule at `from` with `rest`, no ground gap.
2. Every slide and every rest is classified by `classifyLedgeContact` with the feet at `from`. A slide with `dot(rest, n) >= -k_touch_noise_mm` is dropped (rounding).
   - `k_step`, top more than 0.01 mm above the feet, solid not refused in this leg (rule 5): a *step*.
   - `k_step`, top at most 0.01 mm above the feet: a face with the normal (0, 0, 1).
   - `k_wall` and a refused step: a face with the horizontal unit part of `n`.
   - `k_face`: a face with `n`.
   Every face's normal is then taken in plane.
3. Each face resolves as a contact at `from`, slides first, then rests, in list order. When the velocity still leads into one of the faces (below -0.001 mm/s), it becomes `slideAlong(velocity, faces)`. So a body held between two walls has no speed left that it does not move with. Only what the contacts removed counts in `removed_normal_speed` and `impact_demand`.
4. The motion is `slideAlong(rest, faces)`, rests included: sliding along one face must not lead into another one the body touches. A step this motion does not lead into is dropped.
5. With steps left: the *rise* is the greatest height of their tops above the feet. When the capsule can move straight up by all of it, the up contact (0, 0, 1) resolves, `from` and `climb` go up by the rise, `rest` becomes the motion of rule 4 with its z raised to at least 0, and the leg starts again at rule 1. When it cannot, or after three rises in this leg, these solids are refused, and the leg starts again at rule 1.
6. `sweepPastTouched` with that motion gives the pose `at`. Without a hit, a touched solid and a climb, step (4) ends with no contact, and no query is made.
7. With a hit before the fourth leg, the next leg starts at `at` with the motion that is left. The solid just hit is then touched, and rules 2 to 5 slide along it or climb it. A step met on the way needs no rule of its own.
8. Otherwise the legs end at `at`. After a climb the capsule goes straight down again by at most `climb`, as far as it is free; `step_lift` grows by the climb less that way.

Then the contacts are those `queryStructureContacts` finds at the end pose, plus the solid the last leg hit if it is not among them (depth 0, the hit's normal and point) and is no step, in solid order. They resolve as in case (c) today: all faces by their depth, then all walls by `wallSeparation`, then the steps by `stepLift` with at most `k_step_height_mm`, or as walls without headroom. These use the full normals, also in the clamped view.

"Can move straight up by" and "goes straight down as far as it is free" are one function, `verticalWay`: `touchedSolids` for the vertical motion, 0 when that shortens it, else `sweepPastTouched` up to its hit.

`steppedSweepLift` and `sweptStructureContacts` have no caller left. They go with their tests. (`isConvexSolid` is gone already.)

### Ski query

Candidates are compared by their distance before it is floored at 0. The reported distance stays floored. At a flush joint the face the body is over is always at least as deep as the covered edge beside it, so the face wins.

### Numbers

Four legs: engineering choice, enough for a floor, two walls and one more; six change nothing in the map trials. Three rises in a leg: engineering choice, a guard against a loop. 0.01 mm: a top the body stands on within rounding. `k_sweep_legs` (5), `k_touch_noise_mm`, `k_sweep_clearance_mm` and `k_step_height_mm` keep their values.

### Public API

```cpp
// touched_solids.hpp
/// \brief A touched face: the solid, the face's outward unit normal and the contact point.
struct SolidSlide {
    std::size_t solid_index = 0;
    Vec3<double> normal;
    Vec3<Length> point{};
};

struct TouchedSolids {
    // ... as today, and:
    /// \brief The other touched faces: the motion leads along or away from them. A caller that
    ///   changes the motion must not lead it into one of these; the sweep leaves their solids out.
    ///   A solid whose surface the body's centre lies on is in `indices` only.
    std::vector<SolidSlide> rests;
};

/// \brief The longest part of `motion_mm` that leads into none of `faces`.
/// \detail `motion_mm` itself, else without its part along one face, else along the crease of two,
///   else zero. A part along a normal above -k_touch_noise_mm does not lead into the face. Pure.
[[nodiscard]] Vec3<double> slideAlong(Vec3<double> const& motion_mm,
                                      std::span<SolidSlide const> faces);

// step_up.hpp
/// \brief The capsule `volume` with its feet at `feet`, moving by `motion`, as firstHit takes it.
[[nodiscard]] MovingBody uprightBody(Vec3<Length> const& feet, Capsule const& volume,
                                     Vec3<Length> const& motion);

/// \brief How far the walkable top of `solid` behind `contact` lies above the feet.
/// \pre classifyLedgeContact with the same arguments is k_step.
/// \detail The top classifyLedgeContact compares with k_step_height_mm, less feet.z. Pure.
[[nodiscard]] Length stepRise(StructurePrimitive const& solid, SurfaceContact const& contact,
                              Vec3<Length> const& feet, Capsule const& volume);

/// \brief How far the capsule at `feet` gets straight up (`height` > 0) or down (< 0).
/// \detail `height` when nothing is in the way, its part up to the first solid otherwise, 0 when a
///   solid the capsule touches is in the way. Pure.
[[nodiscard]] Length verticalWay(SolidSet const& solids, Vec3<Length> const& feet,
                                 Capsule const& volume, Length height);
```

- `stepRise` and `classifyLedgeContact` share one function for the top.
- `touchedSolids` and `sweepPastTouched`: the precondition `body.axis_mm == 0` becomes `body.axis_mm >= 0`; "centre" becomes "axis" where it speaks of the body.
- `resolveBodyContacts`: step (4) and its cases (a) to (c) are rewritten to the rules above. The sentences on start touches, overlaps, convex solids, the single mid-sweep slide and the raised path go. `step_lift` may exceed one step height; the presentation dip keeps its cap.
- `skiSurface`: "the least distance wins, compared before the floor at 0".

### Evidence

Probe `probes/agent-path-2` (prototype patch on `63df0ff65`, drivers, output); "today" is `4c859a7d7`, "raised path" is `63df0ff65`, from `probes/agent-path-coder`. The patch is a measuring aid, not the code to commit.

| | today | raised path | this plan |
|---|---|---|---|
| A wall of 50 to 600 mm across the path at 20 to 100 m/s, 94,500 ticks: passed the wall | 3,396 | 0 | 0 |
| Along flush boxes, bends and pipes, 5 to 90 m/s: ticks that lose over a tenth of the way; strongest kick | 39,809 of 293,712; 2.5 m/s | 0; 0.01 m/s | 0; 0.01 m/s |
| Skiing at 8 to 60 m/s and sinking at 0 to 25 m/s onto an edge 10 to 145 mm above the feet, 30,000 runs: stopped | 0 | 5,680 | 0 |
| Stairs 149 mm high, 400 mm deep, on skis at 50 m/s, 150 runs: hang on an edge; thrown back | 0; 150 | 11; 150 | 0; 0 |
| Wedge of two walls open 4 to 40 degrees at 5 and 40 m/s, 2,400 runs: 5 ticks or more with speed shown and no way | 0 | 1,489 | 0 |
| same: deepest in a wall | 1,196 mm | 136 mm | 136 mm |
| Touching a step edge and falling at 1 to 60 m/s, 45,000 runs: deeper than 20 mm; through | 0; 0 | 0; 0 | 0; 0 |
| Clamped side view on seven maps, 336,000 ticks: deeper than 20 mm; worst; ticks through a solid; near halts | 8,704; 1,188 mm; 3; 229 | 9,201; 1,177 mm; 3; 221 | 434; 404 mm; 0; 17 |
| Free view, eight kinds of play on seven maps, 2.7 million ticks: deeper than 20 mm; near halts | 2,553; 1,424 | 1,613; 1,689 | 1,570; 1,238 |
| Single agents walking, skiing and at 70 m/s on five maps, 300,000 ticks: deeper than 20 mm; deepest; near halts | 74; 290 mm; 45 | 74; 77 mm; 9 | 70; 77 mm; 8 |
| 91,200 crowds of `probes/agents-push-apart-coder`: crowds through a solid | 3 | 0 | 0 |
| same: jumps over 1 m; crowds with an agent over 20 mm deep after 60 ticks | 37; 23 | 22; 23 | 22; 23 |
| Resting poses at one pipe and bowl joint: ski normal wrong | 17,300 of 61,500 | 0 | 0 |

- Right after the first tick, 149 crowds have an agent over 20 mm deep, against 132 today; the deepest is 246 instead of 302 mm.
- A body that falls past a box edge at up to 20 m/s is moved aside by more than 50 mm in one tick in 457 of 6,000 runs, 190 today; the farthest is the same, 156 mm.
- A body that brushes a step edge while it falls and moves away loses its fall there, always from 30 m/s on; today in 58 to 85 % of the runs.
- Blocks of 100 mm in a corner at 50 m/s still lose 2 of 292 ticks: more joints than legs.
- Most deep map ticks of single agents belong to one agent between rising ground and the underside of a solid. The ground has the last word there, as today. The jumps left on the maps are steep ground that lifts the body.
- Cost of `resolveBodyContacts` with the structure grid, busy machine, against today: up to 1.5 us more per call when nothing is touched, up to 2.2 us more when something is, on `arx_novena_ta` and `ubd_cave` (today 2.4 to 7.3 us); no difference beyond noise on `ubd_skatepark` (8 to 16 us).
- Of 138 `physics` test files 137 pass, `stalactite_map_test` with its 122 cases among them; `kernel_identity_test` needs the new main hash. `collision_performance_test` missed its 10 ms limit twice while the machine was busy, then passed six times in a row (6.1 to 8.2 ms, without the change 7.0 to 7.6 ms). `structure_style_smoke_test` was not linked. The tests of `steppedSweepLift` ran too, as the function was still there.
- Not measured: server and client tests, smoke, `perf_gate.py`.

### Blast radius

`physics:sim` has 432 dependents. Files: `touched_solids.{hpp,cpp}`, `step_up.{hpp,cpp}`, `body_contacts.{hpp,cpp}`, `ski_field.{hpp,cpp}`, `surface_contact.{hpp,cpp}`, four issue files, tests. One module, roughly 70 coder turns.

### Derived data

The main kernel hash moves; the ski-lock hash stays. The prototype's main hash is `0xfdc6fddb315d7679`, that of `63df0ff65`: the hash scenario meets none of the cases that differ. Pin the computed one. No snapshot version, map or table changes. Route checks are parked.

## Acceptance criteria

- Step (4) has one path for a body that touches something at the start and one that does not; no branch on convex solids is left.
- `sweptStructureContacts`, `steppedSweepLift` and `isConvexSolid` are gone.
- `touchedSolids` and `sweepPastTouched` exist once, for rounds and agents; after step 1 of the sequencing both kernel hashes stand.
- At the end only the main hash has moved.
- The crowd trial of `probes/agents-push-apart-coder`, all 91,200 crowds: none through a solid. `path.cc` of the probe: no tick past a wall, no lost tick, no kick over 0.2 m/s.
- `steps.cc` of the probe: no LEDGE run stopped, no STAIRS run stuck. `touch.cc`: no WEDGE run that shows speed while it stands, no TOUCH run through or deeper than 20 mm. `world.cc`, mode `slice`, seven maps: at most 500 ticks deeper than 20 mm, none through a solid.
- ISSUE 26-12-16-04, -05, -06 and 26-12-22-52 are deleted with every link.
- The orchestrator files two issues: "A round sliding along one solid can be led into another it touches" (-53, in the code already; `touchedSolids`: `motion_mm` heeds `slides`, not `rests`; by reading, not reproduced) and "Ground or ceiling presses a body into a solid" (-54, in the code as "Rising ground presses a body into the solid above it"; its link takes the new title; `resolveBodyContacts` steps (4) and (6); probe `agent-path-1`, `run.cc`, `arx_novena_ta`, mode 2, iteration 25).

## Test contract

`resolveBodyContacts`, every suit:
- Resting on the top of a pipe, on a bend's top and on the bottom inside a pipe, a thin wall across the way later in the tick: the body stops at the wall, at every speed up to 100 m/s. The same for a body that touches a flat wall with its side.
- A wall, a floor and a corner of flush boxes whose centres and lengths differ, several joints in one tick, tops equal or off by 0.3 and 0.7 mm: the whole way is kept, and no velocity away from the faces above 0.2 m/s appears.
- V valley of two slopes with n1 = (0.86, 0, 0.5) and n2 = (-0.86, 0, 0.5), body falling and moving along it: it ends in neither slope and keeps its way along the valley.
- Sliding down a slope onto a level floor, and along a ceiling that slopes down to a floor: the end pose is in neither.
- An oblique hit in the middle of a tick: the body goes on along the wall in the same tick; the speed into the wall counts once in `removed_normal_speed` and `impact_demand`. A head-on hit ends at the wall.
- A step touched at the start and a step met later, resting on a floor: lifted, `step_lift > 0`, horizontal speed kept. The same step under a ceiling without headroom, or 151 mm high: a wall.
- A body that moves at 8 to 60 m/s and sinks at 2 to 25 m/s onto a step edge 10 to 145 mm above its feet: it ends on the top in that tick or the next, keeps its horizontal speed and has no fall left.
- Two and three steps of 100 mm within one tick's way: all climbed, `step_lift` is their sum, the horizontal speed stays.
- A body that touches a step edge and falls at 1 to 60 m/s, moving towards it, away from it or not at all: it ends in no solid and not below the step.
- A body that skis into a wedge of two walls, open 4 to 40 degrees: when it no longer moves, its velocity along the ground is 0.
- Clamped view, a wall and a slope oblique to the slice: the body stays on the slice line, ends in no solid, and velocity and way agree.
- A step and a wall met together: the wall stops the body.
- The same result with and without a structure grid.

`touchedSolids`, `sweepPastTouched`:
- A capsule that touches a wall with its side only, its head only, its foot only: touched, with the right normal and a point on the solid.
- A face the motion runs along is in `rests`, one it leads into in `slides`, never in both.
- Set-back of a capsule at a joint of two pipes.
- With axis 0 the existing tests stand unchanged.

`stepRise`: a box edge at 10, 100 and 149 mm; a contact below the top. `verticalWay`: free, a ceiling in the way, a touched ceiling (0), down onto a floor.

`slideAlong`: no face, one, two that oppose each other, a crease, a closed corner (zero), a motion parallel to a face within rounding (unchanged).

`skiSurface`: a body 0.2 mm inside two flush pieces, a pipe and a bowl: the normal is the face's. The reported distance is 0.

Tests that state the old rule and change:
- `BodyContactsTest.StartTouchOnAWallIsAnOverlapThatTakesTheEndPose` and `StartTouchOnAnArcFloorIsAnOverlapThatTakesTheEndPose`: the values stand, names and comments do not.
- `step_up_test.cc`: the cases of `steppedSweepLift` go.
- `surface_contact_test.cc`: the cases of `sweptStructureContacts` go; the grid comparison keeps the other queries.

Do not test: the number of legs, the order of equal faces, the length of the lift.

## Playtest steps

- Walls and pipes (`./play --host`, 3D first person, `speed_unit kmh`, light then heavy). `ubd_skatepark`: ski the half pipe at y = 132 m along its length at top speed into whatever stands at its end, then slide along the long building walls at a shallow angle. `arx_novena_ta`: walk and ski along the large half pipes on the axis y = 0, inside and on top.
  - Correct: you slide along every wall without a jerk and keep your speed; what stands on a pipe stops you.
  - Wrong: a sudden stop or a sideways kick on a flat wall; you come out on the other side of something solid.
  - `raindance_t1`, clamped side view, on skis over the low edges of the bases, also when you land on one: correct is that you glide up and keep your speed; wrong is a dead stop at an ankle-high edge.
  - Over-corrected: you stick to a wall you only brushed, or glide up a step you should bump into.

## Sequencing

1. `touched_solids` for a capsule: axis, `point`, `rests`, public `slideAlong`; Doxygen. Both hashes stand. Done, `e6eb8252e`.
2. The ski query's comparison; Doxygen. Done, `cf3d42cf7`.
3. On top of `63df0ff65`: `stepRise`, `verticalWay`, step (4) by the rules above, their Doxygen; the four issues; the main hash.
4. `sweptStructureContacts` and `steppedSweepLift` go.

Nothing else on the branch may move the hash while it runs. PX-10 waits for it; PX-9 touches other files except `kernel_identity_test.cc`.

## Open questions

None.
