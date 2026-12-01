# PLAN-backside-leftovers-paths: the medium's arm hangs straight back; tube-switch clip residuals measured, bounded and recorded

Status: ready
Pair: normal (one row value, one new measure, Doxygen records; every rule below is asserted by numbers)
Backlog source: docs/backlog/final-backside-redesign.md, "handover animations should not be blocked or clip"; umbrella docs/plans/PLAN-backside-leftovers.md, L3.
Concept sources: none (presentation; no sim, wire or map change).
Closes: ISSUE 26-11-28-01 (light and medium arm-slot guns against the switch paths), 26-11-17-12 (guns on switch paths), 26-11-26-02 (disc S sight block into disc M), and item (a) of 26-11-17-02 (barrels through the forearm).
Order: after PLAN-backside-leftovers-slivers (that plan removes item (b) of 26-11-17-02 and retitles the link line in `tools/scene_viewer/scenes/tubes_a_switch.sh`, which this plan deletes). Disjoint from L1's plans.

## Goal

The switching tube gun runs up to 88 mm into the medium's hanging arm-slot gun. Several guns pass through each other or the right arm on switch paths, recorded by the art critic before the pivot rework. This plan follows the developer's decisions (umbrella, "Decided with the developer (L2, L3)").
- **Medium:** its arm takes the heavy's straight-back hang, which clears every arm gun.
- **Light:** keeps its hang. Its 10 mm impaler residual is asserted.
- **Measure:** a new measure covers the drawn gun parts over a single switch. Every single-switch residual is bounded in time and asserted.
- **Overlap and interrupted switches:** their clips are recorded with depth and duration.

## Scope

- In:
  - `unbound/modelling/suit/suit_geometry.hpp`: the medium row's `arm_hang.segment2_back` 180 → 90 degrees, and its two doc sentences;
  - `src/unbound/animation/tube_layout.hpp/.cpp`: `measureTubeArmGun`'s recorded figures and promise for the light and the medium;
  - new `SwitchPartClearance` and `measureSwitchParts`: the least distance between any two drawn guns' parts over one single switch, how long it stays negative, and the recorded figures, overlap and interrupted cases included;
  - Doxygen of `armHangViolations` (`arm_layout.hpp`) and `stowFitDepthMm` (`thruster_layout_check.hpp`);
  - removing the closed issues' code links.
- Out:
  - The light's hang: 90/90 puts the railgun's top 185 mm above the helmet (probe -1 below). The decision rule keeps 90/180.
  - New switch-path geometry or key changes (`k_tube_rows`, `tubeSwitchKeys`). Every single-switch residual is a moving clip of at most 16 ms, so the residual rule accepts it and the developer's "fix (b) and (c) with geometry" is not triggered: (b) and (c) as recorded no longer occur on single switches (see Measured).
  - A rule that delays a second switch: not decided, not wanted.
  - `measureTubePaths`, `measureTubeRightArm` and `measureTubeClearance`: unchanged.
  - ISSUE 26-10-19-02 stays with `docs/backlog/clear-arm-ready-paths.md`; its figures do not depend on the hang.

## Current state

- **Hang rows.** `ArmHang {segment1_back, segment2_back, rear_drop}` (`suit_geometry.hpp:45`) has one row per suit: light 90/180/280 mm (line ~403), medium 90/180/730 (~482), heavy 90/90/730 (~561). The rows are documented at lines 124-128 (`ArmGeometry`) and 712-716 (`k_suit_geometries`). `UtilityArmGeometryTest.LightAndMediumHangStraightBackThenDownAndTheHeavyStraightBack` (`suit_geometry_test.cc:1378`) pins them. The hang is presentation only: no file under `unbound/game`, `unbound/physics`, `unbound/kinematics`, `src/unbound/physics` or `src/unbound/game` reads it (grep). Target `//unbound/modelling:suit`.
- **`measureTubeArmGun`** (`tube_layout.hpp:182-220`):
  - Doxygen records light small 13.0, impalers -10.0; medium small 18.0, impalers -5.0; medium medium -79.0, impalers -88.4. Heavy is promised (asserted), light and medium are measured. It carries `\todo ISSUE 26-11-28-01`.
  - Tests: `TubeArmGunTest.OnTheHeavyEveryTubeGunClearsEveryHangingArmGunButTheRecordedImpalers` and `...LightAndMediumFiguresAreFiniteWithinTheSwitchAndLogged` (`tube_layout_test.cc:515-557`).
