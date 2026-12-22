# PLAN-rounds-first-hit: a round answers the first surface on its path

Status: ready
Branch: feature/physics-exact
Pair: high
Backlog source: none; `docs/reports/2026-12-22-physics-review.md` E1, E3 and E4 (rounds), ISSUE 26-09-28-14, piece PX-6 of `PLAN-RUNWAY-physics-exact.md`
Concept sources: none
Owner of the plan: planner + developer.

## Goal

A round stops at, bounces off or bursts on the first thing it meets, whatever its size and speed.
Today shockwave parts, slugs and bullets can pass through solids, a grenade that hits a wall can leave with the bounce of a floor it never reached, and a round touching one solid ignores all others for a tick.

## Scope

- In: the contact stages of `stepProjectile`; `sweepBoundaries` tells which region it met and can leave regions out.
- Out: agents (`resolveBodyContacts`, PX-8); round against agent, round or flag; hills crossed between two open end points (X4); faster region queries (PX-10); the overlap tests; landing, fuse, sticking and map-exit rules.

## Current state

`src/unbound/physics/projectile.cpp`, `stepProjectile`, resolves a free round's tick in stages: map edge walls (`k_landing` only), region sweep and push-outs, pinch, ceiling, ground, buried hold, path rule, then solids.

- Each stage moves `new_pos` and reflects `new_v` at once. Solids come last: they may stop the round earlier on its path, but reflect a velocity the ground already reflected (E3).
- The solids stage calls `sweptStructureContacts`. With radius 0 (shockwave parts) it tests the two end points only (E1); with a small radius it takes at most 64 samples per tick (26-09-28-14).
- If the sweep reports `hit_t == 0`, only the end pose is tested, against all solids (E4).
- The region stage cuts back x and y at the crossing but keeps the full z, so the path bends.
- `sweepBoundaries` (`world/volume_sample.hpp`) returns the least travel over all regions; one region touched at the start gives travel 0 and hides the others.
- `firstSolidHit` (`physics/first_hit.hpp`) has no user.

## Design

One module, `physics`, plus a small extension of `world`. No new package edge, thread, config key, wire or map format.

### Rule

The path S runs from the tick's start centre to the unconstrained end (cut at the map exit, as today). Stages run in the order below. A stage that finds a **new contact** on S shortens S to it, all three coordinates, and replaces the contact kept so far, because it lies earlier. Faces the round already touches at the start are **slides**: they do not shorten S. The velocity is answered once, after the last stage: first every slide, then the kept contact.

