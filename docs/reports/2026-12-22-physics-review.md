# Physics review

Scope: the simulation kernel (`src/unbound/physics/`), the world queries under it (`src/unbound/world/`) and the route rollout (`src/unbound/route/`, `tools/route_search/`).
Question: what is wrong, what is not exact, and what wastes compute, measured against two targets: deterministic (floating point inside, fixed point on the interfaces, server as judge) and fast enough for server re-runs and route training.
No repo code was changed. Experiments ran in a scratch copy.

This extends `2026-12-10-performance-audit.md` (cited as "audit") and `docs/plans/PLAN-RUNWAY-perf.md`; it does not repeat their findings.

Labels used per finding:
- **Measured**: reproduced or timed with a throwaway probe. **Read**: from reading the code only; confirm before planning.
- **Identical**: results stay bit-identical. **Moves hash**: re-pins `k_kernel_identity_hash` or `k_ski_lock_identity_hash` when a scenario covers it, and changes trajectories.

## 1. Summary

1. **Two small, bit-identical changes make a route rollout 1.3 to 5 times cheaper** (section 2, W1 and W2). They should come first. On `arx_novena_ta` a rollout goes from about 30 k to about 200 k ticks/s.
2. **Four contact bugs are reproduced** (E1 to E4): shockwave parts fly through solids, two agents on one spot push each other through the floor, a round bounces off ground it never reached, and touching one solid lets a round pass through the next.
3. **One grapple rope can cost most of a server tick** (R1): 0.2 to 0.5 ms on average near structures, up to 7 ms, where an agent's whole tick costs about 4 µs. The exact sweep (X3) fixes it.
4. **Regeneration loses its fractions** (E5): the 750/s suit gets 700/s, and an empty shield shows nothing for 2.4 s after its delay.
5. **Whole-millimetre positions cost little in play** (X1): 6 to 11 mm per second of flight on real routes, 45 mm at worst. The theoretical limit is 50 mm/s per axis.
6. **For training, the next big win is not re-simulating** (W3): route search replays every candidate from the spawn although most of the run is unchanged.

## 2. Do first: two bit-identical speedups

### W1. Grid boxes are cubes around bounding spheres

Where: `world/structure_grid.cpp` `structureGridBox`. Measured. Identical. Small.

Each structure is filed under a cube around its bounding sphere, so a long wall or a wide deck is a candidate far above, below and beside itself.
On `arx_novena_ta` an agent-sized query gets 7.65 candidates per tick; with tight boxes, 0.37.
`structureBounds` already computes the tight box.

Fix: intersect the sphere cube with `structureBounds` padded by `k_structure_grid_box_pad_mm`. The grid is built by `loadMap`, so no map rebakes.

Details already worked out:
- **Dependency cycle**: `structure_grid` -> `structure_bounds` -> `structure_footprint` -> `map_data` -> `structure_grid`. `structure_footprint` needs `map_data` only for `box_section` and `pipe_bend`. Move those two into a leaf target that depends on `structure_primitive`.
- **Contract text and test**: `structure_grid.hpp`, `solid_set.hpp` (`forEachSolidCandidate`) and `StructureGridBoxTest.IsTheBoundingSpherePaddedOnEveryAxis` promise the sphere box. The promise becomes "contains the solid".
- **A tighter query box is not worth it**: replacing the body-sphere cube of the query with the capsule's own box saved 0 to 7 % more instructions with no clear time gain.

Evidence:
- 45 baked maps, 150,000 random contact queries each: 0 mismatches in solids or depths.
- The four rollouts below keep the same trajectory hash.
- Repo tests: see section 8.

### W2. The route pilot scans every structure for the ground height

Where: `world/spawn_surface.cpp` `spawnSurfaceHeight`, called by `route/route_follow.cpp` `surfaceZ`. Measured. Identical. Small.

`followRoute` asks for the surface height on every tick of a `k_high` leg, and also while a jump is pending on the ground. Each call loops over all structures.
With W1 in place this is 40 % of an `arx_novena_ta` rollout.

Fix: ask the structure grid for the column (x, y, all z). Needs W1 to be worthwhile. Additionally the target height is constant within a leg, so the follower can keep it.

### Measured effect of W1 and W2

Instructions are the reliable figure (the machine was under other load). They cover one probe run: map load, three rollouts and three `stepWorld` replays.

