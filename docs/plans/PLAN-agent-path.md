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

## Scope

- In: step (4) of `resolveBodyContacts` (structures and deployables); `steppedSweepLift`; `physics/touched_solids` for an upright capsule; the ski query's choice between two surfaces the body overlaps; the removal of the sampled sweep.
- Out:
  - regions, play area, pinch, ceiling and ground: steps (2), (3), (5) to (7) stay as they are, and the terrain keeps the last word;
  - rounds and ropes: their results must not change;
  - two idle agents level across a slot (ISSUE 26-12-22-50), a bowl's axis (-51), a round's damage while it slides (-43), a round part at a joint (-42);
  - step height, ledge kinds, bounce fraction and every other tuning number.

## Current state

- Step (4) (`src/unbound/physics/body_contacts.cpp`) sweeps the body with `sweptStructureContacts`, which tests sample poses. A body that touches a wall, an arc or a bend at the start of a tick is not swept: it takes the end pose and the contacts found there (ISSUE 26-12-16-06). One floor slide per tick is allowed in mid-sweep (ISSUE 26-12-16-04), and the rest of the motion is projected on the floor faces one after the other (ISSUE 26-12-16-05).
- `steppedSweepLift` (`step_up.cpp`) uses the same sampled sweep for the path raised by one step.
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

One face per solid is enough here. A body that touches a pipe with foot and side meets the second place in the end pose's contacts (step 5 below); the trials show no crossing from it.

### Step (4)

The body moves in at most four legs. `from` is the start of the leg, `rest` the motion left, `n` a face's normal. Each leg:

1. `touchedSolids` for the capsule at `from` with `rest`, no ground gap.
2. Every slide and every rest is classified by `classifyLedgeContact` with the feet at `from`. `k_wall` uses the horizontal unit part of `n`. A slide with `dot(rest, n) >= -k_touch_noise_mm` is dropped (rounding). A slide of kind `k_step` is a *step ahead*; a rest of kind `k_step` is ignored. All others are the *faces*.
3. The motion is `slideAlong(rest, faces)`, rests included: sliding along one face must not lead into another one the body touches. Each face resolves as a contact at `from`, slides first, then rests, in list order.
4. With steps ahead: when `steppedSweepLift(from, from + motion)` has a value, the body takes the whole motion plus the lift, and step (4) ends. Otherwise the steps count as walls: they resolve along their horizontal normals and join the faces, and the motion is computed again from `rest`.
5. `sweepPastTouched` with that motion gives the pose `at`. Without a hit and without a touched solid, step (4) ends with no contact, and no query is made. Otherwise the contacts are those `queryStructureContacts` finds at `at`, plus the solid that was hit if it is not among them (depth 0, the hit's normal and point), in solid order.
6. Without a hit the legs end.
7. With a hit, the contacts whose solids are not touched are classified, with the feet at `at` and z raised to `max(at.z, from.z)`. Only steps: `steppedSweepLift(from, from + motion)`; with a value the body takes the whole motion plus the lift, and step (4) ends. Any step left, or the fourth leg: the legs end. Otherwise the next leg starts at `at` with the motion that is left; the solid just hit is then touched, and rule 3 slides along it.

After the last leg the contacts resolve as in case (c) today: faces by their depth, walls by `wallSeparation`, steps by `stepLift`, or as walls without headroom.

A touched solid with real overlap must be skipped in rule 7. A floor the body rests on appears there with a depth of 1e-13 mm, and would otherwise hide that only steps are ahead.

`steppedSweepLift` uses the same two calls on the raised path: it has no value when `touchedSolids` changes the motion or `sweepPastTouched` finds a hit.

`sweptStructureContacts` has no caller left. It goes, with `isConvexSolid` and the tests of the sampled sweep.

### Ski query

Candidates are compared by their distance before it is floored at 0. The reported distance stays floored. At a flush joint the face the body is over is always at least as deep as the covered edge beside it, so the face wins.

### Numbers

Four legs: engineering choice, enough for a floor, two walls and one more. `k_sweep_legs` (5), `k_touch_noise_mm`, `k_sweep_clearance_mm` and `k_step_height_mm` keep their values.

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
```

- `touchedSolids` and `sweepPastTouched`: the precondition `body.axis_mm == 0` becomes `body.axis_mm >= 0`; "centre" becomes "axis" where it speaks of the body.
- `steppedSweepLift`: "std::nullopt when the capsule, raised by k_step_height_mm, does not get from start to end: a solid it touches there is in its way, or it meets one."
- `resolveBodyContacts`: step (4) and its cases (a) to (c) are rewritten to the rules above. The sentences on start touches, overlaps, convex solids and the single mid-sweep slide go.
- `skiSurface`: "the least distance wins, compared before the floor at 0".

### Evidence

Probe `probes/agent-path-1` (prototype patch, drivers, output), BASE `5952485d7`. The patch is a measuring aid, not the code to commit.

| | today | with this plan |
|---|---|---|
| A wall of 50 to 600 mm across the path at 20 to 100 m/s, body touching nothing, a wall, a floor, a pipe or both, 94,500 ticks: passed the wall | 3,396 | 0 |
| Along flush boxes 1.7 m long, wall or corner, 50 m/s: ticks that lose over a tenth of the way | 70 to 94 % | 0 |
| same, all speeds: strongest kick off the wall | 2.5 m/s | 0.01 m/s |
| V valley of two 60 degree slopes, 20 m/s: ticks that lose way; deepest in a slope at 5 m/s | 164 of 4,000; 10.7 mm | 0; 3.2 mm |
| Single agents walking, skiing and at 70 m/s on five maps, 300,000 ticks: near halts at speed | 45 | 9 |
| same: deepest in a solid; through a solid | 290 mm; 0 | 77 mm; 0 |
| 91,200 crowds of `probes/agents-push-apart-coder`: crowds through a solid | 3 | 0 |
| same: jumps over 1 m; crowds with an agent over 20 mm deep after 60 ticks | 37; 23 | 22; 23 |
| Resting poses at one pipe and bowl joint: ski normal wrong | 17,300 of 61,500 | 0 |

- The crowds ran on the prototype before one needless query was dropped from it (rule 5); on two maps the single-agent output with and without that query is the same byte for byte.
- Right after the first tick, 149 crowds have an agent over 20 mm deep, against 132 today; the deepest is 246 instead of 302 mm.
- Blocks of 100 mm in a corner at 50 m/s still lose 3 of 292 ticks: more joints than legs.
- Of the 74 map ticks deeper than 20 mm, most belong to one agent between rising ground and the underside of a solid. The ground has the last word there, as today.
- Cost of `resolveBodyContacts` with the structure grid, same build flags, busy machine: 1 to 1.5 us more per call when nothing is touched, 2 to 4.5 us more when something is, on `arx_novena_ta` and `ubd_cave` (today 2.6 to 6.1 us); no difference beyond noise on `ubd_skatepark` (about 14 us).
- Of 139 `physics` test files 138 were run and 137 pass; `kernel_identity_test` needs a new main hash. `structure_style_smoke_test` did not link in the probe's setup. `collision_performance_test` misses its time limit on the busy machine with and without the change, and passes alone.
- Not measured: server and client tests, smoke, `perf_gate.py`.

### Blast radius

`physics:sim` has 432 dependents. Files: `touched_solids.{hpp,cpp}`, `step_up.{hpp,cpp}`, `body_contacts.{hpp,cpp}`, `ski_field.{hpp,cpp}`, `surface_contact.{hpp,cpp}`, four issue files, tests. One module, roughly 70 coder turns.

### Derived data

The main kernel hash moves; the ski-lock hash stays. The prototype's main hash is `0xc91d16fd1785e47e`; pin the computed one. No snapshot version, map or table changes. Route checks are parked.

## Acceptance criteria

- Step (4) has one path for a body that touches something at the start and one that does not; no branch on convex solids is left.
- `sweptStructureContacts` and `isConvexSolid` are gone.
- `touchedSolids` and `sweepPastTouched` exist once, for rounds and agents; after step 1 of the sequencing both kernel hashes stand.
- At the end only the main hash has moved.
- The crowd trial of `probes/agents-push-apart-coder`, all 91,200 crowds: none through a solid. `path.cc` of the probe: no tick past a wall, no lost tick, no kick over 0.2 m/s.
- ISSUE 26-12-16-04, -05, -06 and 26-12-22-52 are deleted with every link.
- The orchestrator files two issues: "A round sliding along one solid can be led into another it touches" (`touchedSolids`: `motion_mm` heeds `slides`, not `rests`; by reading, not reproduced) and "Rising ground presses a body into the solid above it" (`resolveBodyContacts` steps (4) and (6); probe `agent-path-1`, `run.cc`, `arx_novena_ta`, mode 2, iteration 25).

## Test contract

`resolveBodyContacts`, every suit:
- Resting on the top of a pipe, on a bend's top and on the bottom inside a pipe, a thin wall across the way later in the tick: the body stops at the wall, at every speed up to 100 m/s. The same for a body that touches a flat wall with its side.
- A wall, a floor and a corner of flush boxes whose centres and lengths differ, several joints in one tick, tops equal or off by 0.3 and 0.7 mm: the whole way is kept, and no velocity away from the faces above 0.2 m/s appears.
- V valley of two slopes with n1 = (0.86, 0, 0.5) and n2 = (-0.86, 0, 0.5), body falling and moving along it: it ends in neither slope and keeps its way along the valley.
- Sliding down a slope onto a level floor, and along a ceiling that slopes down to a floor: the end pose is in neither.
- An oblique hit in the middle of a tick: the body goes on along the wall in the same tick; the speed into the wall counts once in `removed_normal_speed` and `impact_demand`. A head-on hit ends at the wall.
- A step touched at the start and a step met later, resting on a floor: lifted, `step_lift > 0`, horizontal speed kept. The same step under a ceiling without headroom, or 151 mm high: a wall.
- A step and a wall met together: the wall stops the body.
- The same result with and without a structure grid.

`touchedSolids`, `sweepPastTouched`:
- A capsule that touches a wall with its side only, its head only, its foot only: touched, with the right normal and a point on the solid.
- A face the motion runs along is in `rests`, one it leads into in `slides`, never in both.
- Set-back of a capsule at a joint of two pipes.
- With axis 0 the existing tests stand unchanged.

`slideAlong`: no face, one, two that oppose each other, a crease, a closed corner (zero), a motion parallel to a face within rounding (unchanged).

`skiSurface`: a body 0.2 mm inside two flush pieces, a pipe and a bowl: the normal is the face's. The reported distance is 0.

Tests that state the old rule and change:
- `BodyContactsTest.StartTouchOnAWallIsAnOverlapThatTakesTheEndPose` and `StartTouchOnAnArcFloorIsAnOverlapThatTakesTheEndPose`: the values stand, names and comments do not.
- `surface_contact_test.cc`: the cases of `sweptStructureContacts` go; the grid comparison keeps the other queries.

Do not test: the number of legs, the order of equal faces, the length of the lift.

## Playtest steps

- Walls and pipes (`./play --host`, 3D first person, `speed_unit kmh`, light then heavy). `ubd_skatepark`: ski the half pipe at y = 132 m along its length at top speed into whatever stands at its end, then slide along the long building walls at a shallow angle. `arx_novena_ta`: walk and ski along the large half pipes on the axis y = 0, inside and on top.
  - Correct: you slide along every wall without a jerk and keep your speed; what stands on a pipe stops you.
  - Wrong: a sudden stop or a sideways kick on a flat wall; you come out on the other side of something solid.
  - Over-corrected: you stick to a wall you only brushed, or glide up a step you should bump into.

## Sequencing

1. `touched_solids` for a capsule: axis, `point`, `rests`, public `slideAlong`; Doxygen. Both hashes stand.
2. The ski query's comparison; Doxygen.
3. `uprightBody`, `steppedSweepLift`, step (4), their Doxygen; the four issues; the main hash.
4. `sweptStructureContacts` and `isConvexSolid` go.

Nothing else on the branch may move the hash while it runs. PX-10 waits for it; PX-9 touches other files except `kernel_identity_test.cc`.

## Open questions

None.
