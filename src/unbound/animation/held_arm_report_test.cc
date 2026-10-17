// animation/held_arm_model.hpp's sets and report, from the header's contract: the driven set's
// size, order and labels; heldCases' counts and settled cases; heldArmReport's determinism and
// sort order; the report on hand-made mounts (a mount far out of reach lets the right hand go, an
// inward or left-of-centre mount breaks the arm); the greenlight on a table that blocks every arm
// direction; and the held gun's arm clearance on a pitch sweep finer than the report's grid.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using Category = weapon::WeaponCategoryType;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::size_t k_pitch_count = 37;  // k_arm_layout_pitches

std::vector<std::byte> readBaked(suit::SuitType suit) {
    std::string const path =
        "src/unbound/animation/joint_limits_" + std::string(suit::name(suit)) + ".jlt";
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    return bytes;
}

JointLimitTable const& baked(suit::SuitType suit) {
    static std::array<std::optional<JointLimitTable>, 3> tables;
    std::optional<JointLimitTable>& t = tables[toUnderlying(suit)];
    if (!t) {
        std::vector<std::byte> const bytes = readBaked(suit);
        t = parseJointLimitTable(std::span<std::byte const>(bytes));
    }
    EXPECT_TRUE(t.has_value()) << suit::name(suit);
    return *t;
}

bool handHeld(Category c) {
    return c == Category::k_side_arm || c == Category::k_small || c == Category::k_medium;
}

std::size_t capacityOf(suit::SuitType suit, Category c) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    switch (c) {
        case Category::k_side_arm:
            return cap.sidearm;
        case Category::k_small:
            return cap.small;
        case Category::k_medium:
            return cap.medium;
        case Category::k_large:
            return cap.large;
        default:
            return 0;
    }
}

// The guns heldCases holds on carrier `c`: every hand-held weapon ranked at or below `c`.
std::vector<weapon::WeaponType> gunsOn(Category c) {
    std::vector<weapon::WeaponType> guns;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        Category const own = weapon::category(w);
        if (handHeld(own) && toUnderlying(own) <= toUnderlying(c)) guns.push_back(w);
    }
    return guns;
}

std::string caseName(HeldArmCase const& c) {
    return std::string(weapon::name(c.weapon)) + " carrier " +
           std::to_string(static_cast<int>(c.carrier)) + " " + c.driven.label +
           (c.laser ? " laser" : "");
}

auto caseKey(HeldArmCase const& c) {
    return std::make_tuple(toUnderlying(c.carrier), toUnderlying(c.weapon),
                           toUnderlying(c.driven.family), c.driven.pitch_deg, c.driven.label,
                           c.laser);
}

bool sameCase(HeldArmCase const& a, HeldArmCase const& b) { return caseKey(a) == caseKey(b); }

std::size_t rightArmEntries(HeldArmReport const& report, HeldArmViolationKind kind) {
    return static_cast<std::size_t>(std::count_if(
        report.violations.begin(), report.violations.end(),
        [&](HeldArmViolation const& v) { return v.arm == BodySide::k_right && v.kind == kind; }));
}

