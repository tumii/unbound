# PLAN-stalactite-cave-shape: ubd_stalactite ceiling, sight lines and ski-able bowls

Status: ready
Pair: normal
Backlog source: docs/backlog/map-improvements-stalactite-pt1.md (items 1, 2 and 3 of 6; items 4 to 6 are the follow-up plan, see "Out of scope / follow-ups")
Concept sources: none. No guidance CSV row describes this map. The movement rows "on ground: only ski" and "on ground: direction + ski" (guidance/unbound - movement.csv) are why the bowls must be ski-able. No deviation or under-playtest file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today `ubd_stalactite`'s ceiling is a smooth dome, 310 m at the wall and 370 m in the middle, under an even field of small stalactites. Sight lines run from base to base: 13.6 % of enemy-base sight lines reach a bastion, 26 of 113 enemy base points see the flag, and 22 % of spawn-zone pairs see each other (probe stalactite-los-2, baseline). This plan lowers the ceiling toward the middle and adds the skatepark-style noise, scaled up. Ways run through vaults lifted 25 m over them, and a tier of medium stalactites up to cluster size varies the ceiling. Together these close the cross-map sight lines. The level-III floor becomes concave, ski-able bowls with sharp ridge tops.

Draft, quoted:
> * the ceiling is too uniform/flat, use a ceiling noise similar to skatepark's lower deck with double the amplitude and half the frequency (i.e., the same overall view just scaled up)
> * the stalactites on the ceiling are also to uniform, use stalactites of different size. A main target is that there is practically no line of sight between the two bases, esp. to the flag plateau. Achieve this from a combination of a lowered ceiling (in addition to the added noise, it is bulging down towards the middle of the map) and the stalactites (up to the size of the side clusters)
> * the lowest plain ridges should form real bowls. they can have sharp tops, but the bowls shall be ski-able

Developer decisions taken during planning:
- The draft is split. This plan is the cave: ceiling, stalactites, sight lines and bowls. The edges come second.
- Sight lines are measured as defined under "Sight-line metric". At most 1 % of the bastion pairs may be visible. Spawn zone to spawn zone is less strict: at most 25 %.
- The ceiling vaults over the ways.
- Noise fades out at the flags and under the giant, so the flag-gap and giant contract lines stay as they are.
- Bulge depth 60 m, widened toward the side walls (probe variant C).
- The medium stalactite tier is kept.

## Scope

- In:
  1. Ceiling noise: skatepark `ceiling_m` (maps/ubd_skatepark_source/gen_skatepark.py:226) at twice the amplitude and half the frequency, faded out near the base flags and under the giant.
  2. A ceiling base that bulges 60 m down toward the middle in place of today's dome, widened along x. Wherever a sample needs clearance, the ceiling lifts into a vault: a 60° cone dilation of floor + clearance.
  3. A medium stalactite tier (radius 8 to 24 m) between the clusters and the minors. Minors and mediums keep 4 m clear of every bigger footprint.
  4. A sight-line guard in the generator (bastion <= 1 %, spawn <= 25 %), printed in the summary line.
  5. Level-III bowls as concave paraboloids per Worley cell, with a slope guard.
  6. The giant's crystals move to heights relative to its new length. Every other crystal rule is unchanged.
  7. The docstring Contract and Construction rewritten to match. Outputs regenerated.
- Out:
  - Draft items 4 to 6 (rugged gangway outlines, classic-style slopes and cliffs below the gangways, the plateau rock ring with henge gates). They are the follow-up plan.
  - The minimap gangway shade (ISSUE 26-11-29-08). This plan neither touches nor closes it.
  - Any change to paths, the plateau, the pool, the serpentine, the bastion, the overhang boxes, spawn zones, objectives, layer count or the roof.
  - Any C++ library code. No engine change is needed.

## Current state

