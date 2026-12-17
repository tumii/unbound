# PLAN-female-body-data: the female body proportions and bodies per suit

Status: ready
Pair: low (one new header-only leaf and one BUILD block; integer rules written out below; no sim, wire or threading change)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (FB-3a).
Concept sources: none (`guidance/` has no row on gender or body shape). `docs/background/suit.md` "Open decisions" 2 is the art question this series answers; human-owned.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Base: branch `feature/female` (FB-1a/1b merged). Independent of FB-2; `PLAN-female-body-meshes` (FB-3b) builds on it.

## Goal

Give every suit a female body that keeps the male skeleton exactly and changes only drawn surfaces: thinner limbs, narrower shoulders, a narrower waist.
This plan delivers the data (proportions, the core and drawn part lists per gender) in a presentation-only leaf, so the mesh and draw plans after it read one source and the simulation never rebuilds for it.

## Scope

- In: `unbound/modelling/suit/female_body.hpp` (target `//unbound/modelling:female_body`): `femaleProportions(male)`, `genderProportions(suit, gender)`, `genderCoreBody(suit, gender)`, `genderBody(suit, gender)`, and the static_asserted relations below.
- Out: breast, glute and hip-flare forms and every mesh (FB-3b); drawing (FB-3c); armour (FB-5 … FB-7); any change to `suit_geometry.hpp`, `body.hpp`, `body_proportions.hpp` or `skeleton.hpp`; any reader in sim, physics, sync, server or rules.

## Current state

- `unbound/modelling/suit/body_proportions.hpp` (`//unbound/modelling:suit`, 762 dependents): `struct BodyProportions` (integer mm; `TaperedRadius {start, end}`; `TorsoBlock {top_half_right, bottom_half_right, half_forward, rounding, bottom_half_forward}`), `bodySilhouette(p)` (`shoulder`, `chest`, `waist`, `hip`, each the expression in its Doxygen with `h = inflation / 2`), `torsoHalfForwardAt`.
- `unbound/modelling/suit/body.hpp`: `constexpr std::array<BodyPart, k_body_part_max> buildCoreBody(BodyProportions const&)` and `buildBody(...)` (30 parts, fixed kind/side order; `BodyPart::operator==` defaulted).
- `unbound/modelling/suit/skeleton.hpp`: `constexpr Skeleton buildSkeleton(BodyProportions const&)`, `Skeleton::operator==` defaulted.
- `unbound/modelling/suit/suit_geometry.hpp`: `suitGeometry(t).body_proportions` per suit; `suitBody(t)`, `suitCoreBody(t)` (`constexpr std::span<BodyPart const>`); `suitSkeleton(t)`. Its static_asserted row invariants (Doxygen of the suit table, "Proportions" P1 … P8, "Core clearances built into the data", the elbow ring) are the relations the female rows keep below.
- `unbound/common/gender.hpp` (`//unbound/common:gender`, on `feature/female`): `enum class Gender : std::uint8_t { k_male = 0, k_female = 1 }`.
- Male rows (light / medium / heavy, mm): see `suit_geometry.hpp`; the female values follow from them by the rule below.

## Design

New header-only `cc_library` `female_body` in `unbound/modelling/BUILD.bazel`: `hdrs = ["suit/female_body.hpp"]`, deps `:suit`, `//unbound/common:gender`, `//unbound/common:suit`, `//unbound/common:units`, `//unbound/common:fundamental_types`; `visibility = ["//visibility:public"]`. No new package edge (`modelling -> common` is allowed by `* -> common` in `scripts/dependency_rules.txt`).
Namespace `unbound` with `inline namespace modelling`, as `anatomy.hpp`.

