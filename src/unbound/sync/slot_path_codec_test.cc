/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// AgentPresentation::slot_paths in the replay presentation codec (serialization.hpp, the
// k_presentation section): round trips of every kind and direction and the documented rejects.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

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

WorldPresentation presentationWith(std::array<SlotPath, k_inventory_slot_count> const& paths) {
    WorldPresentation p;
    AgentPresentation a;
    a.previous_slot = 2;
    a.hand_slot = std::uint8_t{3};
    a.spin_rising = true;
    a.slot_paths = paths;
    p.agents[k_id] = a;
    return p;
}

AgentPresentation roundTrip(WorldPresentation const& p) {
    WorldPresentation out;
    (void)deserializeWorldState(serializeWorldState(worldOf(), k_replay, &p), nullptr, &out);
    return out.agents.at(k_id);
}

TEST(SlotPathCodecTest, RecordsOfEveryKindAndDirectionRoundTrip) {
    std::array<SlotPath, k_inventory_slot_count> const paths = {
        SlotPath{SlotPathKind::k_draw, false, 12'345'678 * ns},
        SlotPath{SlotPathKind::k_draw, true, 1 * ns},
        SlotPath{SlotPathKind::k_stow, false, 0 * ns},
        SlotPath{SlotPathKind::k_stow, true, 399'999'999 * ns},
        SlotPath{},
        SlotPath{SlotPathKind::k_draw, true, 7 * ns},
    };
    AgentPresentation const out = roundTrip(presentationWith(paths));
    EXPECT_EQ(out.slot_paths, paths);
    EXPECT_EQ(out.previous_slot, 2);
    EXPECT_EQ(out.hand_slot, std::optional<std::uint8_t>{3});
    EXPECT_TRUE(out.spin_rising);
}

TEST(SlotPathCodecTest, ANoneRecordDecodesAsADefaultRecord) {
    std::array<SlotPath, k_inventory_slot_count> paths{};
    paths[1] = SlotPath{SlotPathKind::k_none, true, 55 * ns};
    paths[4] = SlotPath{SlotPathKind::k_none, false, -3 * ns};
    paths[5] = SlotPath{SlotPathKind::k_stow, true, 9 * ns};
    AgentPresentation const out = roundTrip(presentationWith(paths));
    EXPECT_EQ(out.slot_paths[1], SlotPath{});
    EXPECT_EQ(out.slot_paths[4], SlotPath{});
    EXPECT_EQ(out.slot_paths[5], paths[5]) << "the records after a none record stay aligned";
}

TEST(SlotPathCodecTest, AKindAboveStowIsRejected) {
    std::array<SlotPath, k_inventory_slot_count> paths{};
    paths[2] = SlotPath{static_cast<SlotPathKind>(3), false, 10 * ns};
    WorldPresentation const p = presentationWith(paths);
    WorldPresentation out;
    EXPECT_THROW(
        (void)deserializeWorldState(serializeWorldState(worldOf(), k_replay, &p), nullptr, &out),
        std::runtime_error);
}

TEST(SlotPathCodecTest, ANegativePathTimeIsRejected) {
    for (SlotPathKind kind : {SlotPathKind::k_draw, SlotPathKind::k_stow}) {
        std::array<SlotPath, k_inventory_slot_count> paths{};
        paths[3] = SlotPath{kind, true, -1 * ns};
        WorldPresentation const p = presentationWith(paths);
        WorldPresentation out;
        EXPECT_THROW((void)deserializeWorldState(serializeWorldState(worldOf(), k_replay, &p),
                                                 nullptr, &out),
                     std::runtime_error);
    }
}

TEST(SlotPathCodecTest, ABufferOfThePreviousFormatVersionIsRejected) {
    EXPECT_GE(k_snapshot_format_version, 83);
    WorldPresentation const p = presentationWith({});
    std::vector<std::byte> bytes = serializeWorldState(worldOf(), k_replay, &p);
    // the version byte follows the 4-byte magic
    ASSERT_EQ(bytes.at(4), std::byte{k_snapshot_format_version});
    bytes.at(4) = std::byte{80};
    WorldPresentation out;
    EXPECT_THROW((void)deserializeWorldState(bytes, nullptr, &out), std::runtime_error);
}

}  // namespace
}  // namespace unbound
