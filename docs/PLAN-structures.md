;# Plan: map structures beyond the heightfield

Proposed, phased. The successor to [PLAN-first-person.md](PLAN-first-person.md):
once free-heading play lands, the first thing worth *experiencing* in first
person is geometry the heightfield cannot express. This plan is the
map-representation review the ISSUES backlog ("Map representation review —
structures") asks for **and** the build-out it gates — the review conclusions
are the binding decisions below; the phases add a few very primitive
structures on top of them.

Like the first-person plan, this **deliberately opens the sim**: its ground
rule is "the sim changes exactly where a phase says so, test-covered, terrain
behavior preserved byte-for-byte until a phase deliberately generalizes it."

## The idea

A single heightfield stores one height per (x, y). That cannot express a
building wall (vertical face), a half-pipe (curved / overhanging face), a
ramp you pass both over and under, or an interior (two floors at one (x, y)).
The Tribes-lineage hook is sharper: **vertical and curved faces must be
SKIABLE** — a half-pipe wall is a ramp you ride, not a wall you bonk.

**Decision: hybrid representation.** Keep the heightfield as the terrain base,
unchanged. Add a typed list of **structure primitives** to `GameMap`. The
heightfield stays single-valued and keeps its fast bilinear `sampleGround`;
structures carry everything the height grid cannot (verticals, overhangs,
multi-valued height). Two representations, one contact seam.

`map_data.hpp` carries a *list of layers* for multiple floors/overhangs, and a
stack of heightfields still can't do a vertical face or a curved pipe on its
own — that gap is closed separately, by regions (see STATUS.md), not by
structures. **The layer list is the wrong tool for buildings/ramps/half-pipes**;
structures are primitives, not more grids. Layer 0 stays the terrain for this
plan's purposes; caves/interiors (Phase 4 below) is where the two meet.

## Binding design decisions

### Structure primitives (data)

A closed set, enough for buildings + ramps + half-pipes, no more:

- **`OrientedBox`** — center, half-extents (x, y, z), yaw. Buildings, blocks,
  the thing you walk under and on top of. A hollow arrangement of boxes gives
  a crude room without any interior semantics.
- **`Wedge`** (ramp) — a box with one face sloped: footprint + height + a ramp
  direction, yaw. Launch ramps, skiable inclines steeper than the terrain
  ever gets.
- **`ArcSegment`** (quarter-pipe / half-pipe) — an extruded circular arc:
  center axis (horizontal), radius, arc span, length, yaw, plus a concave/
  convex flag. Two of them make a half-pipe; the concave face is the ride.

**Yaw-only orientation** (rotation about world +z). Buildings, ramps and
half-pipes all lie with a horizontal footprint and a vertical-or-tilted face;
none need roll/pitch. Full 3-axis orientation is deferred — adding it later is
a field, not a redesign.

Per GUIDELINES "separate data from algorithm", the primitives are a POD +
enum leaf header (`world/structure_primitive.hpp`) with **no** algorithm
attached, so `map_data.hpp`, the contact query, and the mesh builders each
name them without cycling. `GameMap` gains `std::vector<StructurePrimitive>
structures` (a `std::variant` or a tagged struct — tagged struct preferred,
it serializes and switch-dispatches without visitor noise).

### Map format (versioned, backward-compatible)

`.fpsmap` bumps `FPSZMAP1` → `FPSZMAP2`: the structure list is a new trailing
section written after the layers (count + one record per primitive: a kind
tag + its fixed-size field block). The loader accepts **both** magics; a
`MAP1` file loads with zero structures. Old maps keep working untouched;
that is the whole backward-compat obligation, since a map is a local dev asset
loaded once, never sent on the wire (see Netcode risk).

Structure fields are stored and consumed as **doubles in millimetres**, exactly
like the heightfield's stored floats — see determinism below.

### The unifying seam: a surface-contact query

Movement and skiing today ask `sampleGround(x, y)` for one height + normal
"from directly above". That question is single-valued and terrain-only; it
cannot answer "is there a wall in front of me" or "which face am I skiing".

Generalize to a contact query against **terrain ∪ structures**:

```
SurfaceContact querySurface(GameMap const&, capsule geometry, position, motion);
```

returning
- an optional **support contact** (the stand/ski surface below or behind the
  capsule: a point + outward unit normal), and
- a list of **push-out contacts** (walls: normal + penetration depth) to
  resolve like the existing map-edge walls.

Terrain contributes its `sampleGround` result as a support contact exactly as
today (so with zero structures the query reproduces current behavior). Each
structure primitive contributes a capsule-vs-primitive test. The per-primitive
capsule/box, capsule/wedge, capsule/arc intersections are body-shape-agnostic
geometry and belong in `collision.hpp` beside the existing sphere/capsule
primitives (typed, unit-tested); `querySurface` is the orchestration that
knows the map, unions the results, and classifies support-vs-push-out.

**The query mirrors `sampleGround`'s boundary discipline**: it works in raw
double millimetres, `step()` unwraps the fixed-point position into it and
rounds results back at the mm boundary — no mp-units leak past the seam, same
as the heightfield today.

### Support vs. obstacle: the stickiness rule (the load-bearing decision)

Skiing already rides an arbitrary normal — `skiDirectionalAccel` /
`skiOmnidirectionalAccel` take `normal0` and the slope math is normal-relative.
The missing piece is not the ski physics; it is **deciding when a contact face
is "support" (grounded: cancels gravity's into-surface component, becomes the
ski surface) vs. "obstacle" (push-out only).** A vertical building wall and a
vertical half-pipe wall are the *same geometry* — the difference is entirely
this classification. So it is stated explicitly:

- **Walking (not actively skiing at speed):** a contact is support only if its
  normal's angle to +z is under `k_walk_support_cos` (a walkable-slope
  threshold). Steeper than that and it is a wall — push-out, you slide off. A
  vertical face is never walkable. This is exactly today's implicit terrain
  behavior, made explicit and extended to structure faces.
