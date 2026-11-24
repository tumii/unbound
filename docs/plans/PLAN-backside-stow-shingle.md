# PLAN-backside-stow-shingle: flat launchers stow as a 13° shingle, small and medium stows never overlap

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md (series step 1 of 8): "Assumptions: light and medium stow do not overlap on any armor anymore, if they do, adapt accordingly (...) I guess the widest weapon configuration would use two spinfusors (...)"; "if the stows are too restricting, a last effort is to rotate the disc launchers slightly around their forward axis (they are flat and broad), so they have less height when stowed."
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,in pairs of two, orthogonal to spine. from bottom to top growing in size. the upper pairs work as weapon slots. when weapon is inactive they hold it on the armors back (...)". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On the medium suit the stowed small disc launcher reaches 61 mm into the stowed medium disc launcher: the two stow slots overlap, and the medium slot cannot move up because it already hangs right under the utility arm's root. Every flat launcher (disc and shuriken launchers, every size) now stows tilted 13° about its barrel, lower edge swung back from the pack (a shingle): the small gun's top tucks in front of the medium gun's lower edge, so the stows of every suit keep at least `k_stow_gap` apart with no change to the stow floor, the mains or any weapon. The tilt also shows more of the back in third person (developer's intent). The later backside plans (deep ridge, tube roots, thruster roots) build on this non-overlapping stack.

## Scope

- In:
  - The stow rule (`detail::tubeStowKeyWith`, so `tubeStowKey`, `tubeStowKeyAt`, `tubeSwitchKeys`' `stow`, `armLayoutStows`) tilts every flat launcher by `k_flat_stow_tilt` in both slots of every suit and places the tilted box by its extreme corners.
  - The non-overlap becomes a rule: `stowFitDepthMm == 0` asserted on every suit; `stowFitDeferred` and ISSUE 26-10-10-01 go away.
  - The existing assertions that pin the flat stow are rewritten to the tilted contract (listed under Sequencing).
- Out:
  - Moving the stow floor, the mains, the medium slot or the utility-arm root (developer decision: the shingle replaces the 66 mm drop).
  - Any weapon geometry change (developer decision: no disc-launcher wall change; the wall would buy 12 of the 66 mm).
  - The tube roots' heights (the draft's "roots vertically centred for the widest guns" is `PLAN-backside-tube-roots`). `tubeArmFor` keeps following each gun's stowed centre.
  - The ridge reaching the stows (`PLAN-backside-ridge`).

## Current state

- `unbound/modelling/suit/tube_arms.hpp` `detail::tubeStowKeyWith(suit, slot, weapon, stow_right, stow_floor_up)`: with `h = weaponFoldedHalfExtents(weapon)` (stowed, `h.right` is the vertical half height, `h.up` the depth, `h.forward` the half length), the key is `forward (-1000, 0, 0)`, `up (0, 1000, 0)`, anchor `(stow_right + h.forward, L.backpack_rear - k_stow_gap - h.up, z)`, `z = stow_floor_up + k_stow_gap + h.right` (small) or `min(L.backpack_top - k_stow_gap, arm.root.up - arm.segment_radius - k_stow_arm_root_gap) - h.right` (medium). The `k_tube_rows` Doxygen says "Small and medium stows of one suit may overlap each other (accepted; no tool measures their depth)".
- `src/unbound/animation/thruster_layout_check.hpp`: `stowFitDepthMm(suit)` (0 exactly when every small stow solid lies below or beside every medium one, separating-axis test, touching disjoint); `stowFitDeferred(suit)` true for the medium only, `\todo ISSUE 26-10-10-01`; used by `thruster_layout_check_test.cc:117-119` and `tests/render_sim/thruster_orbs_step_world_test.cc:409-420` (`TheStowFitHoldsUnlessDeferred`, logs `[measured]` on the medium).
- `src/unbound/animation/tube_switch.hpp` `tubeCurves` Doxygen: "stowed (both attached) the medium slots' `bend_rad == pi` (1e-6) and the small slots' `bend_rad` in [0.99 pi, pi]".
- `isDiscLikeProjectile(kind)` (`unbound/modelling/weapon/round_size.hpp`, in `:weapon`): true for `k_disc` only, which the disc and shuriken launchers fire.
- Measured today (`generated/probe/backside-1/`, BASE a5ea6cb), stowed vertical extents: medium small slot top 1346 (disc_launcher_s, half height 105), medium slot bottom 1285 (disc_launcher_m, 135): overlap 61 mm; heavy clear by 19 mm; the light has no medium slot. The medium slot's top is 1555 = arm root 1615 − 35 − 25, below the pack top bound 1565.

