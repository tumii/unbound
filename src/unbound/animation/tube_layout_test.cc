/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The tube measure's adaptive switch shares, its sphere obstacles and other stowed guns, and the
// right arm against the switching gun, on every suit, slot and gun of `tubeSlotGuns`.

#include "src/unbound/animation/tube_layout.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/common/suit/suit_description.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr std::array k_suits{suit::SuitType::k_light, suit::SuitType::k_medium,
                             suit::SuitType::k_heavy};
constexpr std::array k_slots{StowSlot::k_small, StowSlot::k_medium};
constexpr double k_inf = std::numeric_limits<double>::infinity();
// The report's surface sampling; the sphere-only checks use a coarser one (their distance is
// exact).
constexpr double k_sample_mm = 15.0;
constexpr double k_coarse_mm = 40.0;
// Recomputed corner moves agree with the measure's own to this (mm): a gap at the bound is either.
constexpr double k_move_tol_mm = 1e-6;

struct Case {
    suit::SuitType suit;
    StowSlot slot;
    weapon::WeaponType gun;
    TubeLayoutState layout;
    TubeSwitchKeys keys;
};

std::string label(Case const& c) {
    return std::string(suit::name(c.suit)) + " slot " + std::to_string(static_cast<int>(c.slot)) +
           " gun " + std::to_string(static_cast<int>(c.gun));
}

std::vector<Case> cases() {
    std::vector<Case> out;
    for (suit::SuitType const suit : k_suits) {
        for (StowSlot const slot : k_slots) {
            for (weapon::WeaponType const gun : tubeSlotGuns(suit, slot)) {
                std::optional<TubeLayoutState> const l = tubeLayoutState(suit, slot, gun);
                std::optional<TubeSwitchKeys> const k = tubeSwitchKeys(suit, slot, gun);
                if (l.has_value() && k.has_value()) out.push_back({suit, slot, gun, *l, *k});
            }
        }
    }
    return out;
}

double switchMs(suit::SuitType suit) {
    return static_cast<double>(toNanos(suit::describe(suit).slot_switch_duration)) * 1e-6;
}

WeaponAim forwardAim() { return WeaponAim{.frame = {0.0, 1.0, 0.0}, .target = {}}; }

SwitchGunPose poseOn(Case const& c, bool incoming, double share) {
    return incoming
               ? tubeIncomingPoseOn(c.layout.state, forwardAim(), c.layout.slot, c.keys, share)
               : tubeOutgoingPoseOn(c.layout.state, forwardAim(), c.layout.slot, c.keys, share);
}

V mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

// The folded gun box: `weaponFoldedHalfExtents` about the posed box's rear-face centre.
struct FoldedBox {
    V center;
    V right;
    V up;
    V forward;
    V half;  // right, up, forward
};

FoldedBox folded(WeaponBoxPose const& box, weapon::WeaponType gun) {
    V const rear = mmOf(box.center) - box.forward * box.half_extents.z.numerical_value_in(mm);
    V const half = mmOf(weaponFrameVec(weaponFoldedHalfExtents(gun)));
    return {rear + box.forward * half.z, box.right, box.up, box.forward, half};
}

// Corner `k` (bits: right, up, forward sign).
V corner(FoldedBox const& b, int k) {
    double const sr = (k & 1) != 0 ? 1.0 : -1.0;
    double const su = (k & 2) != 0 ? 1.0 : -1.0;
    double const sf = (k & 4) != 0 ? 1.0 : -1.0;
    return b.center + b.right * (sr * b.half.x) + b.up * (su * b.half.y) +
           b.forward * (sf * b.half.z);
}

// The largest move of a sign-matched corner of the folded box between shares `a` and `b`, over
// both paths.
double cornerMove(Case const& c, double a, double b) {
    double most = 0.0;
    for (bool const incoming : {true, false}) {
        FoldedBox const ba = folded(poseOn(c, incoming, a).box, c.gun);
        FoldedBox const bb = folded(poseOn(c, incoming, b).box, c.gun);
        for (int k = 0; k < 8; ++k) most = std::max(most, magnitude(corner(ba, k) - corner(bb, k)));
    }
    return most;
}