- Generator: `maps/ubd_stalactite_source/gen_stalactite.py` (955 lines, stdlib).
  - `floor_pre()` (l. 535) builds the floor and the way mask (samples within w + 2 m of a path centreline) for the computed half, then mirrors.
  - `floor_bowls()` (l. 421) builds the bowls: `25 + 40 (1 - S((d2 - d1)/30)) + r` with value noise r up to 3.5 m.
  - `ceiling()` (l. 628) uses `c_base(x, y) = 310 + 60 S(1 - rho/375)` (l. 175) less the deepest stalactite. Every stalactite length goes through `clamp_length()` (l. 609), measured against `c_base` and `clearance()` (l. 559): 5 m over the pool, 25 m over the way mask, bastion, serpentine and plateau, 15 m elsewhere.
  - Stalactites: `GIANT = (0, 0, 95, 1.6, 262)`; `arms()` (6), `clusters()` (5, r 14 to 24, L 320 before clamping), and `minors(big)` (22 m cells, r 2.5 to 6, L 5 to 22, skipped within R_big + R + 4 m of a big axis).
  - `crystal_specs()` (l. 717) gives the giant's three crystals fixed heights 300, 230 and 165 m. Arm and cluster crystals use `c_base(x, y) - length` for the tip.
  - `build()` (l. 889) applies the guards: layer order, 16-bit range, ramp <= 16° and crystal hosts. It prints `stalactite: minors N, crystals 66, min_clearance_path_m X` and writes the json and three PNGs. `stats["minors"] = 2 * len(stal[3])`.
- Bazel:
  - `//maps:stalactite_gen_check_test` (maps/BUILD.bazel:548) runs the generator with `--check` over `glob(["ubd_stalactite_source/ubd_stalactite*"])`.
  - `//maps:ubd_stalactite_ubdmap_gen` bakes the `.ubdmap`.
  - `src/unbound/world/stalactite_map_test.cc` pins the Contract block, with helpers `layerAt`, `floorAt`, `ceilingAt`, `structureRock` and `rockAt`.
- STATUS: `docs/status/maps.md` line 13 describes the map, including the "corner clusters ... and about 1270 minors" sentence this plan changes.
- PLAYTEST: P-MAP-110 covers the map. Its "Flag ... visible from the plateau as the base's landmark" may no longer hold after this plan; the new step judges it.
- The probes (generated/probe/stalactite-los-2/, BASE `01212dfe55a050c8f69a691b56d85cfe34bc13dd`) reproduced today's generator byte for byte. Their sanity lines: layer0 and layer1 PNGs identical, giant tip 108.00, pool 102.00, flag gap 30.45, no ray drops, no closure or order failure, path clearance 25.00. Their `floor_pre` takes 30 to 38 s.

## Design

Everything happens in `gen_stalactite.py`. The coder regenerates `ubd_stalactite.json`, `ubd_stalactite_layer0.png` and `ubd_stalactite_layer1.png`; layer2, the roof, does not change. No module edge, header, BUILD dependency, wire or snapshot is touched.

The reference implementation is `maps/ubd_stalactite_source/probe_los.py` in `generated/probe/stalactite-los-2/probe.patch`, variant C (`D 60, k 0.8, mediums 1`). Ported into the generator, the formulas below must reproduce its numbers (see Acceptance). The plan quotes the formulas; the patch is there to compare against.

### Bowls (replaces `floor_bowls`)

For a sample (x, y) take the existing seeds (`bowl_seeds()`, unchanged) and their 5x5 candidate lists. With d1 and d2 the distances to the nearest and second-nearest seed, and s = (d1 + d2)/2:

```
f = 1 + 0.15 (NB(x/40, y/40) + NB(-x/40, -y/40) - 1)     # NB = Noise(1, 21), point-symmetric factor in [0.85, 1.15]
z = 25 + BOWL_C * f * d1^2 / s,   BOWL_C = tan(50 deg) / 2
```