| Map | Today | W1 | W1 + W2 | Rollout time per tick, today -> W1 |
|---|---|---|---|---|
| `arx_novena_ta` | 17.2 G | 5.6 G | 3.2 G | 29.8 -> 9.7 µs |
| `raindance_t1` | 10.9 G | 4.7 G | 4.7 G | 20.6 -> 7.7 µs |
| `katabatic_ta` | 4.9 G | 4.4 G | 2.9 G | 6.8 -> 5.1 µs |
| `dangerous_crossing_t2` | 1.8 G | 1.4 G | 1.4 G | 3.9 -> 2.7 µs |

With W2 as well, `arx_novena_ta` ran at 4.3 to 5.8 µs per tick and `katabatic_ta` at 3.2 to 3.9 µs, in a noisier session.

Live matches gain from W1 too (`tools/bench`, whole run): `skatepark_firefight` 15.0 G -> 9.9 G instructions, `skatepark_laser` 9.0 G -> 7.3 G.
The firefight's mean `sim.step_world` fell from 0.80-0.88 ms to 0.51 ms in one run; the second run was disturbed (1.18 ms), so re-time it on a quiet machine.

**Re-profile after W1 before planning any other cost item.** The shares in `PLAN-RUNWAY-perf.md` (structure sweeps 49 %) were taken without it.

## 3. Erroneous

### E1. Shockwave parts pass through solids

Where: `physics/projectile.cpp:295` and `:679`; `physics/collision.cpp:440` `chooseSweepSubstepCount`. Measured. Moves hash if covered.

A shockwave part sweeps with radius 0. `chooseSweepSubstepCount` returns 1 for a radius of 0, so only the start and end points are tested.
This explains the untraced half of issue 26-09-28-14.

Parts that passed, of 70 start offsets:

| Box thickness | 30 m/s | 69.4 m/s (boom blaster launch) | 100 m/s |
|---|---|---|---|
| 100 mm | 60 | 65 | 70 |
| 600 mm | 0 | 40 | 70 |
| 1200 mm | 0 | 10 | 40 |

Same cause, larger radius: a rail slug passes 88 of 98 boxes at 100 mm and 18 of 98 at 1200 mm; the small chaingun passes 15 of 99 at 100 mm and none from 300 mm.

Fix: an exact segment-versus-primitive entry for radius 0, which is also the core of audit plan A. If that stays parked, give the part a nonzero sweep radius; that narrows the gap but does not close it for fast rounds.

### E2. Two agents on one spot push each other through the floor

Where: `physics/collision.cpp:225` `sphereSphereOverlap`; `physics/physics_world.cpp:213` `resolveAgentCollisions`. Measured. Moves hash if covered. Explains issue 26-10-18-15.

When two upright capsules share x and y, the closest points of their axes coincide. The fallback normal is then straight up with the full 600 mm depth, split +300 / -300.
The clamped slice projects both agents onto the same spot, which is how the issue hit it. One agent ends at z = -300, the other climbs to about 1.76 m.
Nothing checks terrain or structures after the push: an agent beside a wall ended 100 mm inside it when a second agent overlapped it by 200 mm.

Fix, both parts:
- a deterministic horizontal fallback normal (for example by agent index order), used whenever the axes overlap in z and the horizontal distance is about 0;
- after the push, sweep the correction against terrain and structures and stop at the first contact; the other agent takes the rest.

### E3. A round bounces off ground it never reached

Where: `physics/projectile.cpp` `stepProjectile`, stages from `:437` to `:697`. Measured. Moves hash if covered.

The region, ceiling and ground stages change the velocity one after another. The structure sweep runs last and may stop the round earlier on its path, but it then reflects the velocity the ground stage already reflected.
A grenade that hits a wall before the floor leaves with vz = +10,042 mm/s when the floor is there and -20,084 without it, from the same impact point.
By reading, a flag can count as landed the same way.

Fix: gather the time of impact of every surface first, respond once to the earliest.

### E4. Touching one solid switches off the sweep against all others

Where: `physics/projectile.cpp:697`; same shape in `physics/body_contacts.cpp:257`. Projectile case measured, agent case read. Moves hash if covered.

If the sweep reports a contact at t = 0, the code tests only the end position. Every other solid on the path is skipped.
A 100 m/s round stops at a 100 mm wall; with a slab touching it at the start it passes the wall with its velocity unchanged.
Issue 26-12-16-06 covers only the arc case.