// The signed distance of point `p` to the box: negative inside.
double signedBoxDistance(FoldedBox const& b, V const& p) {
    V const d = p - b.center;
    std::array<double, 3> const q{std::abs(dot(d, b.right)) - b.half.x,
                                  std::abs(dot(d, b.up)) - b.half.y,
                                  std::abs(dot(d, b.forward)) - b.half.z};
    double outside = 0.0;
    for (double const v : q) outside += std::max(v, 0.0) * std::max(v, 0.0);
    return std::sqrt(outside) + std::min(std::max({q[0], q[1], q[2]}), 0.0);
}

int gridCount() { return static_cast<int>(std::lround(1.0 / k_tube_sample_share)); }

bool isMainRole(ThrusterRole role) {
    return role == ThrusterRole::k_main_lower || role == ThrusterRole::k_main_upper ||
           role == ThrusterRole::k_main_lower_outer || role == ThrusterRole::k_main_rear;
}

V orbCentre(FrameOffsetMm const& c) {
    return {static_cast<double>(c.right.numerical_value_in(mm)),
            static_cast<double>(c.forward.numerical_value_in(mm)),
            static_cast<double>(c.up.numerical_value_in(mm))};
}

// The least clearance of the folded box to the orbs `pick` selects, at the grid shares of both
// paths.
template <typename Pick>
double gridOrbClearance(Case const& c, Pick const& pick) {
    double least = k_inf;
    int const n = gridCount();
    for (ThrusterGeometry const& pod : suitThrusters(c.suit)) {
        if (!pick(pod.role)) continue;
        double const r = static_cast<double>(pod.radius.numerical_value_in(mm));
        for (int i = 0; i <= n; ++i) {
            double const s = static_cast<double>(i) / n;
            for (bool const incoming : {true, false}) {
                FoldedBox const b = folded(poseOn(c, incoming, s).box, c.gun);
                least = std::min(least, signedBoxDistance(b, orbCentre(pod.center)) - r -
                                            k_tube_gun_inflation_mm);
            }
        }
    }
    return least;
}

// --- tubeSampleShares ---

TEST(TubeSampleSharesTest, AscendFromZeroToOneThroughEveryGridShare) {
    int const n = gridCount();
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        std::vector<double> const s = tubeSampleShares(c.layout, c.keys);
        ASSERT_GE(s.size(), 2U);
        EXPECT_EQ(s.front(), 0.0);
        EXPECT_EQ(s.back(), 1.0);
        for (std::size_t i = 1; i < s.size(); ++i) EXPECT_LT(s[i - 1], s[i]) << "at " << i;
        for (int i = 0; i <= n; ++i) {
            double const g = static_cast<double>(i) / n;
            bool const found =
                std::any_of(s.begin(), s.end(), [&](double v) { return std::abs(v - g) <= 1e-12; });
            EXPECT_TRUE(found) << "grid share " << i << " / " << n;
        }
    }
}

TEST(TubeSampleSharesTest, EveryGapIsAGridGapHalvedAtMostFiveTimes) {
    int const n = gridCount();
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        std::vector<double> const s = tubeSampleShares(c.layout, c.keys);
        for (std::size_t i = 1; i < s.size(); ++i) {
            double const gap = s[i] - s[i - 1];
            bool matched = false;
            for (int j = 0; j <= 5; ++j) {
                if (std::abs(gap - 1.0 / (n * std::pow(2.0, j))) <= 1e-12) matched = true;
            }
            EXPECT_TRUE(matched) << "gap " << gap << " at " << s[i - 1];
        }
    }
}

TEST(TubeSampleSharesTest, NoCornerMovesMoreThanTheBoundInAGapAboveTheFinest) {
    int const n = gridCount();
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        std::vector<double> const s = tubeSampleShares(c.layout, c.keys);
        double const finest = 1.0 / (n * 32.0);
        for (std::size_t i = 1; i < s.size(); ++i) {
            if (s[i] - s[i - 1] <= 1.5 * finest) continue;  // j == 5: may move more
            EXPECT_LE(cornerMove(c, s[i - 1], s[i]), k_tube_sample_move_mm + k_move_tol_mm)
                << "gap [" << s[i - 1] << ", " << s[i] << "]";
        }
    }
}

