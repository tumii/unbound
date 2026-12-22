# PLAN-rounds-set-back: a round follows a curved wall across a joint

Status: ready, after PX-6 is merged into the branch
Branch: feature/physics-exact
Pair: high
Backlog source: none; review of PX-6, piece PX-6b of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A round that runs along the inside of a pipe crosses the joint to the next, flush pipe.
After PX-6 a shockwave part can turn back there (51 of 300 crossings at an angle), and fast balls and grenades are thrown off the wall by up to 17.7 m/s.
A ball or grenade that leaves a face at a shallow angle passes the joint to a flush neighbour without a kick.
The rule for touched solids becomes a unit of its own, so that agents (PX-8) call it instead of copying it.

## Scope

- In: `resolveTouchedSolids` and `stopAtSolid` in `src/unbound/physics/projectile.cpp`: moved into a unit, then the two rules below.
- Out: agents (PX-8, which takes over this rule); terrain and regions; the rest of a tick after a contact (X4); rounds at rest in a steep groove (see "Not a defect").

## Current state

- `resolveTouchedSolids` returns the solids a bouncing round touches at its start (`TouchedSolids`: indices and lift). `stopAtSolid` sweeps from the start plus the lift along the path and leaves those solids out.
- The path is straight, a touched concave wall is not. Over one tick the path cuts into the wall: about 10 mm for a part (694 mm per tick) in a pipe of 6 m radius. The wall is left out, so nothing notices.
- At a joint the round is therefore inside the wall when it reaches the next pipe, and meets that pipe's end face, which the first pipe hides. A part is mirrored; a ball or grenade gets the end edge's normal.
- A round that leaves a touched face at a slope above 0.01 is not "lifted" (`PLAN-rounds-first-hit.md`, stage 1). Up to 24 mm before a joint the edge of the flush neighbour is then within the 2 mm reach, counts as touched, and its normal leans back.

## Design

One new unit in `physics`. No new package edge, thread, config key, wire or map format.

### The unit

`src/unbound/physics/touched_solids.{hpp,cpp}`, a Bazel target of its own beside `first_hit`:

```cpp
/// \brief A solid the body slides along, and the face's outward unit normal.
struct SolidSlide {
    std::size_t solid_index = 0;
    Vec3<double> normal;
};

/// \brief What a moving body touches at its start.
struct TouchedSolids {
    /// \brief The touched solids, which the sweep leaves out.
    std::vector<std::size_t> indices;
    /// \brief The faces the motion led into, in the order they were found.
    std::vector<SolidSlide> slides;
    /// \brief The motion without its part into those faces, in mm.
    Vec3<double> motion_mm;
    /// \brief How far off its start the body is swept, in mm.
    Vec3<double> lift_mm;
};

/// \brief The solids `body` touches at its start, and its motion along them.
/// \param ground_gap_mm the body's height over the ground when it starts on it.
/// \pre body.axis_mm == 0.
[[nodiscard]] TouchedSolids touchedSolids(SolidSet const& solids, MovingBody const& body,
                                          std::optional<double> ground_gap_mm);

/// \brief Where a sweep past touched solids ends.
struct SweepEnd {
    /// \brief The body's position at the end of its motion or at the contact, in mm.
    Vec3<double> bottom_mm;
    std::optional<SolidHit> hit;
};

/// \brief Moves `body` along its motion to the first solid it does not touch at its start.
/// \detail The motion is touched.motion_mm, or a shorter part of it when the caller has cut it.
/// \param rise_mm how far the swept motion's end is raised (ground the path's end lies below).
/// \pre body.axis_mm == 0.
[[nodiscard]] SweepEnd sweepPastTouched(SolidSet const& solids, MovingBody const& body,
                                        TouchedSolids const& touched, double rise_mm);
```

The unit holds the constants of the rule and `slideAlong`. It knows no map, no weapon and no velocity. A round that does not bounce passes an empty `TouchedSolids` with its motion. The push at the tick's end (stage 9) stays in `projectile.cpp`: it needs the map. PX-8 lifts the precondition on `axis_mm`.

### Rule: leaving a face

In stage 1, step 3, for a round of radius r that is not lifted and already touches a solid its motion does not lead into: let `a = sqrt(2 r * 2 mm)`, the farthest an edge within 2 mm of the round can lie ahead of its centre. If the contact opposes the motion only slightly (`-dot(S, n) r < 1.5 a |S|`), the solid is judged again, alone, at `J + L` moved by `a` along S, within 2 mm:

- no contact there: the solid is not touched, the sweep judges it;
- otherwise the normal found there replaces `n`. If S does not oppose it, the solid is touched, adds to the lift and is no slide.

Only then does the round count as lifted. Applied to every contact, the same step answers one floor twice (147 instead of 98 mm/s) and fails `round_joint_test`; so the condition matters.

### Rule: set back

`sweepPastTouched` sweeps in legs. The first leg is today's: from the start plus the lift, along the path. When a leg meets a solid N at centre position `p`:

1. Move `p` out of the touched solids: query each one alone at the current position, with the contact radius plus 1 mm (`k_sweep_clearance_mm`), and add each contact's normal times its penetration. The result is `q`.
2. If `q` differs from `p` and the round at `q` does not overlap N, N's face was hidden behind a touched solid. The round is **set back**: the next leg runs from `q` to the old end plus `q - p`. At most four set-backs per call.
3. Otherwise N is the contact, as today.