Fix: put the solids touched at t = 0 into the sweep's existing `skipped` list and sweep the rest.

### E5. Regeneration drops its fractions

Where: `physics/vitals_step.cpp` `stepEnergy`, `stepShield`. Measured. Moves hash.

- **Energy**: 750/s is 7.5 per tick, truncated to 7. Over one second the medium suit got 700. The 500 and 1000 rows are exact. The CSV row is 500 / 750 / 1000.
- **Shield**: each tick's gain is truncated to whole hp. Nothing arrives until the rate passes 100 hp/s, about 2.4 s after the 3 s delay. At 5.25 s after the hit the shield shows 0 where the formula gives 51.

| | Formula | Game |
|---|---|---|
| First visible shield after the delay | about 0.3 s | about 2.4 s |
| Empty to full after the delay | about 3.75 s | 3.92 s |

`guidance/deviation-shield-regen-slope.md` says "about 3.5 s".

Decided by the developer:
- **Energy: fix.** Carry the remainder in thousandths, as `jet_drain_millis` already does.
- **Shield: keep today's behaviour**, it was tuned by feel. Add a comment at `stepShield` and `shieldRegenRateHpPerSecond`: each tick's gain is cut to whole hp, so rates under 100 hp/s add nothing and the shield starts to rise about 2.4 s after the delay. The "about 3.5 s" in the deviation file is 3.9 s in the game (`guidance/` is human-owned).

## 4. Not exact

### X1. Whole-millimetre state drops the remainder every tick

Where: `physics_world.cpp:647` and `:664`, `projectile.cpp:765`, `grapple.cpp` `stepHookFlight`. Measured. Moves hash; wire impact depends on the choice.

Where the 50 mm/s comes from:
- Each tick computes position + velocity x 0.01 s and stores it rounded to a whole mm.
- At 12,349 mm/s the step is 123.49 mm. It is stored as 123, and the 0.49 mm is forgotten, not carried to the next tick.
- With an unchanged velocity the same 0.49 mm is lost every tick: 100 ticks x 0.49 = 49 mm per second. At 12,351 mm/s the step 123.51 becomes 124 and gains 49 mm.
- Half a millimetre per tick is the most rounding can lose, so 50 mm/s per axis is the ceiling. It does not grow with speed.

What it means in play:
- Velocity normally changes every tick (gravity, drag, thrust), so the losses vary in sign and mostly cancel. Over four real routes, contact-free 1 s windows lost 6 to 11 mm on average and 45 mm at worst.
- It is systematic only at constant velocity. Below 50 mm/s per axis nothing moves at all.
- Velocity is rounded to whole mm/s too: without drag, gravity adds 98 instead of 98.1 per tick, and an acceleration under 50 mm/s² is lost.
- The ballistic aim integrates without rounding, so it drifts from the real round: 18 mm mean and 82 mm worst after 5 s, over 147 mortar shots.
- It is deterministic: server and client round alike.

Options:
1. **Align the aim only**: make `ballisticFlight` round as the round does. Small, no change to motion.
2. **Store finer units** (int64 in 1/1024 mm, velocity likewise) and round only when encoding for display. Removes the loss, touches every reader and the wire.
3. **Carry the remainder** in body and round state. Prediction needs it on the wire for the local agent.

Decided: option 1. The measured loss does not justify more for play. Option 3 is drafted and parked in `docs/plans/PLAN-sub-mm-state.md`.

### X2. Push-out from inside a solid is too short

Where: `physics/collision.cpp` `probeVerticalSegVsPolygon` / `capsulePrismLocal` (`:81`, `:157`), `capsuleTaperedBoxLocal` (`:587`), `capsuleConvexLocal` (`:714`). Measured on the plain box, read on the others. Moves hash.

When the capsule's axis is inside a solid, the depth is taken from the middle of the inside stretch, not from its deepest end.
With the foot 1000 mm below a box top, the push is 800 mm where 1300 is needed; it takes 2 to 3 pushes to get out. The choice of exit face is biased toward top and bottom for the same reason.

Fix: for each face with outward normal n, depth = offset - min(n·s0, n·s1) + radius, over the whole axis; take the smallest.

### X3. Sampled sweeps

Where: `sweptStructureContacts`, `sweptCapsuleCapsuleOverlap`, grapple cast, rope legs, flag patch sweep. Read; this is audit P5/P15.

