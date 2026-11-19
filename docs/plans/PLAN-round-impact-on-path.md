# PLAN-round-impact-on-path: a round's map contact lies on the path it flew

Status: ready
Pair: normal
Backlog source: docs/backlog/playtest-findings-11-18.md ("bullets richochet? screenshot_20261118_194656.png")
Concept sources: guidance/unbound - weapons - public summary.csv (chaingun and disc are impact rounds: they end on first contact). No deviation file touches projectiles.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The "ricochet" in the screenshot (rabbit_hole tunnel, chaingun) is not a bounce. The round's map contact is resolved onto a face of the column far from where it flew: a round entering the tunnel's side, where the floor and ceiling layers close, ends 22 to 24 m higher on the hill surface. The tracer draws that jump as a vertical line. The same class moves a disc launched inside a wall 24 m down onto the cave ceiling (PLAN-launch-clearance). After this plan, whenever the ordinary map resolution would put a contact more than a round's radius plus 250 mm off its swept segment, the contact is taken where the segment first enters solid instead. Impacts, explosions and tracers then end where the round actually hit.

## Scope

- In: `stepProjectile`'s map resolution for `k_free` rounds (terrain and layer faces, region walls, pinch, containment). One path rule as the last map step, before the structure and deployable sweep.
- Out: structure and deployable sweeps (already swept along the segment); agent hits; render-side tracer code; ISSUE 26-09-28-14 (rail slugs tunnelling thin structures, a structure-sweep issue); ISSUE 26-08-03-02 items (a)-(c) (the capsule path, ordering). Rounds that left the map (`left_map_at`) touch nothing, as today.

## Current state

- `stepProjectile` (physics/projectile.cpp, contract physics/projectile.hpp:323-440):
  - integrates `new_pos = prev_pos + new_v * tick` (projectile.cpp:318). `crossing_pos` is that end, truncated at the map exit (line 328);
  - then resolves edge walls, then region boundaries (sweep plus push-outs, 416-444), pinch (455-480), the ceiling and ground clamps from `classifyVolumeContact` at the start-of-tick z with `findGroundCrossing` bisection (482-535), and the containment backstop (538-553: a centre inside solid after all that is held at `prev_pos` and counts as a contact);
  - then structures and deployables (swept, 555 on).
  Nothing checks that the resolved position lies on the segment.
- `insideSolid(map, x, y, z, k_ground_epsilon_mm)` (physics/volume_contact.hpp) is the backstop's own solid test.