The path afterwards:

- never set back: as today;
- set back, no contact: the path's end moves by the sum of the set-backs;
- set back, then a contact: the path ends at the contact's position less the lift.

This is the one exception to "a new contact shortens x, y and z by the same fraction". It applies to rounds that touch a solid at the start only; every other round has nothing to be moved out of.

Rejected: counting the hidden solid as touched and keeping the straight path. It is shorter, but the last push then goes out of both pipes, and its result depends on their order: up to 5.3 m/s in one order, 14.4 m/s in the other.

### Not a defect: the level 75 degree groove

The 20 flags and 18 balls that stay in the level 75 degree groove are the ones dropped into it without sideways speed. They stay there without PX-6 as well, where they quiver by up to 3 mm and the flags do not land either. With PX-6 the flags and 18 of the 20 balls lie still. The speed they store stays below 1.3 m/s and does not grow. Nothing is changed.

### Evidence

Probe `probes/rounds-set-back-1` (the coder's throwaway version as a patch on `7efed45a8`):

| | before PX-6 | PX-6 | this rule |
|---|---|---|---|
| parts that cross the arc-to-bend joints of `ubd_skatepark` at an angle, of 300 | 300 | 249 | 300 |
| the same, along the upper wall | 300 | 292 | 300 |
| highest speed off the wall against the arc alone, ball / grenade / launcher grenade, m/s | 6.2 / 14.5 / 16.6 | 11.0 / 14.6 / 17.7 | 1.0 / 1.1 / 1.2 |

- Steps inside a pipe (a second pipe of smaller radius, 200 shots per round and speed): from 2 mm up the counts that pass and turn back equal PX-6's for every round and speed, and from 50 mm up nothing passes. Flush and at 0.5 mm all 200 parts pass (PX-6: 29 and 36 turn back). No round ends up inside the wall.
- Leaving a face: probe `probes/rounds-ground-rise-1` (`px6b_on_top.patch`), two flush boxes, slopes 0.03 to 0.2, 0 to 40 mm before the joint, radii 40, 70 and 150 mm, 5, 20 and 40 m/s. PX-6 kicks up to 42 of 123 shots, by up to 5.6 m/s at 20 m/s and 11 m/s at 40 m/s; before PX-6 none at these slopes. With both rules together: none. The joint table above stays, or improves (ball 0.9 m/s).
- Box table 0 of 45 rows; about 1000 shots of each of seven rounds on five maps: the same ticks in solid as PX-6. Cost per tick: no difference beyond the noise.
- 63 of 63 `physics`, `world` and `render_sim` test files pass with both rules, `kernel_identity_test` with PX-6's hash and `round_joint_test` included. `server` and `client` tests were not run.

### Blast radius

`touched_solids.{hpp,cpp}` (new), its Bazel target, `projectile.cpp`, the Doxygen of `stepProjectile` in `projectile.hpp` where it says how a contact shortens the path, one line in `docs/MAP.md` (the orchestrator's). One module, roughly 40 coder turns.

### Derived data

- Main kernel hash: did not move in the probe. If it moves, stop and report. The ski-lock hash must not move.
- Snapshot version, baked maps: unchanged. Replays with shots diverge, as with PX-6.

## Acceptance criteria

- `projectile.cpp` calls `touchedSolids` and `sweepPastTouched` and holds none of their constants; both sweeps of a tick go through `sweepPastTouched`.
- After step 1 (the move alone) every test passes and both hashes stand.
- The number of legs is bounded by a named constant.
- `kernel_identity_test` passes unchanged.

## Test contract

`touchedSolids`, `sweepPastTouched`:
- Nothing touched: the motion comes back unchanged, no lift; the sweep's end equals `firstSolidHit` along the motion.
- On one box face, moving into it: one slide, the motion along the face, 1 mm clearance after the lift. In a groove of two boxes: the motion along the crease. In a corner of three: zero.
- Along two flush boxes: the second is not hit. A box 50 mm higher is.
- The result is the same with and without a structure grid.

`stepProjectile`:
- A ball, a grenade and a launcher grenade leave a flush pair of boxes at slopes of 0.03, 0.06, 0.1 and 0.14, from 0 to 40 mm before the joint, at 5, 20 and 40 m/s: the same velocity, within 100 mm/s, as over one longer box.
- A shockwave part, a ball and a grenade cross the arc-to-bend joint of `ubd_skatepark` (arc at (40000, -220000), bend at (0, -240000)) at headings of 0, 20 and 45 degrees to the pipe, from many start offsets, up to 50 degrees up the wall. Every one goes on past the joint. A ball and a grenade at 40 m/s gain less than 2 m/s off the wall against the same shot in one longer arc.
- The same with two arcs in line, built in the test.
- A second arc with a radius 50 mm smaller stops the part, the ball and the grenade; none passes and none ends inside the wall.
- A shot that touches nothing at its start gives the same result as the exact query along its path.
Do not test: the number of set-backs, the position within the tick after one.

## Playtest steps

None. Every effect is asserted by a test.

## Sequencing

1. The move into `touched_solids`, without a change of behaviour.
2. The set-back in `sweepPastTouched`.
3. The rule for leaving a face in `touchedSolids`; the Doxygen.

Needs PX-6. PX-8 takes the rule over for agents.

## Open questions

None.