TEST(TubeSampleSharesTest, AGridGapIsSplitExactlyWhenItsCornersMoveMoreThanTheBound) {
    int const n = gridCount();
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        std::vector<double> const s = tubeSampleShares(c.layout, c.keys);
        for (int i = 0; i < n; ++i) {
            double const a = static_cast<double>(i) / n;
            double const b = static_cast<double>(i + 1) / n;
            bool const split = std::any_of(
                s.begin(), s.end(), [&](double v) { return v > a + 1e-12 && v < b - 1e-12; });
            double const move = cornerMove(c, a, b);
            if (split) {
                EXPECT_GT(move, k_tube_sample_move_mm - k_move_tol_mm) << "grid gap " << i;
            } else {
                EXPECT_LE(move, k_tube_sample_move_mm + k_move_tol_mm) << "grid gap " << i;
            }
        }
    }
}

TEST(TubeSampleSharesTest, IsDeterministic) {
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        EXPECT_EQ(tubeSampleShares(c.layout, c.keys), tubeSampleShares(c.layout, c.keys));
    }
}

TEST(TubeSampleSharesTest, TheFinestGapIsTheGridStepOverThirtyTwo) {
    EXPECT_DOUBLE_EQ(k_tube_sample_share_min * 32.0, k_tube_sample_share);
    EXPECT_GT(k_tube_sample_move_mm, 0.0);
}

// --- measureTubePaths ---

TEST(TubePathsMeasureTest, SharesOrbsStowedGunsAndNoExtraOnEveryGun) {
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        double const d_ms = switchMs(c.suit);
        TubePathMeasure const m = measureTubePaths(c.layout, c.keys, k_sample_mm);
        EXPECT_EQ(m.share_count, tubeSampleShares(c.layout, c.keys).size());
        // The grid shares are samples: the adaptive minimum is at most the grid's.
        EXPECT_LE(m.main_mm, gridOrbClearance(c, isMainRole) + 1e-9);
        EXPECT_LE(m.waist_mm, gridOrbClearance(c, [](ThrusterRole r) {
                                  return r == ThrusterRole::k_waist;
                              }) + 1e-9);
        // No sphere: nothing measured.
        EXPECT_EQ(m.extra_mm, k_inf);
        EXPECT_EQ(m.extra_ms, 0.0);
        EXPECT_FALSE(m.extra_incoming);
        if (std::isinf(m.stowed_gun_mm)) {
            EXPECT_EQ(m.stowed_gun_ms, 0.0);
            EXPECT_FALSE(m.stowed_gun_incoming);
        } else {
            EXPECT_GE(m.stowed_gun_ms, 0.0);
            EXPECT_LE(m.stowed_gun_ms, d_ms);
        }
        std::printf("[measured] %s shares %zu stowed gun %.1f (%s %.1f ms)\n", label(c).c_str(),
                    m.share_count, m.stowed_gun_mm, m.stowed_gun_incoming ? "in" : "out",
                    m.stowed_gun_ms);
    }
}

// The state `measureTubeClearance` measures in, by its stated stand-in rule: the layout's loadout
// plus, in order, a chaingun M (small tube slot, capacity has a medium carrier), a chaingun S
// (medium tube slot, capacity has a small carrier) and the stand-in large gun (capacity has a
// large carrier), each in the first empty numbered position only, dropped when that would move
// `layout.slot` off its tube slot or when no position is empty.
PlayerState standInState(Case const& c) {
    PlayerState state = c.layout.state;
    suit::WeaponCapacity const& cap = suit::describe(c.suit).capacity;
    std::vector<weapon::WeaponType> stand_ins;
    if (c.slot == StowSlot::k_small && cap.medium > 0) {
        stand_ins.push_back(weapon::WeaponType::k_chaingun_m);
    }
    if (c.slot == StowSlot::k_medium && cap.small > 0) {
        stand_ins.push_back(weapon::WeaponType::k_chaingun_s);
    }
    if (cap.large > 0) stand_ins.push_back(tubeStandInLargeGun());
    for (weapon::WeaponType const w : stand_ins) {
        for (auto s = static_cast<int>(InventorySlot::k_weapon_1);
             s <= static_cast<int>(InventorySlot::k_weapon_4); ++s) {
            auto& at = state.spawn.loadout.weapons[static_cast<std::size_t>(s)];
            if (at != weapon::WeaponType::k_none) continue;
            PlayerState trial = state;
            trial.spawn.loadout.weapons[static_cast<std::size_t>(s)] = w;
            if (tubeSlotOf(trial, c.layout.slot) == c.slot) state = trial;
            break;  // only the first empty position is tried
        }
    }
    return state;
}