- **Actively skiing (ski held AND tangential speed ≥ `k_ski_min_speed`):** the
  angle cap is **dropped entirely** — *any* contacted face is support. This is
  the one rule that makes a half-pipe wall (and an overhanging pipe lip)
  ridable: at speed you attach to whatever face you're pressed against.

**Hysteresis** (so a face doesn't flicker support↔obstacle at the boundary,
which would jitter gravity every tick):

- Attach at `k_support_attach_mm`, detach only past a wider
  `k_support_detach_mm` — a band, not a knife-edge.
- While skiing, stay attached until tangential speed drops below
  `k_ski_detach_speed` (< `k_ski_min_speed`), not the instant it dips for one
  tick. Below that you fall off the wall under gravity, as expected.

The attachment is **arcade, not a centripetal solve**: staying on a curved
pipe wall is gated on speed, not on a real "is there enough centripetal force
to hold me" check. That is the Tribes feel and it keeps the query pure and
cheap; the honest cost is that a too-slow ride up a pipe pops off at a
speed threshold rather than arcing off ballistically. Called out as a tuning
risk, not hidden.

The hysteresis needs a scrap of per-agent state to remember "attached to a
structure face last tick". Add the minimum to `PlayerState` (an attachment
flag, and a small surface identifier if per-face stickiness proves necessary),
kept in the fixed-point state and copied every tick like `grounded`/`skiing`.
Keep it as small as the rule actually needs — decide the exact shape in
Phase 2 against real feel, not up front. **It MUST be serialized in
snapshots** (wire-format bump, like the `skiing` flag was): it is dynamic
per-agent authoritative movement state, and a predicted client that loses it
on `applySnapshot` would mispredict every reconcile. (Do not copy
`WorldState::constraint`'s omission — that only works because the constraint
is session-constant with a sticky client override.)

### Determinism

All of it stays inside the simulation invariants:

- `querySurface` is **pure** — a function of (map, capsule, position, motion),
  no wall-clock, no RNG, no I/O. Structures are static map data (loaded once,
  never mutated by the sim), so the map stays the fixed input `step()` already
  assumes.
- Double math at the seam, **rounded to fixed-point mm at the boundary**, same
  as `sampleGround`. Authoritative state stays integer mm.
- Cross-machine bit-determinism remains a non-goal (snapshots are truth);
  same-binary replay is the bar, and `replay_test` gains a structures fixture.

### Multi-valued height: what a box breaks, and how each system copes

The moment a box exists you can stand **on** it and walk **under** it: two
valid heights at one (x, y). Every system that assumes one wins or loses
deliberately:

- **`sampleGround` (terrain slope + ground contact):** stays single-valued and
  terrain-only. Overhang never comes from the heightfield; it comes from
  structures, which the (multi-valued) contact query handles. No change to the
  height grid's contract.
- **Spawn-height (`makeSpawnState`) + server spawn clamp:** terrain-only,
  unchanged — you spawn on the ground, never on a roof. Controlled limitation.