- The bowl bottom is 25 m at each seed.
- The ridge between two seeds sits at 25 + BOWL_C f s, which is continuous with a crease (sharp top).
- The slope near the rim is about 2 BOWL_C f = tan 50° x f.
- f is never negative and varies slowly, so the floor rises monotonically from each seed to its rim.
- The old value noise (`n1a`/`n1b` at 23 m and 9 m) is gone.

New generator guard, the bowl guard. Check every second sample (stride 2 m) inside the outline whose final pre-outline floor equals the bowl value (no path, plateau or block raised it) and whose d2 - d1 > 4 m (not on a crease):
- The bowl field's slope (central differences over ±0.5 m) is at most 60°.
- One metre toward the nearest seed, the bowl field is never more than 0.05 m higher (no counter-slope).
- On failure the generator exits 1 without writing: `stalactite: refusing to write: bowl guard failed (max slope S deg, counter-slope samples C)`.

Probe result: lowest floor inside the outline 25.00 m; non-crease slope max 54.3°, p99 50.9°, median 38.9°; counter-slope 0 over 26 702 samples.

### Ceiling base `cb` (replaces `c_base`)

```
noise(x, y)  = 6 cos(2 pi x / 130) cos(2 pi y / 110) + 3 cos(2 pi x / 42) cos(2 pi y / 50)
weight(x, y) = S((d_flag - 25) / 30) * S((hypot(x, y) - 95) / 30),  d_flag = distance to the nearer of (0, +-356)
shape(x, y)  = 310 - 60 S((340 - rho_e) / (340 - 150)) + weight * noise,  rho_e = hypot(0.8 x, y)
req(x, y)    = floor_pre(x, y) + clearance(x, y)  inside the cave outline, else -inf
vault        = max over samples s of req(s) - tan(60 deg) * chamfer distance(x, s)
cb           = max(shape, vault)
```

- `noise` is skatepark's `ceiling_m` without its 42.5 m mean, at twice the amplitude (3 -> 6, 1.5 -> 3) and twice the wavelength (65/55 -> 130/110, 21/25 -> 42/50). Every term is even in x and in y, so the noise is point-symmetric.
- `vault` is a two-pass 8-neighbour chamfer dilation (steps 1 m and sqrt 2 m, slope tan 60°), as `cone_dilate` in the probe: forward pass top-left to bottom-right, backward pass the reverse, over the full 901 x 901 grid.
- Compute `cb` over the full grid, then `mirror(cb)` so the result is exactly point-symmetric.
- Consequences, from the numbers:
  - shape is 310 m wherever rho_e >= 340, so the ceiling above each flag (0, ±356) is 310 m: weight 0 and no stalactite within 20 m, so the flag gap is 30.00 m.
  - Within r <= 150 m, rho_e <= 150, so shape <= 250 + 9 = 259 m. The vault there is at most about 155 m: chute floor <= 130 m at x <= 150 m, plus 25 m.
  - Today's dome reached 370 m in the middle.
  - cb >= floor + clearance holds everywhere inside the outline by construction.

### Stalactites

- Lengths: every `clamp_length` uses `cb` (as a grid) where it used `c_base`. That is the probe's `clamp_grid`: room = cb - floor_pre - clearance, cap = room / (1 - (d/R)^(1/p)) over the footprint.
- Giant: (0, 0, 95, 1.6, L_g) with L_g = cb(0, 0) - 108, so the tip stays at 108 m. With cb(0, 0) = 250, L_g = 142. The giant is not clamped. Its rays rise monotonically because cb is flat (250 m) for r <= 150 m: weight is 0 inside r = 95 m and the vault stays below shape.
- Arms and clusters: unchanged tuples, clamped against `cb`.
- Mediums, new. Run over cells i in 0..14 and j in 0..7, in that order, with salts 21 to 24 of the existing hash `h`:
  - x = -450 + 60 i + (0.15 + 0.7 h(i, j, 21)) 60
  - y = -450 + 60 j + (0.15 + 0.7 h(i, j, 22)) 60
  - R = 8 + 16 h(i, j, 23)^1.5
  - p = 1.3

  A cell is skipped when any of these holds:
  - y > -(R + 2);
  - not `inside_outline(x, y, 415 - R, 35 - R)`;
  - within 30 + R of either flag;
  - within R_other + R + 4 m of any already-placed axis. The placed axes are the giant, the arms, the clusters, their images and every earlier medium with its image.

  Otherwise the length is (0.45 + 0.55 h(i, j, 24)) x room at the rounded axis sample, clamped against `cb`. Its axis and image join the placed list. Probe: 59 south mediums (118 in all), radii 8.0 to 23.6 m.