TEST(DrivenMotionSetTest, HasTheDocumentedSizeFamilyOrderAndUniqueLabels) {
    for (suit::SuitType const suit : k_suits) {
        auto const [weapons, slot] =
            placedOn(suit, weapon::WeaponType::k_pistol, Category::k_side_arm);
        std::vector<DrivenMotion> const set = drivenMotionSet(suit, weapons, slot);
        ASSERT_EQ(set.size(), 1296U) << suit::name(suit);
        std::array<std::size_t, 5> per_family{};
        std::set<std::string> labels;
        for (std::size_t i = 0; i < set.size(); ++i) {
            DrivenMotion const& d = set[i];
            ++per_family[toUnderlying(d.family)];
            EXPECT_TRUE(labels.insert(d.label).second) << "duplicate label " << d.label;
            if (i > 0) {
                EXPECT_LE(toUnderlying(set[i - 1].family), toUnderlying(d.family)) << d.label;
            }
            EXPECT_EQ(d.state.spawn.suit_type, suit);
            EXPECT_EQ(d.state.live.slots.current, static_cast<std::uint8_t>(slot));
            EXPECT_EQ(d.state.spawn.loadout.weapons, weapons);
            char const* const prefix[] = {"standing ", "walking ", "skiing ", "airborne ",
                                          "crouch "};
            EXPECT_EQ(d.label.rfind(prefix[toUnderlying(d.family)], 0), 0U) << d.label;
            EXPECT_NE(d.label.find("pitch " + std::to_string(static_cast<int>(d.pitch_deg))),
                      std::string::npos)
                << d.label;
        }
        EXPECT_EQ(per_family, (std::array<std::size_t, 5>{9, 1152, 36, 96, 3}));
    }
}

TEST(DrivenMotionSetTest, IsDeterministic) {
    auto const [weapons, slot] =
        placedOn(suit::SuitType::k_medium, weapon::WeaponType::k_thumper, Category::k_small);
    std::vector<DrivenMotion> const a = drivenMotionSet(suit::SuitType::k_medium, weapons, slot);
    std::vector<DrivenMotion> const b = drivenMotionSet(suit::SuitType::k_medium, weapons, slot);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].label, b[i].label);
        EXPECT_EQ(a[i].pitch_deg, b[i].pitch_deg);
        EXPECT_EQ(a[i].aim.frame.x, b[i].aim.frame.x);
        EXPECT_EQ(a[i].aim.frame.y, b[i].aim.frame.y);
        EXPECT_EQ(a[i].aim.frame.z, b[i].aim.frame.z);
    }
}

// k_search: per gun on each hand-held carrier class the suit has, every layout pitch ascending,
// laser off then on. k_full adds the eased band per steadied gun, the eased grip band 2.5 degrees
// above each gun's grip top, and the driven set (but its standing family) for the largest small,
// the largest medium and the side-arm pistol.
TEST(HeldCasesTest, CountsAreTheDocumentedOnes) {
    for (suit::SuitType const suit : k_suits) {
        std::size_t search = 0;
        std::size_t band = 0;
        std::size_t driven_guns = 0;
        for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            if (capacityOf(suit, c) == 0) continue;
            for (weapon::WeaponType const w : gunsOn(c)) {
                search += k_pitch_count * 2;
                if (gripPitchTop(suit, w) + 2.5 <= 89.0) band += 2;
                if (c == Category::k_side_arm) continue;
                SteadyPitchInterval const iv = steadyPitchInterval(suit, w);
                if (iv.min_deg > iv.max_deg) continue;
                for (double const p : {iv.min_deg + 2.5, iv.max_deg - 2.5}) {
                    double const weight = steadyPitchWeight(iv, p);
                    if (p >= -89.0 && p <= 89.0 && weight > 0.0 && weight < 1.0) band += 2;
                }
            }
            ++driven_guns;  // the largest of a small or medium class, the pistol on the side arm
        }
        std::vector<HeldArmCase> const s = heldCases(suit, HeldCaseSet::k_search);
        EXPECT_EQ(s.size(), search) << suit::name(suit);
        std::vector<HeldArmCase> const f = heldCases(suit, HeldCaseSet::k_full);
        // The guns with driven (non-standing) cases. The header names the largest small and
        // medium gun and the side-arm pistol; whether the largest side-arm gun is one too is not
        // stated unambiguously, so the count is checked against the guns actually driven.
        std::set<std::pair<Category, weapon::WeaponType>> driven;
        for (HeldArmCase const& c : f) {
            if (c.driven.family != HeldMotionFamily::k_standing)
                driven.insert({c.carrier, c.weapon});
        }
        EXPECT_TRUE(driven.contains({Category::k_side_arm, weapon::WeaponType::k_pistol}));
        for (Category const c : {Category::k_small, Category::k_medium}) {
            if (capacityOf(suit, c) == 0) continue;
            EXPECT_TRUE(driven.contains({c, largestWeaponOf(c)})) << suit::name(suit);
        }
        EXPECT_GE(driven.size(), driven_guns);
        EXPECT_LE(driven.size(), driven_guns + 1);
        EXPECT_EQ(f.size(), search + band + (driven.size() * (1296 - 9) * 2)) << suit::name(suit);
    }
}

