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
   - A bouncing round: solids within `k_ground_epsilon_mm` of its surface are *touched*. This is judged at the point 0.01 mm behind the start along S, because on the surface itself the overlap test's normal is a stand-in. A touched solid whose surface is still within 1e-6 mm there is one the round moves along: no slide. For every other one with `dot(S, n) < 0`, S loses its part along `n` and the solid is a slide. Go over the touched solids twice; if S still leads into one, S becomes zero.
2. **Map edge walls** (`k_landing`), as today: a new contact.
3. **Solids on the path**: `firstSolidHit` along S with the contact radius (0 for a part), touched solids in `skipped`. A new contact.
4. **Region boundaries.** Call `sweepBoundaries` along S. For a hit at travel > 0, take `boundaryPushOuts` for the round's own height at that point of S; if one of them opposes S, it is a new contact with all those pushes' normals, and the pushes are applied. Otherwise (travel 0, or no wall at that height) add the region to `skipped` and sweep again. When no crossing is left, the push-outs at S's end are applied as slides.
5. **Pinch**: blocked at travel > 0 is a new contact; at travel 0, x and y stay at the start and it is a slide.
6. **Ceiling, then ground**: a crossing from `findGroundCrossing` is a new contact and drops the region and pinch slides. The plain clamp (round already on the face, or no crossing found) is a slide.
7. **Buried hold**: as today; drops every contact and slide.
8. **Path rule**: applies when the tick has a map contact (stages 2, 4 to 7), and drops all of them as today, the kept contact included. The re-taken path is swept against the solids once more; a hit there replaces the re-taken contact.
9. **Touched solids at the end**: unless held, each touched solid is queried at the final centre; penetration is pushed out and counts as a slide.

The answer to a normal is today's `note_contact_normal`, `note_into_face` and `bounced`, in one function. The round has a contact when it has a kept contact, a slide or a hold. `impact_solid` is the kept contact's solid; with a kept map contact -1; with slides only, the first sliding solid.

Why this order: solids are the cheapest exact test and shorten the path for all later stages. It also brings solids ahead of pinch and vertical clamps, as `resolveBodyContacts` has them (ISSUE 26-08-03-02, whose order half this settles).

Behaviour that changes on purpose:

- A non-bouncing round that starts in contact with a solid bursts where it starts, not up to one tick farther along.
- A bouncing round within 1 mm of a solid slides along it instead of stopping for the rest of the tick.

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
- About 1200 shots of each of six rounds on `ubd_skatepark`, `ubd_rabbit_hole`, `ubd_cave`, `arx_novena_ta`. Ticks with more than 20 mm of the path in solid: parts 2205 -> 23, flags 386 -> 2, discs 15 -> 1, slugs 267 -> 100, bullets 69 -> 26, grenades 96 -> 99. What is left was looked at for parts and grenades: mostly terrain crossed between two open points, and a grenade pressed 3 to 8 mm into the ground by a pipe, which happens today as well.
- Cost per tick: about the same (0.6 to 1.4 times, varying between runs on a busy machine).
- All 57 linkable `physics` test files that use rounds or `stepWorld` pass, `physics_world_test` (346) included; only `kernel_identity_test`'s main hash moves. Tests in `server` and `client` were not run.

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
- A part whose centre lies exactly on a yawed wedge's foot edge, moving into the wedge: does not end inside it.
- Region wall met at a height where there is no wall: the round flies on in a straight line. With a real wall behind that one: stops there.
- `impact_solid`: solid first, map first, slide only.
- Seeded random shots on a baked map with pipes and regions, under ten seconds: no part's tick crosses a structure.

`sweepBoundaries`: `region` names the wall met; `skipped` gives the next one; an empty `skipped` gives today's result.

Smoke: a thrown grenade in a loaded map bounces and stays outside solids until it bursts.
Do not test: the order in which slides are answered, timings, the 0.01 mm and 1e-6 mm constants.

## Playtest steps

None. Every effect is asserted by a test.

## Sequencing

1. `sweepBoundaries` with `region` and `skipped`.
2. The stages, the single answer, the Doxygen.
3. The hash, the issues.

Runs beside PX-7: only `kernel_identity_test.cc` is shared. The second to merge pins the hash again.

## Open questions

None.
