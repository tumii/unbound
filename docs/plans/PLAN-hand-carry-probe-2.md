# PLAN-hand-carry-probe-2: second carry probe round (sideways offset, partial view follow, pitch bands)

Status: ready
Pair: normal
Backlog source: none; follows `PLAN-hand-carry-probe` (its tool must be merged first: this plan extends `tools/arm_layout/carry_probe.{hpp,cpp}`). The decision it serves is Q1 of `PLAN-hand-carry-2-pose.md` (the carry geometry).
Concept sources: as `PLAN-hand-carry-1-record.md`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Round 1 (commit `2edeb83`, message `carry probe report:`) found no carry that clears everything. Its findings:

- No candidate passes the hard gaps: the best shared one fails 16 of 60 (suit, gun) pairs.
- Every failure sits at look-down -85 to -89 degrees:
  - the carry against the railgun drawn at tau 1 (`gun`, down to -62.9 mm on every carrier but the light side arm);
  - the medium-carrier guns against the body (`body`, down to -60.1 mm, `impaler_m`).
  - Orbs, arm segments, stows, the hang and reach are clear by 200 mm or more.
- Every candidate in stage 2 is unseen at a level look (`share 0.000`, `visible no` on all 60 pairs). The ranking put fail counts first, so only deep drops (300-350 mm) reached stage 2. The report cannot say whether a visible candidate exists, or whether the view check works.

This round answers three questions so that part 2 can be decided:

1. Is a body-relative carry clear at every pitch at all, once it may also move sideways or partly follow the view?
2. Which carries are visible at a level look, and what do they cost in clearance?
3. How much of the failure lies inside the fire band (|pitch| <= `k_arm_fire_band_deg`, 60), which the arm promises assert? Beyond the band the arm promises only measure.

## Scope

- In:
  - `CarryCandidate` gains `lateral_mm` and `follow`; the grid is widened.
  - The gaps are split by pitch band.
  - New rank keys and report sections: an identity sanity line, the best candidate clear at all pitches, the best visible candidate.
  - A new run report in the final commit message.
- Out:
  - Anything outside `tools/arm_layout/`.
  - Changing what a gap measures.
  - Joint limits of the right arm.
  - The transition paths.

## Current state

- `tools/arm_layout/carry_probe.hpp` (from `PLAN-hand-carry-probe`, commits `5e57c63`..`2edeb83`):
  - `CarryCandidate{drop_mm, back_mm, tilt_deg}`; `carryGrid()` (125);
  - `carryBox(suit, w, carrier, candidate, pitch_deg)`: turn about +x through `G0`, move `(0, -back, -drop)`, carried by the chest map;
  - `CarryWorst`, `CarryGaps{body, orb, robot_gun, robot_arm, hang, stow, reach, visible, screen_share, guns, failing_guns, unseen_guns}`;
  - `carryGaps(suit, carrier, candidate, pitches, full)`;
  - `CarryRanked{candidate, gaps, failing_pairs, unseen_pairs, max_share, min_hard_mm}`;
  - `carryProbe(suits, threads, times)` with stage 2 on the 10 best plus each suit's best;
  - `printCarryReport`.
  - `search --carry [--suit]` in `search_main.cpp`.
- Round 1 timings: stage 1 0.8 s for 125 candidates, stage 2 2.5 s for 10.
- `k_arm_fire_band_deg = 60` (`src/unbound/animation/arm_layout.hpp:84`). `armViolationAsserted` asserts within it and only measures beyond it.

## Design

### The candidate

`CarryCandidate{drop_mm, back_mm, tilt_deg, lateral_mm = 0, follow = 0}`. The construction of round 1, extended:

1. The rest carry: turn `H0` about the axis through `G0` along +x by `-tilt_deg`, then move it by `(lateral_mm, -back_mm, -drop_mm)` (`lateral_mm` positive toward the chest's right).
2. At `pitch_deg` it is moved by the chest map, as in round 1.
3. It is then turned about the axis through its own right-hand grip point (`gripPalmPoint` of the box after step 2) along the posed chest's right, by `follow * pitch_deg` (positive raises the muzzle).

With `lateral_mm = 0` and `follow = 0` it is round 1's box exactly. `follow = 1` would turn it with the full view pitch; `follow` here only takes 0 and 0.5.

Grid (engineering choice: round 1's ranges plus shallower drops and tilts for visibility, a sideways offset, and half view-follow), nesting order follow, lateral, drop, back, tilt (tilt innermost):

| Field | Values |
|---|---|
| `follow` | {0, 0.5} |
| `lateral_mm` | {-100, -50, 0, 50, 100} |
| `drop_mm` | {50, 100, 150, 200, 250, 300, 350} |
| `back_mm` | {0, 50, 100, 150, 200} |
| `tilt_deg` | {0, 15, 30, 45, 60} |

That is 1750 candidates.

### Bands

- Pitches with `|p| <= k_arm_fire_band_deg` are **in band**; the others are **out of band**.
- `carryGaps` is unchanged. `carryProbe` calls it twice per (suit, carrier, candidate): once on the in-band pitches of the stage's set and once on the out-of-band ones.
- `CarryRanked` keeps both results: `gaps` (in band) and `gaps_out` (out of band), with `failing_pairs` (in band), `failing_pairs_out`, `unseen_pairs`, `max_share`, `min_hard_mm` (in band) and `min_hard_mm_out`.
- `visible` and `screen_share` are taken from the in-band call (pitch 0).

### Ranking

Lexicographic:
1. `failing_pairs` (in band) ascending.
2. `unseen_pairs` ascending.
3. `failing_pairs_out` ascending.
4. `max_share` ascending.
5. `min_hard_mm` descending.
6. `(follow, lateral_mm, drop_mm, back_mm, tilt_deg)` ascending.

Stage 2 measures, on full samples at `k_arm_layout_pitches`, the union of:
- the 10 best of stage 1's shared ranking;
- each suit's best;
- the stage-1 best "clear at every pitch": `failing_pairs + failing_pairs_out == 0`, ranked by keys 2, 4, 5, 6;
- the stage-1 best "visible": `unseen_pairs == 0`, ranked by keys 1, 3, 4, 5, 6.

Expected run time:
- stage 1, 1750 / 125 x 0.8 s, about 11 s (twice the pitch calls, on the same pitches in total);
- stage 2, at most about 14 candidates x 0.25 s, about 4 s.
Both on the round-1 machine.

### Report (the contract the planner reads)

Round 1's lines, with each candidate header now `drop <mm> back <mm> tilt <deg> lateral <mm> follow <f>: fail <n> fail_out <n> unseen <n> share <0.000> min <mm> min_out <mm>`. Each per-(suit, carrier) line is printed twice, prefixed `in ` and `out `. Then:

```
identity: light visible yes|no share <0.000>; medium ...; heavy ...
shared rank 1..5: (as above)
best clear at every pitch: (candidate block) | none
best visible: (candidate block) | none
best light / best medium / best heavy: (candidate block)
```

The `identity` line measures the candidate `{0, 0, 0, 0, 0}` (the held pose) at pitch 0 for every carrier, `visible` meaning every carrier visible and `share` the largest. It comes right after the header line.

### Public API sketch (changes to `tools/arm_layout/carry_probe.hpp`)

```cpp
/// \brief One lowered-carry candidate in the rest chest frame: the level held box turned muzzle
///   down by `tilt_deg` about the chest's right through the right-hand grip, moved `lateral_mm`
///   right, `back_mm` back and `drop_mm` down; at a view pitch carried by the chest and turned
///   by `follow` times that pitch about the chest's right through its grip.
struct CarryCandidate {
    double drop_mm = 0.0;
    double back_mm = 0.0;
    double tilt_deg = 0.0;
    double lateral_mm = 0.0;
    double follow = 0.0;
};

/// \brief The 1750 grid candidates of the plan's table, nesting follow, lateral, drop, back,
///   tilt (tilt innermost).
[[nodiscard]] std::vector<CarryCandidate> carryGrid();

/// \brief (round 1's doc, plus:) `lateral_mm` joins the rest move as `(lateral_mm, -back_mm,
///   -drop_mm)`; after the chest map the box turns about the axis through its `gripPalmPoint`
///   along the posed chest bone's right by `follow * pitch_deg` (muzzle up for a positive
///   pitch). With `lateral_mm == 0` and `follow == 0` the result equals round 1's for the same
///   `drop_mm`, `back_mm` and `tilt_deg`.
[[nodiscard]] WeaponBoxPose carryBox(suit::SuitType suit, weapon::WeaponType w,
                                     weapon::WeaponCategoryType carrier,
                                     CarryCandidate const& candidate, double pitch_deg);

struct CarryRanked {
    CarryCandidate candidate;
    /// In-band gaps (|pitch| <= k_arm_fire_band_deg), per (suit, carrier).
    std::vector<std::pair<std::pair<suit::SuitType, weapon::WeaponCategoryType>, CarryGaps>> gaps;
    /// Out-of-band gaps, same order.
    std::vector<std::pair<std::pair<suit::SuitType, weapon::WeaponCategoryType>, CarryGaps>>
        gaps_out;
    int failing_pairs = 0;      ///< in band
    int failing_pairs_out = 0;  ///< out of band
    int unseen_pairs = 0;
    double max_share = 0.0;
    double min_hard_mm = 0.0;      ///< in band
    double min_hard_mm_out = 0.0;  ///< out of band
};

/// \brief (round 1's doc with the plan's bands, ranking and stage-2 set.)
[[nodiscard]] std::vector<CarryRanked> carryProbe(std::span<suit::SuitType const> suits,
                                                  int threads, CarryStageTimes* times = nullptr);

/// \brief (round 1's doc with the plan's report sections.)
void printCarryReport(...);  // signature as round 1, plus whatever the identity line needs
```

`printCarryReport` may take the identity results and the two "best" entries as extra parameters, or compute them from `ranked`. The report format is the contract, not the parameter list.

### Blast radius

`tools/arm_layout` only: `carry_probe.hpp`, `carry_probe.cpp`, maybe `search_main.cpp`. 0 game targets. About 40 coder turns.

### Derived data

None.

## Acceptance criteria

1. `bazel run //tools/arm_layout:search -- --carry` prints the report of "Report" and exits 0. The stage times are printed; the coder's report says if either exceeds twice its expected time.
2. The identity line reports `visible yes` with `share` above 0 for every suit. If it does not, the view check is wrong, and the coder fixes it before the final run, naming the fix in a commit message.
3. `carryBox` with `lateral_mm = 0` and `follow = 0` equals round 1's box for every grid point of round 1.
4. The final commit message holds the whole report under `carry probe report:` (round 2).
5. `tools/run_tests.sh` and the three gate scripts pass.

## Test contract

- `carryGrid`: 1750 entries, every combination once, in the nesting order.
- `carryBox`:
  - Criterion 3 (round 1's points).
  - A pure `lateral_mm` moves the centre by exactly that along the chest's right at pitch 0.
  - With `follow = 0.5`: at pitch 0 the same as `follow = 0`; at pitch `p` the angle between its `forward` and the `follow = 0` box's `forward` is `|p| / 2` degrees within 1e-6, and the grip point is the same.
- Bands: for a candidate measured by `carryProbe`, every in-band worst case's `pitch_deg` has `|p| <= 60` and every out-of-band one `|p| > 60`.
- Ranking: `carryProbe`'s result is sorted by the plan's keys.
- The "clear at every pitch" entry, when reported, has `failing_pairs == failing_pairs_out == 0`. The "visible" entry, when reported, has `unseen_pairs == 0`.
- The identity candidate is visible for one suit and one gun (the sanity of the view check).
- Do not test: which candidate wins, gap values, timings.

## Playtest steps

None.

## Sequencing

1. `CarryCandidate` fields, `carryBox` extension, `carryGrid`. Commit.
2. Band split in `carryProbe`, new `CarryRanked` fields, ranking, stage-2 set. Commit.
3. Report sections and the identity line. Commit.
4. Run the tests and gates. Run `search --carry`; if the identity line is not visible on every suit, fix the view check and rerun. Put the full report in the final commit message under `carry probe report:`.

Not parallel with another plan that edits `carry_probe.*`. It can run in parallel with `PLAN-hand-carry-1-record`.

## Open questions

None.

## Out of scope / follow-ups

- `PLAN-hand-carry-2-pose`: decided from this report with the developer:
  - if a candidate is clear at every pitch and visible, part 2 uses it;
  - if only in band, the developer accepts the out-of-band residual as measured (the arm convention) or picks a fallback (Q4 there).
