#include "src/unbound/render/melee_trail.hpp"

#include <gtest/gtest.h>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

TEST(BuildMeleeTrailTest, RestIsEmpty) {
    PlayerState state;
    state.melee_cooldown_remaining = 0 * ns;
    EXPECT_TRUE(buildMeleeTrail(state).empty());
}

TEST(BuildMeleeTrailTest, MidSwingProducesOrderedNonEmptyAlphasEndingAtTheBladePose) {
    MeleeSpec const& spec = meleeSpec(WeaponType::k_melee);
    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.melee_cooldown_remaining = spec.cooldown - NanosecondI64{toNanos(spec.swing) / 2 * ns};

    std::vector<MeleeTrailSlab> const slabs = buildMeleeTrail(state);
    ASSERT_FALSE(slabs.empty());

    for (MeleeTrailSlab const& slab : slabs) {
        EXPECT_GT(slab.alpha, 0.0f);
        EXPECT_LE(slab.alpha, k_melee_trail_alpha);
        EXPECT_QUANTITY_NEAR(k_melee_trail_half_thickness_mm * mm, slab.pose.half_extents.x,
                             1e-6 * mm);
        EXPECT_QUANTITY_NEAR(spec.range_mm * 0.5, slab.pose.half_extents.z, 1e-6 * mm);
    }

    // Alphas are non-decreasing oldest (index 0) -> newest (last index), i.e. non-increasing
    // newest -> oldest.
    for (std::size_t i = 0; i + 1 < slabs.size(); ++i) {
        EXPECT_LE(slabs[i].alpha, slabs[i + 1].alpha);
    }

    // The newest slab coincides with the blade's own pose at the current progress (q_N ==
    // progress exactly).
    WeaponBoxPose const current_blade = meleeBladePose(state, 0.5);
    MeleeTrailSlab const& newest = slabs.back();
    EXPECT_NEAR(newest.pose.forward.x, current_blade.forward.x, 1e-9);
    EXPECT_NEAR(newest.pose.forward.y, current_blade.forward.y, 1e-9);
}

TEST(BuildMeleeTrailTest, EmptyOnceElapsedReachesSwingPlusWindow) {
    MeleeSpec const& spec = meleeSpec(WeaponType::k_melee);
    PlayerState state;
    state.suit_type = SuitType::k_light;
    NanosecondI64 const elapsed =
        spec.swing + NanosecondI64{static_cast<std::int64_t>(k_melee_trail_window_ns) * ns};
    ASSERT_LT(toNanos(elapsed), toNanos(spec.cooldown));
    state.melee_cooldown_remaining = spec.cooldown - elapsed;

    EXPECT_TRUE(buildMeleeTrail(state).empty());
}

}  // namespace
}  // namespace unbound::render