- **Aim / spawn raycast (`heightfield_pick`):** raymarches the heightfield
  only, so a crosshair ray passes *through* a building to the terrain behind
  it, and a map-select pick can't land on a roof. Left terrain-only initially;
  extending the raymarch to test structures is a later, self-contained upgrade
  (log to ISSUES when it bites — first-person aim at a wall will want it).
- **Birds-eye / map-select camera:** top-down; structures draw as their top
  silhouette over the terrain. Truthful enough (you see the footprint).
- **2D slice view:** single height per x along the slice — it *cannot*
  truthfully show a cave under you or a roof over you. It shows structures
  intersecting the slice plane as a cross-section/silhouette and is honest
  about the rest. The 2D view stays the movement/netcode test bench, not a
  structures-authoring view.
- **Bots:** run the same `step()` kernel, so they get structure push-out and
  (Phase 2) skiable support for free — no separate bot path. They still spawn
  and wander on terrain; no structure-aware navigation is attempted.

## Phases — each ships alone, gated

**Phase 0 — data + visibility.** *(All six open design questions were answered
YES by the user 2026-07-19; this plan's decisions are binding. Amendment:
spawning on buildings/roofs SHOULD eventually work — acceptable to defer since
spawns already drop in from above ground.)*
`structure_primitive.hpp`; `GameMap.structures`;
`.fpsmap` v2 save/load with the v1-compatible loader; `ArcSegment` carries a
**sweep angle** so quarter/half/three-quarter pipes are one primitive;
`gen_rolling_hills` places the user-specified test set: a simple **house**
(two boxes as vertical walls + one box as a roof spanning them, so an agent
can pass UNDER and later stand ON it), one **wedge**, and **three pipes**
(quarter, half, three-quarter sweeps); a minimal 3D structure mesh so the
things are *visible* (reuse the `TerrainVertex` layout and a terrain-like
pipeline — flat/height-shaded, no grid yet). Sim is untouched: structures are
inert, you pass through them. *This front-loads a bare render deliberately —
the skeleton put all rendering in Phase 3, but Phases 1–2 gate on playtests and
you cannot playtest collision against geometry you can't see.*
*Acceptance:* round-trip save/load unit test (incl. a v1 file → zero
structures); the generated map renders the box/ramp/pipe in the 3D view;
existing sim + replay unchanged (structures ignored).

**Phase 1 — solid structures (push-out, no skiable support).** `querySurface`
returns push-out contacts for capsule-vs-{box, wedge, arc}; `step()` resolves
them after the existing map-edge wall block, reusing `resolveWallImpact` /
`resolveImpactVelocity` on the contact normal. Projectiles collide too
(`projectile.cpp`'s ground block gains structure contacts — bounce/despawn per
kind). No grounded/ski generalization yet: you cannot pass through a wall, a
ramp deflects you, but structure faces don't yet count as ground.
*Acceptance:* unit tests for each capsule/primitive intersection; a walk into
the box stops; replay with structures is deterministic. *Playtest gate:*
collisions feel solid, no tunneling at ski speed (swept test if a fast body
tunnels a thin wall — reuse the sweep-substep machinery).

**Phase 2 — skiable support (the big sim phase).** Generalize the support
classification: `querySurface`'s support contact feeds `ground0`'s slope/
gravity-cancel and the ski normal; implement the walk-vs-ski stickiness rule
and its hysteresis; walk on a roof, ski the half-pipe wall, ride a ramp. This
is where terrain behavior stops being byte-identical — guard the terrain-only
path with tests that pin it (no structures ⇒ old numbers) and put the new feel
behind a playtest gate. *Acceptance:* terrain-only replay byte-identical to
pre-phase; structure-support unit tests (a face at each angle classifies
correctly with hysteresis). *Playtest gate — the whole point:* the half-pipe
rides like Tribes; roofs are standable; no gravity jitter at classification
boundaries.

**Phase 3 — render polish.** Grid-line shading on structure faces (terrain
already reads slope/height; structures want the moving grid so you *feel*
speed skiing a wall); birds-eye structure silhouettes; 2D slice cross-section/
silhouette. *Acceptance:* visual, user playtest — grid reads as speed on a
pipe wall; birds-eye and 2D show the structures honestly.

**Phase 4 — caves / interiors decision point — ANSWERED, closed.** Layers do
terrain-scale natural geometry (caverns, shafts, map-scale overhangs, via
regions — see STATUS.md); structure primitives do built interiors (rooms,
corridors) — a hollow arrangement of boxes is already a room at arbitrary yaw,
solid and skiable, with analytic normals. No new mechanism for interiors; the
work is authoring, not engine. The one accepted consequence (structure
queries have no broad phase) is tracked in ISSUES.

