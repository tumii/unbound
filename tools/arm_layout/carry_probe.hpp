/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdio>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

// The carry probe: measures a grid of lowered hand-gun carries (the hand gun parked in the chest
// frame while a robot-carried gun is selected) against the body, the thruster orbs, the tube
// stows, the robot-carried guns and arms, the right hand's comfortable reach and the first-person
// view, and ranks them hard requirements first. A tool library: nothing in the game links it;
// its report decides the carry pose.
namespace unbound::tools {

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

/// \brief The 1750 grid candidates: follow {0, 0.5} x lateral {-100, -50, 0, 50, 100} x drop
///   {50, 100, 150, 200, 250, 300, 350} x back {0, 50, 100, 150, 200} x tilt {0, 15, 30, 45, 60},
///   in that nesting order (follow outermost, tilt innermost).
[[nodiscard]] std::vector<CarryCandidate> carryGrid();

/// \brief The carry box of `w` on `carrier` for `suit` at view pitch `pitch_deg`, model frame of
///   `armLayoutState`.
/// \detail With `(weapons, slot) = placedOn(suit, w, carrier)`, `S0 = armLayoutState(suit, 0)`
///   holding `weapons` with `slot` current, the level held box `H0 = firingWeaponPose(S0,
///   armLayoutAim(suit, 0), slot)` and `G0 = gripPalmPoint(H0, w, suit, k_right)`:
///   - the rest carry turns `H0` (centre and axes) about the axis through `G0` along +x (the rest
///     chest's right) by `-tilt_deg` (muzzle down), then moves it by `(lateral_mm, -back_mm,
///     -drop_mm)` (`lateral_mm` positive toward the chest's right);
///   - at `pitch_deg` it is the rest carry moved by the rigid map that takes the chest bone of
///     `armLayoutTorso(suit, 0)` onto the chest bone of `armLayoutTorso(suit, pitch_deg)`
///     (body-relative, not along the view): the same box relative to the chest bone at every
///     pitch;
///   - after the chest map the box turns about the axis through its `gripPalmPoint` (right hand)
///     along the posed chest bone's right by `follow * pitch_deg` (muzzle up for a positive
///     `follow * pitch_deg`), so its grip point stays put; the turn is `follow * pitch_deg`
///     about the chest's right through the grip (the forward is not square to that axis, so
///     the 3D angle between the forwards before and after can be slightly smaller).
///   A zero tilt skips the tilt turn, a zero move skips the move, a chest bone equal to the rest
///   one skips the map and a zero `follow * pitch_deg` skips the follow turn, so the default
///   candidate at pitch 0 gives `H0` exactly, and `lateral_mm == 0` with `follow == 0` gives the
///   box of the same `drop_mm`, `back_mm` and `tilt_deg` without those fields; `half_extents` is
///   always `H0`'s. Pure.
/// \pre `suit` valid; `carrier` a hand-held class `suit` has (`k_side_arm`, `k_small` or
///   `k_medium`); `placedOn(suit, w, carrier)`'s precondition; `pitch_deg` in [-89, 89].
[[nodiscard]] WeaponBoxPose carryBox(suit::SuitType suit, weapon::WeaponType w,
                                     weapon::WeaponCategoryType carrier,
                                     CarryCandidate const& candidate, double pitch_deg);

/// \brief One worst gap and the case that attains it (the first case in evaluation order on
///   ties).
struct CarryWorst {
    double gap_mm = std::numeric_limits<double>::infinity();  ///< signed; < 0 penetration depth
    weapon::WeaponType weapon = weapon::WeaponType::k_none;   ///< the hand gun
    /// The robot gun (the ready or the hanging one), for the stow gap the stowed weapon, k_none
    /// for the body, orb and reach gaps.
    weapon::WeaponType robot = weapon::WeaponType::k_none;
    double tau = 1.0;  ///< the robot gun's ready progress; 0 for a hanging gun
    I32 pitch_deg = 0;
};

/// \brief The worst gaps of one candidate for one suit and one hand carrier, over that carrier's
///   guns, the given pitches and every robot case; `visible` and `screen_share` at pitch 0.
/// \detail Every gap is a signed distance in mm (positive clear, negative the penetration
///   depth) between the carry's samples and an obstacle:
///   - `body`: the drawn body parts of `armLayoutTorso` without the human arm parts
///     (`posedBodyPartOutsideMm`);
///   - `orb`: the suit's thruster orbs (`|sample - centre| - radius`);
///   - `robot_gun`: the selected robot gun's parts on its ready path (`armLayoutReady`, taus 0,
///     0.25, 0.5, 0.75, 1; fold `1 - tau`), both ways (carry samples against its part boxes and
///     its samples against the carry boxes): side +1 the railgun and every small gun of
///     `armGunSet(suit, +1)`, side -1 (a suit with a large carrier) every gun of `armGunSet(suit,
///     -1)`;
///   - `robot_arm`: that ready arm's two segments, minus `k_utility_arm_segment_radius`;
///   - `hang`: the other side's hanging gun (fold 1) and arm (a suit with a large carrier only:
///     every side -1 gun while side +1 is selected, the railgun on side +1 while side -1 is);
///   - `stow`: the tube stows of `armLayoutStows` carried by the chest, the hand gun's own stow
///     skipped;
///   - `reach`: the right hand's reach margin `k_hold_reach_fraction * R - |G.palm - G.forward *
///     wristToPalm - shoulder|` on `gripTarget` of the carry, the right shoulder of the torso.
///   Weapon parts are oriented boxes (a cylinder's or frustum's radial half extents both the
///   larger of its two). `visible`: some sample of the carry's front half lies in the view
///   frustum from the eye at pitch 0 (vertical FOV 90 degrees, aspect 16:9); `screen_share` the
///   fraction of a 64 x 36 grid of pixel-centre rays that hit a carry box.
struct CarryGaps {
    CarryWorst body, orb, robot_gun, robot_arm, hang, stow, reach;
    bool visible = false;       ///< every gun of the carrier visible at pitch 0
    double screen_share = 0.0;  ///< the largest over the carrier's guns
    int guns = 0;               ///< the carrier's guns measured
    int failing_guns = 0;       ///< guns with a hard gap < 0
    int unseen_guns = 0;        ///< guns not visible at pitch 0
    /// \brief The smallest of the seven hard gaps.
    [[nodiscard]] double minHardMm() const;
    /// \brief Every hard gap `>= 0`.
    [[nodiscard]] bool passes() const;
};

/// \brief `CarryGaps` of `candidate` for `suit` and `carrier` at `pitches` (each pitch in the
///   order given; `visible` and `screen_share` always at pitch 0, whether or not `pitches` holds
///   it). The carrier's guns are every weapon of category `k_side_arm`, `k_small` or `k_medium`
///   that `carrierTakes(carrier, category)`, ascending. Samples: when `full`, each weapon part of
///   the carry (`weaponPartPoses(carryBox, w, 0, 0, 0, carrier)`) on a 5 x 5 grid per face and
///   the robot guns' parts likewise; otherwise the carry's envelope box alone on 3 x 3 per face
///   (also as the carry box the robot samples are measured against) and the robot parts on 3 x
///   3. A suit without a large carrier has no side -1 cases and `hang.gap_mm` stays +infinity.
///   Pure, deterministic.
/// \pre as `carryBox` for every gun of the carrier; every pitch in [-89, 89].
[[nodiscard]] CarryGaps carryGaps(suit::SuitType suit, weapon::WeaponCategoryType carrier,
                                  CarryCandidate const& candidate, std::span<I32 const> pitches,
                                  bool full);

/// \brief One ranked candidate: its gaps per (suit, hand carrier) in band and out of band, and
///   the rank keys.
struct CarryRanked {
    CarryCandidate candidate;
    /// In-band gaps (the measured pitches with `|pitch| <= k_arm_fire_band_deg`), per (suit, hand
    /// carrier); their `visible` and `screen_share` are the candidate's view.
    std::vector<std::pair<std::pair<suit::SuitType, weapon::WeaponCategoryType>, CarryGaps>> gaps;
    /// Out-of-band gaps (the measured pitches with `|pitch| > k_arm_fire_band_deg`), same order.
    std::vector<std::pair<std::pair<suit::SuitType, weapon::WeaponCategoryType>, CarryGaps>>
        gaps_out;
    int failing_pairs = 0;         ///< (suit, gun) pairs with an in-band hard gap < 0
    int failing_pairs_out = 0;     ///< (suit, gun) pairs with an out-of-band hard gap < 0
    int unseen_pairs = 0;          ///< (suit, gun) pairs not visible at pitch 0
    double max_share = 0.0;        ///< the largest screen share
    double min_hard_mm = 0.0;      ///< the smallest in-band hard gap
    double min_hard_mm_out = 0.0;  ///< the smallest out-of-band hard gap
};

/// \brief The wall-clock seconds of the probe's two stages.
struct CarryStageTimes {
    double stage1_s = 0.0;
    double stage2_s = 0.0;
};

/// \brief The two-stage probe over `suits`; returns stage 2's candidates in the shared ranking's
///   order.
/// \detail Stage 1 measures every `carryGrid` candidate with `carryGaps` (coarse samples, the
///   pitches `k_arm_ready_pitches`) for every suit of `suits` and every hand carrier class
///   (`k_side_arm`, `k_small`, `k_medium`) it has, calling `carryGaps` twice: once on the stage's
///   in-band pitches (`|p| <= k_arm_fire_band_deg`) into `gaps`, once on its out-of-band pitches
///   into `gaps_out`. Stage 2 measures the same way, on the full samples at
///   `k_arm_layout_pitches`, the union of: the 10 best of stage 1's shared ranking; each suit's
///   best of stage 1; stage 1's best "clear at every pitch" candidate (`failing_pairs +
///   failing_pairs_out == 0`, ranked by `unseen_pairs` ascending, `max_share` ascending,
///   `min_hard_mm` descending, then the candidate tuple); and stage 1's best "visible" candidate
///   (`unseen_pairs == 0`, ranked by `failing_pairs`, `failing_pairs_out`, `max_share` ascending,
///   `min_hard_mm` descending, then the candidate tuple), each when it exists. The ranking
///   compares, lexicographically: `failing_pairs` ascending, `unseen_pairs` ascending,
///   `failing_pairs_out` ascending, `max_share` ascending, `min_hard_mm` descending, then
///   `(follow, lateral_mm, drop_mm, back_mm, tilt_deg)` ascending; the shared ranking's keys run
///   over every suit, a suit's ranking's over that suit's gaps alone. So a candidate with fewer
///   in-band failing pairs ranks first whatever its share or margin. `gaps` and `gaps_out` are in
///   suit order of `suits`, then carrier order. When `times` is given it receives each stage's
///   wall-clock time. Deterministic; independent of `threads`.
/// \pre `suits` non-empty, each valid and distinct; `threads >= 1`.
[[nodiscard]] std::vector<CarryRanked> carryProbe(std::span<suit::SuitType const> suits,
                                                  int threads, CarryStageTimes* times = nullptr);

/// \brief Writes the report for `ranked` (in shared order): the header line with the stage
///   timings; the `identity:` line, which measures the default candidate (the held pose) at
///   pitch 0 on full samples for every hand carrier of each suit of `suits` and prints per suit
///   `visible yes` when every carrier is visible and the largest share; shared ranks 1 to 5
///   (fewer when `ranked` is shorter); `best clear at every pitch` (the best entry of `ranked`
///   with `failing_pairs == failing_pairs_out == 0` by the "clear at every pitch" ranking of
///   `carryProbe`) and `best visible` (the best entry with `unseen_pairs == 0` by the "visible"
///   ranking), each `none` when no entry qualifies; then for each suit of `suits` its best entry
///   of `ranked` by that suit's ranking with that suit's keys and lines. A candidate block is the
///   rank line `<label>: drop <mm> back <mm> tilt <deg> lateral <mm> follow <f>: fail <n>
///   fail_out <n> unseen <n> share <s> min <mm> min_out <mm>` followed by two lines per (suit,
///   hand carrier), prefixed `in` with the in-band gaps and `out` with the out-of-band ones.
///   A rank line's printed fail, fail_out, unseen, share, min and min_out are recomputed from the
///   entry's `gaps` and `gaps_out` over the block's suits (a per-suit block uses that suit's
///   keys); the "best clear at every pitch" and "best visible" picks use the entries'
///   `CarryRanked` fields, which equal the recomputed shared keys for `carryProbe`'s output.
///   Gaps in mm with one decimal, shares with three.
/// \pre every suit of `suits` appears in every entry's `gaps`.
void printCarryReport(std::FILE* out, std::span<suit::SuitType const> suits,
                      std::span<CarryRanked const> ranked, double stage1_s, double stage2_s);

}  // namespace unbound::tools
