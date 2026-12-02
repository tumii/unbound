/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// AgentPresentation::step_dip and step_dip_at in the replay presentation codec (serialization.hpp,
// the k_presentation section): round trips and the documented rejects.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/step_dip.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr SnapshotSections k_replay = SnapshotSections::k_full | SnapshotSections::k_presentation;
constexpr std::uint64_t k_id = 6;

WorldState worldOf() {
    WorldState world;
    world.tick = tickFromNanos(0);
    world.agents.push_back(makeAgent(0.0, 0.0, k_id));
    return world;
}

WorldPresentation presentationWith(MilliMeterF64 dip, std::optional<TickPoint> at) {
    WorldPresentation p;
    AgentPresentation a;
    a.previous_slot = 2;
    a.spin_rising = true;
    a.step_dip = dip;
    a.step_dip_at = at;
    p.agents[k_id] = a;
    return p;
}

AgentPresentation roundTrip(WorldPresentation const& p) {
    WorldPresentation out;
    (void)deserializeWorldState(serializeWorldState(worldOf(), k_replay, &p), nullptr, &out);
    return out.agents.at(k_id);
}

TEST(StepDipCodecTest, AnEmptyStampRoundTrips) {
    AgentPresentation const out = roundTrip(presentationWith(0.0 * mm, std::nullopt));
    EXPECT_QUANTITY_EQ(0.0 * mm, out.step_dip);
    EXPECT_FALSE(out.step_dip_at.has_value());
    EXPECT_EQ(out.previous_slot, 2);
    EXPECT_TRUE(out.spin_rising);
}

TEST(StepDipCodecTest, ASetStampAndDipRoundTripBitForBit) {
    TickPoint const at = tickFromNanos(123'456'789);
    for (MilliMeterF64 dip : {0.0 * mm, 37.123456789 * mm, k_step_dip_cap_mm * mm}) {
        AgentPresentation const out = roundTrip(presentationWith(dip, at));
        EXPECT_QUANTITY_EQ(dip, out.step_dip);
        EXPECT_EQ(out.step_dip_at, std::optional<TickPoint>{at});
        EXPECT_EQ(out.previous_slot, 2) << "the fields around the dip stay aligned";
    }
}

TEST(StepDipCodecTest, ANegativeOrNonFiniteDipIsRejected) {
    for (double bad : {-1.0, -1e-9, std::numeric_limits<double>::quiet_NaN(),
                       std::numeric_limits<double>::infinity()}) {
        WorldPresentation const p = presentationWith(bad * mm, tickFromNanos(5));
        WorldPresentation out;
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(worldOf(), k_replay, &p),
                                                 nullptr, &out),
                     std::runtime_error)
            << bad;
    }
}

TEST(StepDipCodecTest, TheVersionByteFollowsTheMagic) {
    WorldPresentation const p = presentationWith(10.0 * mm, tickFromNanos(5));
    std::vector<std::byte> const bytes = serializeWorldState(worldOf(), k_replay, &p);
    ASSERT_GT(bytes.size(), 4U);
    EXPECT_EQ(bytes.at(4), std::byte{k_snapshot_format_version});
}

}  // namespace
}  // namespace unbound