TEST(HeldCasesTest, SearchCasesAreSettledStandingAtAscendingLayoutPitchesLaserOffThenOn) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<HeldArmCase> const s = heldCases(suit, HeldCaseSet::k_search);
        ASSERT_EQ(s.size() % (k_pitch_count * 2), 0U);
        for (std::size_t g = 0; g < s.size(); g += k_pitch_count * 2) {
            for (std::size_t k = 0; k < k_pitch_count * 2; ++k) {
                HeldArmCase const& c = s[g + k];
                EXPECT_EQ(c.weapon, s[g].weapon);
                EXPECT_EQ(c.carrier, s[g].carrier);
                EXPECT_EQ(c.laser, k >= k_pitch_count) << caseName(c);
                EXPECT_EQ(c.driven.family, HeldMotionFamily::k_standing);
                EXPECT_EQ(c.driven.pitch_deg, k_arm_layout_pitches[k % k_pitch_count]);
                EXPECT_EQ(
                    c.driven.label,
                    "standing pitch " + std::to_string(k_arm_layout_pitches[k % k_pitch_count]));
                EXPECT_FALSE(c.driven.state.live.slots.switched_at.has_value()) << caseName(c);
                EXPECT_EQ(c.driven.state.live.look.laser_on, c.laser) << caseName(c);
                auto const [weapons, slot] = placedOn(suit, c.weapon, c.carrier);
                EXPECT_EQ(c.driven.state.spawn.loadout.weapons, weapons);
                EXPECT_EQ(c.driven.state.live.slots.current, static_cast<std::uint8_t>(slot));
                EXPECT_EQ(carrierClass(suit, weapons, slot), c.carrier);
            }
        }
    }
}

TEST(HeldArmReportTest, IsDeterministicAndSortedByCaseThenArmThenKind) {
    for (suit::SuitType const suit : k_suits) {
        // A mount pair that breaks the right arm, so the report has entries to order.
        FrameOffsetMm hand = firingOffset(suit, FiringMount::k_hand);
        FrameOffsetMm sidearm = firingOffset(suit, FiringMount::k_sidearm);
        hand.right = -hand.right;
        sidearm.right = -sidearm.right;
        HeldArmReport const a =
            heldArmReportFor(baked(suit), suit, HeldCaseSet::k_search, hand, sidearm);
        HeldArmReport const b =
            heldArmReportFor(baked(suit), suit, HeldCaseSet::k_search, hand, sidearm);
        ASSERT_EQ(a.violations.size(), b.violations.size());
        ASSERT_EQ(a.greenlit.size(), b.greenlit.size());
        EXPECT_GT(a.violations.size(), 0U) << suit::name(suit);
        for (std::size_t i = 0; i < a.violations.size(); ++i) {
            HeldArmViolation const& x = a.violations[i];
            HeldArmViolation const& y = b.violations[i];
            EXPECT_TRUE(sameCase(x.where, y.where));
            EXPECT_EQ(x.arm, y.arm);
            EXPECT_EQ(x.kind, y.kind);
            EXPECT_EQ(x.depth_mm, y.depth_mm);
            EXPECT_GE(x.depth_mm, 0.0);
            if (x.kind == HeldArmViolationKind::k_limits) EXPECT_EQ(x.depth_mm, 0.0);
            if (i == 0) continue;
            HeldArmViolation const& p = a.violations[i - 1];
            auto const key = [](HeldArmViolation const& v) {
                return std::tuple_cat(caseKey(v.where),
                                      std::make_tuple(toUnderlying(v.arm), toUnderlying(v.kind)));
            };
            EXPECT_LT(key(p), key(x)) << caseName(x.where);  // strictly: one entry per kind
        }
        for (std::size_t i = 0; i < a.greenlit.size(); ++i) {
            EXPECT_TRUE(sameCase(a.greenlit[i], b.greenlit[i]));
            if (i > 0) EXPECT_LT(caseKey(a.greenlit[i - 1]), caseKey(a.greenlit[i]));
        }
    }
}

