# Plan: omni-ski — energy-fed edge hold + speed park

Phases 1–4 (attach-at-contact, omni ride, adhesion, edge carve, HUD refusal
flash) are landed and playtested; their description lives in
[STATUS.md](STATUS.md). This file holds what the 2026-07-27 playtest opened:
one sim phase and one map phase.

## Playtest findings (user, 2026-07-27) — binding direction

- **Grabbing works; the ride does not yet.** The wall ride should feel like a
  natural extension of skiing + attach — explicitly NOT the hard-rail arcade
  feel (neither the pre-rework rails nor Titanfall's).
- **No magic clamp to horizontal.** Hitting a wall with considerable
  non-tangential speed (e.g. downward) must visibly slide in height first,
  while the ski-steering carve *naturally* brings the velocity to the
  horizontal line — then hold. Today the edge filter cancels ~95% of off-line
  gravity instantly and for free, which reads as snapping to the z=0 plane.
- **The hold must cost ENERGY, not obey a timer.** The natural end of a wall
  grind: compute the force needed to keep ego at zero negative z-speed and
  drain suit energy to exert it. No time-based or other magic tuning constants
  for "how long you may grind".
- **Edge-balancing is a FEATURE.** The current (user-retuned) constants let
  ego ride the top edge of a rail/wall, balancing along a pipe with flat or
  rounded edges, held by the attractive ski spring. Preserve it; it should
  keep falling out of tuning, never be special-cased away.
- User hand-tunes since the rework landed (current values in constants.hpp):
  `k_attach_adhesion_max` ~1.5 g — deliberately above the 1 g bound past which
  gravity alone can no longer peel a past-vertical ride; stickiness is wanted,
  and Phase 5's energy exhaustion becomes the ride's natural end instead —
  `k_attach_track_spring` 1000 /s², `k_attach_stick_rebound_mm` 150. The dead
  `k_ski_min_speed`/`k_ski_detach_speed` were removed (pathfinder rule).

## Phase 5 — the edge exerts a finite, energy-fed force *(IMPLEMENTED 2026-07-27, awaiting playtest; wire v3 carries the drain accumulator)*

Reframe `filterOffLineAccel` from "cancel off-line acceleration" to "the ski
edge exerts a counter-force, bounded by grip and paid for in energy":

- **Demand**: the off-line tangential acceleration the filter would cancel,
  `a_demand = |off_line| * (1 - k_ski_offline_accel_fraction)`.
- **Grip cap**: the edge can exert at most `k_edge_hold_max_accel` (seed ~1 g).
  Demand beyond the cap passes through unfiltered — this is what makes a
  hard downward-loaded attach *sink* first instead of clamping: the carve
  (`skiSteerAccel`, perpendicular to velocity, does no work, stays free)
  rotates the velocity toward the line over its natural transition period,
  and only then does demand fall within the cap and the ride level out.
- **Energy cost**: drain ∝ exerted accel. Natural scale:
  `drain/s = suit.energyDrainPerSecond() * (a_exerted / g) *
  k_edge_hold_cost_factor` — holding a full 1 g across a plumb wall costs
  like jet-hover, a down-angled line costs ~nothing. At `energy == 0` the
  edge exerts nothing (mirror the jetting gate): gravity takes over, the ride
  slides down the face, and the band/geometry ends the grind — the requested
  natural end, no timers.
- Regen keeps its existing rule (runs when not jetting); the hold's drain
  competes with it, so grind endurance is the energy pool, same as jets.

Implementation notes:
- **Integer energy vs fractional drain.** `PlayerState::energy` is int32 and
  the per-tick jet drain truncates (`rate * 0.01`). A proportional hold drain
  is fractional almost every tick and must not truncate to zero (an
  accidentally free hold). Either keep a small fixed-point drain accumulator
  in `PlayerState` (authoritative → wire bump, like `attach_normal` was) or
  accumulate in the energy field at a finer scale. Decide at implementation;
  do not silently accept truncation.
- Terrain paths untouched; the filter only runs attached. Terrain-only replay
  stays byte-identical (same tripwire as the earlier phases).
- HUD: the existing energy bar already shows the cost; no new UI. If playtest
  wants a "grip saturated" cue later, that is a separate ISSUES entry.

*Acceptance:* drain only while the filter is engaged and ∝ demand (down-line
≈ free, horizontal-across-plumb-wall ≈ hover cost); at 0 energy the ride
starts sinking under gravity; a heavy downward attach sinks then levels
(z-velocity crosses zero later than one tick, unlike today); terrain replay
byte-identical. *Playtest gate:* a wall grind has a felt, energy-bounded
duration; committing to a dive costs height before the line wins; edge
balancing still works.

## Phase 6 — NW speed park *(IMPLEMENTED 2026-07-27, awaiting playtest; .fpsmap v4, map regenerated: 171 structures. Spawning is now structure-aware — `spawnSurfaceHeight`, highest surface wins, so spawn atop the ramp works and a covered spot cannot be spawned under)*

A high-speed testbed: a launch ramp feeding parallel lanes of attach targets.
Map frame: 1600×1600 m, x east(+)/west(−), y north(+)/south(−); NW corner
(−800, +800). All in `gen_rolling_hills.cpp` (coordinate with the in-flight
uncommitted map/structures work already in `world/` — build on it, don't
collide with it).

- **The ramp**: a long wedge at the NW edge, running east — west end high,
  east end low (wedge slope rises along local +x ⇒ yaw π), long/tall enough
  to reach top ski speeds by its end (suggest a few hundred metres of run;
  exact dims are the implementer's, sized against the corner terrain height).
- **At the ramp's end, lanes west→east, ordered north→south** (travel is
  east, so "far left" = north), a few metres of gap between lanes:
  1. *Far left*: a long **half-pipe with rounded edges** (`sweep_rad = π`,
     `arc_edge = k_rounded`) extending to the east border — coping to
     balance-ride on.
  2. – 7. **Six high, long walls** (boxes), yaw stepping from 0° (parallel
     to travel) to 90° (perpendicular) in 18° steps. Their flat top edges
     double as the edge-balance testbed.
  8. *Right-most (the perpendicular wall's lane)*: a **full pipe, 6 m
     diameter** (`radius_mm = 3000`, sweep 2π), running east for a quarter
     of the map length (~400 m), then continuing in **270° segments
     (sweep 3π/2), 10 m each**, until the east border.

Implementation notes / gaps to verify first:
- **Full 2π sweep**: existing content maxes at 3π/2. Verify mesh (annular end
  faces should degenerate cleanly) and collision handle a closed pipe.
- **The missing quarter's orientation is currently not free.** The arc has no
  sweep-*start* field — angle 0 sits at the bottom and sweeps toward local
  +x/+z, so a 3π/2 segment's opening lands where that convention puts it
  (yaw π can only mirror it). Expect to add a `sweep_start_rad` field
  (+ `.fpsmap` version bump, loader default 0 for old files) to aim the
  opening.
- **ANSWERED (user, 2026-07-27): the gap rotates/alternates** — top, bottom,
  side, or any angle in between, segment to segment: a parcours for testing
  in-pipe skiing and entering/leaving a pipe from different angles.
- **Outside/top-of-pipe riding must work** (user expects it from the current
  attachment rules, and the rotating-gap parcours is also its testbed). It
  does NOT yet: `classifyStructureSupport` gates every arc support (ski and
  walk) to the designated ride side (`onArcRideSide`), so a concave pipe's
  outer shell is push-out only — you cannot even stand on it. Remove that
  support gate (both shells of a thick pipe are supportable; the deepest-
  penetration winner already picks the correct nearer shell) — the adhesion
  budget + spring now judge convex rides on merit, which is exactly the
  mechanism the gate predates.

*Acceptance:* map round-trip test covers the new fields; the park renders and
collides; ramp → each lane reachable in one run. *Playtest gate:* top speed
reached by ramp end; each wall angle and both pipe runs attachable from it.

## Tuning knobs (current, user-owned — hand-edited between sessions)

| Constant | Current | Direction |
|---|---|---|
| `k_attach_adhesion_max` | ~1.5 g | Larger = stickier convex/past-vertical holds. ≥ 1 g: gravity alone never peels a ride; energy (Phase 5) is the end. |
| `k_attach_track_spring` | 1000 /s² | Larger = snappier face tracking; also the edge-balance strength. |
| `k_attach_stick_rebound_mm` | 150 | Larger = harder dives stick instead of bouncing. |
| `k_ski_offline_accel_fraction` | 0.05 | Larger = duller edge. |
| `k_wall_steer_cos`/`_sin` | 45° | Left/right line rotation. |
| `k_edge_hold_max_accel` | ~1 g | Max grip the edge exerts; demand past it sinks. |
| `k_edge_hold_cost_factor` | 1.0 | Energy cost of the hold. **Must be high enough that drain beats energy regen, or the grind never self-terminates.** |

**The self-terminating-grind threshold (measured).** The edge-hold drains
`energyDrainPerSecond (1000) × (exerted/g) × k_edge_hold_cost_factor × dt` per
tick; on a plumb wall (exerted ≈ g) that is `10 × cost_factor` energy/s. Energy
regens at `energyRegenPerSecond` (light 500, heavy 750). So the pool only
empties — i.e. the grind ends naturally — when `1000 × cost_factor > regen`,
which for the light suit means **`k_edge_hold_cost_factor ≳ 0.5`** (~0.75
heavy). Below that, regen outpaces the hold and a wall-grind is free and
infinite. The four `EdgeHoldEnergyTest` cases assert the self-terminating
behavior, so they fail whenever the tuning drops below this threshold — a real
signal, not a stale pin. (If a permanently-free grind is ever wanted, those
tests must be re-scoped to assert the mechanic via a seeded-empty pool instead
of depletion-from-full.)

## Phase 7 — speed-scaled carve (IN PROGRESS)

The wall-hold fix. The carve (`skiSteerAccel`) is a fixed acceleration, so its
turn rate `omega = a / speed` collapses at speed — you cannot flatten a dive on
a flat wall fast enough (a flat face, unlike a pipe, can't redirect velocity for
free). Make the carve authority scale with speed so `omega` stays adequate as
speed rises (a real carving edge bites harder the faster you go — force ~ v^2,
giving `omega ~ const` or growing).

**Guardrails (user, binding) — must not become free ground mobility.** The same
`skiSteerAccel` drives terrain directional ski, so a stronger carve must NOT let
a ground skier snap direction for free:
- **Bleed kinetic energy on the turn, physically.** A hard/fast carve scrubs
  speed (like edging into a turn): replace the current speed-*preserving* rescale
  with a model that removes speed proportional to how hard you are turning
  (turn-rate or lateral-accel dependent). Tunable `k_` constant.
- **And/or rate-limit the angular turn rate.** Cap `omega` per tick so no tick
  can spin the velocity past a maximum — check first whether any cap exists
  today (the current rescale is speed-preserving, NOT rate-limiting, so likely
  none). A cap plus the speed-scaled force gives "quick but bounded" turns.
Pick the combination that keeps terrain carving from feeling frictionless while
letting a fast wall-rider flatten out over a bounded distance. Both are seeds,
hand-tuned by playtest; terrain-only replay pinned where it matters.
*Playtest gate:* a fast wall-dive levels within a sane distance; ground carving
still costs speed to turn hard (no free direction snaps).

## Phase 8 — jet-gated active hold (NEXT)

The complement to the carve: an energy-funded *velocity* leveling that actively
holds the ride line, distinct from the edge-hold (which only cancels
acceleration). **Gate: engages if and only if attached AND ski held AND jet
held** — the intent "I want to use my jets to attach/hold" must be explicit. No
directional key => the held line is horizontal (zero-z, the roll-corrected
default); a directional key picks the line as usual. While engaged, spend jet
energy to null the residual off-line (downward, on a plumb wall) *velocity* so
the ride tracks the line instead of drifting, on top of Phase 7's carve.
Reconcile with the existing attached+jetting surface-frame thrust branch
(physics_world.cpp) — this jet-hold is that branch's behavior when no
into/off-face (`jump`/`ski`-dir) maneuver is commanded. *Playtest gate:* ski+jet
on a wall holds height on demand and costs energy; ski-alone does not.

## Open decisions (unchanged)

- Terrain vs. attached directional filter inconsistency — deliberate, revisit
  only if it reads wrong in play (ISSUES).
- `move_back` engages the same line as forward; a real reverse/climb
  affordance on W/S is still deferred (ISSUES).