The first overlapping sample is used, up to half a radius late, so normals come from an already penetrating pose. This is where "left or right on the wedge" becomes a matter of sample position.
An exact time of impact removes that. It does not remove true ties; those stay with the server.
Unparked by the developer (`PLAN-RUNWAY-perf.md`, P4). It fixes E1, the rail tunnelling and the rope's cost (R1) with one query.

### X4. Other approximations (all read)

| What | Where | Consequence | Exact form |
|---|---|---|---|
| Terrain contact is vertical | `volume_contact.cpp` | a 500 mm sphere sits about 146 mm into a 45° slope | centre height = h + r / cos(slope) |
| Agents have no swept terrain test | `body_contacts.cpp` | a fast body can cross a thin ridge | reuse the round's ground crossing |
| Normals are blended, heights are facets | `volume_sample.cpp` | the normal does not match the surface | probably wanted for smooth skiing; document it |
| Region height checked at t = 0, 0.5, 1 | `volume_sample.cpp:1533` `sweepBoundaries` | a crossing between probes is missed | solve the crossing first, test the span there; also cheaper |
| Rest of the tick is dropped after a contact | `body_contacts.cpp`, `projectile.cpp` | speed loss at contacts | continue with the remaining time, capped at 2-3 contacts |
| Contacts resolve in index order | `body_contacts.cpp` | corner results depend on map order (26-12-16-04, -05) | solve the two deepest planes together |
| Fixed-step marches | `clearanceAlong` | lasers, melee, jets and ropes miss solids thinner than the step | audit plan B; `segmentSolidLength` is already exact |
| Arc lip sampled at 9 points | `collision.cpp` | small normal error | closed form for a circle |

Checked and fine: flag touch is tested at the end position only, but the 1.5 m radius cannot be skipped below about 300 m/s.

## 5. Wasteful

W1 and W2 are in section 2. After W1, the largest shares of `stepWorld` on `arx_novena_ta` are ski surface queries 44 %, volume contact 15 %, body contact resolution 13 % and grid lookups 12 % (inclusive, so they overlap).

### W3. Route search replays unchanged ticks

Where: `tools/route_search/route_search.cpp:91` `neighbours`, `:59` `evaluateAll`; `route_run.cpp` `rollRoute`. Read. Identical. Medium.

A neighbour changes one coordinate of one leg, yet every candidate starts at the spawn. `stepWorld` is pure, so the state at each leg start can be saved and resumed.

- Save `RouteRun` plus the score so far at each leg start of the incumbent.
- Resume at the leg before the changed one when the mode changes: a `k_low` leg reads the next leg's mode for its energy reserve.
- A changed waypoint also moves the end of the leg that leads to it, so resume at that leg's start.
- Stop a rollout once it cannot beat the incumbent.
- `rollRoute` also copies the whole `PlayerState` (792 bytes) every tick; a reference is enough up to the step.

Expected gain: about half of all ticks if changes spread evenly over the legs, more with the early stop. Not measured.

### W4. Ski surface is queried up to five times per tick

Where: `physics/ski_field.cpp`, `ski_step.cpp`, `ski_approach.cpp`. Share measured, fix read. Identical if done as described. Medium.

A skiing agent queries at tick start, at tick end, once to prepare and up to twice for the approach. The start query repeats the previous tick's end query whenever nothing moved the agent in between.

- Gather the candidates once per tick with one box that covers all queries, then test only those.
- Each contact runs `classifyLedgeContact`, which bisects 60 times (`step_up.cpp:66`) for a top that `structureColumnSpan` gives directly. The closed form can differ in the last bits, so treat that part as moving the hash.

### W5. `stepWorld` allocates and copies for a single agent

Where: `physics/world_step.cpp`, `physics_world.cpp:806`, `projectile.cpp:818`. Counts measured. Identical. Medium.

One agent and no rounds still cost 27 to 30 allocations and about 2 KB per tick.

- `resolveProjectileCollisions` builds about 20 vectors before checking whether there is a round. Return early when there is none.
- `AgentStep{std::move(out), output, ...}` copies `output`; it should move it.
- `hold_out_judged_ends` and `restore_judged_ends` scan all rounds twice per tick even when nothing was judged.
- `applyShockwavePushes` sorts orders before looking for a shockwave part.
- For rollouts: `stepWorldInto(prev, input, map, scratch, &next)` with reused buffers, and `stepWorld` as a thin wrapper.

`sim.collisions` alone takes about 0.3 µs of a 2.7 to 4 µs tick with nothing to collide.