- **`armHangViolations`** (`arm_layout.hpp:413-414`): "On the heavy's row the list is empty (asserted in arm_layout_test); the light's and medium's entries are measured and logged". `ArmLayoutPromiseTest.TheHeavysHangHasNoViolationAtAnyPitch` (`arm_layout_test.cc:449`).
- **No part-level measure.** The tube measures box each gun as its folded envelope (`weaponFoldedHalfExtents`) and never measure drawn parts against each other. A part outside the envelope (the disc launcher S's sight block, ISSUE 26-11-26-02) is unseen, and `stowFitDepthMm` (`thruster_layout_check.hpp:105-118`, `\todo ISSUE 26-11-26-02`) measures stow solids.
- **The pieces a part-level measure needs exist:**
  - `weaponBoxPoses(state, aim, now, motion, presentation)` (`weapon_motion.hpp:847`): every slot's drawn box, arm slot excluded;
  - `tubeSwitchPoses` (`tube_switch.hpp:345`): which slots are on a tube path;
  - `weaponPartPoses(envelope, type, spin, fold, break, carrier)` (`weapon_motion.hpp:133`) and `weaponOpenFraction(state, presentation, now, slot)` (`:439`): the drawn parts;
  - `foldPresentation(prev, before, after, sample, now)` (`unbound/kinematics/presentation_fold.hpp:50`): the presentation a switch leaves;
  - `boxBoxMm` (`tube_layout.cpp:269`, file-local): signed box distance on surface grids.
  - `animation -> kinematics` is allowed (`scripts/dependency_rules.txt:764`).
- **Code links:**
  - `ISSUE 26-11-17-12` in `tube_switch.cpp:488` (a `//` comment line);
  - `ISSUE 26-11-26-02` in `thruster_layout_check.hpp:116-117`;
  - `ISSUE 26-11-28-01` in `tube_layout.hpp:217`;
  - `ISSUE 26-11-17-02` in `tools/scene_viewer/scenes/tubes_a_switch.sh:2`.
- **Issue texts:**
  - ISSUE 26-11-17-12 lists (a)-(d) with heavy scenes.
  - ISSUE 26-11-17-02 (a) is "chaingun barrels through the right forearm and elbow on the stow and draw legs (medium and heavy, front_left, about 860 to 880)". Those frames are from `generated/sv/interrupted-tube-switch/` (switch at 800, interrupted at 860).

## Measured

Probe `generated/probe/backside-leftovers-paths-1/` (BASE e51d346), the hang. All six sanity figures (round A, the recorded Doxygen values) are reproduced to 0.0 mm. Round B is light and medium at 90/90:

| `measureTubeArmGun`, least over tube guns (mm) | 90/180 | 90/90 |
|---|---|---|
| light small, arm guns but impalers | 13.0 (chaingun S, in 15.0) | 215.7 |
| light small, impaler S / imploder S | -10.0 (chaingun S, out 135.0) | 200.3 |
| medium small, arm guns but impalers | 18.0 (chaingun S, in 15.0) | 218.0 (chaingun S, in 18.5) |
| medium small, impaler S / imploder S | -5.0 (out 135.0) | 215.6 (chaingun S, in 11.5) |
| medium medium, arm guns but impalers | -79.0 (chaingun M, in 15.25) | 121.0 (chaingun M, in 15.25) |
| medium medium, impaler S / imploder S | -88.4 (chaingun M, in 13.5) | 98.0 (chaingun M, in 15.25) |

- `armHangViolations` lines:
  - at 90/180: light 8 (`arm_gun`, pitch -89), medium 16 (8 `arm_gun`, 8 `arm_stow`, pitch -89);
  - at 90/90: 0 on every suit.
- The idle tilt test passes in both rounds.
- Ready-path counts, logged and not asserted (`RowsReadyViolationsAreLogged`), medium 123 → 98:
  - `arm_stow` 32 → 0;
  - `arm_gun` 32 → 15;
  - `uneven` 16 → 32;
  - `unreached` 24 → 32;
  - the draw starts fully stretched: reach 400 mm against the soft limit 380, as on the heavy (`k_rail_arm_soft_reach_band`: the claws may come off the rail by at most 7.4 mm in a draw's first samples).
- Hanging-gun tops at pitch 0 against the helmet top:
  - medium at 90/90: highest 1765 (impaler S) against 2000; every gun's rear face between 623 and 759 mm behind the feet;
  - light at 90/90: the railgun 1985 against 1800, which fails the rule, so the light keeps 90/180 (railgun top 1785).
- Full `bazel test //...` with both suits at 90/90: 897 of 899 pass.
  - `UtilityArmGeometryTest...` (the row pin) fails.
  - `ArmReadyViolationsTest.AViaFarInFrontLeavesTheReachWhereTheRowDoesNot` fails. It uses the light's row, which stays 90/180 here, so it holds.
  - The manual tests that depend on `//unbound/modelling:suit` passed. Exceptions: `mount_mesh_test` and `suit_mesh_quality_test` timed out at 300 s under 16 parallel actions, and `collision_performance_test` missed its timing budget under load. None reads the hang.

Probe `generated/probe/backside-leftovers-paths-2/` (BASE e51d346), the clips. These are real scene runs through `scene_runner` (stepWorld, presentation folded as `scene_viewer` folds it), evaluated every 1 ms. Each drawn part is taken as its oriented box, cylinders as their boxes, and nothing is inflated. Sanity: `measureTubeRightArm` medium medium impaler M forearm 28.0 (in 57.5) and `measureTubePaths` heavy medium chaingun M `stowed_gun_mm` 8.0 (in 15.25) are both reproduced; the box distance of two boxes 10 mm apart is 10.0. (Its "box against itself = -10" line was a wrong expectation: a surface-grid distance reads 0 there.) Loadouts:
- light `sword,S,pistol,none,none,railgun`;
- medium `sword,S,M,pistol,none,railgun`;
- heavy `sword,S,M,pistol,mortar,railgun`.

Every small gun S and every medium-category gun M was run, and every switch below is single (it starts after the previous one ended):

| suit, switch | least part clearance (mm) | ms below 0 |
|---|---|---|
| light, melee → S | -13.8 (impaler S / imploder S vs the resting pistol, 55 ms in) | 6 |
| light, S → melee | 20.1 | 0 |
| medium, melee → S | -19.9 (disc launcher S or shuriken launcher S vs the stowed disc launcher M or shuriken launcher M, 6 ms in) | at most 16 |
| medium, S → M | -12.5 (impaler M / imploder M vs the resting pistol, 60 ms in) | at most 2 |
| medium, M → S | 3.4 | 0 |
| heavy, melee → S | 10.0 | 0 |
| heavy, S → M | 4.0 | 0 |
| heavy, M → S | -0.3 (chaingun M vs the hanging mortar, 125 ms in) | 1 |
| all at rest | light 135.3, medium 5.5 (disc launcher S vs disc launcher M), heavy 20.8 | 0 |

- The right arm against every gun on a tube path, single switches: at least 48.0 mm (light impaler S). The forearm item (a) of 26-11-17-02 does not occur on a single switch.
- Overlapping and interrupted switches, recorded, not bounded:
  - ISSUE 26-11-17-12 scene A (heavy, `switch:1@0,switch:2@1000,switch:4@1020,switch:3@1040`): chaingun S into impaler M by 66.0 mm at 1020, below 0 for 30 ms;
  - scene C (`switch:2@0,switch:3@1000,switch:5@1020,switch:4@1040`): impaler M into the pistol by 41.2 mm at 1025, 14 ms;
  - interrupted "back" (`switch:0@0,switch:1@300,switch:2@800,switch:1@860`, `generated/sv/interrupted-tube-switch/shots.sh`): the disc launcher M on the right tube into the right upper arm by 55.7 mm (medium, 8 ms) and 23.4 mm (heavy, 4 ms) at 860;
  - every other interrupted scene is clear.

## Design

Modules: `modelling` (one row value and two doc sentences), `animation` (one new measure, Doxygen). New dependency edge: `//src/unbound/animation:tube_layout` → `//unbound/kinematics:presentation_fold` (`animation -> kinematics` is allowed).

1. `suit_geometry.hpp`, medium row: `.arm_hang = {.segment1_back = 90 * deg, .segment2_back = 90 * deg, .rear_drop = 730 * mm}`. Doc at lines 124-128 and 712-716 becomes: "`hang` is straight back, then straight down (90 and 180 degrees) on the light; on the medium and the heavy both segments point straight back (90 and 90 degrees), which takes the hanging guns off the tube stows and the tube switch paths (developer decision). On the light 90/90 would lift the railgun's top above the helmet, so the light keeps 90/180 and its impaler residual (`measureTubeArmGun`)."
2. `measureTubeArmGun` Doxygen: replace the light and medium figures with:
   - light small 13.0 (chaingun S, in 15.0), `k_impaler_s`, `k_imploder_s` -10.0 (chaingun S, out 135.0);
   - medium small 218.0 (chaingun S, in 18.5);
   - medium medium 98.0 (impaler S, chaingun M, in 15.25).
   Promise: "Promised on the medium and the heavy (asserted): `gun_mm >= 0` on both slots for every arm gun except `k_impaler_s` and `k_imploder_s` on the heavy's medium slot, a recorded deviation of at most 15 mm. On the light (asserted): `gun_mm >= 0` for every arm gun except `k_impaler_s` and `k_imploder_s`, a recorded deviation of at most 10 mm." Delete the `\todo ISSUE 26-11-28-01` line.
3. `armHangViolations` Doxygen: "On the medium's and the heavy's rows the list is empty (asserted in arm_layout_test); the light's entries are measured and logged."
4. `measureSwitchParts` (API below) in `tube_layout.hpp/.cpp`. In `tube_layout.cpp` it reuses `surfacePoints`/`boxBoxMm`; no new file. BUILD: add `//unbound/kinematics:presentation_fold` to `:tube_layout`'s deps. The figures in its Doxygen are the function's own output on the test matrix, which the test logs. The probe's figures above are the expected values. A difference of more than 2 mm or 2 ms from them is reported in the coder's hand-off, not silently recorded.
5. `stowFitDepthMm` Doxygen: replace the `\todo ISSUE 26-11-26-02` lines with "It measures the stow solids, not the drawn parts; the drawn parts at rest are `measureSwitchParts`' (`tube_layout.hpp`)."
6. Links: delete the `// ISSUE 26-11-17-12 ...` line in `tube_switch.cpp:488` and line 2 of `tools/scene_viewer/scenes/tubes_a_switch.sh` (`# ISSUE 26-11-17-02 ...`).

### Public API sketch

`src/unbound/animation/tube_layout.hpp`:

```cpp
/// \brief The least clearance between the drawn parts of two guns over one switch, and how long
///   it is negative.
/// \detail `least_mm` (mm, negative: the parts interpenetrate by that much); `least_ms` (ms
///   after the switch stamp) of the first sample reaching it; `first`, `second` the weapons of
///   that pair, the lower slot first; `below_zero_ms` the number of 1 ms samples whose least is
///   below 0. With no pair measured: `+inf`, 0, `k_none`, `k_none`, 0.
struct SwitchPartClearance {
    double least_mm;
    double least_ms;
    weapon::WeaponType first;
    weapon::WeaponType second;
    int below_zero_ms;
};

/// \brief The drawn guns of `state`'s loadout against each other over a single switch from
///   `from` to `to` (no switch in progress when it starts).
/// \pre `state.spawn.suit_type` valid; `from != to`; `from` and `to` are `k_melee` or a numbered
///   slot (`k_weapon_1..4`) holding a weapon; `sample_mm > 0`. Anything else is undefined.
/// \detail With `t0 = tickFromNanos(2'000'000'000)`: `S0` is `state` with current slot `k_melee`
///   and no switch stamp; `S1` is `S0` with current `from` and `switched_at = t0 - 1 s`; `S2` is
///   `S1` with current `to` and `switched_at = t0`; `P1 = foldPresentation({}, S0, S1, nullptr,
///   t0 - 1 s)`, `P2 = foldPresentation(P1, S1, S2, nullptr, t0)` (kinematics/
///   presentation_fold.hpp), so the switch to `from` has ended and no slot path is recorded. At
///   every whole millisecond `k = 0 .. D` (`D` the longer of `slotPathDuration(suit, weapons,
///   to, k_draw)` and, when `from` is a numbered slot, `slotPathDuration(suit, weapons, from,
///   k_stow)`, in whole ms rounded up), `now = t0 + k ms`, `aim` the `WeaponAim` of frame
///   `{0, 1, 0}` and target `{}`, zero motion: every numbered slot's box of
///   `weaponBoxPoses(S2, aim, now, {}, P2)` (the melee and arm slots are not measured) gives its
///   parts `weaponPartPoses(box, weapon, 0, 1 - weaponOpenFraction(S2, P2, now, slot), 0,
///   carrierClass(suit, weapons, slot))`; a pair of slots counts at `now` when at least one of
///   the two is on a tube path (a slot of `tubeSwitchPoses(S2, aim, now, {}, P2)`'s `incoming`,
///   `outgoing`, `outgoing_other` or `returning`); its distance is the least, over every part of
///   one and every part of the other, of the signed distance between the two parts' oriented
///   boxes (`WeaponPartPose::pose`; a cylinder as its box) over both boxes' surface points on a
///   `sample_mm` grid; no inflation. A sample's least is the least over its counted pairs.
///   Pure, deterministic.
///   Measured on the shipped rows at `sample_mm` 5 (loadouts light `{sword, S, pistol}`, medium
///   `{sword, S, M, pistol}`, heavy `{sword, S, M, pistol, mortar}`, every S of
///   `tubeSlotGuns(suit, k_small)` and every medium-category M of `tubeSlotGuns(suit,
///   k_medium)`), least with pair, ms and ms below 0, per suit and switch kind (melee to S, S
///   to melee on the light, S to M, M to S): <the function's own figures from the test log>.
///   At rest (all stowed; measured by probe, not by this function): light 135.3, medium 5.5
///   (disc launcher S vs disc launcher M), heavy 20.8.
///   Promised (asserted): `below_zero_ms <= 50` for every switch of that matrix.
///   Not measured here, recorded: overlapping or interrupted switches clip longer, e.g. on the
///   heavy a small gun into the medium gun by 66 mm for 30 ms (switches at 1000, 1020, 1040 ms),
///   and the medium gun on the right tube into the right upper arm by 56 mm (medium) and 23 mm
///   (heavy) for up to 8 ms when a switch back interrupts a draw 60 ms in.
[[nodiscard]] SwitchPartClearance measureSwitchParts(PlayerState const& state, InventorySlot from,
                                                     InventorySlot to, double sample_mm);
```

The placeholder `<the function's own figures from the test log>` is the only text the coder writes in this Doxygen: one line per suit and switch kind, each with the least, the pair, the ms and the ms below 0 that the matrix test logs. The at-rest line is the probe's figures as written (this function always measures a switch, never a rest state), and the test does not measure rest.

### Blast radius

| changed file | target | rdeps |
|---|---|---|
| `unbound/modelling/suit/suit_geometry.hpp` (one value, doc) | `//unbound/modelling:suit` | 649 |
| `unbound/modelling/suit/suit_geometry_test.cc` | `:suit_geometry_test` | 1 |
| `src/unbound/animation/tube_layout.hpp/.cpp` | `//src/unbound/animation:tube_layout` | 19 |
| `src/unbound/animation/arm_layout.hpp` (doc) | `:arm_layout` | 93 |
| `src/unbound/animation/thruster_layout_check.hpp` (doc) | `:thruster_layout_check` | 75 |
| `src/unbound/animation/tube_switch.cpp` (one comment line) | `:tube_switch` | (cpp only) |
| `tools/scene_viewer/scenes/tubes_a_switch.sh` | none | 0 |

`//unbound/modelling:suit` is included by most of the tree (649 of 1,731 targets). Step 1 changes it alone: one value, two doc paragraphs and the test pin, API-stable. About 10 files, two modules plus a script, about 60 coder turns.

### Derived data

- `measureTubeArmGun` Doxygen figures: in scope (Design 2).
- The ready model's logged counts (medium 123 → 98): logged, nothing pins them.
- `measureTubePaths`, `measureTubeRightArm`, `measureTubeClearance`, ISSUE 26-10-19-02's list: unaffected (the arm slot is never part of them).
- Hold tables, the arm layout search base, kernel hash, snapshot version, maps, STATUS's version block: unchanged (presentation only).
- Relation tests the new medium value must satisfy, with margins at 90/90:
  - `armHangViolations` medium: 0 entries at every pitch;
  - `idleTiltViolations`: empty;
  - `measureTubeArmGun` medium: least 98.0;
  - medium gun tops: at least 235 mm below the helmet top (1765 against 2000);
  - `armHolds` steps: 90 is a multiple of 5 in [0, 180].

## Acceptance criteria

1. `suitGeometry(k_medium).arm.hang == ArmHang{90 * deg, 90 * deg, 730 * mm}`; the light row is `{90, 180, 280}` and the heavy row unchanged (`suit_geometry.hpp`). The row pin test asserts light 90/180, medium and heavy 90/90.
2. `armHangViolations(suitArmLayout(k_medium), k_medium)` is empty, asserted in `arm_layout_test` next to the heavy's.
3. `measureTubeArmGun`, asserted in `tube_layout_test`:
   - the medium on both slots: every tube gun of `tubeSlotGuns` against every gun of `armGunSet(k_medium, +1)` gives `gun_mm >= 0`;
   - the light's small slot: `gun_mm >= 0` for every arm gun but `k_impaler_s` and `k_imploder_s`, which are `>= -10.5`.
4. `measureSwitchParts` exists as sketched, with a matrix test asserting `below_zero_ms <= 50` for every switch of the Doxygen's matrix. Its Doxygen carries the function's own figures, filled in for the placeholder.
5. `grep -rn 'ISSUE 26-11-28-01\|ISSUE 26-11-17-12\|ISSUE 26-11-26-02\|ISSUE 26-11-17-02' src unbound tools` is empty.
6. `bazel build //...`, `tools/run_tests.sh` and the four merge gates of CLAUDE.md pass; `scripts/dependency-graph.sh --check` passes with the new `tube_layout -> presentation_fold` edge.

## Test contract

- **Row pin** (`suit_geometry_test`): light 90/180, medium and heavy 90/90; `segment1_back` 90 on all.
- **`armHangViolations`**: empty for the medium and the heavy at every pitch. The light's entries stay logged, not asserted.
- **`measureTubeArmGun`**:
  - the medium on both slots and the light: the floors of criterion 3 (impaler floors with 0.5 mm slack);
  - every result finite with `gun_ms` in `[0, switch duration]`;
  - the heavy test unchanged.
- **`measureSwitchParts`**:
  - Classes:
    - a melee-to-gun draw (light, medium, heavy);
    - a gun-to-melee stow (light);
    - small-to-medium and medium-to-small switches (medium, heavy);
    - a loadout with a single tube gun and nothing else, where a draw has no pair (`+inf`, 0, `k_none`, `k_none`, 0);
    - a loadout whose other guns are far from every path, which gives a finite positive least.
  - Relations:
    - `least_ms` in `[0, D]`;
    - `below_zero_ms` in `[0, D + 1]`;
    - `below_zero_ms == 0` whenever `least_mm >= 0`;
    - `first`/`second` both non-`k_none` exactly when `least_mm` is finite;
    - deterministic (two calls equal);
    - a smaller `sample_mm` never raises `least_mm` by more than the coarser grid's step (use 5 and 2.5 on one case).
  - Promise: `below_zero_ms <= 50` over the matrix of the Doxygen.
  - Do not assert the logged least values (they are records, not contract).
- **Smoke**: the matrix test itself (it runs the shipped rows through `weaponBoxPoses` and `tubeSwitchPoses`, the renderers' entry points). It is expected to take about a minute; put it in `tube_layout_test` (size large) or a new `switch_parts_test` (size large) with the same deps.
- **Do not test**: the row values beyond the pin, tuning constants, the probe's figures.

## Playtest steps

P-ARM-81 Medium weapon arm held straight back.
- **Scene viewer:** run `tools/scene_viewer/scenes/rig_a_idle_medium.sh` and `arm_layout_a_hang.sh` (medium back, side and front at 1400), then `tubes_a_switch.sh` (medium, body and mesh, 300 to 950).
- **In game:** `./play`, medium with `sword,chaingun_s,disc_launcher_m,pistol,none,railgun`, third person from behind and the side. Switch 1, 2, 1 at full speed and in a replay at 25 %, then draw the railgun (arm slot) and back.
- **Correct:**
  - at rest the railgun stands muzzle up at the end of a level two-segment arm reaching straight back from the pack top, its top below the helmet;
  - every tube gun leaves and enters its stow clear of the hanging gun;
  - the railgun's draw lifts off the straight arm in one smooth motion.
- **Wrong:** a switching gun through the hanging gun; the elbow flipping sides in the first 50 ms of a draw; a visible gap between claws and gun at the draw start (allowed: at most 7 mm).
- **Over-corrected:** the hanging gun standing off the arm's end, or its top above the helmet.
- **Known and accepted:** drawing a disc launcher S or shuriken launcher S, its sight block passes the stowed disc launcher M by up to 2 cm for about 16 ms.

## Sequencing

1. `suit_geometry.hpp`: the medium row's `segment2_back` and the two doc paragraphs; `suit_geometry_test.cc`'s pin. One commit, alone (649 rdeps). Builds and tests green: probe -1's full run with both suits changed failed only the pin and a light-only test that this plan leaves untouched.
2. `measureTubeArmGun` Doxygen and `armHangViolations` Doxygen (Design 2, 3); delete the `26-11-28-01` link.
3. `measureSwitchParts`: declaration, definition, BUILD dep. Then the Doxygen figures: the coder runs the matrix once through a throwaway program that is not committed, fills the placeholder and lists the figures in the hand-off. The tester's matrix test logs the same figures, and the reviewer compares them.
4. `stowFitDepthMm` Doxygen; the link deletions of Design 6.
5. Orchestrator, with the merge:
   - delete `docs/issues/low-26-11-28-01-*`, `low-26-11-17-12-*` and `low-26-11-26-02-*`, and `nit-26-11-17-02-*` (its (b) went with the slivers plan, its (a) here);
   - `docs/status/animation.md` line 10: "(`arm_hang` 90/90, light 90/180)", "the medium's and heavy's hangs have no violation at any pitch";
   - P-ARM-21 (`docs/PLAYTEST.md:501`): "the hanging gun straight down behind the back on the light, at the end of a level arm on the medium and the heavy";
   - P-ARM-58 "Known": "the two guns overlap by up to 66 mm for about 30 ms just after the third switch (recorded in `measureSwitchParts`)";
   - add P-ARM-81.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes -1 and -2, BASE e51d346); criteria recomputed from the tables (medium floors from 98.0 and 121.0; light floors from 13.0 and -10.0).
- [x] Current state cited from `suit_geometry.hpp`, `suit_geometry_test.cc`, `tube_layout.hpp/.cpp`, `tube_layout_test.cc`, `arm_layout.hpp`, `arm_layout_test.cc`, `weapon_motion.hpp`, `tube_switch.hpp/.cpp`, `presentation_fold.hpp`, `thruster_layout_check.hpp`, `dependency_rules.txt`.
- [x] Premises probed with passed sanity lines (S3's self line was a wrong expectation of the probe, explained above).
- [x] P-ARM-81 free (PLAYTEST's last P-ARM is 80, plans' 78); issue IDs exist; no scene times introduced except existing scripts.
- [x] New edge `animation -> kinematics` allowed.
- [x] Blast radius filled in; the 649-rdep header is step 1 alone.
- [x] No simulation change (the hang is not read by sim code).
- [x] Every In line has a criterion.
- [x] Open questions empty.