Probe launch-wall-2 (`generated/probe/launch-wall-2/`, BASE `5e07499fec3413c42f6a729c2a02eb3ef4b0a328` plus launch-wall-1's patch; both sanity lines reproduced round 1; no fixes). It stepped chaingun_s, chaingun_l and disc_m rounds from rabbit_hole tunnel starts (main tunnel |x| 26-85 m, |y| <= 4.5 m; cross tunnels; lifts 0.3, 1.5 and 2.5 m over layer 0; 7 yaw offsets, 12 pitches). It flagged a tick whose end lies more than 300 mm from the tick's straight segment:
- 46 884 of 302 400 shots jumped.
- The 40 printed jumps are all `k_chaingun_s` (weapon id 11), the first loop, which filled the print cap.
- Large class: start (26000, 0, -3344), heading 60 degrees, pitch 45 degrees. Tick 1 ends at (28887, 5000, 24169) with despawn, 21.6 m off the segment. y 5000 is the tunnel band's edge, z the hill surface (layer 2 = 24109 there). Others at heading 30 degrees end at (34660, ±5000, 21957), 13.6 to 20.4 m off.
- Small class on the open hill past the mouth: a pitch-8 round ends 1.1 m above its segment (157570, 0, 13813) -> (157570, 0, 14948).

Probe launch-wall-1 (same BASE): disc_m and chaingun_s started 100 to 600 mm inside the skatepark entrance wall end at tick 1 on the cave ceiling 24 m below (z 39469 to 40013).

## Design

- One rule in `stepProjectile` (physics, `//src/unbound/physics:sim`), applied to a `k_free` round without `left_map_at` after the containment backstop and before the structure and deployable sweep. Let `S` be the segment `prev_pos -> crossing_pos` (the tick's unconstrained motion, truncated at the map exit) and `p` the position the map resolution produced. When the tick had a map contact and `distance(p, S) > radius + k_impact_off_path_mm`:
  - if `prev_pos` is inside solid (`insideSolid(..., k_ground_epsilon_mm)`), the round is held at `prev_pos` (as the containment backstop holds);
  - else march `S` from `prev_pos` in equal steps of at most `max(radius, 10 mm)` to the first sample inside solid. Bisect between it and the last clear sample until the gap is at most 1 mm. The position becomes the last clear point;
  - if no sample of `S` is inside solid, the position becomes `crossing_pos` and the tick counts as no map contact (the clamps were spurious);
  - with a solid sample, it is a map contact: `hit_something`. Its normal is `-normalize(S)`, used for a bounce (`resolveContactVelocity` / rubber, as every other contact), for `note_contact_normal` and for `note_into_face`. A `rule.lands` round lands when that normal's z is at least `k_walk_support_cos`. Every other contact flag follows the existing per-motion rules.
- `k_impact_off_path_mm = 250` in projectile.hpp. Engineering choice: legitimate resolutions stay within a radius of the segment (push-outs by at most the round's radius; bisected crossings on the segment), and the probe's defects are 1 100 mm and more.
- The client predicts with the same `stepProjectile`, so one rule serves server and client.
- Cost: the march runs only on a flagged tick (a defect today), at most `|S| / step` `insideSolid` calls (chaingun: 8.3 m / its radius).

### Public API sketch

```cpp
// physics/projectile.hpp

/// \brief How far (mm) beyond its own radius a round's resolved map contact may lie from the
///   tick's swept segment before stepProjectile re-takes the contact along the segment: 250.
///   Engineering choice: every ordinary resolution stays within the radius; a contact moved onto
///   another face of the column lies a metre or more off.
inline constexpr double k_impact_off_path_mm = 250.0;
```

`stepProjectile`'s Doxygen (projectile.hpp, the `k_free` per-motion paragraph) gains this paragraph:

```cpp
/// \detail Path rule (a `k_free` round without `left_map_at`, after the containment backstop and
///   before structures and deployables): with `S` the segment from the tick-start centre to the
///   tick's unconstrained end (cut at the map exit) and `p` the centre the terrain, layer, region
///   and pinch resolution produced, a tick with such a contact whose `p` lies farther than
///   `radius + k_impact_off_path_mm` from `S` is resolved along `S` instead. A start centre
///   inside solid (`insideSolid` with `k_ground_epsilon_mm`) holds the round there. Otherwise the
///   centre becomes the last point of `S` before its first point inside solid, found by marching
///   `S` in steps of at most `max(radius, 10 mm)` and bisecting to 1 mm. That counts as a map
///   contact with outward normal `-normalize(S)` (bounce, stick, land or despawn by the same rules
///   as any contact; a landing round lands when that normal's z is at least `k_walk_support_cos`).
///   When no point of `S` is inside solid, the centre is `S`'s end and the tick has no map
///   contact. So a map contact always lies within `radius + k_impact_off_path_mm` of the path the
///   round flew.
```

### Blast radius

- `physics/projectile.hpp` (constant and Doxygen) and `projectile.cpp`, `//src/unbound/physics:sim`: 280 dependents. API-stable (no signature change).
- Size: 2 files, 1 module, about 50 coder turns.

### Derived data

- Kernel identity hash: changes only if its scenario has a flagged tick. If `physics/kernel_identity_test` fails, the coder confirms in the commit message that a flagged tick caused it (a test print is enough) and updates the hashes in the test. The orchestrator updates STATUS's version block.
- Snapshot, replay format, maps: untouched (no new state).

## Acceptance criteria

- For every `k_free` round whose tick had a map contact, `stepProjectile`'s result lies within `radius + k_impact_off_path_mm` of that tick's segment `prev_pos -> crossing_pos` (map-exit cut included), and its centre is not inside solid.
- rabbit_hole, chaingun_s from (26000, 0, -3344) mm with heading 60 degrees and pitch 45 degrees (the probe's case): its despawn tick ends below the tunnel ceiling's top layer at the end point (z below `layer 2` there) and within the bound above. Today it ends 21.6 m off at (28887, 5000, 24169).
- skatepark, disc_m started 300 mm inside the entrance wall (probe B_ROCK): despawns at tick 1 at its start point, not on the ceiling below.
- Rounds whose ordinary resolution already lies on the segment are unchanged. Existing projectile tests (`projectile_test`, `projectile_contact_test`, `cave_sim_test`, `rabbit_hole_map_test`, `projectile_map_edge_test`) pass unmodified.
- `kernel_identity_test` passes (updated only as under Derived data).

## Test contract

`stepProjectile` path rule (tester, new cases in `projectile_contact_test.cc` or a new `projectile_path_rule_test.cc` with `//maps:rabbit_hole_fpsmap` and `//maps:skatepark_fpsmap` data):
- Class "jump case": rabbit_hole chaingun_s, the start and direction above, plus the probe's heading 30 / pitch 20 start (26000, 0, -3344). The end lies within `radius + k_impact_off_path_mm` of the segment and is not inside solid.
- Class "start in rock": skatepark disc_m at (137300, 200000, 63800) mm moving +x: held at its start, `should_despawn`.
- Class "bouncy in a jump case": `k_grenade_bouncy_explosive` (bounces) with the jump-case start and direction: it stays live. Its velocity after the tick has a positive component along `-normalize(S)` (it bounced back along its path) and its centre is on the segment.
- Class "unaffected": a round hitting flat open ground at a shallow angle (an existing fixture). The result equals what the existing tests pin (no new literal).
- A small sweep (one rabbit_hole start, every yaw offset and pitch of the probe's grid for chaingun_s): no tick ends farther than the bound from its segment.
- Do not test: the step size, the bisection count, `k_impact_off_path_mm`'s value, or the exact contact point beyond "on the segment, outside solid".

Smoke (stepWorld, the path the game runs): a chaingun shooter in the rabbit_hole main tunnel fires up into the tunnel's side (yaw 60 degrees off the axis, pitch 45 degrees). The round's `DespawnEvent` position lies within 2 m of the shooter's muzzle-to-wall line and below the tunnel roof (layer 1 at that point).

## Playtest steps

- P-WPN-82 Tunnel impacts (`./play` local, map `rabbit_hole`, chaingun S, then disc launcher). Stand in the W-E tunnel, fire up and to the side into the tunnel's curved wall, then into the floor at shallow angles, then into the cross tunnels' walls. Correct: tracers end on the wall where they hit, discs explode there. Wrong: a tracer turns into a vertical line, or an explosion appears on the hill above or the floor below. Over-corrected: rounds stop in mid-air short of the wall (a metre or more of empty space before the impact).

## Sequencing

1. `k_impact_off_path_mm` and the path rule in `projectile.cpp`, the Doxygen paragraph, and any kernel hash update (`physics: a round's map contact lies on the path it flew`). One commit; the tree stays green.

Not in parallel with PLAN-launch-clearance on the kernel hash: whichever lands second re-runs `kernel_identity_test` after the merge. Files are disjoint.

## Open questions

None.

## Out of scope / follow-ups

- The underlying classification fault (why `classifyVolumeContact` at the start-of-tick z picks layer 2 for a round entering the tunnel's closed band, and the 1.1 m slope lift) stays. The path rule makes it harmless for rounds. A follow-up can fix the face choice itself and let the rule catch only real outliers; the orchestrator files it as an issue when this plan lands.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe or engineering choice).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The premise carries probe results (launch-wall-1 and -2, BASE 5e07499, sanity passed). The fix itself was not probed; the acceptance cases are the probe's own failing cases.
- [x] Playtest ID free (P-WPN-82); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants hold (pure; positions rounded at the boundary as today).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