**The rule** (developer's picks from probes `female-look-1` … `female-look-3`; engineering rounding). With `scaled(v, k) = (v * k + 500) / 1000` on the integer mm value `v` (positive, so round half up):

| field | female value |
|---|---|
| `neck_radius`, `upper_arm_radius.start/.end`, `forearm_radius.start/.end`, `thigh_radius.end`, `shin_radius.start/.end`, `ankle_joint_radius` | `scaled(male, 900)` |
| `shoulder_joint_radius`, `yoke_half.right`, `yoke_bottom_half_right`, `chest.top_half_right` | `scaled(male, 920)` |
| `chest.bottom_half_right`, `abdomen.top_half_right` | `scaled(male, 916)` |
| `abdomen.bottom_half_right`, `pelvis.top_half_right` | `scaled(male, 860)` |
| `elbow_joint_radius` | `max(upper_arm_radius.end, forearm_radius.start) + 6` (female values; the suit table's elbow ring) |
| `knee_joint_radius` | `max(thigh_radius.end, shin_radius.start) + 6` (female values; P7) |
| every other field (all heights, lengths, `shoulder_half_width`, `hip_half_width`, `thigh_radius.start`, `hip_joint_radius`, depths, roundings, helmet, jaw, hand, foot, pack, inflation, stature) | the male value |

The shares as named constants in the header: `k_female_limb_permille = 900`, `k_female_shoulder_permille = 920`, `k_female_chest_waist_permille = 916` (= 1000 − 0.6 × 140, the upper waist), `k_female_waist_permille = 860`.
`thigh_radius.start` and `hip_joint_radius` stay male on purpose: the suit table's core clearance `2 * (hip_half_width - thigh_radius.start) >= 20` (the inner thigh gap) and P5/P6 (pelvis flush with the thigh, hidden hip ball) then hold unchanged; the wider female hip comes from the glute and flare forms of FB-3b, which size themselves from the male thigh radius.

Resulting rows (for the reviewer's recomputation; the tests assert relations, not these): light neck 50, shoulder ball 50, yoke right 74, yoke bottom 161, chest 161 / 119, abdomen 119 / 99, pelvis top 99, upper arm 43 / 36, forearm 36 / 25, elbow 42, thigh 74 / 50, shin 50 / 32, knee 56, ankle 37; medium 59, 61, 87, 198, 198 / 151, 151 / 120, 120, 54 / 41, 41 / 29, 47, 86 / 56, 56 / 36, 62, 41; heavy 77, 75, 110, 239, 239 / 183, 174 / 163, 163, 68 / 52, 52 / 34, 58, 108 / 81, 81 / 52, 87, 58.
Silhouettes (`bodySilhouette`, shoulder / chest / waist / hip): female light 235 / 171 / 109 / 169 (male 239 / 185 / 125 / 169), medium 316 / 218 / 140 / 204 (male 321 / 235 / 160 / 204), heavy 365 / 269 / 193 / 258 (male 372 / 290 / 220 / 258). The first three columns equal the look probe's `final` rows (`probes/female-clear-1/output.txt`, BASE `5ffefa16c`); its hip column differs because the probe grew the thigh start by 7 %, which this plan moves into FB-3b's forms.

The female tables are `constexpr` (built by `buildCoreBody`/`buildBody` of `femaleProportions(suitGeometry(t).body_proportions)`), one per suit, in an `inline constexpr` array in the header; the male branch returns the existing `suitGeometry` data.
**Hands stay male.** `buildHand(p).wrist_to_palm = b + forearm_radius.end` (`unbound/modelling/suit/hand.hpp:71`) would move the female palm 3 / 3 / 4 mm toward the wrist; the held grips, hold tables and the shared hand meshes are the male ones, so both female tables replace their two `k_hand` parts with the male table's (`suitCoreBody(t)` / `suitBody(t)` at the same index). Every other part of the female tables is the builder's output. Head, jaw, backpack and feet come out equal to the male ones without an override: `buildCoreBody` builds them from the helmet, jaw, pack, foot fields, `hip_half_width`, `inflation` and `bodyLandmarks` (which reads only heights, `stature`, `inflation`, the torso blocks' `half_forward`, `backpack_half_forward` and helmet fields), all unchanged.

### Public API sketch

```cpp
/// \brief The share (per mille) of a male radius a female limb keeps: neck, upper arm and forearm
///   (both ends), the thigh's knee end, the shin (both ends) and the ankle ball.
inline constexpr I32 k_female_limb_permille = 900;
/// \brief The share (per mille) of the male shoulder ball, yoke half width (top and bottom) and
///   chest top half width a female body keeps: the narrower shoulder.
inline constexpr I32 k_female_shoulder_permille = 920;
/// \brief The share (per mille) of the male chest bottom and abdomen top half widths a female body
///   keeps: the upper waist.
inline constexpr I32 k_female_chest_waist_permille = 916;
/// \brief The share (per mille) of the male abdomen bottom and pelvis top half widths a female body
///   keeps: the waist.
inline constexpr I32 k_female_waist_permille = 860;

/// \brief The female proportions of a suit's male row `male`: every field equal to `male`'s except
///   the narrowed ones. With `s(v, k) = (v * k + 500) / 1000` on the mm value (integer division):
///   `neck_radius`, `upper_arm_radius` (both ends), `forearm_radius` (both ends),
///   `thigh_radius.end`, `shin_radius` (both ends), `ankle_joint_radius` = `s(male, 900)`;
///   `shoulder_joint_radius`, `yoke_half.right`, `yoke_bottom_half_right`, `chest.top_half_right`
///   = `s(male, 920)`; `chest.bottom_half_right`, `abdomen.top_half_right` = `s(male, 916)`;
///   `abdomen.bottom_half_right`, `pelvis.top_half_right` = `s(male, 860)`; `elbow_joint_radius =
///   max(upper_arm_radius.end, forearm_radius.start) + 6` and `knee_joint_radius =
///   max(thigh_radius.end, shin_radius.start) + 6` on the female values. Pure, constexpr.
/// \pre every field of `male` that is scaled is > 0 mm.
/// \detail Keeps every height, length and `shoulder_half_width`/`hip_half_width`, so
///   `buildSkeleton(femaleProportions(m)) == buildSkeleton(m)`; keeps `thigh_radius.start` and
///   `hip_joint_radius`.
[[nodiscard]] constexpr BodyProportions femaleProportions(BodyProportions const& male);

/// \brief The proportions a body of `gender` on suit `suit` is drawn with:
///   `suitGeometry(suit).body_proportions` for `k_male`, `femaleProportions` of it for
///   `k_female`.
/// \pre `suit` is light, medium or heavy; `gender` a declared enumerator.
/// \detail For each suit, static_asserted on the female row:
///   - same skeleton: `buildSkeleton(female) == suitSkeleton(suit)`;
///   - the torso narrows downward (P1): `chest.top_half_right > chest.bottom_half_right >=
///     abdomen.top_half_right >= abdomen.bottom_half_right >= pelvis.top_half_right >
///     pelvis.bottom_half_right`;
///   - each capsule's end radius is at most its start radius (upper arm, forearm, thigh, shin);
///   - the elbow ring and P7 as in the rule; P6 `hip_joint_radius == thigh_radius.start - 6`;
///     the inner thigh gap `2 * (hip_half_width - thigh_radius.start) >= 20`;
///   - against the male row's `bodySilhouette`: female `shoulder`, `chest` and `waist` strictly
///     smaller, `hip` equal, and the waist share `waist / chest` strictly smaller (cross
///     products);
///   - across suits light, medium, heavy: female `chest.top_half_right` and `neck_radius`
///     strictly increasing.
[[nodiscard]] constexpr BodyProportions const& genderProportions(suit::SuitType suit,
                                                                Gender gender);

/// \brief The un-inflated body of `gender` on `suit`, in `suitCoreBody` order (`k_body_part_max`
///   parts): `suitCoreBody(suit)` for `k_male`; for `k_female`, `buildCoreBody(
///   genderProportions(suit, k_female))` with both `k_hand` parts replaced by `suitCoreBody(suit)`'s
///   at the same index (the hands stay male: grips and hand meshes are the male ones).
/// \pre as `genderProportions`.
/// \detail Female and male parts agree in `kind`, `side` and `shape` part by part; the female
///   `k_head`, `k_jaw`, `k_backpack`, `k_hand` and `k_foot` parts equal the male ones exactly.
[[nodiscard]] constexpr std::span<BodyPart const> genderCoreBody(suit::SuitType suit,
                                                                Gender gender);

/// \brief The drawn body of `gender` on `suit`, in `suitBody` order: `suitBody(suit)` for
///   `k_male`; for `k_female`, `buildBody(genderProportions(suit, k_female))` with both `k_hand`
///   parts replaced by `suitBody(suit)`'s at the same index.
/// \pre as `genderProportions`.
/// \detail Same kind/side/shape agreement and the same five equal kinds as `genderCoreBody`.
[[nodiscard]] constexpr std::span<BodyPart const> genderBody(suit::SuitType suit, Gender gender);
```

### Blast radius

- New target `//unbound/modelling:female_body`: 0 dependents until FB-3b.
- `unbound/modelling/BUILD.bazel`: a new block only; no existing target changes.
- No existing header changes. Size: 2 files by the coder (header, BUILD block), the tester's test file and BUILD block; one module; about 20–30 coder turns.

### Derived data

None: no sim, physics, sync or rules target depends on the new leaf (0 dependents), so the kernel hashes, the snapshot version and the hold tables are untouched. The suit table's static_asserts are untouched.

## Acceptance criteria

- `unbound/modelling/suit/female_body.hpp` exists with the four functions and four constants of the sketch, header-only and `constexpr`, and `//unbound/modelling:female_body` builds.
- The header static_asserts every relation listed under `genderProportions`, for all three suits.
- `genderProportions(t, k_male)` is `suitGeometry(t).body_proportions` (same object); `genderCoreBody(t, k_male)` and `genderBody(t, k_male)` are `suitCoreBody(t)` and `suitBody(t)`.
- `bazel query 'rdeps(//..., //unbound/modelling:female_body)'` lists only the new target and its test.
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

`female_body_test.cc` in `unbound/modelling/suit/`, target `//unbound/modelling:female_body_test`. For each of light, medium, heavy:

- `femaleProportions`: each scaled field equals `s(male, k)` with its documented share (compute from the male row and the constant, not a literal); every unscaled field equals the male one (compare the whole struct after copying the scaled fields from the expected female); elbow and knee equal their `max(...) + 6` on the female values. Rounding boundary: a synthetic row whose scaled value lands on `.5` (e.g. `neck_radius` 55 at 900 → 50) rounds up.
- Skeleton: `buildSkeleton(femaleProportions(male)) == suitSkeleton(t)`.
- `genderProportions(t, k_male)` is the address of `suitGeometry(t).body_proportions`; `k_female` equals `femaleProportions` of it.
- `genderCoreBody` / `genderBody`: size `k_body_part_max`; male spans equal `suitCoreBody`/`suitBody` element-wise; female spans equal `buildCoreBody`/`buildBody` of the female row at every index except the two `k_hand` parts, which equal the male table's; kind, side, shape agree with the male part by part; the `k_head`, `k_jaw`, `k_backpack`, `k_hand`, `k_foot` parts equal the male ones.
- Silhouette relations as documented (female shoulder, chest, waist smaller; hip equal; waist share smaller).
- Female limb parts are thinner: each female `k_upper_arm`, `k_forearm`, `k_shin` radius (both ends) is strictly smaller than the male one.
- Smoke: for each suit and gender, every part of `genderBody` is well formed for `bodyPartOutsideMm` (negative at its own centre `a`).
- Must not be tested: the per-mille constants' values, the resulting mm literals of the table above.

## Playtest steps

None: nothing is drawn yet (FB-3c draws it).

## Sequencing

1. Add `unbound/modelling/suit/female_body.hpp` and the `female_body` `cc_library` block; build `//unbound/modelling:female_body`.
2. Nothing else; may run beside FB-2 (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer's look picks, probes `female-look-1` … `-3`, `female-clear-1`; the suit table's relations), and the rows and silhouettes were recomputed from the rule for all three suits.
- [x] Current state cited from `body_proportions.hpp`, `body.hpp`, `skeleton.hpp`, `suit_geometry.hpp`, `gender.hpp` read for this plan.
- [x] Probe results cited with BASE; the plan's silhouettes reproduce the probe's for shoulder, chest, waist.
- [x] No playtest step (nothing drawn).
- [x] No new dependency edge outside `* -> common`.
- [x] Blast radius filled in: new leaf only.
- [x] Simulation invariants untouched (no sim reader).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