## Design

- Module: `//unbound/modelling:tube_arms` only (plus the test-model check in `//src/unbound/animation:thruster_layout_check`). No new dependency edge: `:tube_arms` already depends on `:weapon`, which owns `round_size.hpp`.
- Numbers:
  - `k_flat_stow_tilt` = 13° (developer decision from the shingle numbers: gain `2w + 5 − 45 / tan θ` mm for a medium launcher of half width `w` over a 40 mm-thick small one; 12° leaves the medium's disc pair short, 13° clears it). As integer per-mille components: cos 974, sin 225 (`974² + 225² = 999301`, unit within 1/1000).
  - Rounding: the tilted half extents round up to whole mm (`(a + 999) / 1000`), so the extreme corners keep their bounds and lie within 1 mm of them.
- Rule (both slots, every suit, every weapon): with `h = weaponFoldedHalfExtents(weapon)`, `(c, s) = (974, 225)` when `isFlatStow(weapon)`, else `(1000, 0)`:
  - `stowHalfHeight = ceil((h.right c + h.up s) / 1000)` mm, `stowHalfDepth = ceil((h.right s + h.up c) / 1000)` mm (untilted: exactly `h.right`, `h.up`);
  - key `forward (-1000, 0, 0)`, `up (0, c, -s)` (the pack-side face turns to face forward and down, so its lower edge stands back), anchor `(stow_right + h.forward, L.backpack_rear - k_stow_gap - stowHalfDepth, z)`, `z = stow_floor_up + k_stow_gap + stowHalfHeight` (small) or `medium_top - stowHalfHeight` (medium), `medium_top` as today.
  - So the box's most forward corner lies `k_stow_gap` (within 1 mm further) behind the pack's rear plane, a small box's lowest corner `k_stow_gap` (within 1 mm higher) above the floor, a medium box's highest corner at `medium_top` (within 1 mm lower); every untilted key is bit-identical to today's.
- Measured with this rule (`generated/probe/backside-2/`, Run B, BASE 8cbe13b; least distance between any small and any medium stow solid, trigger boxes included, 2 mm surface sampling): medium 5.5 mm (disc_launcher_s / disc_launcher_m), heavy 24.8 mm (same pair); `stowFitDepthMm` 0 on all three suits; a tilted box reaches up to 151 mm behind its own pack-side corner, 156 mm behind the pack's rear plane (medium disc_launcher_m: plane −169, pack side −174.1, rear −324.8; flat it reached 45 mm). Variant A (medium slot only) measured 6.2 / 26.9 mm; B was chosen by the rule fixed before the run (B passes 5 mm on every suit and fails no test A does not).
- `tubeArmFor` unchanged: it reads the key's `anchor.up` (the stowed centre), which the rule still sets.
- `stowFitDeferred` is deleted; `stowFitDepthMm`'s Doxygen keeps its contract.
- No threads, config keys, bindings, wire or map format touched; the kernel hash is unchanged (both probe runs: `kernel_identity_test` passed).

### Public API sketch

```cpp
// unbound/modelling/suit/tube_arms.hpp

/// \brief The stow tilt of a flat launcher, as the per-mille cosine and sine of 13 degrees
///   (974, 225): turned about its barrel so the face against the pack faces forward and down and
///   its lower edge stands back from the pack (a shingle the gun below tucks under).
inline constexpr std::int16_t k_flat_stow_tilt_cos = 974;
inline constexpr std::int16_t k_flat_stow_tilt_sin = 225;

/// \brief Whether `weapon` stows tilted: true exactly when it fires `k_disc`
///   (`isDiscLikeProjectile(weapon::describe(weapon).projectile)`: the disc and shuriken
///   launchers, every size), false for every other type including `k_none`. The same in both
///   slots of every suit. Pure.
[[nodiscard]] constexpr bool isFlatStow(weapon::WeaponType weapon);

/// \brief The stowed box's vertical half extent (mm): `h.right` for an untilted weapon, and for a
///   flat one `ceil((h.right * 974 + h.up * 225) / 1000)` with `h = weaponFoldedHalfExtents(weapon)`,
///   the height of its corners above and below its centre, rounded up to whole mm. Pure.
[[nodiscard]] constexpr MilliMeterI32 stowHalfHeight(weapon::WeaponType weapon);

/// \brief The stowed box's half extent along the body's `forward` (mm): `h.up` untilted, else
///   `ceil((h.right * 225 + h.up * 974) / 1000)`. Pure.
[[nodiscard]] constexpr MilliMeterI32 stowHalfDepth(weapon::WeaponType weapon);

/// \brief The stow key of `weapon` in `suit`'s `slot`: lying across the pack, barrel left
///   (`forward (-1000, 0, 0)`); `up (0, 1000, 0)` (grip back, top face against the pack) for an
///   untilted weapon, `up (0, k_flat_stow_tilt_cos, -k_flat_stow_tilt_sin)` when
///   `isFlatStow(weapon)`.
/// \detail `tubeStowKeyAt(suit, slot, weapon, suitGeometry(suit).stow_floor_up)`. With `L =
///   bodyLandmarks(suitGeometry(suit).body_proportions)`, `G = suitGeometry(suit)`: envelope centre
///   `(row stow_right, L.backpack_rear - k_stow_gap - stowHalfDepth(weapon), z)` with `z =
///   G.stow_floor_up + k_stow_gap + stowHalfHeight(weapon)` for `k_small` and `min(L.backpack_top -
///   k_stow_gap, G.arm.root.up - G.arm.segment_radius - k_stow_arm_root_gap) -
///   stowHalfHeight(weapon)` for `k_medium`; `anchor` (the rear attach, the right end) is that
///   centre plus `(h.forward, 0, 0)`. Consequences over the box's eight corners (`h` its folded half
///   extents, axes `forward`, `up`, `cross(forward, up)`): the most forward corner lies in
///   `[L.backpack_rear - k_stow_gap - 1, L.backpack_rear - k_stow_gap]`; on `k_small` the lowest
///   corner in `[floor + k_stow_gap, floor + k_stow_gap + 1]`; on `k_medium` the highest corner in
///   `[top - 1, top]` with `top` that `min`. For an untilted weapon those hold with equality and the
///   key is today's. nullopt when the suit has no such slot (the light's medium). Holds for every
///   weapon type.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<GunKey> tubeStowKey(suit::SuitType suit, StowSlot slot,
                                                          weapon::WeaponType weapon);
