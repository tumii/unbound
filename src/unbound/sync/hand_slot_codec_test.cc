/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// AgentPresentation::hand_slot in the replay presentation codec (serialization.hpp, the
// k_presentation section): round trips at the boundaries and the documented rejects.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

namespace unbound {
namespace {

constexpr SnapshotSections k_replay = SnapshotSections::k_full | SnapshotSections::k_presentation;
constexpr std::uint8_t k_last_slot = static_cast<std::uint8_t>(k_inventory_slot_count - 1);

WorldState worldOf(std::vector<std::uint64_t> const& ids) {
    WorldState world;
    world.tick = tickFromNanos(0);
    for (std::uint64_t id : ids) world.agents.push_back(makeAgent(0.0, 0.0, id));
    return world;
}

/// One agent's presentation with `hand_slot` and a non-default `previous_slot`.
WorldPresentation presentationWith(std::uint64_t id, std::optional<std::uint8_t> hand_slot) {
    WorldPresentation p;
    AgentPresentation a;
    a.previous_slot = 2;
    a.hand_slot = hand_slot;
    a.spin_rising = true;
    p.agents[id] = a;
    return p;
}

TEST(HandSlotCodecTest, HandSlotRoundTripsEmptyAndAtBothBoundaries) {
    WorldState const world = worldOf({1, 2, 3});
    WorldPresentation p;
    p.agents[1].hand_slot = std::nullopt;
    p.agents[2].hand_slot = std::uint8_t{0};
    p.agents[3].hand_slot = k_last_slot;
    for (auto& [id, a] : p.agents) a.previous_slot = 1;
    WorldPresentation out;
    (void)deserializeWorldState(serializeWorldState(world, k_replay, &p), nullptr, &out);
    ASSERT_EQ(out.agents.size(), 3U);
    EXPECT_EQ(out.agents[1].hand_slot, std::nullopt);
    EXPECT_EQ(out.agents[2].hand_slot, std::optional<std::uint8_t>{0});
    EXPECT_EQ(out.agents[3].hand_slot, std::optional<std::uint8_t>{k_last_slot});
    for (auto const& [id, a] : out.agents) {
        EXPECT_EQ(a.previous_slot, 1) << id;
        EXPECT_FALSE(a.spin_rising) << id;
    }
}

TEST(HandSlotCodecTest, HandSlotKeepsItsNeighboursIntact) {
    WorldState const world = worldOf({4});
    WorldPresentation const p = presentationWith(4, std::uint8_t{3});
    WorldPresentation out;
    (void)deserializeWorldState(serializeWorldState(world, k_replay, &p), nullptr, &out);
    EXPECT_EQ(out.agents[4].previous_slot, 2);
    EXPECT_EQ(out.agents[4].hand_slot, std::optional<std::uint8_t>{3});
    EXPECT_TRUE(out.agents[4].spin_rising);
}

/// The bytes of a one-agent replay snapshot with an engaged `hand_slot` and the index of its
/// presence byte: the first byte that differs from the same snapshot with an empty record (the
/// published order puts the presence byte right after `previous_slot`, then the slot byte).
struct Located {
    std::vector<std::byte> bytes;
    std::size_t presence = 0;
};

Located locate() {
    WorldState const world = worldOf({5});
    WorldPresentation const empty = presentationWith(5, std::nullopt);
    WorldPresentation const engaged = presentationWith(5, k_last_slot);
    std::vector<std::byte> const a = serializeWorldState(world, k_replay, &empty);
    std::vector<std::byte> const b = serializeWorldState(world, k_replay, &engaged);
    EXPECT_EQ(b.size(), a.size() + 1) << "the slot byte follows only a present record";
    std::size_t i = 0;
    while (i < a.size() && i < b.size() && a[i] == b[i]) ++i;
    EXPECT_LT(i + 1, b.size());
    EXPECT_EQ(a.at(i), std::byte{0}) << "empty presence byte";
    EXPECT_EQ(b.at(i), std::byte{1}) << "present presence byte";
    EXPECT_EQ(b.at(i + 1), std::byte{k_last_slot});
    return Located{b, i};
}

TEST(HandSlotCodecTest, APresenceByteAboveOneIsRejected) {
    Located located = locate();
    located.bytes.at(located.presence) = std::byte{2};
    WorldPresentation out;
    EXPECT_THROW((void)deserializeWorldState(located.bytes, nullptr, &out), std::runtime_error);
}

TEST(HandSlotCodecTest, ASlotAtTheSlotCountIsRejectedAndTheLastSlotAccepted) {
    Located located = locate();
    WorldPresentation out;
    EXPECT_NO_THROW((void)deserializeWorldState(located.bytes, nullptr, &out));
    EXPECT_EQ(out.agents[5].hand_slot, std::optional<std::uint8_t>{k_last_slot});
    located.bytes.at(located.presence + 1) = static_cast<std::byte>(k_inventory_slot_count);
    EXPECT_THROW((void)deserializeWorldState(located.bytes, nullptr, &out), std::runtime_error);
}

TEST(HandSlotCodecTest, TheFormatVersionNamesTheHandSlotLayout) {
    EXPECT_GE(k_snapshot_format_version, 83);
}

}  // namespace
}  // namespace unbound