- Minors: `minors(big)` unchanged, with `big` now also holding every medium and its image. Probe: 830 minors in all (today about 1270).
- `ceiling()` returns `(ceil, (giant, arm_l, clu_l, med_l, min_l))`. The summary's `minors` uses `stal[4]` and the new `mediums` uses `2 * len(stal[3])`.

### Crystals

- The giant's three flank crystals go to z = 108 + {0.733, 0.469, 0.218} L_g, in today's order (azimuths -30, -90 and -150°). These are today's fractions: (300 - 108)/262, (230 - 108)/262 and (165 - 108)/262.
- Arm and cluster tips use `cb(x, y) - length` (the grid at the rounded axis) in place of `c_base`.
- Every other crystal rule, count and colour stays.
- The existing crystal guard (host within 60 m) still applies. If it fails, the cause is a crystal height above the new ceiling base, and the fix is the height rule above. The guard is not relaxed.

### Sight-line metric (generator guard; also the Contract the tester pins)

- Ground g(x, y) is the quantised floor layer at (x, y) by the two-triangle rule (`surface_at`). Inside the box rectangles |x| <= 31, 352 <= |y| <= 370 it is raised to at least 280 m.
- A segment a -> b is clear when none of its points t = k/n, k = 1..n-1, n = floor(|b - a| in m), is blocked. A point (x, y, z) is blocked when:
  - z >= ceiling(x, y), or
  - z <= floor(x, y) (layer 0, without the box), or
  - 268 <= z <= 280 and (x, y) lies in a box rectangle.
- Lattice of a rectangle [x0, x1] x [y0, y1]: nx = max(1, floor((x1 - x0)/12)), points x0 + (i + 0.5)(x1 - x0)/nx, and the same in y.
- Team-1 spawn points are the lattices of the three zones: 26 + 28 + 18 = 72. The zones are [-370, -56] x [-428, -422], [-54, 38] x [-428, -376] and [152, 370] x [-428, -422].
- Team-1 bastion points are the lattice of [-56, 40] x [-430, -365]: 8 x 5 = 40. Flag point: (0, -356).
- Team-2 points are the images (-x, -y).
- Observer eye: g + 2 m.
- Target body of a team-2 point: g + 1 m and g + 2 m. Target flag: (0, 356) at 280.5, 281.5 and 283 m.
- A pair is visible when the segment from the observer's eye to any one of the target's points is clear.
- Bastion metric: observers are team-1 spawn, bastion and flag points (113); targets are team-2 bastion points and the team-2 flag (41). That is 4 633 pairs; the guard requires visible <= 1.0 %.
- Spawn metric: team-1 spawn observers x team-2 spawn targets, 72 x 72 = 5 184 pairs; the guard requires visible <= 25.0 %.
- Point symmetry makes the team-2 direction identical, so only team 1 -> team 2 is computed.
- Guard failure: exit 1 without writing, `stalactite: refusing to write: sight-line guard failed (bastion A %, spawn B %)`.
- Probe, variant C: bastion 0 / 4 633 (0.00 %), spawn 0 / 5 184 (0.00 %), 0 of 113 observers see the enemy flag. Today: 13.58 %, 22.13 % and 26 / 113.

### Summary line