```

`tubeStowKeyAt`'s Doxygen keeps its relations (floor raised by `d` raises the small anchor by `d`, leaves the medium one). The `k_tube_rows` Doxygen sentence "Small and medium stows of one suit may overlap each other (accepted; no tool measures their depth)" becomes "Small and medium stows of one suit never overlap: `stowFitDepthMm` (animation/thruster_layout_check.hpp) is 0 on every suit, and on a 2 mm surface grid every small stow solid keeps at least `k_stow_gap` from every medium one (least: medium 5.5 mm, heavy 24.8 mm), the flat launchers' shingle tilt (`isFlatStow`) making room on the medium."

`tubeCurves` Doxygen (`src/unbound/animation/tube_switch.hpp`): "stowed (both attached) every slot's `bend_rad` in [0.975 pi, pi]" (measured least 3.0749 rad = 0.9788 pi, heavy small disc_launcher_s, both sides, `generated/probe/backside-2/output.txt` Run B; the tilted end face leaves the root off the gun's plane, so the U closes a few degrees short; untilted medium guns keep `pi`; 0.975 pi leaves 0.012 rad below the least).

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `unbound/modelling/suit/tube_arms.hpp` | `//unbound/modelling:tube_arms` | 178 |
| `src/unbound/animation/thruster_layout_check.hpp` | `//src/unbound/animation:thruster_layout_check` | small (tests and tools) |