// Whether another numbered slot of `state` holds a gun on a small, medium or large carrier.
bool hasOtherCountedGun(Case const& c, PlayerState const& state) {
    for (auto s = static_cast<int>(InventorySlot::k_weapon_1);
         s <= static_cast<int>(InventorySlot::k_weapon_4); ++s) {
        auto const slot = static_cast<InventorySlot>(s);
        if (slot == c.layout.slot) continue;
        weapon::WeaponCategoryType const k =
            carrierClass(c.suit, state.spawn.loadout.weapons, slot);
        if (k == weapon::WeaponCategoryType::k_small || k == weapon::WeaponCategoryType::k_medium ||
            k == weapon::WeaponCategoryType::k_large) {
            return true;
        }
    }
    return false;
}

TEST(TubePathsMeasureTest, StowedGunIsInfiniteExactlyWithoutAnotherCountedGun) {
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        bool const other = hasOtherCountedGun(c, standInState(c));
        double const v = measureTubePaths(c.layout, c.keys, k_coarse_mm).stowed_gun_mm;
        if (other) {
            EXPECT_TRUE(std::isfinite(v)) << v;
        } else {
            EXPECT_EQ(v, k_inf);
        }
    }
}

// The first gun of every suit and slot: the sphere checks need no full matrix.
std::vector<Case> firstGuns() {
    std::vector<Case> out;
    for (Case const& c : cases()) {
        if (out.empty() || out.back().suit != c.suit || out.back().slot != c.slot) {
            out.push_back(c);
        }
    }
    return out;
}

TEST(TubePathsMeasureTest, AnEmptyExtraIsTheDefault) {
    for (Case const& c : firstGuns()) {
        SCOPED_TRACE(label(c));
        TubePathMeasure const a = measureTubePaths(c.layout, c.keys, k_coarse_mm);
        TubePathMeasure const b =
            measureTubePaths(c.layout, c.keys, k_coarse_mm, std::span<TubeObstacleSphere const>{});
        EXPECT_EQ(b.extra_mm, k_inf);
        EXPECT_EQ(a.body_mm, b.body_mm);
        EXPECT_EQ(a.main_mm, b.main_mm);
        EXPECT_EQ(a.waist_mm, b.waist_mm);
        EXPECT_EQ(a.stowed_gun_mm, b.stowed_gun_mm);
        EXPECT_EQ(a.held_step_mm, b.held_step_mm);
        EXPECT_EQ(a.share_count, b.share_count);
    }
}

TEST(TubePathsMeasureTest, ASphereOnTheBoxSurfaceMeetsItByItsRadiusAndTheInflation) {
    for (Case const& c : firstGuns()) {
        SCOPED_TRACE(label(c));
        double const d_ms = switchMs(c.suit);
        FoldedBox const b = folded(poseOn(c, true, 0.0).box, c.gun);
        std::array const extra{TubeObstacleSphere{corner(b, 7), 10.0}};
        TubePathMeasure const m = measureTubePaths(c.layout, c.keys, k_coarse_mm, extra);
        EXPECT_LE(m.extra_mm, -10.0 - k_tube_gun_inflation_mm + 1e-9);
        EXPECT_GE(m.extra_ms, 0.0);
        EXPECT_LE(m.extra_ms, d_ms);
        // A sphere changes no other clearance.
        TubePathMeasure const none = measureTubePaths(c.layout, c.keys, k_coarse_mm);
        EXPECT_EQ(m.body_mm, none.body_mm);
        EXPECT_EQ(m.main_mm, none.main_mm);
        EXPECT_EQ(m.stowed_gun_mm, none.stowed_gun_mm);
    }
}

