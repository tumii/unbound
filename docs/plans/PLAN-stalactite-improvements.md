# PLAN-stalactite-improvements: one-turn ramp, back-wall wedge, smaller plateau with an open stone ring

Status: ready
Pair: normal
Backlog source: docs/backlog/map-improvements-stalactite.md (first part; the scaled-down `ubd_stalactite_s` is PLAN-stalactite-small)
Concept sources: none (no guidance CSV row covers map layout; no deviation or under-playtest file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Three layout changes to `ubd_stalactite`, all stated for the south half and point-mirrored as today:
- The broad ramp continues the west gangway in one smooth right-hand turn instead of an S-bend beside a dead-end gangway.
- A wedge on the back wall behind the bastion lets a capper sliding along the wall be turned toward the flag.
- The plateau shrinks by 10 % and its stone ring gets walk-through gaps and irregular stones.

The draft, quoted:
> - left curved ramp shall go from left part of back gangway and turn smoothly to the central plateau, no backwards gangway left anymore. the wall behind the curved ramp shall slope up raggedly, but not too steeply. the ground in front of it /on the inside of the curve is the typical rounded pits.
> - on the back wall, behind the bastion, there shall be a short (maybe 5m depth) wedge formed by the cave wall that points towards the flag (could be used to redirect oneself towards the flag from a sidewards motion.)
> - the central plateau may decrease in radius by 10 percent, adapt the number of stones accordingly. Also: there may be gaps between the stones that are traversable, randomize their distance and size a bit more, so they do not form the circle so perfectly -- should still be recognizable as a stone circle, but not as "perfect".

Decisions taken with the developer in planning:
- **Ramp.** It arrives from the WSW at -150° and is steeper, about 18° instead of ≤16°. The ramp guard is raised to 20°; the chute stays the steepest way.
- **Wedge.** It is a rock feature (one 45°-yawed box), not a heightmap notch. A diagonal heightmap face would stair-step on the 1 m grid (the ISSUE 26-11-30-18 artefact) and snag a skier instead of deflecting them.
- **Ring.** It gets 8 walk-through gaps (1 + 1 + 2 per half) of 2.0 to 3.5 m. Stone radius becomes 0.75 to 1.25 m. Stones follow a ±1 m radial wave.
- **Split.** The small map is a second plan.

## Scope

- In:
  - The west gangway is shortened.
  - New ramp centreline and profile.
  - The rising, ragged back slope on the ramp's outer side.
  - Ramp gate moved to -150°.
  - Plateau radius ×0.9 and the chute and spur ends that follow from it.
  - New ring stone rules (radius, wave, walk-through gaps), the wedge feature (both halves), the notched bastion spawn zone and the shortened west spawn strip.
  - The ramp guard at 20° and the ring guard for wide gaps.
  - The generator's docstring Contract and Construction.
  - Regenerated checked-in outputs.
- Out:
  - `ubd_stalactite_s` (PLAN-stalactite-small).
  - Parametrising the generator by scale (PLAN-stalactite-small does it).
  - ISSUE 26-11-30-18 (bowl crests) and ISSUE 26-11-29-08 (minimap gangways): both stay open, their links stay.
  - The giant stalactite's radius (stays 95 m), the ceiling shape, the mediums, the minors, the crystals' specs, the serpentine, the chute's top and the east gangway: all unchanged.
  - No engine (C++) change.

## Current state

- `maps/ubd_stalactite_source/gen_stalactite.py` (stdlib Python) writes `ubd_stalactite.json` and three 16-bit PNGs, checked in.
  - `//maps:stalactite_gen_check_test` runs it with `--check` (`maps/BUILD.bazel` lines 552–562).
  - The `ubd_stalactite_ubdmap_gen` genrule bakes the JSON (lines 544–550).
  - The module docstring's "Contract" block is what `src/unbound/world/stalactite_map_test.cc` pins (one test per Contract line). "Construction" is how the map is built.
- Ramp today: `RAMP_POINTS` uniform Catmull-Rom from (-160, -412) to (-85, -85), profile linear from 275 m to 105 m at A7, built in `ramp_polyline()` and `paths()`.
  - The guard `ramp_steepest(ps) > TAN16` refuses any step steeper than 16° (`main()`).
  - The test rebuilds the same Catmull-Rom in `rampLine()` (test lines 144–189).
- West gangway: `paths()`, `west = [(-56, -425), (-380, -425)]` at 275 m; the old ramp branches off it at x = -160.
- Plateau: `plateau_r(theta) = 125 + 4 cos(2θ + 0.5) + 2.5 cos(4θ + 1.1)`; the floor is 105 m inside it (`floor_plateau_and_pool`).
  - The test pins 105 m for 30 < r ≤ 118 and 25 m of headroom for the same band (test lines 523, 734).
  - The test has its own `plateauR` (line 980).
- Chute: `chute_z` reaches 105 m at x = 130; its vertices are (289, 284, 270, 250, 150, 130, 115).
- Spur: (45, -313, 125) → (0, -135, 105) → (0, -110, 105).
- Gates: `GATES = [(-135, 12.5), (-90, 8), (0, 7.5)]`.
- Ring: `ring_stones()` places 102 stones (status/maps.md). Radius is 0.75 + 0.30 h; every joint is 0.05–0.5 m, so the ring is closed for every suit. End stones sit 1.15 m less their radius from the upright (`RING_POST_M`).
- Spawn zones: `manifest()` builds them as three rectangles; `SPAWN_RECTS` mirrors them for the sight-line guard. The test builds its lattice from each zone's AABB (`spawnPoints`, test line 579) and pins 72 points, 4633 and 5184 pairs (lines 643–660).
- Spawn selection tests membership with `pointInPlanShape` (`src/unbound/rules/spawn_select.cpp` lines 140, 186). Its `k_polygon` case is an even-odd crossing test (`src/unbound/world/plan_shape.hpp` lines 46–68), so a non-convex notched polygon is a valid zone.
- Rock features with box blocks (`kind`, `center_mm`, `half_mm`, `yaw_deg`) already exist: the gate uprights (`rounded_upright`). `image_feature` turns a block's yaw by 180°.
- Suit lower-hemisphere radii are light 0.3, medium 0.5 and heavy 0.7 m (generator Contract "Ring", pinned by the ring smoke tests).
- The `docs/status/maps.md` `ubd_stalactite` entry describes the current map. The orchestrator rewrites it when this lands.

## Design

Only the generator changes; the map test follows the new Contract (tester).

**Reference implementation.** It is the `gen_stalactite.py` part of probe round 2's patch, `/ai/unbound/generated/probe/stalactite-improve-2/probe.patch` (BASE `a0b24317cee2c1c59fb967ea5d4ebb8152e869b1`): lines 1–556, the first `diff --git` block. It was run end to end: every guard passes and the plain run exits 0. Apply it with:

```sh
git apply --include=maps/ubd_stalactite_source/gen_stalactite.py /ai/unbound/generated/probe/stalactite-improve-2/probe.patch
```

Then remove the probe-only code:
- `probe_block`, the `--probe` flag and its early return.
- The `stats` keys `fq`, `cq`, `ps` and `walked_samples`. `walked_line_misses` returns the count again.

Also delete the now-unused `RAMP_POINTS` and `TAN16`.

What follows is the behaviour that code has, in the words the docstring must carry.

### Numbers (all engineering choices made in planning; sources in brackets)

| Item | Value |
|---|---|
| West gangway centreline | y = -425 from x = -56 to -325, 275 m (was to -380) |
| Ramp start | (-325, -425), heading west, on the gangway's end |
| Ramp arc 1 | centre (-325, -365), radius 60 m, W → N, ends (-385, -365) |
| Ramp north leg | x = -385 from y = -365 to S2 |
| Ramp arc 2 | radius 150 m, centre (-235, S2.y); the 60° fillet between x = -385 and the arrival line; S2 = (-385, -308.88), ends (-310.0, -178.98) |
| Ramp arrival line | along the ray at -150° heading 30°, through A7 = 135 (cos -150°, sin -150°) = (-116.91, -67.50); end A8 = 108 (cos -150°, sin -150°) = (-93.53, -54.00) |
| Ramp profile | 275 m for the first `RAMP_FLAT_M` = 6 m of arclength, then linear to 105 m at A7, 105 m to A8 |
| Ramp length to A7 / grade | 530.40 m / atan(170 / 524.40) = 17.96° (probe) |
| Ramp guard | no vertex step steeper than 20° (was 16°) |
| Ramp heading | turns right monotonically: largest left turn 0.00000°, total -149.5° (probe) |
| Back slope | outer (left) side of the ramp, see Construction below; largest rise 34.60 m (probe) |
| Plateau | R(θ) = 0.9 (125 + 4 cos(2θ + 0.5) + 2.5 cos(4θ + 1.1)); min 109.37, max 118.35 m (probe) |
| Chute | vertices x = 289, 284, 270, 250, 137, 117, 102 at y = 0; z = 275 for x ≥ 284, 105 for x ≤ 117, linear between, so steepest atan(170 / 167) = 45.5°; bank 0 for x ≥ 270, rising to 3 m at 250, 3 m to 137, falling to 0 at 117 |
| Spur | (45, -313, 125) → (0, -123, 105) → (0, -98, 105) |
| Gates | ramp -150°, spur -90°, chute 0° (openings unchanged: 29 / 20 / 19 m) |
| Stones | radius 0.75 + 0.50 h(i, a, 91); end stones of an arc 0.75 + 0.30 h(i, a, 91); length and closed gap rules unchanged |
| Ring wave | J(σ) = 1.0 (2 N1(σ / 15, 95) − 1) S(min(σ − σ_a, σ_b − σ) / 6) m, radial, σ_a, σ_b the arc's edges |
| Walk-through gaps | per arc max(1, floor(A / 60 m)) joints; arc lengths 23.53, 77.59, 144.34 m → 1, 1, 2 per half, 8 in all; nominal width 2.0 + 1.5 h(j, a, 96) m |
| Ring result (probe) | 80 stones (per half 3, 13, 24 on the arcs chute image → ramp, ramp → spur, spur → chute); closed gaps 0.084–0.413 m; wide gaps 2.170–3.321 m; post gaps 0.123–0.333 m; least sink 0.066 m; midpoint inset R − |mid| 2.096–3.981 m |
| Wedge | rock feature, one box: centre (0, -430 m), half (3.536, 3.536) m in plan (mm 3536), yaw 45°, bottom 274 m; top = the highest ceiling sample with \|x\| + \|y + 430\| ≤ 5.5 m and y ≥ -431, rounded up to 0.1 m, + 0.5 m (313.90 m in the probe; lowest ceiling there 310.93); apex at (0, -425); fill FLOOR_FADE |
| Bastion spawn zone | polygon (-54, -428), (-7, -428), (-7, -421), (7, -421), (7, -428), (38, -428), (38, -376), (-54, -376) (mm in the JSON); its AABB is unchanged |
| West spawn strip | x from -310 to -56 (was -370), y -428 to -422 |
| Sight-line lattice | 21 + 28 + 18 = 67 team-1 spawn points (probe); bastion pairs (67 + 40 + 1) × 41 = 4428, at most 1 % = 44 visible; spawn pairs 67² = 4489, at most 25 % = 1122 visible; probe: 0.000 % and 0.000 % |
| Unchanged figures (probe) | minors 1022, mediums 144, crystals 66 (no host miss), min path clearance 25.00 m, lowest floor 25.00 m, bowl slope 54.3°, cliff back/front faces 205.90 / 183.77 m |
| Plateau headroom | at least 72.11 m for 30 < r ≤ 106 (probe measured that band; the Contract band to 109 m is covered by the 25 m plateau clearance inside R ≥ 109.37); gate ceilings at least 126.36 m over 122 m |

### Construction texts the docstring gains (verbatim intent; the coder words them in the docstring's style)

- **Ramp.** The ramp has two arcs and two straights:
  - Arc 1 runs from (-325, -425) about (-325, -365), radius 60 m, from heading west to heading north.
  - Then a straight north along x = -385.
  - Arc 2 is the radius-150 m fillet from x = -385 onto the arrival line through A7 with heading 30°.
  - Then the arrival line to A7 and on to A8.
  - All parts are sampled at steps of 1 m or less.
  - Profile: 275 m for the first 6 m, then linear in arclength to 105 m at A7, 105 m on to A8.
- **Back slope.** It applies at every south sample inside the outline, with x in [-430, -280] and y in [-430, -150].
  - The sample's nearest ramp segment foot must lie strictly between the ramp's ends, the sample must be on the left (outer) side, and it must be more than w = 12.5 m from the centreline (rd = lateral − 12.5 > 0).
  - The floor is raised to at least z_P + τ_b tan β (max(0, rd − W)), with z_P the ramp's height at the foot.
  - β(s) = 38 + 12 N1(s / 30, 101) degrees.
  - W(s, rd) = 4 V_103(s / 20, rd / 15) S(rd / 10) m.
  - τ_b(s) = clamp((50 − g) / 15, 0, 1), where g is the outline distance (`outline_gap`: the distance to the cave outline, negative outside it) of the band-edge point foot + 12.5 n_left.
  - So the wall behind the ramp rises at 38–50° where the ramp runs within 35 m of the outline and fades out where the ramp leaves the wall.
  - Because d W / d rd ≤ 4 (1.5 / 15 + 1.5 / 10) = 1, the slope never falls outward.
- **Ring.**
  - `ring_spec(a, A)` takes the largest stone count n such that the n stones' lengths, plus every joint (r_i + g_i + r_(i+1)), fit in A.
  - The joint widths are the closed gaps, except for n_wide = max(1, floor(A / 60)) walk-through joints of 2.0 + 1.5 h(j, a, 96) m.
  - Walk-through joint k sits at index min(n − 2, floor((k + 0.2 + 0.6 h(k, a, 97)) (n − 1) / n_wide)), one per stratum.
  - Stone points are the ring curve's points at σ, moved radially by J(σ). End stones still start and end at the posts' E points, where J is 0.
- **Wedge.** It follows the cliffs in the feature order, so the order is: crystals, then south ring stones, gates, cliffs, the wedge, then their images in the same order.

### Contract lines that change (the docstring states each; the tester pins them)

- Extent, layers, closure, flags, overhang boxes, ceiling, giant, pool, level III, crystals, cliffs: unchanged.
- **Gangway floor 275 m** along: west y = -425 from x = -56 to **-325**; east as today; and images.
- **Features, in order:** the 66 crystals, the south ring stones (arcs as today), the south gates (ramp, spur, chute), the south cliffs (west, east), **the south wedge**, then images in the same order; each rock and cliff feature's seed is its index.
- **Plateau (level II):** floor 105 m ± 0.05 m at every sample with 30 m < r ≤ **109 m**.
- **Plateau headroom:** at least 25 m for 30 m < r ≤ **109 m**.
- **Ring:**
  - Stones are lying capsules with horizontal axes at 105.7 m.
  - Radius 0.75 to **1.25 m**; an arc's first and last stone 0.75 to 1.05 m.
  - Axis midpoints within **[R(θ) − 4.5, R(θ) − 1.5] m** of the centre, with R the new plateau radius.
  - On an arc, consecutive stones are either **closed, 0.05 to 0.55 m** apart in plan (axis distance less both radii, narrower than the lightest suit's 0.6 m), or **walk-through, 1.8 to 3.7 m** apart (wider than the heavy suit's 1.4 m).
  - Exactly **8** walk-through joints over the whole ring, 4 per half, at least one on every arc.
  - The stone count is even.
  - Every stone's underside is 0.05 to **0.55 m** under the plateau and its top 1.45 to **1.95 m** over it.
  - End stones lie 0.05 to 0.4 m in plan from their gate upright's footprint (unchanged).
  - The ring is closed on foot for every suit except at the gates and the walk-through joints.
- **Gates:** as today, at θ **-150** (ramp), -90 (spur), 0 (chute) and images.
- **Wedge:**
  - Two rock features of one box block each.
  - South: centre (0, -430 000 mm), plan half extents 3536 × 3536 mm, yaw 45°, bottom at 274 m, so its plan apex lies at (0, -425 m) ± 0.01 m and points at the team-1 flag.
  - Its top is above the ceiling at every grid sample inside its footprint.
  - North: the point image (yaw -135°).
  - No spawn zone contains a point within 2 m of either wedge footprint.
- **Ways:**
  - Ramp as in Construction.
  - Chute (289, 0) → (102, 0), floor 105 m for x ≤ 117.
  - Spur (45, -313) → (0, -123) → (0, -98).
  - Serpentine unchanged.
  - Walkability, 25 m ceiling and "level I to plateau" as today.
  - The chute is still the steepest way.
- **Back slope:** for every y in [-360, -315] (the ramp's north leg):
  - The floor along x from -397.5 to -429 never falls by more than 0.01 m from one 1 m step to the next.
  - The floor at x = -420 is 14 to 27 m above the floor at x = -385 (rise ≥ tan 38° × (22.5 − 4) = 14.45 and ≤ tan 50° × 22.5 = 26.8 m).
- **Sight lines:** unchanged rules over the new spawn zones: 4428 bastion pairs, at most 1 % visible; 4489 spawn pairs, at most 25 % visible.
- **Spawn zones:** three per team, z span [270, 285] m, every zone inside its own half; the bastion zone is the notched polygon above.
- **Guards:** the docstring's guard list says "a ramp step steeper than 20 degrees" and lists the ring guard's new figures:
  - closed gaps in [0.05, 0.55] m;
  - wide gaps in [1.8, 3.7] m.
- **Summary line:** unchanged format.

### Public API sketch

No C++ API changes. The contract surface is the generator's docstring (above) and its outputs. The generator's functions are internal to the script.

### Blast radius

- No header changes.
- `//maps:ubd_stalactite_ubdmap` has 6 dependent targets (`bazel query 'rdeps(//..., //maps:ubd_stalactite_ubdmap)'` prints 7 lines including itself):
  - `//src/unbound/world:stalactite_map_test` and `:overview_terrain_test`;
  - `//src/unbound/render:cutaway_smoke_test`, `:cutaway_test` and `:terrain_shipped_faces_test`;
  - and `//:smoke`.
- The other dependents read map-independent properties (cutaway layer 0, flag-stand supports, overview high ground brighter than the pool, no doubled faces). None depends on the ramp, ring or plateau radius.
- Changed files:
  - Coder: `gen_stalactite.py`, `ubd_stalactite.json`, `ubd_stalactite_layer0.png`, `ubd_stalactite_layer1.png`. Layer 2 is unchanged in the probe.
  - Tester: `src/unbound/world/stalactite_map_test.cc`.
- Two modules (maps, world test).
- About 30 to 50 coder turns.

### Derived data

- The four checked-in generator outputs are regenerated by running the generator; `--check` must then exit 0.
- The baked `maps/ubd_stalactite.ubdmap` is a genrule output (rebuilt by Bazel). Playtesters copy it with `cp -f bazel-bin/maps/*.ubdmap maps/`.
- Not affected: no snapshot version, no kernel hash, no hold tables or layouts.
- `docs/status/maps.md` (ubd_stalactite entry): stone count 102 → 80, plateau, ramp, gates, wedge. The orchestrator updates it on landing.
- Stills under `generated/sv/stalactite-gates-floor/` (P-MAP-119) are outdated; nothing reads them.
- Relation tests and their probe margins:
  - ramp walked-line clearance 25 m (min path 25.00);
  - plateau headroom ≥ 25 m (72.11);
  - gate ceiling ≥ 5 m (126.36);
  - ring post gaps 0.05–0.4 (0.123–0.333);
  - closed gaps ≤ 0.55 (0.413);
  - wide gaps ≥ 1.8 (2.170).

## Acceptance criteria

1. `bazel test //maps:stalactite_gen_check_test` passes. `python3 maps/ubd_stalactite_source/gen_stalactite.py` prints a summary line with `ring_stones 80`, `mediums 144` and `crystals 66`.
2. The generator source contains no `probe_block`, no `--probe` handling, no `RAMP_POINTS` and no `TAN16`, and its ramp guard bound is 20°.
3. The module docstring's Contract and Construction state every changed line listed in "Contract lines that change" and "Construction texts", with the numbers of the table.
4. Every test of `//src/unbound/world:stalactite_map_test` passes against the new Contract, including the smoke tests below.
5. `tools/run_tests.sh` is green; the four other dependent tests pass unchanged.
6. The two wedge features and the notched spawn polygons are in `ubd_stalactite.json`. The south wedge's box has `yaw_deg` 45, `half_mm` [3536, 3536, …] and `center_mm` [0, -430000, …].
7. Every criterion holds for both halves (each is the other's point image) and for all three suits where a walk is involved.

## Test contract

The tester rewrites `src/unbound/world/stalactite_map_test.cc` from the new docstring Contract. The test's own `rampLine()`, `chuteLine()`, `serpentineLine()` and `plateauR` follow the Construction texts. Concretely:

- **Changed pins:**
  - Gangway west line ends at x = -325.
  - Plateau floor and headroom bands go to r ≤ 109.
  - Ring radius 0.75–1.25 (end stones ≤ 1.05).
  - Midpoint band [R − 4.5, R − 1.5].
  - Consecutive-gap test: each non-gated pair is either in [0.05, 0.55] (closed) or in [1.8, 3.7] (walk-through), and exactly 8 pairs are walk-through. Bounds sit one unit inside and outside, i.e. 0.049/0.551 and 1.799/3.701 as the file does today.
  - Gate angles -150 / -90 / 0 and images.
  - Feature order includes the wedge.
  - Sight-line pair counts 4428 / 4489 and spawn lattice size 67 from the zones' AABBs.
  - Chute line (289, 0) → (102, 0); serpentine line ends (0, -123) → (0, -98).
- **New pins:**
  - Wedge: two rock features of one `k_box`, centres (0, ∓430 m), the plan apex at (0, ∓425 m) ± 0.01 m, bottom 274 m, top above the ceiling at every grid sample inside the footprint. Each is the other's point image, which the existing image test already covers.
  - No spawn zone of either team contains a point within 2 m of a wedge footprint. Sample each zone's AABB at 0.5 m and test `pointInPlanShape`.
  - Back slope: the north-leg rule above (non-decreasing within 0.01 m; 14 to 27 m rise at x = -420 over x = -385). Check it for y in [-360, -315] at 1 m steps, and for the image at (-x, -y).
  - Ramp heading: along the test's `rampLine()` the signed heading change between consecutive 1 m steps is never a left turn of more than 0.01°.
- **Smoke (course_dims `runScripted` via the file's `walkOutward`; start radius 100 m stays inside every stone, whose least radial extent is R − 4.5 − 1.25 ≥ 103.6 m):**
  - Every suit walks out through the ramp gate at -150° (farthest radius ≥ plateauR + 2 m). Probe: 148.15 m against R 110.34.
  - Every suit walks out through every walk-through joint. Aim at the angle of the midpoint of the two nearest axis ends; farthest ≥ plateauR + 2 m. Probe: all 8 joints and all three suits THROUGH, least farthest 141.58 m against R 110.94.
  - The "held by the ring" smokes (mid-arc, at a stone joint, at an end-stone notch) aim at closed joints picked from the map: a non-gated consecutive pair with gap < 1 m, its facing-ends midpoint angle; farthest < plateauR − 1.5 m. They no longer use fixed angles, since a fixed angle may now hit a walk-through joint. Probe: the closed joint at -163.18° held all suits (farthest 108.77–109.43 against R 112.72).
  - The existing spawn smoke and chute walk-up smoke unchanged (spawn smoke passed in the probe).
- **Do not test:**
  - stone counts per arc or the total beyond "even, ≥ 60";
  - exact wave values;
  - β or W values;
  - the wedge top height beyond "above the ceiling";
  - lip τ;
  - minors/mediums counts.

## Playtest steps

P-MAP-121 Stalactite ramp, wedge and ring.
- Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.ubdmap maps/`, `./play --host`, `/force map ubd_stalactite`, CTF, `bots 0`, 3D, 1280x720; light suit, then heavy.
- (a) Ramp. From your bastion, ski west along the back gangway into the ramp and down to the plateau.
  - Correct: one continuous right-hand curve with no reverse bend and no gangway stub left beside it. The wall behind the ramp rises raggedly at a skiable angle, so you can ski up into it and back down. Bowls lie inside the curve.
  - Wrong: a bump or step where the gangway meets the ramp, or a sheer wall behind the ramp.
  - Over-corrected: the back slope so gentle and wide that it reads as a second ramp.
- (b) Wedge. Ski east and then west along the back wall behind your bastion, hugging the wall, at full speed.
  - Correct: the 5 m wedge behind the flag deflects you diagonally toward the flag.
  - Wrong: you stop dead, snag on an edge, or pass it unnoticed.
  - Also say whether it reads as part of the cave wall (tone, top hidden in the ceiling).
- (c) Ring. Walk around the plateau rim.
  - Correct: a recognisable stone circle with uneven stones, a slight wave, and a few gaps you can walk through: 2 on each half between the gates, 1 between ramp and chute image, 1 between ramp and spur, 2 between spur and chute.
  - Wrong: still a perfect ring, or so broken that it no longer reads as a circle.
  - Judge whether the smaller plateau feels cramped in one-flag fights.

## Sequencing

1. Generator.
   - Apply the generator part of the probe patch (Design, "Reference implementation").
   - Remove the probe-only code, `RAMP_POINTS` and `TAN16`.
   - Rewrite the module docstring's Contract, Construction and guard list per Design.
   - Run `python3 maps/ubd_stalactite_source/gen_stalactite.py` (about 40 s) to write the four outputs.
   - Check that `python3 maps/ubd_stalactite_source/gen_stalactite.py --check` exits 0, then `bazel build //maps:all`.
   - One commit: generator and outputs together, so the gen check stays green.
   - The tester's update of `stalactite_map_test.cc` follows. Until it lands, `stalactite_map_test` fails on the old pins, so the coder's commit is not merged alone (the orchestrator merges coder and tester together).
2. The orchestrator updates `docs/status/maps.md` and copies P-MAP-121 into PLAYTEST.md.

This plan is disjoint from every other plan's files except PLAN-stalactite-small, which starts after this one lands.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No C++ API; the docstring Contract is the surface.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: `generated/probe/stalactite-improve-1/` (BASE 3b8b08c, guard failures fixed in round 2) and `generated/probe/stalactite-improve-2/` (BASE a0b2431; sanity reproduced round 1; all guards pass; suit walks measured). Derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (map data only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
