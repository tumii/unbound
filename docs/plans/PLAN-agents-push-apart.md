# PLAN-agents-push-apart: agents are pushed out of each other and out of solids, once and to the right place

Status: ready
Branch: feature/physics-exact
Pair: normal
Backlog source: none; piece PX-8a of `PLAN-RUNWAY-physics-exact.md`, findings E2 and X2 of the physics review
Concept sources: none
Owner of the plan: planner + developer.

## Goal

Two agents on one spot are pushed apart sideways, not through the floor, and neither ends inside a wall or the ground.
An agent whose body axis is inside a solid is pushed out in one push, and is noticed at all when it is partly inside a pipe's wall.

## Scope

- In: `resolveAgentCollisions`; the penetration of an upright capsule whose axis lies inside a structure (`collision.cpp`).
- Out: how an agent's own path meets solids (PX-8b); rounds and ropes, whose results must not change; exits through a pipe's length ends (see Design); a pair's swept test (`sweptCapsuleCapsuleOverlap` stays sampled); the closing-speed and damage rules.

## Current state

- `resolveAgentCollisions` (`src/unbound/physics/physics_world.cpp`) pushes a touching pair along the contact normal by inverse mass and checks nothing afterwards.
- For two upright capsules with the same x and y, `capsuleCapsuleOverlap` finds coinciding axis points and gives the fallback normal (0, 0, 1) with the full depth. Two light agents on one spot of `flatFloor` go to z = -300, and one ends on top of the other at z = 1798. A clamped session projects both agents onto its slice, so they get there easily. This is ISSUE 26-10-18-15.
- With the axis inside a solid, `capsuleStructureOverlap` measures the depth at the middle of the axis's inside stretch, not at its deepest end: `probeVerticalSegVsPolygon`, `capsulePrismLocal`, `capsuleTaperedBoxLocal`, `capsuleConvexLocal`, `capsuleFrustumOverlap`.
- For arcs and bends `arcSectionNearest` judges inside or outside at one axis point only (ISSUE 26-12-22-32).
- `stepWorld` (`world_step.cpp`) calls `resolveAgentCollisions` once per tick; `map`, `constraint` and `solids` are at hand there.
- `resolveBodyContacts` (`body_contacts.hpp`) moves a body for one tick against the play area, regions, solids, ceiling, ground and slice.

## Design

No new module, package edge, thread, config key, wire or map format.

### Agents apart

1. **Normal.** When the two feet share x and y and the axes overlap in z (the penetration is the sum of the radii), the normal is horizontal: the slice's horizontal direction in a clamped session, else (1, 0, 0). The first agent of the pair goes along it, the second against it. Agent order is fixed, so this is deterministic.
2. **Push.** Each agent is moved by `resolveBodyContacts` from its current feet, with `shift / k_physics_tick` as velocity, the face `classifyVolumeContact` gives at its feet as `start_face`, and no rubber patches. Only the returned feet are used; velocity and damage of that call are dropped. The gain is the feet's movement along the push direction, after rounding.
3. **Shares.** The first agent is pushed by its inverse-mass share. The second is pushed by what is left of the penetration, if more than 0.5 mm. If more than 1 mm is still left, the first is pushed by that. Both limits are the rounding of whole-millimetre positions. When both are blocked the overlap stays for this tick.

The velocity exchange and the crash damage follow as today, with the new normal.

### Out of a solid

The depth of a solid along a direction `n` is how far the whole axis must move along `n` to leave the solid: `offset - min(n·s0, n·s1)`, with `s0`, `s1` the axis ends and `offset` the solid's extent along `n`. The penetration is the least depth plus the radius.

