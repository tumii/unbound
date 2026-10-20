// The side-arm promise model from its header (animation/sidearm_model.hpp) on the baked joint-limit
// tables: which kinds count toward the promise, the order and determinism of sidearmViolations, and
// two hand-made broken rest rules it must catch. The shipped rest's clearance is measured, not
// asserted here. One suit only: every sidearmViolations call takes seconds.
#include "src/unbound/animation/sidearm_model.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/modelling/suit/sidearm_harness.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr suit::SuitType k_suit = suit::SuitType::k_light;

JointLimitTable const& baked() {
    static std::optional<JointLimitTable> const k_table = [] {
        std::string const path =
            "src/unbound/animation/joint_limits_" + std::string(suit::name(k_suit)) + ".jlt";
        std::ifstream in(path, std::ios::binary);
        EXPECT_TRUE(in.good()) << path;
        std::vector<char> chars((std::istreambuf_iterator<char>(in)),
                                std::istreambuf_iterator<char>());
        std::vector<std::byte> bytes(chars.size());
        std::memcpy(bytes.data(), chars.data(), chars.size());
        return parseJointLimitTable(std::span<std::byte const>(bytes));
    }();
    EXPECT_TRUE(k_table.has_value());
    return *k_table;
}

auto key(SidearmViolation const& v) {
    return std::tuple{v.case_kind, v.partner, v.sidearm, v.pitch_deg, v.progress, v.kind};
}

auto group(SidearmViolation const& v) {
    return std::tuple{v.case_kind, v.partner, v.sidearm, v.pitch_deg, v.kind};
}

SidearmViolation ofKind(SidearmViolationKind kind) {
    return SidearmViolation{.case_kind = SidearmCaseKind::k_rest,
                            .partner = weapon::WeaponType::k_none,
                            .sidearm = weapon::WeaponType::k_none,
                            .pitch_deg = 0,
                            .progress = 0.0,
                            .kind = kind,
                            .depth = 1.0};
}

TEST(SidearmViolationAssertedTest, IsFalseExactlyForTheTransitHandOverAndTubeKinds) {
    for (SidearmViolationKind const k :
         {SidearmViolationKind::k_gun_body, SidearmViolationKind::k_gun_arm,
          SidearmViolationKind::k_gun_hand, SidearmViolationKind::k_gun_gun,
          SidearmViolationKind::k_strap, SidearmViolationKind::k_limits,
          SidearmViolationKind::k_limb, SidearmViolationKind::k_reach,
          SidearmViolationKind::k_uneven, SidearmViolationKind::k_long,
          SidearmViolationKind::k_gun_head, SidearmViolationKind::k_gun_view}) {
        EXPECT_TRUE(sidearmViolationAsserted(ofKind(k))) << static_cast<int>(k);
    }
    EXPECT_FALSE(sidearmViolationAsserted(ofKind(SidearmViolationKind::k_gun_transit)));
    for (SidearmCaseKind const c : {SidearmCaseKind::k_draw, SidearmCaseKind::k_put_away}) {
        for (SidearmViolationKind const k :
             {SidearmViolationKind::k_limits, SidearmViolationKind::k_uneven}) {
            for (I32 const pitch :
                 {k_sidearm_steep_pitch_deg, 75, 89, -k_sidearm_steep_pitch_deg, -75, -89}) {
                SidearmViolation v = ofKind(k);
                v.case_kind = c;
                v.pitch_deg = pitch;
                EXPECT_FALSE(sidearmViolationAsserted(v)) << pitch;
            }
            SidearmViolation v = ofKind(k);
            v.case_kind = c;
            v.pitch_deg = k_sidearm_steep_pitch_deg - 1;
            EXPECT_TRUE(sidearmViolationAsserted(v));
        }
    }
    EXPECT_FALSE(sidearmViolationAsserted(ofKind(SidearmViolationKind::k_handover)));
    EXPECT_FALSE(sidearmViolationAsserted(ofKind(SidearmViolationKind::k_gun_tube)));
}