TEST(TubePathsMeasureTest, ASphereFarToTheRightIsClearAndMeasured) {
    for (Case const& c : firstGuns()) {
        SCOPED_TRACE(label(c));
        double const d_ms = switchMs(c.suit);
        std::array const extra{TubeObstacleSphere{V{2000.0, 0.0, 1000.0}, 10.0}};
        TubePathMeasure const m = measureTubePaths(c.layout, c.keys, k_coarse_mm, extra);
        EXPECT_GT(m.extra_mm, 0.0);
        EXPECT_TRUE(std::isfinite(m.extra_mm));
        EXPECT_GE(m.extra_ms, 0.0);
        EXPECT_LE(m.extra_ms, d_ms);
    }
}

// --- measureTubeRightArm ---

TEST(TubeRightArmTest, BothCapsulesAreMeasuredWithinTheSwitchAndNeverWhileTheRightHandHolds) {
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        double const d_ms = switchMs(c.suit);
        TubeRightArmClearance const r = measureTubeRightArm(c.layout, k_sample_mm);
        std::printf("[measured] %s right arm upper %.1f (%s %.1f ms) forearm %.1f (%s %.1f ms)\n",
                    label(c).c_str(), r.upper_arm_mm, r.upper_arm_incoming ? "in" : "out",
                    r.upper_arm_ms, r.forearm_mm, r.forearm_incoming ? "in" : "out", r.forearm_ms);
        EXPECT_TRUE(std::isfinite(r.upper_arm_mm));
        EXPECT_TRUE(std::isfinite(r.forearm_mm));
        for (auto const& [ms, incoming] : {std::pair{r.upper_arm_ms, r.upper_arm_incoming},
                                           std::pair{r.forearm_ms, r.forearm_incoming}}) {
            EXPECT_GE(ms, 0.0);
            EXPECT_LE(ms, d_ms);
            EXPECT_NE(poseOn(c, incoming, ms / d_ms).holder, Holder::k_right_hand)
                << (incoming ? "in " : "out ") << ms << " ms";
        }
    }
}