No whole-tree header. Size: 6 files plus one issue file deleted (`tube_arms.hpp`, `tube_arms_test.cc`, `tube_switch.hpp` doc, `tube_switch_test.cc`, `thruster_layout_check.{hpp,cpp}`, `thruster_layout_check_test.cc`, `tests/render_sim/thruster_orbs_step_world_test.cc`), 2 modules, about 30 coder turns.

### Derived data

- Stowed poses of every flat launcher (draw, `armLayoutStows`, the stow-solid clearances of the ridge, pack, helmet and thruster checks): recomputed at run time, nothing baked.
- `tools/arm_layout --tubes` searched anchors (`hand_over`, `take_over`, `swing`): not re-searched; the switch-path clearances are measured, not promised (`k_tube_rows` Doxygen), and the asserted ones passed in both probe runs. The measured figures quoted in the `k_tube_rows` Doxygen ("least per suit and slot: ...") were taken with flat stows: the coder re-runs `bazel run //tools/arm_layout:search -- --tubes --report` (the report of the shipped rows; the coder does not paste any searched row it prints) and rewrites those figures from its output.
- Kernel hash, snapshot version, hold tables, maps: unchanged.

## Acceptance criteria

- `tube_arms.hpp` has `k_flat_stow_tilt_cos/_sin`, `isFlatStow`, `stowHalfHeight`, `stowHalfDepth`, and `detail::tubeStowKeyWith` implements the Design rule; every untilted key equals today's.
- `stowFitDeferred` no longer exists; `tests/render_sim/thruster_orbs_step_world_test.cc`'s stow-fit test asserts `stowFitDepthMm(suit) == 0` on every suit; `docs/issues/low-26-10-10-01-stow-heights-and-stow-floor.md` and every `ISSUE 26-10-10-01` link are deleted.
- The `k_tube_rows` Doxygen states the non-overlap and carries the re-measured `--tubes --report` figures.
- `//src/unbound/physics:kernel_identity_test` passes unchanged.
- Merge gates pass (`tools/run_tests.sh`, unused deps, dependency graph, docs refs).

## Test contract