- **Convex solids** (box, tapered box, tilted box, wedge, frustum). The directions to try are the outward face normals, and for an axis of non-zero length also the horizontal directions square to an edge that bounds the solid as seen from above. In a cross-section polygon these are its least and greatest x. For a convex solid this set is complete, so the least depth is the true one. Faces come first, and only a smaller depth replaces a found one.
- **Contact point** (it must lie on the solid, `classifyLedgeContact` needs that): for a sloped face the deepest axis end plus `n` times the depth; for a face parallel to the axis the middle of the inside stretch, moved the same way; for an edge the point of the edge nearest the moved axis.
- **Tapered box**: solved by `capsuleConvexLocal`. `capsuleTaperedBoxLocal`, `insideFaceQuad` and `HexFace` go; `taperedBoxFaces` returns `ConvexFaces`.
- **Arc and bend sections** are not convex. Skip this step when the axis has no length or does not reach the band between the shells. Otherwise cut the axis at every shell, sweep-end radial and lip circle it crosses, and test each piece's middle; that is an exact inside test. If a piece is inside, try these moves and keep the shortest after which the whole axis is outside (stretches up to 0.001 mm do not count):
  - each axis end, and the axis point nearest the pipe's axis, moved radially onto each shell;
  - the axis moved level until it touches the outer shell's side, or until one of its ends lies on a shell;
  - per faced straight cut: along the cut's normal, level to each of its two corners, and each axis end to each corner;
  - per faced rounded lip: away from the lip's centre, along the sweep-end normal, and level to its sides.

  If none of them clears the axis, the exit is that of the longest inside piece's middle point.
- **Length ends of a pipe** are not tried, as today. Pipes are built end to end, and a push along the pipe would go into the next one.

A sphere or point (axis length 0) gets exactly today's result, so rounds, ropes and `nearestStructureSurface` do not change.

### Public API

```cpp
/// \pre `agents` and `damage_out` non-null; `solids` are the tick's structures and deployables.
/// \detail ... (as today, with the three rules above in place of the plain push)
void resolveAgentCollisions(std::vector<PlayerState>* agents,
                            std::vector<PlayerState> const& tick_start, TickPoint now,
                            GameMap const& map, MovementConstraint const& constraint,
                            SolidSet solids, std::vector<DamageEvent>* damage_out,
                            bool friendly_fire);
```

`collision.hpp` keeps its signatures. Its Doxygen changes where it says "midpoint", "nearest face" or "Inside or outside is judged at the axis point nearest": the frame comment, box, wedge, arc, bend, frustum. The convex text says: the least move, along a face normal or level away from an edge, that takes the whole axis out.

### Evidence

Probe `probes/agents-apart-1` (prototype patch, drivers, output), BASE `bc55b1b5d`; the touched functions are the same at `5fee9dc11`. The patch is a measuring aid, not the code to commit.

| | today | with this plan |
|---|---|---|
| Two agents on one spot of `flatFloor`, 9 suit pairs, free and clamped: lowest z | -125 to -875 mm | 0 |
| same: apart after | 3 to 8 ticks, one on top of the other | 1 tick, side by side |
| 9,000 overlapping pairs on three maps, after one tick: deeper than 2 mm in a solid | 244 | 0 |
| same: deeper than 2 mm in the ground | 1,714 | 0 |
| Axis inside a convex solid, 36,000 poses: need more than one push | 30,690 | 0 |
| Axis in a pipe wall across a cut, `ubd_cave`, light suit, 8,000 poses: reported clear | 178 | 0 |

- The three maps are `ubd_skatepark`, `arx_novena_ta` and `katabatic_ta`. On `ubd_cave` 11 of 3,000 pairs still end in a solid; the listed ones fall several metres within that tick, so they were placed inside rock, which the driver does not filter. Seven stay overlapped by 7 to 325 mm, in the listed cases between region walls that leave no room for both.
- Convex solids: in 400 directions no shorter way out was found for 7,200 poses. Arcs and bends: a shorter one for at most 4 of 600 poses per set; up to 3 % of the poses need a second push, 10 to 15 % on sloped arcs.
- Cost of a query from outside the solid: no difference beyond the noise of a busy machine (100 to 1000 ns).
- 121 of 125 `physics` test files pass. Three fail because they state the old rule (see Test contract), and `kernel_identity_test` needs a new main hash. `collision_performance_test` missed its time limit when four tests ran at once and passes alone.
- Not measured: server and client tests, smoke, `perf_gate.py`, how often the last fallback for arcs is used.

