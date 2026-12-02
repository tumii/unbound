/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/contact_shadow.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"

// contactShadow (render/contact_shadow.hpp \detail): relations to the suit radius, the terrain or
// structure top below the feet and the owning constants; no step multiples.
namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

// The depth is the solid's top within 1 mm (header \detail).
constexpr double k_surface_tol_mm = 1.0;

constexpr suit::SuitType k_suits[] = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                      suit::SuitType::k_heavy};

double suitRadiusMm(suit::SuitType t) {
    return static_cast<double>(suit::describe(t).radius.numerical_value_in(mm));
}

PlayerState at(suit::SuitType t, std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    PlayerState s;
    s.spawn.suit_type = t;
    s.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
    return s;
}

TEST(ContactShadowTest, StandingOnFlatGroundIsTheSmallestDarkestPatchUnderTheFeet) {
    GameMap const map = flatFloor();
    for (suit::SuitType const t : k_suits) {
        std::optional<ContactShadow> const s = contactShadow(at(t, 1500, -700, 0), map);
        ASSERT_TRUE(s.has_value());
        EXPECT_DOUBLE_EQ(s->center_mm.x, 1500.0);
        EXPECT_DOUBLE_EQ(s->center_mm.y, -700.0);
        EXPECT_NEAR(s->center_mm.z, k_contact_shadow_lift_mm, k_surface_tol_mm);
        EXPECT_NEAR(s->radius_mm, suitRadiusMm(t), 1e-9);
        EXPECT_FLOAT_EQ(s->alpha, k_contact_shadow_alpha);
    }
}

TEST(ContactShadowTest, RisingWidensAndFadesThePatchMonotonicallyOnTheGround) {
    GameMap const map = flatFloor();
    std::optional<ContactShadow> previous =
        contactShadow(at(suit::SuitType::k_medium, 0, 0, 0), map);
    ASSERT_TRUE(previous.has_value());
    for (std::int64_t z : {250, 1000, 2333, 4000, 5500}) {
        SCOPED_TRACE(z);
        std::optional<ContactShadow> const s =
            contactShadow(at(suit::SuitType::k_medium, 0, 0, z), map);
        ASSERT_TRUE(s.has_value());
        EXPECT_NEAR(s->center_mm.z, k_contact_shadow_lift_mm, k_surface_tol_mm);
        EXPECT_GT(s->radius_mm, previous->radius_mm);
        EXPECT_LT(s->alpha, previous->alpha);
        EXPECT_GT(s->alpha, 0.0f);
        EXPECT_LE(s->radius_mm,
                  suitRadiusMm(suit::SuitType::k_medium) * (1.0 + k_contact_shadow_spread) + 1e-9);
        // Radius and alpha read the same depth fraction q.
        double const q_radius =
            (s->radius_mm / suitRadiusMm(suit::SuitType::k_medium) - 1.0) / k_contact_shadow_spread;
        double const q_alpha = 1.0 - static_cast<double>(s->alpha / k_contact_shadow_alpha);
        EXPECT_NEAR(q_radius, q_alpha, 1e-5);
        previous = s;
    }
}

TEST(ContactShadowTest, JustInsideTheRangeHasAPatchJustOutsideHasNone) {
    GameMap const map = flatFloor();
    auto const range = static_cast<std::int64_t>(k_contact_shadow_range_mm);
    std::optional<ContactShadow> const inside =
        contactShadow(at(suit::SuitType::k_light, 0, 0, range - 100), map);
    ASSERT_TRUE(inside.has_value());
    EXPECT_NEAR(inside->center_mm.z, k_contact_shadow_lift_mm, k_surface_tol_mm);
    EXPECT_GE(inside->alpha, 0.0f);
    EXPECT_FALSE(contactShadow(at(suit::SuitType::k_light, 0, 0, range + 100), map).has_value());
}

TEST(ContactShadowTest, AboveAStructureThePatchSitsOnTheStructure) {
    // flatSlabWithShaft: floor at 0, slab top at 4000 mm except in the 3000 mm shaft at the origin.
    GameMap const map = flatSlabWithShaft();
    constexpr double k_slab_top_mm = 4000.0;
    std::optional<ContactShadow> const on_slab =
        contactShadow(at(suit::SuitType::k_medium, 6000, 0, 5000), map);
    ASSERT_TRUE(on_slab.has_value());
    EXPECT_NEAR(on_slab->center_mm.z, k_slab_top_mm + k_contact_shadow_lift_mm, k_surface_tol_mm);
    // The same height over the shaft reaches the floor: further below, so fainter and wider.
    std::optional<ContactShadow> const in_shaft =
        contactShadow(at(suit::SuitType::k_medium, 0, 0, 5000), map);
    ASSERT_TRUE(in_shaft.has_value());
    EXPECT_NEAR(in_shaft->center_mm.z, k_contact_shadow_lift_mm, k_surface_tol_mm);
    EXPECT_LT(in_shaft->alpha, on_slab->alpha);
    EXPECT_GT(in_shaft->radius_mm, on_slab->radius_mm);
}

TEST(ContactShadowTest, OverAPitDeeperThanTheRangeThereIsNone) {
    // thickSlabWithShaft: a 40 m deep shaft at the origin through a slab topped at 40000 mm.
    GameMap const map = thickSlabWithShaft();
    EXPECT_FALSE(contactShadow(at(suit::SuitType::k_medium, 0, 0, 40'000), map).has_value());
    // Beside the shaft, the slab top is right under the feet.
    EXPECT_TRUE(contactShadow(at(suit::SuitType::k_medium, 12'000, 0, 40'000), map).has_value());
}

TEST(ContactShadowTest, EachSuitsRadiusFollowsItsCapsuleRadius) {
    GameMap const map = flatFloor();
    for (std::int64_t z : {0, 3000}) {
        double ratio = -1.0;
        for (suit::SuitType const t : k_suits) {
            std::optional<ContactShadow> const s = contactShadow(at(t, 0, 0, z), map);
            ASSERT_TRUE(s.has_value());
            double const r = s->radius_mm / suitRadiusMm(t);
            if (ratio >= 0.0) EXPECT_NEAR(r, ratio, 1e-9) << z;
            ratio = r;
        }
    }
}

TEST(ContactShadowTest, OnlyPositionAndSuitMatter) {
    GameMap const map = flatFloor();
    PlayerState const plain = at(suit::SuitType::k_heavy, 300, 400, 2000);
    PlayerState busy = plain;
    busy.live.body.grounded = true;
    busy.live.body.skiing = true;
    busy.live.vitals.energy = suit::describe(suit::SuitType::k_heavy).energy;
    busy.live.vitals.armor = suit::describe(suit::SuitType::k_heavy).armor;
    std::optional<ContactShadow> const a = contactShadow(plain, map);
    std::optional<ContactShadow> const b = contactShadow(busy, map);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->center_mm.x, b->center_mm.x);
    EXPECT_EQ(a->center_mm.y, b->center_mm.y);
    EXPECT_EQ(a->center_mm.z, b->center_mm.z);
    EXPECT_EQ(a->radius_mm, b->radius_mm);
    EXPECT_EQ(a->alpha, b->alpha);
}

}  // namespace
}  // namespace unbound::render