// A mount far ahead of the body puts the grip out of the right arm's comfortable reach: the right
// hand lets the grip go (settledHoldArms' eased grip), so no arm enters the gun, and every case
// lists a right-arm k_reach entry (the hand off the grip), so such a mount scores worse.
TEST(HeldArmReportTest, AMountFarOutOfReachLetsTheRightHandGoAndIsReportedAsReach) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm hand = firingOffset(suit, FiringMount::k_hand);
        FrameOffsetMm sidearm = firingOffset(suit, FiringMount::k_sidearm);
        hand.forward += 1500 * mm;
        sidearm.forward += 1500 * mm;
        HeldArmReport const report =
            heldArmReportFor(baked(suit), suit, HeldCaseSet::k_search, hand, sidearm);
        EXPECT_EQ(rightArmEntries(report, HeldArmViolationKind::k_reach),
                  heldCases(suit, HeldCaseSet::k_search).size())
            << suit::name(suit);
        EXPECT_EQ(rightArmEntries(report, HeldArmViolationKind::k_arm_gun), 0U) << suit::name(suit);
        for (HeldArmViolation const& v : report.violations) {
            if (v.kind == HeldArmViolationKind::k_reach) {
                // Beyond comfortable reach: the depth is the grip's positive excess.
                EXPECT_GT(v.depth_mm, 0.0) << caseName(v.where);
            }
        }
    }
}

// A mount moved inward and down, and one left of the centre line, cross the right arm over the
// body or into the gun: the report lists right-arm limit, limb or arm-gun entries.
TEST(HeldArmReportTest, InwardAndLeftOfCentreMountsBreakTheRightArm) {
    for (suit::SuitType const suit : k_suits) {
        FrameOffsetMm const row_hand = firingOffset(suit, FiringMount::k_hand);
        FrameOffsetMm const row_sidearm = firingOffset(suit, FiringMount::k_sidearm);
        FrameOffsetMm inward_hand = row_hand;
        FrameOffsetMm inward_sidearm = row_sidearm;
        inward_hand.right = 5 * mm;
        inward_sidearm.right = 5 * mm;
        inward_hand.up -= 150 * mm;
        inward_sidearm.up -= 150 * mm;
        inward_hand.forward = row_hand.forward / 3;
        inward_sidearm.forward = row_sidearm.forward / 3;
        FrameOffsetMm left_hand = row_hand;
        FrameOffsetMm left_sidearm = row_sidearm;
        left_hand.right = -row_hand.right - (150 * mm);
        left_sidearm.right = -row_sidearm.right - (150 * mm);
        for (auto const& [name, hand, sidearm] :
             {std::make_tuple("inward and down", inward_hand, inward_sidearm),
              std::make_tuple("left of centre", left_hand, left_sidearm)}) {
            HeldArmReport const report =
                heldArmReportFor(baked(suit), suit, HeldCaseSet::k_search, hand, sidearm);
            std::size_t const broken = rightArmEntries(report, HeldArmViolationKind::k_limits) +
                                       rightArmEntries(report, HeldArmViolationKind::k_limb) +
                                       rightArmEntries(report, HeldArmViolationKind::k_arm_gun);
            EXPECT_GT(broken, 0U) << suit::name(suit) << " " << name;
        }
    }
}