TEST(SidearmViolationsTest, AreSortedOnePerGroupAndDeterministic) {
    std::vector<SidearmViolation> const a = sidearmViolations(baked(), k_suit);
    std::vector<SidearmViolation> const b = sidearmViolations(baked(), k_suit);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(key(a[i]), key(b[i])) << i;
        EXPECT_EQ(a[i].depth, b[i].depth) << i;
    }
    EXPECT_TRUE(std::is_sorted(a.begin(), a.end(),
                               [](auto const& x, auto const& y) { return key(x) < key(y); }));
    for (std::size_t i = 1; i < a.size(); ++i) {
        EXPECT_NE(group(a[i - 1]), group(a[i])) << i;
    }
    for (SidearmViolation const& v : a) {
        if (v.kind == SidearmViolationKind::k_handover) {
            EXPECT_EQ(v.case_kind, SidearmCaseKind::k_draw);
            EXPECT_EQ(v.partner, weapon::WeaponType::k_none);
            EXPECT_EQ(v.progress, 1.0);
        }
    }
}

// A transit entry comes only from a sample with a tube gun on its way: a tube switch strictly in
// progress (progress above 0), its partner the small or medium tube gun.
TEST(SidearmViolationsTest, TransitEntriesComeOnlyFromATubeSwitchInProgress) {
    std::vector<SidearmViolation> const vs = sidearmViolations(baked(), k_suit);
    int transits = 0;
    for (SidearmViolation const& v : vs) {
        if (v.kind != SidearmViolationKind::k_gun_transit) continue;
        ++transits;
        EXPECT_GT(v.progress, 0.0) << static_cast<int>(v.case_kind) << " " << v.pitch_deg;
        ASSERT_NE(v.partner, weapon::WeaponType::k_none);
        weapon::WeaponCategoryType const c = weapon::describe(v.partner).category;
        EXPECT_TRUE(c == weapon::WeaponCategoryType::k_small ||
                    c == weapon::WeaponCategoryType::k_medium)
            << static_cast<int>(v.case_kind) << " " << v.pitch_deg;
    }
    std::printf("[measured] k_gun_transit entries on %s: %d\n", suit::name(k_suit).data(),
                transits);
}

// A rest 150 mm ahead of the wrist puts the gun into the hand or the held small gun on the settled
// small-gun rest, where it gives more such entries than the shipped rule.
TEST(SidearmViolationsTest, ARestAheadOfTheWristPutsTheGunIntoTheHandOrTheHeldGun) {
    weapon::WeaponType const s = largestWeaponOf(weapon::WeaponCategoryType::k_small);
    auto const count = [s](std::vector<SidearmViolation> const& vs) {
        return std::count_if(vs.begin(), vs.end(), [s](SidearmViolation const& v) {
            return v.case_kind == SidearmCaseKind::k_rest && v.partner == s && v.progress == 0.0 &&
                   (v.kind == SidearmViolationKind::k_gun_hand ||
                    v.kind == SidearmViolationKind::k_gun_gun);
        });
    };
    SidearmRestRule const rule{.behind_wrist = -150 * mm, .under_forearm = 5 * mm};
    auto const broken = count(sidearmViolations(baked(), k_suit, rule));
    auto const shipped = count(sidearmViolations(baked(), k_suit));
    std::printf("[measured] settled small-gun rest hand/gun entries: shipped %td, broken %td\n",
                shipped, broken);
    EXPECT_GT(broken, shipped);
}

// A rest 60 mm into the forearm puts the gun into the arm.
TEST(SidearmViolationsTest, ARestInsideTheForearmPutsTheGunIntoTheArm) {
    SidearmRestRule const rule{.behind_wrist = 5 * mm, .under_forearm = -60 * mm};
    std::vector<SidearmViolation> const vs = sidearmViolations(baked(), k_suit, rule);
    EXPECT_TRUE(std::any_of(vs.begin(), vs.end(), [](SidearmViolation const& v) {
        return v.kind == SidearmViolationKind::k_gun_arm;
    }));
}

}  // namespace
}  // namespace unbound