- `isFlatStow`: true for each of disc_launcher_s/m/l and shuriken_launcher_s/m/l; false for a chaingun, a grenade launcher, an impaler, a side arm, a melee weapon and `k_none`.
- `stowHalfHeight` / `stowHalfDepth`: equal `h.right` / `h.up` for every untilted weapon; for every flat one, at least `h.right·cos13° + h.up·sin13°` (resp. `h.right·sin13° + h.up·cos13°`) and less than that plus 1 mm.
- `tubeStowKey` over every suit, slot and weapon (the light's medium is nullopt): `forward (-1000,0,0)`; `up` as the sketch says per `isFlatStow`; `forward` and `up` orthogonal and unit within 1/1000; the corner relations of the sketch (most forward corner, small lowest corner, medium highest corner, each in its 1 mm band); envelope centre `right` equals the row's `stow_right`.
- Non-overlap: `stowFitDepthMm(suit) == 0` for every suit; and for every pair of a small-carrier and a medium-carrier stow solid of `armLayoutStows(suit)` (trigger boxes included), the least `weaponBoxOutsideMm` of one solid at the points of a 2 mm grid on each face of the other, both ways round, is at least `k_stow_gap` (the grid is the measured promise: the medium's least on it is 5.5 mm; `k_tube_rows`' Doxygen states it as sampled on that grid).
- `tubeCurves`: stowed, both tubes attached, `bend_rad` in `[0.975 pi, pi]` on every suit, slot and stowed gun.
- Smoke: `tests/render_sim/thruster_orbs_step_world_test` (stow fit through the app's stow path) passes on every suit.
- Do not test: 13° itself, the per-mille values beyond the stated relations, the measured clearances 5.5 / 24.8 mm, any stow coordinate literal.

## Playtest steps

- P-ARM-64 Shingle stows: `./play`, local match, `suit_model mesh`, each suit; the light with a disc launcher S, the medium and heavy with a disc launcher S on the small carrier and a disc launcher M on the medium carrier (loadout screen, L), then the same with shuriken launchers. Third person (C), walk, then F5 freelook round the back. Correct: each disc launcher hangs across the back tilted, its lower edge further from the back than its upper edge; the small launcher's upper edge sits in front of (under) the medium launcher's lower edge with a visible gap, no box passes through another or through the back; more of the back shows below each launcher than before. Wrong: launchers flat against the back, a box through another or through the back, the lower edge toward the back. Over-corrected: launchers standing out like open flaps (lower edge far off the back, more than a hand), or the stack reading as louvres from the side.

## Sequencing

1. `tube_arms.hpp`: constants, `isFlatStow`, `stowHalfHeight`, `stowHalfDepth`, the new `detail::tubeStowKeyWith`, Doxygen of `tubeStowKey` and `k_tube_rows`. In the same commit rewrite the assertions that pin the replaced flat rule so the tree stays green: `unbound/modelling/suit/tube_arms_test.cc` `TubeStowKeyTest.LiesAcrossThePackBarrelLeftGripBackWithItsTopFaceTheGapBehindThePack` (the `up` expectation, the top-face line `key.anchor.forward + h.up == backpack_rear - k_stow_gap`, the small lower-side line) and `TubeStowKeyTest.EveryMediumStowsUpperFaceIsTheLowerOfThePackTopAndTheArmRootBound` (upper face → highest corner, equality → the 1 mm band), each to the sketch's corner relation; `src/unbound/animation/tube_switch_test.cc` `TubeCurvesTest.AStowedGunsTubesBendIntoAU` to `[0.975 pi, pi]`; `tube_switch.hpp`'s doc sentence. Green.
2. Delete `stowFitDeferred` (header, `.cpp`, `thruster_layout_check_test.cc:117-119`), make `TheStowFitHoldsUnlessDeferred` assert depth 0 on every suit (rename `TheStowFitHolds`), delete the issue file and its links. Green.
3. Re-run `tools/arm_layout --tubes --report`, rewrite the `k_tube_rows` measured figures. Merge gates.

Runs before `PLAN-backside-ridge` and `PLAN-backside-tube-roots`; may run in parallel with `PLAN-backside-thruster-leaf` (disjoint files).

## Out of scope / follow-ups (the backside series)

The draft is split into eight plans, each leaving `main` green, in this order:
1. `PLAN-backside-stow-shingle` (this plan).
2. `PLAN-backside-thruster-leaf`: thruster placement into its own modelling target (ready).
3. `PLAN-backside-ridge`: the deep ridge (stows lie on it, ends at the small stow's bottom with a steep smooth return, MERC's panel by the same rules, the heavy's top reaching both arm sockets, root landmarks for the thruster plans).
4. `PLAN-backside-tube-roots`: aux-arm (tube) roots on the ridge's flank under the guns, vertically centred for each slot's widest gun.
5. `PLAN-backside-main-roots`: main thruster roots at the ridge's lower end (light two side by side, medium plus two from the corners at 45° then down and out, heavy plus two in stacked lines).
6. `PLAN-backside-shoulder-waist-roots`: shoulder roots on an extended ridge, the heavy's waist thrusters from between the stows near the back.
7. `PLAN-backside-thruster-fields`: the widened fields of fire and the firing extension animation.
8. `PLAN-backside-handover`: hand-over paths clear of the new back, the arm lifting outward.

## Open questions

None. (The five tests that timed out under load in backside-2, `render:mount_mesh_test`, `render:pack_ridge_test`, `render:suit_mesh_quality_test`, `render:structure_mesh_test` and `animation:joint_limits_rigor_test`, pass on the Run B patch: `generated/probe/backside-3/`, BASE 61b8768, sanity matched. So the assertions listed in sequencing step 1 are the whole list.)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry a probe result: backside-1 (a5ea6cb), backside-2 (8cbe13b), backside-3 (61b8768), all with passed sanity lines.
- [x] Playtest ID P-ARM-64 is the next free; issue 26-10-10-01 exists; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no whole-tree header; fits the size limit.
- [x] Simulation invariants hold (presentation only; kernel identity passed in both probe runs).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