### Blast radius

`physics:sim` has 432 dependents. Files: `collision.{hpp,cpp}`, `physics_world.{hpp,cpp}`, `world_step.cpp`, one comment in `first_hit.hpp`, two issue files, tests. One module, roughly 50 coder turns. No file in common with PX-6b except `kernel_identity_test.cc`, which PX-6b does not change.

### Derived data

The main kernel hash moves, through the agent push alone; the ski-lock hash stays. The change of depth moves neither. The prototype's main hash on its base was `0x683c44191f20bbde`; the branch has other changes since, so pin the computed one. No snapshot version, map or table changes. Route checks are parked.

## Acceptance criteria

- `resolveAgentCollisions` moves agents only through `resolveBodyContacts` and to their poses at the time of contact.
- No agent ends a tick below the floor when two agents share one spot of `flatFloor`, free or clamped, for every suit pair.
- `collision.cpp` has one solver for convex solids given by faces; `capsuleTaperedBoxLocal` is gone.
- After step 1 both kernel hashes stand; after step 2 only the main hash moves.
- ISSUE 26-10-18-15 and ISSUE 26-12-22-32 are deleted with every link, including the sentence in `first_hit.hpp` that names the second one.

## Test contract

`resolveAgentCollisions` (existing tests get `flatFloor`, free heading and no solids):
- Two agents at the same x and y, every suit pair: after one call they are side by side at z = 0, their distance the sum of the radii within 2 mm; clamped, they lie on the slice, also on one that is not along x. Two calls with the same input give the same result.
- One agent stands on the other's head: the lower one stays on the floor, the upper one goes up by the whole penetration.
- An agent between a wall and a second agent that overlaps it by 200 mm: it does not enter the wall, and the second agent moves by the whole penetration. The same with a deployable's solid and a region wall in place of the box.
- Both agents between two walls with too little room: neither enters a wall, nothing diverges over 100 calls.
- On a slope neither agent ends below the ground.
- Momentum, damage and events are as before for a pair at different x or y.

`capsuleStructureOverlap`, for each kind, axis partly and wholly inside:
- Moving the capsule by normal times penetration leaves the solid (tested with the radius less 0.1 mm). Not for sloped arcs, where one push may fall short; there the axis is out after a few.
- Foot 1000 mm below the top of a large box, axis vertical, radius 300: the penetration is 1300.
- A tall axis through a rolled box: the normal is a unit vector, the contact lies on the box, one push is enough.
- The contact lies on the solid's surface.
- Every upright axis with a point well inside a pipe's wall overlaps: across a straight cut, across a rounded lip, through the whole wall.
- A sphere gives the same result as before in every kind.

Tests that state the old rule and change:
- `CapsuleFrustumOverlapTest.AxisInsideIsPushedOutTheNearestFace`: 500 instead of 450 mm at the top, measured from the lower end.
- `TiltCollisionTest.AxisThroughARolledBoxExitsThroughOneFace`: as in the list above.
- `StepWorldTest.FlagCarrierDeceleratesFasterThanATwinInLevelFlightAtEqualStartSpeed`: the clamped default puts both agents on one spot, where they now touch side by side. Use free heading.

Do not test: which move an arc picks among equals, the push limits of 0.5 and 1 mm.

## Playtest steps

- Two players stand on each other's spot (one walks into the other in a corner, then against a flat wall, then on a steep slope). Correct: they slide apart along the wall or slope within an instant. Wrong: one sinks into the floor or wall, pops up onto the other's head, or both jitter.

## Sequencing

1. Depth over the whole axis in `collision.cpp`: convex solids, then arcs and bends; Doxygen; ISSUE 26-12-22-32.
2. `resolveAgentCollisions` and its call in `stepWorld`; ISSUE 26-10-18-15; the main hash.

It can run beside PX-6b. It is the only hash-moving piece while it runs.

## Open questions

None.