// With a table that blocks every arm direction, every checked arm is outside the table: it is
// either listed k_limits or its case is greenlit (each case at most once). At level aim without
// the laser the right hand grips, so each such case is one or the other.
TEST(HeldArmReportTest, OnATableThatBlocksEveryArmDirectionEachGrippingCaseIsLimitsOrGreenlit) {
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable blocked = baked(suit);
        std::size_t roots = 1;
        for (std::uint16_t const n : blocked.arm.root_counts) roots *= n;
        blocked.arm.nodes.assign(roots, limitNode(LimitNodeState::k_blocked, 0));
        HeldArmReport const report = heldArmReport(blocked, suit, HeldCaseSet::k_search);
        HeldArmReport const own = heldArmReport(baked(suit), suit, HeldCaseSet::k_search);
        EXPECT_GE(rightArmEntries(report, HeldArmViolationKind::k_limits) + report.greenlit.size(),
                  rightArmEntries(own, HeldArmViolationKind::k_limits) + own.greenlit.size());
        for (std::size_t i = 1; i < report.greenlit.size(); ++i) {
            EXPECT_FALSE(sameCase(report.greenlit[i - 1], report.greenlit[i]));
        }
        int checked = 0;
        for (HeldArmCase const& c : heldCases(suit, HeldCaseSet::k_search)) {
            if (c.laser || c.driven.pitch_deg != 0.0) continue;
            bool const limits = std::any_of(
                report.violations.begin(), report.violations.end(), [&](HeldArmViolation const& v) {
                    return v.arm == BodySide::k_right && v.kind == HeldArmViolationKind::k_limits &&
                           sameCase(v.where, c);
                });
            bool const green = std::any_of(report.greenlit.begin(), report.greenlit.end(),
                                           [&](HeldArmCase const& g) { return sameCase(g, c); });
            EXPECT_TRUE(limits || green) << suit::name(suit) << " " << caseName(c);
            ++checked;
        }
        EXPECT_GT(checked, 0);
    }
}

// The settled hold on the suit's own mounts sends no upper arm, elbow or forearm into the
// held gun at any pitch, on a sweep one degree apart (finer than the report's 5-degree grid).
TEST(HeldArmPoseViolationsTest, NoArmEntersTheHeldGunOnAOneDegreePitchSweep) {
    for (suit::SuitType const suit : k_suits) {
        for (Category const c : {Category::k_side_arm, Category::k_small, Category::k_medium}) {
            if (capacityOf(suit, c) == 0) continue;
            for (weapon::WeaponType const w : gunsOn(c)) {
                auto const [weapons, slot] = placedOn(suit, w, c);
                for (int pitch = -89; pitch <= 89; ++pitch) {
                    PlayerState state;
                    state.spawn.suit_type = suit;
                    state.live.body.position =
                        Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
                    state.live.body.prev_position = state.live.body.position;
                    state.live.body.grounded = true;
                    state.live.look.view_yaw = yawToQuantum(0.0);
                    state.live.look.view_pitch = pitchToQuantum(pitch * k_deg);
                    state.spawn.loadout.weapons = weapons;
                    state.live.slots.current = static_cast<std::uint8_t>(slot);
                    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch * k_deg);
                    WeaponAim const aim =
                        weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
                    BodyMotion const motion = bodyMotionTarget(state, aim);
                    WeaponBoxPose const held = firingWeaponPose(state, aim, slot);
                    HumanArmPoses const arms = settledHoldArms(state, aim, held, motion);
                    for (HeldArmPoseFinding const& f :
                         heldArmPoseViolations(baked(suit), state, aim, motion, arms, held, w, c)) {
                        EXPECT_NE(f.kind, HeldArmViolationKind::k_arm_gun)
                            << suit::name(suit) << " " << weapon::name(w) << " carrier "
                            << static_cast<int>(c) << " pitch " << pitch << " arm "
                            << (f.arm == BodySide::k_left ? "left" : "right") << " depth "
                            << f.depth_mm;
                    }
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
