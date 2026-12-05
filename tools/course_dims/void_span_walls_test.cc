/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "tools/course_dims/maneuvers.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"

// End to end through GameServer::tick(): an open void (a k_void k_z_span region) is a wall only
// where rock stands outside it. Each run is compared with the same run on the map without the
// region, for every suit.
namespace unbound::course_dims {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr double k_half_mm = 4000.0;  // the void is an 8 m x 8 m square centred on the origin
constexpr std::int32_t k_ticks = 300;

// The 80 m flat floor at z = 0, with a void square over [z_min, z_max] when given.
GameMap floorWithVoid(std::optional<std::pair<double, double>> span) {
    GameMap map = wideFlatFloor();
    if (span) {
        Region r;
        r.shape = RegionShape::k_polygon;
        r.sign = RegionSign::k_void;
        r.extent = RegionExtent::k_z_span;
        r.z_min_mm = span->first;
        r.z_max_mm = span->second;
        r.first_point = static_cast<std::uint32_t>(map.region_points.size());
        r.point_count = 4;
        map.region_points.push_back({-k_half_mm, -k_half_mm});
        map.region_points.push_back({k_half_mm, -k_half_mm});
        map.region_points.push_back({k_half_mm, k_half_mm});
        map.region_points.push_back({-k_half_mm, k_half_mm});
        map.regions.push_back(r);
        buildRegionIndex(&map);
    }
    return map;
}

// Walks forward (heading +x, yaw 0) from the settled feet at `x_mm`; no jump, no jet.
Maneuver walk(suit::SuitType suit, std::int64_t x_mm) {
    Maneuver m;
    m.suit = suit;
    m.feet_x_mm = x_mm;
    m.max_ticks = k_ticks;
    m.plan.forward = true;
    m.plan.jump_tick = k_ticks;
    m.plan.jet_ticks = 0;
    return m;
}

// Placed in the air at (x_mm, 0, z_mm) moving +x at vx_mm_s, no input.
Maneuver fly(suit::SuitType suit, std::int64_t x_mm, std::int64_t z_mm, std::int64_t vx_mm_s) {
    Maneuver m = walk(suit, x_mm);
    m.feet_z_mm = z_mm;
    m.airborne = true;
    m.start_vx_mm_s = vx_mm_s;
    m.plan.forward = false;
    return m;
}

TEST(VoidSpanWallsSmoke, WalkingHeadsPlusX) {
    std::vector<Sample> const s = runManeuver(floorWithVoid(std::nullopt), walk(k_suits[0], 0));
    ASSERT_EQ(s.size(), static_cast<std::size_t>(k_ticks + 1));
    EXPECT_GT(s.back().x_mm, s.front().x_mm + 2 * static_cast<std::int64_t>(k_half_mm));
}

// The void's span starts at the floor top and reaches 20 m above it: it removes nothing, and
// every run moves exactly as on the floor alone.
TEST(VoidSpanWallsSmoke, OpenAirVoidOnAFlatFloorChangesNoRun) {
    GameMap const plain = floorWithVoid(std::nullopt);
    GameMap const open = floorWithVoid(std::pair{0.0, 20000.0});
    for (suit::SuitType const suit : k_suits) {
        EXPECT_EQ(runManeuver(open, walk(suit, -10000)), runManeuver(plain, walk(suit, -10000)))
            << "walk in, suit " << static_cast<int>(suit);
        EXPECT_EQ(runManeuver(open, walk(suit, 0)), runManeuver(plain, walk(suit, 0)))
            << "walk out, suit " << static_cast<int>(suit);
        EXPECT_EQ(runManeuver(open, fly(suit, 0, 5000, 8000)),
                  runManeuver(plain, fly(suit, 0, 5000, 8000)))
            << "fly out, suit " << static_cast<int>(suit);
    }
}

// A 3 m pit: walking out from its centre stops at its wall, at the same place whether the void
// ends at the rim or 20 m above it.
TEST(VoidSpanWallsSmoke, PitWallStopsAWalkerWhateverTheVoidsTop) {
    GameMap const to_rim = floorWithVoid(std::pair{-3000.0, 0.0});
    GameMap const to_sky = floorWithVoid(std::pair{-3000.0, 20000.0});
    for (suit::SuitType const suit : k_suits) {
        std::vector<Sample> const rim = runManeuver(to_rim, walk(suit, 0));
        std::vector<Sample> const sky = runManeuver(to_sky, walk(suit, 0));
        ASSERT_FALSE(sky.empty());
        ASSERT_FALSE(rim.empty());
        EXPECT_EQ(sky.back().x_mm, rim.back().x_mm) << static_cast<int>(suit);
        EXPECT_EQ(sky.back().z_mm, rim.back().z_mm) << static_cast<int>(suit);
        // Held inside the pit, below the rim, its side against the wall: the axis stands the
        // suit's radius short of the pit edge (within a millimetre of rounding).
        std::int64_t const radius_mm = static_cast<std::int64_t>(
            suit::k_suits[static_cast<std::size_t>(suit)].radius.numerical_value_in(mm));
        EXPECT_NEAR(static_cast<double>(sky.back().x_mm),
                    static_cast<double>(static_cast<std::int64_t>(k_half_mm) - radius_mm), 1.0)
            << static_cast<int>(suit);
        EXPECT_LT(sky.back().z_mm, 0) << static_cast<int>(suit);
    }
}

// Above the rim the open pit is no wall: flying out of it, or over it, lands as without it.
TEST(VoidSpanWallsSmoke, FlyingOutOfOrOverAPitAboveTheRimLandsAsWithoutIt) {
    GameMap const plain = floorWithVoid(std::nullopt);
    GameMap const pit = floorWithVoid(std::pair{-3000.0, 20000.0});
    for (suit::SuitType const suit : k_suits) {
        std::vector<Sample> const out = runManeuver(pit, fly(suit, 0, 5000, 8000));
        std::vector<Sample> const out_ref = runManeuver(plain, fly(suit, 0, 5000, 8000));
        ASSERT_FALSE(out.empty());
        ASSERT_FALSE(out_ref.empty());
        EXPECT_EQ(out.back(), out_ref.back()) << "fly out, suit " << static_cast<int>(suit);
        EXPECT_GT(out.back().x_mm, static_cast<std::int64_t>(k_half_mm))
            << "fly out, suit " << static_cast<int>(suit);

        std::vector<Sample> const over = runManeuver(pit, fly(suit, -10000, 9000, 20000));
        std::vector<Sample> const over_ref = runManeuver(plain, fly(suit, -10000, 9000, 20000));
        ASSERT_FALSE(over.empty());
        ASSERT_FALSE(over_ref.empty());
        EXPECT_EQ(over.back(), over_ref.back()) << "fly over, suit " << static_cast<int>(suit);
        EXPECT_GT(over.back().x_mm, static_cast<std::int64_t>(k_half_mm))
            << "fly over, suit " << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound::course_dims