### W6. Column queries do more than asked (read)

Where: `world/volume_sample.cpp:372` `buildBaseParity`, `:564` `solidWorkIntervals`, `:1118` `bearingFace`.

- Height-only callers still pay for blending and normalising normals. Add a height-only path.
- `bearingFace` builds up to 8 further columns around the footprint, with run-time sin/cos of fixed angles. Make the ring a constant table (check the values stay bit-equal).
- `nearestOpenFeetZ` rebuilds the column `classifyVolumeContact` just built.
- `footprintCandidateRegions`, `nearestBoundaries` and `boundaryPushOuts` allocate and sort per call. Reject by plan box first and reuse buffers.

### W7. Smaller items (read)

- `findGroundCrossing` (`projectile.cpp:104`): 21 full classifications per impact (audit P26). Solve the crossing per terrain triangle instead.
- `segment_solid.cpp`: `columnIntervals` loops over every region; `regionPlanBoxes(map)` is rebuilt per blast target. Build the boxes at load. `polyRoots` bisects quadratics.
- Ballistic aim: up to two full solves per shot, each a scan of up to 89 flights plus 16 bisections. Start the scan from the drag-free elevation.
- Deployables are never broad-phased, and the fall pass is O(n²).
- Structure trig (yaw sin/cos, `structureAxes`, `boundingSphere`) is recomputed per test. A record per structure built at load would remove it, but W1 removes most of the tests; judge it again after W1 (audit item 23).

## 6. Grapple rope

Code: `physics/grapple.cpp` (cast, hook flight), `physics/grapple_step.cpp` (pivots, pull, cuts), `kinematics/rope.cpp` (geometry).
The band and its hard stop looked sound: velocity-only, momentum conserved without pivots, step size stable for any rope over a few millimetres.
Known and not repeated here: 26-10-25-05, -06, -08, 26-11-24-13, 26-12-13-12.

### R1. The leg sweep samples every few millimetres

Where: `grapple_step.cpp:149` `sweepLeg`. Measured. Moves hash if a rope scenario covers it. Answers issue 26-10-25-07.

A leg is swept as a 7.5 mm sphere in 500 mm pieces with 65 samples each, per structure, over the whole stretch inside the structure's bounding sphere.
A 40 m leg through one large structure's sphere means about 5,000 contact tests. This runs every tick for every flying or attached rope.

One `updateRopePivots` call, 300 clear legs of 20 to 35 m near structures, W1 already in:

| Map | Median | Mean | 95 % | Worst |
|---|---|---|---|---|
| `katabatic_ta` | 4 µs | 241 µs | 1.3 ms | 3.1 ms |
| `arx_novena_ta` | 5 µs | 221 µs | 1.3 ms | 7.4 ms |
| `raindance_t1` | 3 µs | 206 µs | 1.5 ms | 6.0 ms |
| `ubd_skatepark` | 33 µs | 173 µs | 1.2 ms | 3.9 ms |
| `ubd_cave` | 65 µs | 463 µs | 1.9 ms | 4.8 ms |

`sweepLeg` is 98 % of it, the terrain check 1 %. The tick budget is 10 ms, and clients replay it during prediction.

Fix: one exact first-hit query, segment against primitive grown by 7.5 mm, per candidate. This is the query P4 needs for radius 0 and small radii, so the rope should be its second user.
`segmentSolidLength` shows the order of magnitude: 5 to 14 µs per leg on the three open maps and 84 to 114 µs on `ubd_cave` and `ubd_skatepark`, although it visits every structure without the grid.
Until then, clip each leg to the structure's tight box instead of its sphere: identical results where the box contains the solid, and most of the stretch disappears.

### R2. Turning the view beside a wall cuts the rope

Where: `grappleOwnerEnd`, used by `updateRopePivots`. Measured.

The rope starts at the launcher muzzle, which reaches up to 446 mm from the light suit's axis while its capsule is 300 mm wide. Beside a wall the muzzle can be inside the wall.
For a light standing 5 mm from a wall with the rope running away from it, 38 of 256 view directions cut the rope at once. The heavy never does: its muzzle stays inside its capsule.

Fix: pull the owner end back onto the capsule when the line from the capsule axis to the muzzle meets a solid. Solving the pivots from the capsule centre instead would fix this and 26-10-25-08 together, but the drawn rope then needs its own last leg to the muzzle. Recommended: the second.

