/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// posedSkeleton (animation/skeleton_pose.hpp) against its Doxygen: translation and heading
// covariance within the stated tolerances (origins 1e-6 mm, axes 1e-9).
#include "src/unbound/animation/skeleton_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<double, 3> k_pitches_deg = {-30.0, 0.0, 40.0};
constexpr Length k_origin_tol = 1e-6 * mm;
constexpr double k_axis_tol = 1e-9;

// `suit` with its default loadout holding `slot`, settled, at the view pitch `pitch_deg`.
PlayerState holding(suit::SuitType suit, InventorySlot slot, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    state.live.body.position = {1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    return state;
}

Vec3<Length> feetOf(PlayerState const& state) {
    return Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                        state.live.body.position.z};
}

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_origin_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_origin_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_origin_tol);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(expected.x, actual.x, k_axis_tol);
    EXPECT_NEAR(expected.y, actual.y, k_axis_tol);
    EXPECT_NEAR(expected.z, actual.z, k_axis_tol);
}

// Calls `check(state)` for every suit, every occupied hand slot of its default loadout and every
// pitch of `k_pitches_deg`.
template <typename Check>
void forEveryHold(Check const& check) {
    int holds = 0;
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot :
             {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
              InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            if (defaultLoadout(suit).weapons[static_cast<std::size_t>(slot)] ==
                weapon::WeaponType::k_none) {
                continue;
            }
            for (double const pitch_deg : k_pitches_deg) {
                SCOPED_TRACE(::testing::Message()
                             << suit::name(suit) << " slot " << static_cast<int>(slot) << " pitch "
                             << pitch_deg);
                check(holding(suit, slot, pitch_deg));
                ++holds;
            }
        }
    }
    EXPECT_GE(holds, 3 * 2 * static_cast<int>(k_pitches_deg.size()));
}

TEST(PosedSkeletonTest, TranslatingTheBodyAndTheTargetTranslatesEveryOriginAndNoAxis) {
    forEveryHold([](PlayerState const& here) {
        PlayerState there = here;
        there.live.body.position = {2434 * mm, -1267 * mm, 389 * mm};
        there.live.body.prev_position = there.live.body.position;
        Vec3<Length> const shift = feetOf(there) - feetOf(here);
        WeaponAim const aim = weaponAimOf(here);
        WeaponAim const moved{aim.frame, aim.target + shift};
        SkeletonPose const a = posedSkeleton(here, aim, k_now);
        SkeletonPose const b = posedSkeleton(there, moved, k_now);
        for (std::size_t i = 0; i < a.bones.size(); ++i) {
            SCOPED_TRACE(::testing::Message() << "bone " << i);
            expectPointNear(a.bones[i].origin + shift, b.bones[i].origin);
            expectDirNear(a.bones[i].right, b.bones[i].right);
            expectDirNear(a.bones[i].forward, b.bones[i].forward);
            expectDirNear(a.bones[i].up, b.bones[i].up);
        }
    });
}

TEST(PosedSkeletonTest, TurningTheHeadingRotatesEveryOriginAndAxisAboutTheVerticalThroughTheFeet) {
    forEveryHold([](PlayerState const& base) {
        Vec3<Length> const feet = feetOf(base);
        WeaponAim const aim = weaponAimOf(base);
        SkeletonPose const a = posedSkeleton(base, aim, k_now);
        for (std::uint16_t const turn :
             {std::uint16_t{5000}, std::uint16_t{16384}, std::uint16_t{40000}}) {
            double const angle = yawFromQuantum(turn) - yawFromQuantum(0);
            double const c = std::cos(angle);
            double const s = std::sin(angle);
            auto const rp = [&](Vec3<Length> const& p) {
                Vec3<Length> const d = p - feet;
                return feet + Vec3<Length>{d.x * c - d.y * s, d.x * s + d.y * c, d.z};
            };
            auto const rd = [&](Vec3<double> const& v) {
                return Vec3<double>{v.x * c - v.y * s, v.x * s + v.y * c, v.z};
            };
            PlayerState turned = base;
            turned.live.look.view_yaw = static_cast<std::uint16_t>(base.live.look.view_yaw + turn);
            turned.live.melee.swing_yaw =
                static_cast<std::uint16_t>(base.live.melee.swing_yaw + turn);
            SkeletonPose const b =
                posedSkeleton(turned, WeaponAim{rd(aim.frame), rp(aim.target)}, k_now);
            for (std::size_t i = 0; i < a.bones.size(); ++i) {
                SCOPED_TRACE(::testing::Message() << "turn " << turn << " bone " << i);
                expectPointNear(rp(a.bones[i].origin), b.bones[i].origin);
                expectDirNear(rd(a.bones[i].right), b.bones[i].right);
                expectDirNear(rd(a.bones[i].forward), b.bones[i].forward);
                expectDirNear(rd(a.bones[i].up), b.bones[i].up);
            }
        }
    });
}

}  // namespace
}  // namespace unbound