`stalactite: minors N, mediums M, crystals 66, min_clearance_path_m X, los_bastion_pct A, los_spawn_pct B, bowl_slope_max_deg S`, with two decimals for X, A and B and one for S.

### Headroom (probe variant C, informational)

- Over the plateau ring 30 m < r <= 118 m: min 43.2 m, median 135.8 m (today 129.4 and 241.2).
- Over the bowls (floor < 70 m, outside the way mask): min 38.6 m, median 237.2 m (today 121.8 and 277.9).
- The ceiling inside the outline ranges from 80.1 to 318.4 m.
- 13.7 % of the cave plan has less than 60 m of headroom (today 11.0 %).

### Public API sketch

There is no C++ API. The contract the tester pins is the generator's docstring Contract block. These are its new and changed lines, verbatim:

```
- Ceiling: every grid sample within 150 m of (0, 0) is lower than the ceiling above each base flag
  (the ceiling bulges down toward the middle); the ceiling above each flag is 29.5 to 31 m above it.
- Plateau headroom: at every grid sample with 30 m < r <= 118 m the ceiling is at least 25 m above
  the floor.
- Sight lines (terrain only: floor, ceiling and the overhang boxes taken as the rectangles |x| <= 31 m,
  352 m <= |y| <= 370 m, z in [268, 280] m). Ground g = the floor by the two-triangle rule, at least
  280 m inside a box rectangle. A segment a -> b is clear when none of its points k/n, k = 1..n-1,
  n = floor(|b - a| in m), has z >= ceiling, z <= floor, or lies inside a box. Lattice of a rectangle:
  nx = max(1, floor(width / 12 m)) columns at x0 + (i + 0.5) width / nx, the same in y. Team-1 spawn
  points: the lattices of its three spawn zones (72); bastion points: the lattice of
  [-56, 40] x [-430, -365] m (40); flag point (0, -356 m); team 2's are the images. Eye: g + 2 m;
  a target point's body: g + 1 m and g + 2 m; the flag: 280.5, 281.5 and 283 m. A pair is visible
  when the eye sees any one of the target's points. Of the 4633 pairs (team-1 spawn, bastion and
  flag points) x (team-2 bastion points and flag) at most 1 % are visible; of the 5184 pairs
  (team-1 spawn points) x (team-2 spawn points) at most 25 % are visible.
- Level III: the lowest floor sample inside the outline lies in [25, 28.5] m (unchanged line).
```

The Construction block is rewritten to the formulas in the Design sections above: bowls, ceiling base, vault, stalactite tiers, giant length and crystal heights, and both guards. The "Ceiling:" paragraph drops `C_base(rho) = 310 + 60 S(1 - rho / 375)` and the sentence "rises monotonically out to its radius" keeps its reason (cb is flat there). The guard list gains the bowl and sight-line guards, and the summary-line text changes to the new format.

### Blast radius

