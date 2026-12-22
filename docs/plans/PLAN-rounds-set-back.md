# PLAN-rounds-set-back: a round follows a curved wall across a joint

Status: ready, after PX-6 is merged into the branch
Branch: feature/physics-exact
Pair: normal
Backlog source: none; review of PX-6, piece PX-6b of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A round that runs along the inside of a pipe crosses the joint to the next, flush pipe.
After PX-6 a shockwave part can turn back there (51 of 300 crossings at an angle), and fast balls and grenades are thrown off the wall by up to 17.7 m/s.

## Scope

- In: the sweep against solids in `stepProjectile` (`stopAtSolid`, `src/unbound/physics/projectile.cpp`), in both places that call it.
- Out: agents (PX-8, which takes over this rule); terrain and regions; the rest of a tick after a contact (X4); rounds at rest in a steep groove (see "Not a defect").

## Current state

- `resolveTouchedSolids` returns the solids a bouncing round touches at its start (`TouchedSolids`: indices and lift). `stopAtSolid` sweeps from the start plus the lift along the path and leaves those solids out.
- The path is straight, a touched concave wall is not. Over one tick the path cuts into the wall: about 10 mm for a part (694 mm per tick) in a pipe of 6 m radius. The wall is left out, so nothing notices.
- At a joint the round is therefore inside the wall when it reaches the next pipe, and meets that pipe's end face, which the first pipe hides. A part is mirrored; a ball or grenade gets the end edge's normal.

## Design

One function in `physics`. No new package edge, thread, config key, wire or map format.

### Rule

`stopAtSolid` sweeps in legs. The first leg is today's: from the start plus the lift, along the path. When a leg meets a solid N at centre position `p`:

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
- Box table 0 of 45 rows; about 1000 shots of each of seven rounds on five maps: the same ticks in solid as PX-6. Cost per tick: no difference beyond the noise.
- 62 of 62 `physics`, `world` and `render_sim` test files pass, `kernel_identity_test` with PX-6's hash included. `server` and `client` tests were not run.

### Blast radius

`projectile.cpp`, and the Doxygen of `stepProjectile` in `projectile.hpp` where it says how a contact shortens the path. One module, roughly 20 coder turns.

### Derived data

- Main kernel hash: did not move in the probe. If it moves, stop and report. The ski-lock hash must not move.
- Snapshot version, baked maps: unchanged. Replays with shots diverge, as with PX-6.

## Acceptance criteria

- Both callers of `stopAtSolid` get the rule from the one function.
- The number of legs is bounded by a named constant.
- `kernel_identity_test` passes unchanged.

## Test contract

`stepProjectile`:
- A shockwave part, a ball and a grenade cross the arc-to-bend joint of `ubd_skatepark` (arc at (40000, -220000), bend at (0, -240000)) at headings of 0, 20 and 45 degrees to the pipe, from many start offsets, up to 50 degrees up the wall. Every one goes on past the joint. A ball and a grenade at 40 m/s gain less than 2 m/s off the wall against the same shot in one longer arc.
- The same with two arcs in line, built in the test.
- A second arc with a radius 50 mm smaller stops the part, the ball and the grenade; none passes and none ends inside the wall.
- A shot that touches nothing at its start gives the same result as the exact query along its path.
Do not test: the number of set-backs, the position within the tick after one.

## Playtest steps

None. Every effect is asserted by a test.

## Sequencing

1. The legs in `stopAtSolid`, the Doxygen.

Needs PX-6. PX-8 takes the rule over for agents.

## Open questions

None.
