/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/melee_trail.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

TEST(BuildMeleeTrailTest, RestIsEmpty) {
    PlayerState state;
    state.live.melee.cooldown_remaining = 0 * ns;
    EXPECT_TRUE(buildMeleeTrail(state).empty());
}

TEST(BuildMeleeTrailTest, MidSwingProducesOrderedNonEmptyAlphasEndingAtTheBladePose) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.melee.cooldown_remaining =
        meleeCooldown(weapon::WeaponType::k_sword) - NanosecondI64{toNanos(spec.swing) / 2 * ns};

    std::vector<MeleeTrailSlab> const slabs = buildMeleeTrail(state);
    ASSERT_FALSE(slabs.empty());

    for (MeleeTrailSlab const& slab : slabs) {
        EXPECT_GT(slab.alpha, 0.0f);
        EXPECT_LE(slab.alpha, k_melee_trail_alpha);
        EXPECT_QUANTITY_NEAR(k_melee_trail_half_thickness_mm * mm, slab.pose.half_extents.x,
                             1e-6 * mm);
        Vec3<Length> const pivot =
            eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
        Vec3<Length> const tip = slab.pose.center + slab.pose.forward * slab.pose.half_extents.z;
        EXPECT_QUANTITY_NEAR(spec.range, magnitude(tip - pivot), 1e-6 * mm);
    }

    // Alphas are non-decreasing oldest (index 0) -> newest (last index), i.e. non-increasing
    // newest -> oldest.
    for (std::size_t i = 0; i + 1 < slabs.size(); ++i) {
        EXPECT_LE(slabs[i].alpha, slabs[i + 1].alpha);
    }

    // The newest slab coincides with the blade's own pose at the current arc progress (a_N == a
    // exactly).
    WeaponBoxPose const current_blade = meleeBladePose(state, meleeArcProgress(0.5));
    MeleeTrailSlab const& newest = slabs.back();
    EXPECT_NEAR(newest.pose.forward.x, current_blade.forward.x, 1e-9);
    EXPECT_NEAR(newest.pose.forward.y, current_blade.forward.y, 1e-9);
}

// buildMeleeTrail's own doc: at arc progress a the slabs sit at a_i = a * i / N (i = 1..N), whose
// yaw is y(a) = swing_yaw + half_angle - 2*half_angle*a, strictly decreasing in a -- so, in the
// returned (oldest -> newest) order, every slab's yaw must lie in [current blade yaw, left-end
// yaw) and decrease monotonically from the oldest slab down toward the newest, which sits exactly
// at the current blade yaw.
TEST(BuildMeleeTrailTest, SlabYawsDecreaseMonotonicallyFromTheLeftEndToTheCurrentBladeYaw) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.melee.swing_yaw = 0;
    std::int64_t const arc_half_ns =
        std::llround(static_cast<double>(toNanos(spec.swing)) *
                     (k_melee_grab_end + (1.0 - k_melee_grab_end) / 2));
    state.live.melee.cooldown_remaining =
        meleeCooldown(weapon::WeaponType::k_sword) - NanosecondI64{arc_half_ns * ns};

    std::vector<MeleeTrailSlab> const slabs = buildMeleeTrail(state);
    ASSERT_FALSE(slabs.empty());

    double const left_end_yaw = half_angle;  // a(0), swing_yaw == 0
    double const current_blade_yaw = 0.0;    // y(a == 0.5) == swing_yaw here

    double previous_yaw = left_end_yaw + 1e-6;  // sentinel above every real yaw
    for (MeleeTrailSlab const& slab : slabs) {
        double const yaw = std::atan2(slab.pose.forward.y, slab.pose.forward.x);
        EXPECT_LT(yaw, previous_yaw) << "yaws must strictly decrease oldest -> newest";
        EXPECT_LT(yaw, left_end_yaw + 1e-9) << "no slab may reach the swing's own left end";
        EXPECT_GE(yaw, current_blade_yaw - 1e-9) << "no slab may pass the current blade yaw";
        previous_yaw = yaw;
    }
}

