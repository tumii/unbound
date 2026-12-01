/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// \brief Tests for the shared structure predicates and searches.
#include "src/unbound/testing/structure_fixtures.hpp"

#include <cstddef>
#include <optional>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::testing {
namespace {

StructurePrimitive plain(double top_z = 1000.0) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = 500.0;
    s.half_y_mm = 400.0;
    s.half_z_mm = 300.0;
    s.center_z_mm = top_z - s.half_z_mm;
    s.yaw_rad = 0.7;
    s.pitch_rad = 0.0;
    s.roll_rad = 0.0;
    return s;
}

TEST(IsPlainBoxTest, AYawedUntiltedUntaperedBoxIsPlain) { EXPECT_TRUE(isPlainBox(plain())); }

TEST(IsPlainBoxTest, AWedgeIsNotPlain) {
    StructurePrimitive s = plain();
    s.kind = StructureKind::k_wedge;
    EXPECT_FALSE(isPlainBox(s));
}

TEST(IsPlainBoxTest, APitchedOrRolledBoxIsNotPlain) {
    StructurePrimitive pitched = plain();
    pitched.pitch_rad = 0.1;
    EXPECT_FALSE(isPlainBox(pitched));
    StructurePrimitive rolled = plain();
    rolled.roll_rad = 0.1;
    EXPECT_FALSE(isPlainBox(rolled));
}

TEST(IsPlainBoxTest, AnyNonZeroTopInsetMakesItNotPlain) {
    for (double StructurePrimitive::* inset :
         {&StructurePrimitive::top_inset_neg_x_mm, &StructurePrimitive::top_inset_pos_x_mm,
          &StructurePrimitive::top_inset_neg_y_mm, &StructurePrimitive::top_inset_pos_y_mm}) {
        StructurePrimitive s = plain();
        s.*inset = 50.0;
        EXPECT_FALSE(isPlainBox(s));
    }
}

TEST(IsPlainBoxTest, AnyZeroHalfExtentMakesItNotPlain) {
    for (double StructurePrimitive::* half :
         {&StructurePrimitive::half_x_mm, &StructurePrimitive::half_y_mm,
          &StructurePrimitive::half_z_mm}) {
        StructurePrimitive s = plain();
        s.*half = 0.0;
        EXPECT_FALSE(isPlainBox(s));
    }
}

TEST(HighestPlainBoxTest, AnEmptyMapHasNone) {
    GameMap const map;
    EXPECT_EQ(highestPlainBox(map), std::nullopt);
}

TEST(HighestPlainBoxTest, AMapOfOnlyTiltedBoxesHasNone) {
    GameMap map;
    StructurePrimitive a = plain();
    a.pitch_rad = 0.2;
    StructurePrimitive b = plain();
    b.roll_rad = 0.2;
    map.structures = {a, b};
    EXPECT_EQ(highestPlainBox(map), std::nullopt);
}

TEST(HighestPlainBoxTest, PicksTheHigherOfTwoPlainBoxes) {
    GameMap map;
    map.structures = {plain(1000.0), plain(2000.0)};
    EXPECT_EQ(highestPlainBox(map), std::optional<std::size_t>{1});
    map.structures = {plain(2000.0), plain(1000.0)};
    EXPECT_EQ(highestPlainBox(map), std::optional<std::size_t>{0});
}

TEST(HighestPlainBoxTest, EqualTopsGoToTheLowerIndex) {
    GameMap map;
    StructurePrimitive taller_body = plain(1500.0);
    taller_body.half_z_mm = 600.0;
    taller_body.center_z_mm = 1500.0 - 600.0;
    map.structures = {plain(1000.0), plain(1500.0), taller_body};
    EXPECT_EQ(highestPlainBox(map), std::optional<std::size_t>{1});
}

TEST(HighestPlainBoxTest, AHigherTiltedBoxIsIgnored) {
    GameMap map;
    StructurePrimitive tilted = plain(5000.0);
    tilted.pitch_rad = 0.3;
    map.structures = {tilted, plain(1000.0)};
    EXPECT_EQ(highestPlainBox(map), std::optional<std::size_t>{1});
}

}  // namespace
}  // namespace unbound::testing