1. **Solids touched at the start.**
   - A round that does not bounce (`!rule.bounces`): any solid it touches or overlaps at the start centre (`queryStructureContacts` with its contact radius) is its contact, at the start centre. S has length 0 from here on.
   - A bouncing round, with S as its path so far, `J` the point 0.01 mm behind the start along S (on a surface itself the overlap test's normal is a stand-in), and a **lift** L, zero at first:
     1. If the round is within `k_ground_epsilon_mm` (2 mm) of the ground at its start, L raises it to 1 mm above the ground, and the round counts as *lifted*.
     2. Query the solids within 2 mm of its surface at `J`. One whose surface passes within 1e-6 mm of the centre at `J`, or whose normal S does not oppose, is *touched* and is no slide. It still adds to L: L grows along its normal until the clearance is 1 mm. For a centre on the surface that normal comes from a second query of the solid alone, at `J` moved by (0.5, 0.4, 0.3) mm, and the clearance counts as 0. The round counts as lifted when the centre lies on the surface, or when S runs along the face: `dot(S, n) <= 0.01 |S|`. A face the round leaves at a steeper angle adds to L but does not make it lifted.
     3. Take the others from the least to the most opposed. Query each again, alone, at `J + L`: within 0.25 mm if the round is lifted, else within 2 mm. No contact there: the solid is not touched, the sweep of stage 3 judges it. Otherwise the round is lifted from here on and the solid is touched; if S opposes the normal `n` found now, the solid is a slide, `n` joins the slide faces, and L grows along `n` until the clearance is 1 mm.
     4. S becomes its longest part that leads into none of the slide faces (tolerance 1e-6 mm): S itself, else S without its part along one face, else S along the crease `n1 x n2` of two faces, else zero.
2. **Map edge walls** (`k_landing`), as today: a new contact.
3. **Solids on the path**: `firstSolidHit` with the contact radius (0 for a part), touched solids in `skipped`, from the start plus L along S. If the round is on the ground at its start, the swept motion ends no lower than the ground plus the radius. The ground is read in the column of S's end. If that column's bearing face (`VolumeContact::face`) is not the one the round starts on, it may be the top of a region wall S has not been cut at yet: then the ground is the lower of that height and the start's ground plane continued to S's end. The fraction found applies to S itself, unlifted. A new contact.
4. **Region boundaries.** Call `sweepBoundaries` along S. For a hit at travel > 0, take `boundaryPushOuts` for the round's own height at that point of S; if one of them opposes S, it is a new contact with all those pushes' normals, and the pushes are applied. Otherwise (travel 0, or no wall at that height) add the region to `skipped` and sweep again. When no crossing is left, the push-outs at S's end are applied as slides.
5. **Pinch**: blocked at travel > 0 is a new contact; at travel 0, x and y stay at the start and it is a slide.
6. **Ceiling, then ground**: a crossing from `findGroundCrossing` is a new contact and drops the region and pinch slides. The plain clamp (round already on the face, or no crossing found) is a slide.
7. **Buried hold**: as today; drops every contact and slide.
8. **Path rule**: applies when the tick has a map contact (stages 2, 4 to 7), and drops all of them as today, the kept contact included. The re-taken path is swept against the solids once more; a hit there replaces the re-taken contact. The sweep starts lifted by L as in stage 3, without the ground's correction.
9. **Touched solids at the end**: unless held, each touched solid is queried at the final centre and its penetration is pushed out; it counts as a slide only when deeper than 1 mm. The map has the last word: if a push moved the round beyond the ceiling or ground of its column (classified at the start's height and face), z is clamped to that face, as a slide. If the round then still overlaps a touched solid by more than 1 mm, the gap is too small for it: it stays at the tick's start, and its slides and contact are answered as usual.

Why the lift: positions are whole millimetres, so a rolling round sits up to a millimetre inside or above its surface. Swept from there it meets the end edge of the next, flush solid, whose normal leans back, and is thrown up. Lifted by 1 mm it passes edges up to about 1 mm high; a real step still stops it. Faces the path runs along need the lift as well: a shockwave part flying along two flush solids otherwise hits the end face of the second. "Lifted" narrows the second query so that this end face is not taken for a touched one; a solid the round is leaving must not narrow it, or the floor ahead is missed and part of a tick is lost.

The answer to a normal is today's `note_contact_normal`, `note_into_face` and `bounced`, in one function. The round has a contact when it has a kept contact, a slide or a hold. `impact_solid` is the kept contact's solid; with a kept map contact -1; with slides only, the first sliding solid.

Why this order: solids are the cheapest exact test and shorten the path for all later stages. It also brings solids ahead of pinch and vertical clamps, as `resolveBodyContacts` has them (ISSUE 26-08-03-02, whose order half this settles).

Behaviour that changes on purpose:

- A non-bouncing round that starts in contact with a solid bursts where it starts, not up to one tick farther along.
- A bouncing round within 2 mm of a solid slides along it instead of stopping for the rest of the tick.
- A bouncing round rolls over joints between solids, and from terrain onto a flush solid, without a kick. Today it is thrown up at some of them.
- A shockwave part inside a pipe bounces off the wall where it meets it, and loses the rest of that tick: about 9 % less travel along a pipe than today, with or without a joint.

### API

`world/volume_sample.hpp`:

```cpp
struct BoundarySweep {
    bool hit = false;
    double travel = 1.0;
    /// \brief The region whose boundary gives `travel`: the lowest id on a tie; meaningless when
    ///   `hit` is false.
    std::uint32_t region = 0;
};

/// (existing text, plus:) Regions whose id is in `skipped` are not considered.
BoundarySweep sweepBoundaries(GameMap const& map, FootprintCylinder const& start,
                              MilliMeterF64 end_x_mm, MilliMeterF64 end_y_mm,
                              std::span<std::uint32_t const> skipped = {});
```

`physics/projectile.hpp`: `stepProjectile` keeps its signatures. Its Doxygen gains the Rule above in place of the sentences it contradicts: "(and any earlier contact this tick)", "already resolved against every other this-tick clamp", the path-rule paragraph's "before structures and deployables", and the text on `impact_solid` in the overload with `solids`.

### Evidence

Probe `probes/rounds-first-hit-1` (BASE `086386a30`), a working version of this rule as patches:

- Boxes of 100, 600 and 1200 mm, 70 start offsets, 30 to 5000 m/s, shockwave part, rail slug and small bullet: today up to 70 of 70 pass; with the rule none, in all 45 combinations.
- Grenade into a wall above a floor: leaves with vz -20,089 mm/s with and without the floor; today 10,045 with it.
- Grenade at 100 m/s along a slab into a 100 mm wall: stops at the wall with the slab touching, 1 mm above and 1 mm inside.
- About 1200 shots of each of six rounds on `ubd_skatepark`, `ubd_rabbit_hole`, `ubd_cave`, `arx_novena_ta`. Ticks with more than 20 mm of the path in solid: parts 2205 -> 23, flags 386 -> 2, discs 15 -> 1, slugs 267 -> 100, bullets 69 -> 26, grenades 96 -> 99. What is left was looked at for parts and grenades: mostly terrain crossed between two open points.
- Joints, creases and narrow gaps: probe `probes/rounds-first-hit-2` (patch on `c47f1a993`), a ball and a bouncy grenade at 5, 20 and 40 m/s, 40 start offsets each:

  | | today | `c47f1a993` | this rule |
  |---|---|---|---|
  | two boxes off by 0.4 mm, tilted boxes, terrain to a slab (flush, 0.4 mm up): highest speed off the surface, mm/s | 10,061 | 10,257 | 140 |
  | the same: least part of a tick's travel kept | 0.08 | 0.03 | 0.88 |
  | arc to bend in `ubd_skatepark`, bottom of the pipe: highest speed off the surface, mm/s | 88 | 10,005 | 146 |
  | the same: least part of a tick's travel kept | 0.08 | 0.06 | 0.52 (only at 40 m/s) |
  | step of 50 mm | crossed at 20 and 40 m/s | stops | stops |

  Higher up the pipe the bend itself steers the round: up to 2,600 mm/s at 40 m/s, as today. In sloping V grooves of 45 and 60 degrees both rounds roll on (at `c47f1a993` the grenade hangs in the 60 degree one); against a wall across the groove they come to rest.
- 500 shots of each of seven rounds on those four maps and `ubd_stalactite`, ticks with more than 20 mm in solid, today / `c47f1a993` / this rule: grenades 6 / 46 / 2, parts 977 / 12 / 9, flags 172 / 1 / 1, discs 7 / 0 / 0, balls 114 / 113 / 114, bullets 49 / 29 / 29, slugs 208 / 138 / 138. 43 of the 46 were one grenade that stage 9 pushed out of a pipe bend into the floor of `ubd_rabbit_hole`. The balls are one ball between two solids closer together than its diameter.
- A grenade in a gap too small for it can stay nearly still: up to 50 ticks in a row, today up to 58.
- Faces the path runs along: probe `probes/rounds-first-hit-3` (patch on `aaf162739`). Two flush boxes in all six directions and yawed, surface 0.4 mm away to 0.9 mm inside, parallel or drifting off by up to 0.08: ticks that lose half their travel, and highest speed off the face for a grenade at 20 m/s: today 1,556 of 44,800 and 4,401 mm/s; without stage 1's lift off such faces 367 and 6,221; with the lift but without "lifted" 0 and 4,539; this rule 0 and 2. Shockwave parts: 9,090 of 20,140 ticks without the lift, 0 of 12,800 with it. Rolling, groove, step and box cases stay as in the tables above, except two corner end positions.
- Crossing the arc-to-bend joint at an angle (coder's cases, `probes/rounds-first-hit-coder`, up to 50 degrees up the wall): 9 to 15 % of crossings change the speed off the surface by more than 0.1 m/s against the arc alone, up to 17.7 m/s; today 8 to 17 %, up to 16.6. The bend's own steering is part of that number.
- Rail slugs newly pass through rock in 215 ticks of 24,000 shots started near regions (`ubd_skatepark`, `ubd_cave`), and no longer do in 165. All 215 enter through a floor, a hilltop or a ceiling between two open end points (X4), none through a wall.
- Ground under the sweep: probe `probes/rounds-ground-rise-1` (patch on `b680e05c1`), `halfHeightDivider`, a part, a launcher grenade and a grenade on the floor, 300 starts each, a box of 100, 200 and 600 mm in front of the wall. Read at S's end without regard to the face, 34 to 175 of 300 get past the box, and a solid 50 mm overhead changes 173 to 263 of 300 ticks; with this rule all stop at the box and none changes. The start's plane alone would be too low where the ground gets steeper: 217 of 600 parts then meet a solid buried 5 mm under a hill, against 72 with this rule. Joints, grooves, flush faces and map shots are the same to the last digit.
- Cost per tick: about the same (0.6 to 1.4 times, varying between runs on a busy machine).
- At `c47f1a993` with the patch, 62 of the 63 `physics`, `world` and `render_sim` test files tried pass, `kernel_identity_test` with that commit's hash included; `thin_wall_smoke_test` (`server`) could not be linked by hand and was not run.
- First version of the rule: all 57 linkable `physics` test files that use rounds or `stepWorld` pass, `physics_world_test` (346) included; only `kernel_identity_test`'s main hash moves. Tests in `server` and `client` were not run.

### Blast radius

`volume_sample.hpp` is a widely included header: it is a step of its own. Files: `volume_sample.{hpp,cpp}`, `projectile.{hpp,cpp}`, `collision.hpp` (one todo line), `kernel_identity_test.cc` (hash), one issue file deleted, one edited; two modules; roughly 60 coder turns.

### Derived data

- Main kernel hash: moves; re-pinned in this plan. The ski-lock hash must not move.
- Snapshot version, baked maps: unchanged. Replays with shots diverge; a new game version is cut at the branch end.
- `sweepBoundaries`' other caller (agents) passes no `skipped`: same results.

## Acceptance criteria

- `projectile.cpp` does not call `sweptStructureContacts`.
- `new_v` is changed by contacts in one place, after the last stage; the buried hold is the only exception.
- Every new contact shortens x, y and z by the same fraction of S.
- ISSUE 26-09-28-14's file and link are gone. ISSUE 26-08-03-02's text no longer names the order of solids against pinch and vertical clamps; its other half stays.
- `kernel_identity_test` passes with one re-pinned hash.

## Test contract

`stepProjectile`:
- A shockwave part, a rail slug and a small bullet, each at its own launch speed, against boxes of 100, 600 and 1200 mm from many start offsets within one tick's travel: none ends beyond the box. The same for a part against a deployable's solid through `stepWorld`, with one damage event.
- Wall before floor: the same shot leaves with the same velocity with the floor and without it. Floor before wall: only the floor answers. The same pair for a ceiling.
- A flag that reaches a wall before the ground on the same tick does not land on that tick.
- Touching a slab, just above it and slightly inside it, and flying along it into a thin wall: stops at the wall.
- A non-bouncing round that starts in contact: despawns at its start position, `impact_solid` names the solid.
- A ball rolling on a box top keeps its horizontal speed per tick, also when it starts a fraction of a millimetre off.
- A ball and a bouncy grenade at 5, 20 and 40 m/s, from many start offsets, roll across: two abutting boxes with tops 0.3 and 0.7 mm above a whole millimetre, in both orders; two abutting boxes tilted alike; terrain onto a slab, flush and 0.4 mm up; the arc-to-bend joint of `ubd_skatepark` (arc at (40000, -220000), bend at (0, -240000)) along the bottom of the pipe. Speed off the surface stays below 300 mm/s, and no tick keeps less than 0.4 of its travel. A step of 50 mm stops them.
- On `halfHeightDivider`, a part and a launcher grenade that start on the floor and whose tick ends inside the divider: both stop at a thin box in front of it, and at a deployable's solid there. A solid overhead changes nothing.
- A shockwave part and a grenade fly along two flush boxes, on a floor, a wall and a ceiling, on the surface and up to 0.9 mm inside it: no tick loses half its travel, and the grenade's speed off the face stays below 100 mm/s (gravity set aside).
- A ball and a grenade in a sloping V groove of two boxes (45 and 60 degrees) move down it: no tick after the first 40 moves less than a fifth of what the velocity asks for, two ticks at most excepted. A wall across the groove stops them.
- A grenade between a solid and the floor in a gap lower than its diameter: its centre never ends a tick closer to the floor than its radius less 1 mm, and never inside the solid.
- A part whose centre lies exactly on a yawed wedge's foot edge, moving into the wedge: does not end inside it.
- Region wall met at a height where there is no wall: the round flies on in a straight line. With a real wall behind that one: stops there.
- `impact_solid`: solid first, map first, slide only.
- Seeded random shots on a baked map with pipes and regions, under ten seconds: no part's tick crosses a structure.

`sweepBoundaries`: `region` names the wall met; `skipped` gives the next one; an empty `skipped` gives today's result.

Smoke: a thrown grenade in a loaded map bounces and stays outside solids until it bursts.
Do not test: the order in which slides are answered, timings, the 0.01 mm, 0.25 mm, 1e-6 mm and 0.01 (angle) constants.

## Playtest steps

None. Every effect is asserted by a test.

## Sequencing

1. `sweepBoundaries` with `region` and `skipped`.
2. The stages, the single answer, the Doxygen.
3. The hash, the issues.

Runs beside PX-7: only `kernel_identity_test.cc` is shared. The second to merge pins the hash again.

## Open questions

None.
