// layout_search.hpp: the rows are the search's output. Every searched arm field and the
// right-shoulder offset of each row equal `searchArmLayout(suit)` with `found`, and since that
// search returns the first segment length that passes, no shorter `l` passes (A2). Each suit's
// search runs the ready stage for several hangs and takes from about half an hour to over an hour,
// far past a large test's timeout, so this target is tagged manual: run it by hand
// (`bazel test //tools/arm_layout:layout_search_reproduction_test`) after pasting rows.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include "src/unbound/animation/arm_layout.hpp"
#include "tools/arm_layout/layout_search.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::tools {
namespace {

void expectRowIsTheResult(suit::SuitType suit, ArmSearchResult const& r) {
    SuitGeometry const& g = suitGeometry(suit);
    ArmLayout const row = suitArmLayout(suit);
    EXPECT_TRUE(r.found) << suit::name(suit);
    EXPECT_EQ(r.layout.root, row.root) << suit::name(suit);
    EXPECT_EQ(r.layout.segment_length, row.segment_length) << suit::name(suit);
    EXPECT_EQ(r.layout.hang, row.hang) << suit::name(suit);
    EXPECT_EQ(r.layout.fire_hint, row.fire_hint) << suit::name(suit);
    EXPECT_EQ(r.layout.idle_tilt_back, row.idle_tilt_back) << suit::name(suit);
    EXPECT_EQ(r.layout.ready, row.ready) << suit::name(suit);
    EXPECT_EQ(r.firing[static_cast<std::size_t>(FiringMount::k_right_shoulder)],
              g.firing[static_cast<std::size_t>(FiringMount::k_right_shoulder)])
        << suit::name(suit);
    if (suit::describe(suit).capacity.large > 0) {
        EXPECT_EQ(r.firing[static_cast<std::size_t>(FiringMount::k_left_shoulder)],
                  g.firing[static_cast<std::size_t>(FiringMount::k_left_shoulder)])
            << suit::name(suit);
    }
}

TEST(ArmLayoutReproductionTest, TheLightRowIsTheSearchAtItsSegmentLength) {
    suit::SuitType const suit = suit::SuitType::k_light;
    expectRowIsTheResult(suit, searchArmLayoutAt(suit, suitGeometry(suit).arm.segment_lengths[0]));
}

TEST(ArmLayoutReproductionTest, EveryRowIsTheShortestPassingSearch) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        expectRowIsTheResult(suit, searchArmLayout(suit));
    }
}

}  // namespace
}  // namespace unbound::tools