- No C++ header changes.
- `rdeps(//..., //maps:ubd_stalactite_ubdmap)` = 7 targets: `//:smoke`, the filegroup, `//src/unbound/render:cutaway_smoke_test`, `:cutaway_test`, `:terrain_shipped_faces_test`, `//src/unbound/world:overview_terrain_test` and `:stalactite_map_test`.
- `rdeps(//..., //maps:ubd_stalactite.ubdmap)` = 44 targets, mostly the binaries and map-list consumers that only carry the file.
- Changed files: the generator, the json, 2 PNGs, and stalactite_map_test.cc (the tester's). Modules: maps and the world test.
- Expected size: 60 to 90 coder turns. One generator run is about 1 minute: floor about 35 s, ceiling and dilation a few seconds, sight lines about 5 s.

### Derived data

- Regenerated in this plan: `ubd_stalactite.json` (crystal positions) and `ubd_stalactite_layer0.png` / `layer1.png`. Layer2 is byte-identical. The baked `.ubdmap` is rebuilt by its genrule; local `./play` copies need `cp -f bazel-bin/maps/*.ubdmap maps/`.
- Unaffected: the snapshot version, the kernel hash, hold tables and wire. The map's structure count is unchanged: 2 boxes plus 66 x 4 crystal capsules.
- Relation tests whose margins move, from the probe (variant C):
  - flag gap 30.00 m (band 29.5 to 31; today 30.45);
  - giant tip 108.00 m, 0 ray drops;
  - walked-line ceiling clearance min 25.00 m (>= 25);
  - closure min >= 2 m: 0 failures;
  - lowest level-III floor 25.00 m (band 25 to 28.5);
  - `overview_terrain_test` high-ground cells: floor unchanged at 270 m and above, so it still holds;
  - the cutaway smoke's hidden features stay > 0 (the giant, arm and cluster crystals hang from the ceiling).

## Acceptance criteria

- `python3 maps/ubd_stalactite_source/gen_stalactite.py` prints `stalactite: minors 830, mediums 118, crystals 66, min_clearance_path_m 25.00, los_bastion_pct 0.00, los_spawn_pct 0.00, bowl_slope_max_deg 54.3`. These are the probe's variant-C figures. The last code commit's message quotes this line.
- `bazel test //maps:stalactite_gen_check_test //src/unbound/world:stalactite_map_test //src/unbound/render:cutaway_smoke_test //src/unbound/render:cutaway_test //src/unbound/world:overview_terrain_test //src/unbound/render:terrain_shipped_faces_test` passes.
- The generator refuses to write (exit 1) when the bowl guard or the sight-line guard fails. Readable in the diff: both guards sit in `main()` beside the existing ones.
- The docstring Contract carries the four lines from the API sketch verbatim, and its Construction block names no `c_base` and no 370 m.
- `ubd_stalactite_layer2.png` is unchanged in the diff.
- The ceiling noise term equals skatepark's `ceiling_m` oscillation with amplitudes 6 and 3 and wavelengths 130/110 and 42/50 m. Readable in the generator's noise function.

## Test contract

The tester extends `src/unbound/world/stalactite_map_test.cc` from the docstring Contract only, against the baked map.
- Bulge: the highest ceiling sample with r <= 150 m is lower than `ceilingAt(0, ±356)`. Use whole-metre samples; there is no float bound because the margin is about 50 m.
- Plateau headroom: at every grid sample with 30 m < r <= 118 m, ceiling - floor >= 25 m - one quantisation step (`k_quant`).
- Sight lines: implement the metric exactly as the Contract line states, with `layerAt` for floor and ceiling and the box rectangles as written (not `structureRock`).
  - Assert the pair totals are 4 633 and 5 184. A different total means the lattice is wrong, not the map.
  - Assert visible <= 1 % (at most 46 of 4 633) and visible <= 25 % (at most 1 296 of 5 184).
  - Compute team 1 -> team 2 and team 2 -> team 1. Both must hold; they are equal by symmetry.
- Unchanged tests stay as they are: flag gap, giant tip and monotonic rays, lowest floor, walked lines, closure, crystals and both smokes. They now check the new geometry.
- Smoke: the existing spawn-standing smoke and the chute-walk smoke (`course_dims::runScripted`) go through the entry points the game uses. The chute is the way whose ceiling the vault now carries, so the walk exercises it end to end.
- Do not test:
  - the bulge depth (60 m), noise amplitudes or wavelengths, BOWL_C or the 50° rim angle;
  - medium or minor counts, medium radii;
  - headroom medians or minima beyond the 25 m plateau line;
  - exact visible counts (the probe's 0 is not a contract; the bounds are).
- Bowl slopes are a generator guard, not a C++ test: the seeds are generator internals.

## Playtest steps

P-MAP-111 Stalactite cave shape. Setup: `bazel build //maps:all && cp -f bazel-bin/maps/*.ubdmap maps/`, `./play --host`, `/force map ubd_stalactite`, CTF, `bots 0`, 3D, 1280x720 then 1920x1080, light suit then heavy.
- (a) Sight lines. Stand on your flag box and look north, then walk all three of your spawn strips and look at the enemy base. Correct: no part of the enemy bastion or flag is visible; at most glimpses between spawn strips, through gaps in the stalactites. Wrong: a clear view of the enemy flag from anywhere in your base. Over-corrected: from your own flag you cannot see the cave at all; the ceiling closes in within 30 m.
- (b) Ceiling. From the plateau and from a bowl, look up. Correct: the ceiling sags toward the middle, rippled at a scale of about 40 to 130 m, with stalactites of clearly different sizes (needles, medium cones up to cluster size, the giant). Wrong: an even field of equal stalactites, or a visibly flat ceiling. Judge: vaults over the ramp, chute and spur read as cave passages, not as stamped-out grooves.
- (c) Flight room. Jet from the plateau edge across to the far plateau edge and over a bowl. Correct: there is room to fly over the bowls and around the medium stalactites. Wrong: a medium stalactite blocks a way's mouth, or you hit the ceiling on a normal jet arc over the plateau (about 136 m of headroom in the middle, at least 43 m anywhere over it).
- (d) Bowls. Ski down into a level-III bowl from its rim and up the other side without jetting. Correct: a smooth concave run, steepest at the rim, sharp ridge tops between bowls. Wrong: a flat bottom, a bump or dip on the way down, or a wall too steep to ski up into the next bowl.
- (e) Judge the base's landmark: P-MAP-110 says the flag is visible from the plateau. Is it still, and does it matter now?

## Sequencing

Each step leaves a green tree: the generator rerun, outputs committed, and `//maps:stalactite_gen_check_test` plus `//src/unbound/world:stalactite_map_test` passing.
1. Bowls: replace `floor_bowls` with the paraboloid rule, add the bowl guard, update the docstring's bowl construction, regenerate. The existing tests hold: the lowest floor is 25.00, and ways, plateau and closure are unchanged because the ceiling still clears the floor by today's margins.
2. Ceiling base: add `noise`, `weight`, `shape`, the chamfer `vault` and `cb`. Switch `clamp_length` and the crystal tips to `cb`. Set the giant length to `cb(0, 0) - 108` and the giant crystal heights to the fractions. Update the Construction block and regenerate. Contract lines still hold: the flag gap becomes 30.00.
3. Medium tier: add `mediums`, extend `minors`' exclusion list, change `ceiling()`'s return and the summary counts, regenerate.
4. Sight-line guard and summary line: add the metric and the guard, write the new Contract lines and summary format into the docstring, regenerate. The guard only reads the grids, so the outputs are byte-identical to step 3's. The printed line must match Acceptance.

The steps are sequential (one file). They can run in parallel with any plan that touches neither `maps/ubd_stalactite_source/` nor `stalactite_map_test.cc`.

## Out of scope / follow-ups

- Next plan (`PLAN-stalactite-edges`, to be planned from the same backlog file, items 4 to 6):
  - rugged gangway outlines: band width varying along the path, centrelines and the 275 m walked lines kept;
  - classic-style steep slopes below the gangways with cliff features;
  - the plateau's ring of lying rocks with henge gates at the six entries.
  It runs after this plan. The sight-line guard then re-checks automatically, since the floor near the gangways changes.
- ISSUE 26-11-29-08 (minimap gangways) stays open.
- Noticed, not in scope: the bowls at 48 overview cells may alias differently. Watch the minimap in P-MAP-111 (b); no issue until seen.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. There is no C++ API; the Contract lines are given verbatim.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: generated/probe/stalactite-los-2/, BASE 01212dfe, all 5 sanity lines passed. Derived data is listed.
- [x] Playtest and issue IDs are free or exist (P-MAP-111 free; ISSUE 26-11-29-08 exists). There are no scene shots, and no coder step says "with tests".
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; there are no shared-header edits; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold; no sim code is touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