**Out of scope:** structure-aware bot navigation; destructible / dynamic
structures (the query assumes static map data — dynamic would touch snapshots);
3-axis primitive orientation; textured/material structure surfaces; spawning on
roofs.

## Backlog (post-plan, kept in mind — user 2026-07-20)

- **Full 3-axis orientation** (yaw+pitch+roll) for primitives — today yaw-only.
- **"Pipe corner" primitives** connecting pipes of different orientations.

## Risks

- **Feel regression (Phase 2 is the whole game).** The stickiness rule and its
  constants decide whether a half-pipe is fun or infuriating; gate on
  playtests, keep terrain-only pinned by tests, hand-tune the `k_` constants
  between sessions (never revert a hand-edit — GUIDELINES).
- **Sim purity.** The contact query must stay pure and boundary-rounded; any
  wall-clock/RNG/float-state creep breaks replay. `replay_test` with a
  structures fixture is the tripwire.
- **Spawn / aim raycast assumptions.** `heightfield_pick` and the spawn factory
  are terrain-only and stay so initially; a ray through a building is a known,
  documented gap, not a silent one — ISSUES entry when first-person aim needs
  it.
- **Tunneling.** A body skiing a thin wall at speed can pass through a
  single-position overlap test; use the swept substep machinery already in
  `collision.hpp` for the fast paths.
- **Netcode: map itself never on the wire, but replay + one state field.**
  The map is static, so structures add nothing to the map protocol; the
  Phase 2 attachment field in `PlayerState` DOES ride snapshots (see the
  hysteresis section) — a small wire bump. Replay/determinism tests must
  exercise a structured map.
- **Arcade attachment.** Speed-gated pipe attachment (no centripetal solve) can
  read wrong at a slow pipe lip; a tuning matter, logged not hidden.

## `k_` constants philosophy

Introduce the classification knobs as named `constexpr` in `constants.hpp`, seed
them **loose** and tune by playtest — do not invent tight values up front:

- `k_walk_support_cos` — walkable-slope cutoff (cosine of the max ground angle
  that counts as standable while walking).
- `k_ski_min_speed` / `k_ski_detach_speed` — the skiing attach/detach speed
  band (detach < min, the hysteresis gap).
- `k_support_attach_mm` / `k_support_detach_mm` — the contact-distance
  attach/detach band.
- reuse `k_ground_epsilon_mm` for the terrain-contact epsilon.

These are balance numbers: hand-edited between sessions, pinned by tests only
where a test asserts *behavior* (terrain-only invariance), never the literal.

## Touch list

- **`world/structure_primitive.hpp`** (new) — POD primitives + kind enum, leaf.
- **`world/map_data.{hpp,cpp}`** — `GameMap.structures`; `.fpsmap` v2 read/write;
  v1-compatible loader.
- **`physics/collision.{hpp,cpp}`** — capsule-vs-{box, wedge, arc} primitives
  (typed, swept variants for the fast paths) + tests.
- **`physics/surface_contact.{hpp,cpp}`** (new, or folded near `physics_world`)
  — `querySurface` orchestration + support/push-out classification + hysteresis.
- **`physics/physics_world.cpp`** (`step()`) — Phase 1 structure push-out after
  the map-edge walls; Phase 2 route `ground0`/`ground1` support + ski normal
  through `querySurface`; the stickiness rule.
- **`physics/state.hpp`** (`PlayerState`) — minimal attachment state (Phase 2).
- **`physics/constants.hpp`** — the `k_` classification constants.
- **`physics/projectile.cpp`** — structure collision (Phase 1).
- **`render3d/primitives.{hpp,cpp}`** — `buildBox`/`buildWedge`/`buildArc`
  meshes in the `TerrainVertex` layout.
- **`render3d/`** — a `StructureRenderer` (or extended `TerrainRenderer`) with a
  terrain-like static-geometry pipeline; grid-line frag shader (Phase 3).
- **`render/renderer.cpp`** — 2D slice cross-section + birds-eye silhouettes
  (Phase 3).
- **`render3d/heightfield_pick.*`** — structure-aware raymarch (deferred; ISSUES).
- **`world/gen_rolling_hills.cpp`** — place the test box + ramp + half-pipe.
- **tests** — `map_data` round-trip (incl. v1), `collision`/`surface_contact`
  units, `replay_test` structures fixture.