### R3. An edge pivot never slides off the end of its edge

Where: `rope.cpp` `solvePivot` with `clamp_to_extent`. Measured.

A rope around a vertical box corner stays hooked to it when the owner rises above the box. The contact is clamped to the corner's end and the pivot holds as long as the angle around the endless edge line is positive.
With the straight line to the anchor long clear, the rope was still 12.1 m where 10.4 m is direct. It pulls toward the corner, and the extra length counts against the hard stop. Round pivots release correctly.

Fix: when the contact is clamped, drop the pivot if the straight leg between its neighbours is clear. `k_point` already uses that rule.

### R4. A rope anchored in a half pipe passes through the pipe's wall

Where: `grapple_step.cpp:563` (the anchor's structure is excluded) and `:402` (step 5 tests one plane). Measured.

The anchor's own structure is checked only when the owner is behind the plane of the face the anchor sits on. That is right for convex solids. In a half pipe the opposite wall is in front of that plane.
With the anchor at the bottom and the owner outside, the leg crossed 1.19 m of solid with no pivot and no snap.

Fix: for arcs and bends, always sweep the leg against the anchor's structure, skipping the first few centimetres at the anchor. Decided: it bends at the rim, by the rule in R7.

### R5. The rope jumps over thin bars

Where: `updateRopePivots`, steps 3 and 4. Measured. Moves hash if covered.

Legs are tested where they are at the end of the tick, not over the area they swept. An owner crossing at 30 m/s with the pole halfway along the rope passed through a 100 mm pole in 13 of 60 tries, and through a 50 mm one in 33 of 60. From 200 mm thickness it took 60 m/s to miss.
The current default maps hold few such bars (`ubd_cave` from 300 mm); several T2 classics have bars of 50 to 100 mm.

Fix: test whether the bar's axis crosses the triangle between the old and the new leg. Low priority; do it with R1 if the query makes it easy.

### R6. A rope hooked to a deployable outlives it

Where: `grapple_step.cpp:721` `resolveFarEnd`. Read; a rope to a nonexistent target id held in the probe.

A hit on a turret or box is stored as `k_world` with its index in the combined solid list. Nothing looks at it again, so the rope holds in empty air after the deployable is destroyed, and does not follow one that falls.
The header documents `k_world` as an immovable anchor, so this may be intended; it looks like an oversight.

Decided: let go. Fix: a `k_deployable` target with the deployable's id, detached when it is gone (rope clear without the arm cooldown, as for a hooked agent that dies). Wire change. The documentation of `k_world` in `state/agent.hpp` changes with it.

### R7. One pipe rim uses up the whole bend budget

Where: `classifyContact` (arcs and bends give a `k_point`), `admits`. Measured on a pipe the rope is not anchored to. Moves hash if covered.

The rule today: a rope holds at most 2 pivots of any kind, and a second box or wedge edge snaps it. A bend on a pipe is a fixed point, not an edge, so the second-edge rule does not see it.
A fixed point cannot roll round the lip. As the owner goes over the rim and down outside, the rope touches the same lip again and takes a second point; the third touch snaps. That happened on every rim tried (100 to 1000 mm thick, flat and rounded), 0.6 to 8 m of descent after the first touch.

Decided: a rope bends on a round rim, and the second edge snaps it.

Fix:
- **Rounded lip**: one rolling pivot along the lip's line, radius = half the wall thickness + the rope radius, solved by `solvePivot` like a pole. It counts as the rope's one edge, so one rim bends and the next rim or box edge snaps.
- **Flat cut**: its two corners are two edges, as on a box. Going right over snaps at the second corner.
- Store it as `k_edge` on the arc with a feature per sweep end; then `admits` needs no change and the wire format stays. `ropePath` must draw the arc round a `k_edge` whose radius exceeds the rope radius.
- A bend's rim is curved, and so are the open ends of a pipe: they keep `k_point`, but count as an edge too.
- Consequence: a rope over the rims of two different pipes, which can hold today, snaps.

### Smaller

- `ropePath` allocates and is built only for a length and two directions; `cutRopesByDamage` builds it again. A fixed array of two pivots' worth of points is enough for the sim.
- `nearestStructureSurface` for a fixed anchor is recomputed every tick.
- The terrain check samples every 250 mm, so it misses thinner region walls; `segmentSolidLength` is exact.

Checked and fine: a leg grazing a box corner was caught in 3,999 of 3,999 cases, and a rope orbiting a tapered pole held a full lap at every taper tried.

## 7. Determinism

- **Same binary, same machine**: nothing found that breaks it. The `thread_local` buffers are cleared before use.
- **Same binary, different CPU**: not guaranteed. The kernel calls libm (`sin`, `cos`, `atan2`, `exp`, `hypot`, ...), linked dynamically, and glibc picks FMA or non-FMA versions at run time. With FMA masked off, `sin`, `cos`, `atan2`, `exp` and `asin` gave different bits over 200,000 inputs. All four rollouts still kept their hash, because millimetre rounding hides the difference. That is luck, not a guarantee, and a finer state (X1) makes it more likely to show.
- `TARGET.md` does not ask for cross-machine identity, so this is no defect today. It matters if routes are trained on one CPU type and replayed on another. The fix is a small in-tree sin/cos/atan2/exp; precomputed structure trig covers part of it.
- **Compiler flags are not a lever**: `-march=x86-64-v3` saved 5 % of instructions with an identical hash, and `-c opt` was within 1 % of the default mode. Leave both alone.

## 8. Plan candidates

| # | Plan | Findings | Hash | Size | Depends on |
|---|---|---|---|---|---|
| 1 | Tight grid boxes, surface height on the grid | W1, W2 | identical | small | - |
| 2 | Re-profile firefight, laser and rollout; add a rope bench scenario | R1 | - | small | 1 |
| 3 | Exact time of impact, for bodies, rounds and rope legs | E1, E4, X3, R1, 26-09-28-14 | moves | large | 1 |
| 4 | Contact fixes | E2, E3, X2 | moves | medium | 3 for E3 |
| 5 | Energy remainder, shield comment | E5 | moves | small | - |
| 6 | Rope behaviour | R2, R3, R4, R6, R7, 26-10-25-05, -08 | moves if covered, wire for R6 | medium | 3 |
| 7 | Lean step for rollouts | W5, W4 (shared candidates) | identical | medium | 2 |
| 8 | Route search checkpoints | W3 | identical | medium | - |
| 9 | Ballistic aim rounds as the round does | X1 option 1 | moves if covered | small | - |

Order: 1 and 2 first, since they change what is worth doing. Then 3, with E3's "earliest impact wins" as its first user. 5, 8 and 9 are independent.
Plan 3 is the exact query: first hit of a segment against each primitive grown by a radius (0 for shockwave parts, 7.5 mm for the rope, the body radius for rounds), then the upright capsule. Land it one user at a time: rounds, rope, agents.

Test hints:
- E1: a part at launch speed against 100, 600 and 1200 mm solids over many start offsets, not one.
- E2: two agents at equal x, y on `flatFloor`; neither may end below the floor.
- E3: the same shot with and without a floor behind the wall must leave the wall with the same velocity.
- E4: a round touching a slab at the start must still stop at the wall.
- R1: the exact query against a dense sampled sweep on baked maps; R3: a rope round a corner with the owner rising above it must straighten.
- W1: compare grid candidates' contacts with an all-solids scan on baked maps.

Repo tests with W1 built into `structureGridBox` in the scratch copy: 201 of 202 tests in `physics`, `world` and `route` pass, both kernel hashes included. The one failure is `structure_grid_test`, which asserts the sphere box.

Decided by the developer:
- Hash changes are acceptable; the exact sweep is unparked.
- The energy bug is fixed; the shield keeps its feel.
- Whole-millimetre positions stay, as the cost of the fixed-point interfaces. Only the aim is aligned (plan 9). A finer state is drafted and parked: `docs/plans/PLAN-sub-mm-state.md`.
- A rope lets go when its deployable is destroyed (R6).
- A rope bends on a round rim and snaps at the second edge (R7, R4).

## 9. Checked and dropped, limits

- An early stop for the step-up bisection saves almost nothing (audit item 20). W4 proposes a closed form for the other bisection, the ledge top.
- The near-parallel threshold in `closestSegmentPoints` is far below rounding noise; it looked harmless.
- Not reviewed: melee step, action gates, buckler, hand weapons, weapon poses, server history lookup.
- Rollouts were measured with one agent and no enemies. The probe replayed four routes from `generated/route-baseline-site/`, two of which (`katabatic_ta`, `dangerous_crossing_t2`) are maps whose route smoke cases are disabled (26-12-16-03); as load they are fine.