TEST(BuildMeleeTrailTest, EmptyOnceElapsedReachesSwingPlusWindow) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    NanosecondI64 const elapsed =
        spec.swing + NanosecondI64{static_cast<std::int64_t>(k_melee_trail_window_ns) * ns};
    ASSERT_LT(toNanos(elapsed), toNanos(meleeCooldown(weapon::WeaponType::k_sword)));
    state.live.melee.cooldown_remaining = meleeCooldown(weapon::WeaponType::k_sword) - elapsed;

    EXPECT_TRUE(buildMeleeTrail(state).empty());
}

PlayerState swingingAt(std::int64_t elapsed_ns) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    state.live.melee.cooldown_remaining =
        meleeCooldown(weapon::WeaponType::k_sword) - NanosecondI64{elapsed_ns * ns};
    return state;
}

// No trail while the left hand still grabs the grip off its rail (arc progress 0).
TEST(BuildMeleeTrailTest, IsEmptyDuringTheGrab) {
    std::int64_t const swing = toNanos(meleeOf(weapon::WeaponType::k_sword).swing);
    for (double const g : {0.0, 0.3, 0.7, 1.0}) {
        PlayerState const state =
            swingingAt(std::llround(static_cast<double>(swing) * k_melee_grab_end * g));
        ASSERT_TRUE(meleeSwingProgress(state).has_value());
        ASSERT_EQ(meleeArcProgress(*meleeSwingProgress(state)), 0.0);
        EXPECT_TRUE(buildMeleeTrail(state).empty()) << g;
    }
    // Just after the arc starts there is one.
    EXPECT_FALSE(
        buildMeleeTrail(
            swingingAt(std::llround(static_cast<double>(swing) * k_melee_grab_end) + swing / 20))
            .empty());
}

// Over the arc the newest slab is fresh (full alpha), the slabs stay at most N and ordered by age;
// over the cooldown tail the trail only fades.
TEST(BuildMeleeTrailTest, TheNewestSlabIsFreshThroughTheArcAndTheTrailFadesOverTheTail) {
    std::int64_t const swing = toNanos(meleeOf(weapon::WeaponType::k_sword).swing);
    std::int64_t const arc_start = std::llround(static_cast<double>(swing) * k_melee_grab_end);
    for (std::int64_t e = arc_start + 1'000'000; e < swing; e += 5'000'000) {
        std::vector<MeleeTrailSlab> const slabs = buildMeleeTrail(swingingAt(e));
        ASSERT_FALSE(slabs.empty()) << e;
        EXPECT_LE(slabs.size(), static_cast<std::size_t>(k_melee_trail_segment_count)) << e;
        EXPECT_FLOAT_EQ(slabs.back().alpha, k_melee_trail_alpha) << e;
        for (std::size_t i = 0; i + 1 < slabs.size(); ++i) {
            EXPECT_LE(slabs[i].alpha, slabs[i + 1].alpha) << e;
        }
    }
    float previous_total = 1e9f;
    float previous_newest = 1e9f;
    std::int64_t const tail_end =
        std::min<std::int64_t>(toNanos(meleeCooldown(weapon::WeaponType::k_sword)) - 1,
                               swing + static_cast<std::int64_t>(k_melee_trail_window_ns));
    for (std::int64_t e = swing; e <= tail_end; e += 2'000'000) {
        std::vector<MeleeTrailSlab> const slabs = buildMeleeTrail(swingingAt(e));
        float total = 0.0f;
        for (MeleeTrailSlab const& slab : slabs) total += slab.alpha;
        float const newest = slabs.empty() ? 0.0f : slabs.back().alpha;
        EXPECT_LE(total, previous_total + 1e-6f) << e;
        EXPECT_LE(newest, previous_newest + 1e-6f) << e;
        previous_total = total;
        previous_newest = newest;
    }
}

}  // namespace
}  // namespace unbound::render