// measureTubeRightArm's promise on the shipped rows: the switching gun keeps clear of the right
// upper arm and the forearm's elbow half on every suit, slot and gun.
TEST(TubeRightArmTest, TheGunKeepsClearOfTheRightArmOnEveryShippedRow) {
    int checked = 0;
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        TubeRightArmClearance const r = measureTubeRightArm(c.layout, k_sample_mm);
        EXPECT_GE(r.upper_arm_mm, 0.0);
        EXPECT_GE(r.forearm_mm, 0.0);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// --- measureTubeRightArm, keys overload ---

TEST(TubeRightArmKeysTest, TheTablesKeysGiveTheTwoArgumentResultExactly) {
    int checked = 0;
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        TubeRightArmClearance const a = measureTubeRightArm(c.layout, k_sample_mm);
        TubeRightArmClearance const b = measureTubeRightArm(c.layout, c.keys, k_sample_mm);
        EXPECT_EQ(b.upper_arm_mm, a.upper_arm_mm);
        EXPECT_EQ(b.upper_arm_ms, a.upper_arm_ms);
        EXPECT_EQ(b.upper_arm_incoming, a.upper_arm_incoming);
        EXPECT_EQ(b.forearm_mm, a.forearm_mm);
        EXPECT_EQ(b.forearm_ms, a.forearm_ms);
        EXPECT_EQ(b.forearm_incoming, a.forearm_incoming);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// A candidate row (the shipped one with the slot's lift 40 mm longer; hand-over and
// take-over unchanged, so the precondition holds): every figure is a distance or +inf and every
// time lies within the switch.
TEST(TubeRightArmKeysTest, ACandidateRowsFiguresAreDistancesAndTimesWithinTheSwitch) {
    int checked = 0;
    for (Case const& c : cases()) {
        SCOPED_TRACE(label(c));
        TubeSuitRow row = k_tube_rows[static_cast<std::size_t>(c.suit)];
        row.slots[static_cast<std::size_t>(c.slot)]->lift += 40 * mm;
        TubeSwitchKeys const keys = tubeSwitchKeysOf(row, c.suit, c.slot, c.gun);
        ASSERT_NE(keys, c.keys);
        TubeRightArmClearance const r = measureTubeRightArm(c.layout, keys, k_sample_mm);
        double const d_ms = switchMs(c.suit);
        for (double const v : {r.upper_arm_mm, r.forearm_mm}) {
            EXPECT_TRUE(std::isfinite(v) || v == k_inf) << v;
        }
        for (double const ms : {r.upper_arm_ms, r.forearm_ms}) {
            EXPECT_GE(ms, 0.0);
            EXPECT_LE(ms, d_ms);
        }
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// --- measureTubeArmGun ---

// The layout with `arm` in its arm slot.
TubeLayoutState withArmGun(TubeLayoutState layout, weapon::WeaponType arm) {
    layout.state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm;
    return layout;
}

void expectSame(TubeArmGunClearance const& a, TubeArmGunClearance const& b) {
    EXPECT_EQ(a.gun_mm, b.gun_mm);
    EXPECT_EQ(a.gun_ms, b.gun_ms);
    EXPECT_EQ(a.gun_incoming, b.gun_incoming);
}

bool isImpaler(weapon::WeaponType w) {
    return w == weapon::WeaponType::k_impaler_s || w == weapon::WeaponType::k_imploder_s;
}

std::string armLabel(Case const& c, weapon::WeaponType arm) {
    return label(c) + " arm " + std::to_string(static_cast<int>(arm));
}

void logArmGun(Case const& c, weapon::WeaponType arm, TubeArmGunClearance const& r) {
    std::printf("[measured] %s gun %.1f (%s %.2f ms)\n", armLabel(c, arm).c_str(), r.gun_mm,
                r.gun_incoming ? "in" : "out", r.gun_ms);
}

// The heavy's promise, full matrix: every tube gun on both slots against every utility-arm gun is
// clear, but the two impalers on the medium slot, a recorded deviation of at most 15 mm (0.5 mm
// slack). Every result is a finite distance at a time within the switch.
TEST(TubeArmGunTest, OnTheHeavyEveryTubeGunClearsEveryHangingArmGunButTheRecordedImpalers) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    double const d_ms = switchMs(heavy);
    int checked = 0;
    for (Case const& c : cases()) {
        if (c.suit != heavy) continue;
        for (weapon::WeaponType const arm : armGunSet(heavy, +1)) {
            SCOPED_TRACE(armLabel(c, arm));
            TubeArmGunClearance const r = measureTubeArmGun(c.layout, c.keys, k_sample_mm, arm);
            logArmGun(c, arm, r);
            EXPECT_TRUE(std::isfinite(r.gun_mm)) << r.gun_mm;
            EXPECT_GE(r.gun_ms, 0.0);
            EXPECT_LE(r.gun_ms, d_ms);
            double const floor = c.slot == StowSlot::k_medium && isImpaler(arm) ? -15.5 : 0.0;
            EXPECT_GE(r.gun_mm, floor);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// The light's and the medium's promise: the medium clears every hanging arm gun on both slots;
// the light clears every one but the two impalers, a recorded deviation of at most 10 mm (0.5 mm
// slack). Every result is a finite distance at a time within the switch, and logged.
TEST(TubeArmGunTest, TheMediumClearsEveryArmGunAndTheLightAllButTheImpalersWithinTenMm) {
    int checked = 0;
    for (Case const& c : cases()) {
        if (c.suit == suit::SuitType::k_heavy) continue;
        double const d_ms = switchMs(c.suit);
        for (weapon::WeaponType const arm : armGunSet(c.suit, +1)) {
            SCOPED_TRACE(armLabel(c, arm));
            TubeArmGunClearance const r = measureTubeArmGun(c.layout, c.keys, k_sample_mm, arm);
            logArmGun(c, arm, r);
            EXPECT_TRUE(std::isfinite(r.gun_mm)) << r.gun_mm;
            EXPECT_GE(r.gun_ms, 0.0);
            EXPECT_LE(r.gun_ms, d_ms);
            double const floor = c.suit == suit::SuitType::k_light && isImpaler(arm) ? -10.5 : 0.0;
            EXPECT_GE(r.gun_mm, floor);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(TubeArmGunTest, IsDeterministic) {
    for (Case const& c : firstGuns()) {
        SCOPED_TRACE(label(c));
        weapon::WeaponType const arm = armGunSet(c.suit, +1).front();
        expectSame(measureTubeArmGun(c.layout, c.keys, k_coarse_mm, arm),
                   measureTubeArmGun(c.layout, c.keys, k_coarse_mm, arm));
    }
}

// Whatever the layout's arm slot holds (nothing, the measured gun or another arm gun) is replaced.
TEST(TubeArmGunTest, DoesNotDependOnWhatTheLayoutsArmSlotHolds) {
    for (Case const& c : firstGuns()) {
        SCOPED_TRACE(label(c));
        std::span<weapon::WeaponType const> const set = armGunSet(c.suit, +1);
        ASSERT_GE(set.size(), 2U);
        weapon::WeaponType const arm = set.front();
        TubeArmGunClearance const base = measureTubeArmGun(
            withArmGun(c.layout, weapon::WeaponType::k_none), c.keys, k_coarse_mm, arm);
        for (weapon::WeaponType const held : {arm, set.back()}) {
            SCOPED_TRACE("held " + std::to_string(static_cast<int>(held)));
            expectSame(measureTubeArmGun(withArmGun(c.layout, held), c.keys, k_coarse_mm, arm),
                       base);
        }
    }
}

// The arm-slot gun is not part of `stowed_gun_mm`: measureTubePaths ignores the arm slot.
TEST(TubePathsMeasureTest, IsUnchangedByAGunInTheArmSlot) {
    for (Case const& c : firstGuns()) {
        SCOPED_TRACE(label(c));
        TubePathMeasure const a =
            measureTubePaths(withArmGun(c.layout, weapon::WeaponType::k_none), c.keys, k_coarse_mm);
        TubePathMeasure const b = measureTubePaths(
            withArmGun(c.layout, armGunSet(c.suit, +1).front()), c.keys, k_coarse_mm);
        EXPECT_EQ(a.stowed_gun_mm, b.stowed_gun_mm);
        EXPECT_EQ(a.stowed_gun_ms, b.stowed_gun_ms);
        EXPECT_EQ(a.stowed_gun_incoming, b.stowed_gun_incoming);
        EXPECT_EQ(a.body_mm, b.body_mm);
        EXPECT_EQ(a.main_mm, b.main_mm);
        EXPECT_EQ(a.share_count, b.share_count);
    }
}

// measureTubePaths' promise on the heavy: no switching gun meets a stowed gun on either slot.
TEST(TubePathsMeasureTest, OnTheHeavyNoSwitchingGunMeetsAStowedGun) {
    int checked = 0;
    for (Case const& c : cases()) {
        if (c.suit != suit::SuitType::k_heavy) continue;
        SCOPED_TRACE(label(c));
        EXPECT_GE(measureTubePaths(c.layout, c.keys, k_sample_mm).stowed_gun_mm, 0.0);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

// End to end: the heavy's medium chaingun switches clear of the hanging railgun and of its stowed
// guns, and the heavy's hang has no violation.
TEST(HandoverLargeHangSmokeTest, TheHeavysMediumChaingunSwitchesClearOfTheHangingRailgun) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    weapon::WeaponType const gun = weapon::WeaponType::k_chaingun_m;
    std::optional<TubeLayoutState> const layout = tubeLayoutState(heavy, StowSlot::k_medium, gun);
    std::optional<TubeSwitchKeys> const keys = tubeSwitchKeys(heavy, StowSlot::k_medium, gun);
    ASSERT_TRUE(layout.has_value());
    ASSERT_TRUE(keys.has_value());
    EXPECT_GE(measureTubeArmGun(*layout, *keys, k_sample_mm, weapon::WeaponType::k_railgun).gun_mm,
              0.0);
    EXPECT_GE(measureTubePaths(*layout, *keys, k_sample_mm).stowed_gun_mm, 0.0);
    EXPECT_TRUE(armHangViolations(suitArmLayout(heavy), heavy).empty());
}

}  // namespace
}  // namespace unbound
