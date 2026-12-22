/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/recorder.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <stdexcept>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// stream_memory.hpp (the per-role message whitelist and StreamMemory) and recorder.hpp (Recorder's
// clock, cadence, chains, keyframe groups and message filtering).
namespace unbound::replay {
namespace {

constexpr SnapshotSections k_world_sections =
    SnapshotSections::k_full | SnapshotSections::k_loadouts | SnapshotSections::k_presentation;

// The world payload the recorder writes for `world` with no presentation passed.
std::vector<std::byte> recordedWorld(WorldState const& world) {
    WorldPresentation const none;
    return serializeWorldState(world, k_world_sections, &none);
}

NanosecondI64 tickTime(std::int64_t n) { return NanosecondI64{n * k_physics_tick_ns * ns}; }

// A world that differs per tick index.
WorldState worldAt(std::int64_t n) {
    WorldState w;
    w.agents = {makeAgent(static_cast<double>(n) * 10.0, 5000.0, 7),
                makeAgent(1000.0, 5000.0 + static_cast<double>(n % 13), 9)};
    return w;
}

WorldInput inputAt(std::int64_t n) {
    WorldInput in;
    in.agent_inputs.resize(2);
    in.agent_inputs[0].controls.move_left = (n % 2) == 0;
    in.agent_inputs[1].controls.jet_held = (n % 3) == 0;
    return in;
}

std::vector<std::byte> chatLine(char const* text) {
    return encodeChatLine(ChatLine{3, ChatScope::k_all, text});
}

std::vector<std::byte> const k_garbage{std::byte{0xFE}, std::byte{1}};

bool isWorld(RecordKind k) {
    return k == RecordKind::k_world_key || k == RecordKind::k_world_delta;
}
bool isInput(RecordKind k) {
    return k == RecordKind::k_input_key || k == RecordKind::k_input_delta;
}

std::int64_t tickOf(Record const& r) { return toNanos(r.time) / k_physics_tick_ns; }

std::vector<std::byte> viewerPayload(std::uint64_t id) {
    std::vector<std::byte> out(8);
    for (std::size_t i = 0; i < 8; ++i) out[i] = static_cast<std::byte>((id >> (8 * i)) & 0xFF);
    return out;
}

// --- isConvergentMessage / isRecordedMessage ----------------------------------------------------

std::vector<MessageType> everyMessageType() {
    std::vector<MessageType> out;
    for (int v = 1; v < static_cast<int>(MessageType::k_num_messages); ++v) {
        out.push_back(messageType(std::vector<std::byte>{static_cast<std::byte>(v)}));
    }
    return out;
}

std::set<MessageType> const k_convergent = {
    MessageType::k_roster,       MessageType::k_spawn_markers, MessageType::k_stats,
    MessageType::k_session_info, MessageType::k_match_state,   MessageType::k_sim_rules,
    MessageType::k_spectators};

TEST(RecordedMessageTest, ConvergentIsExactlyTheSevenRestatedTypes) {
    std::vector<MessageType> const all = everyMessageType();
    ASSERT_FALSE(all.empty());
    for (MessageType type : all) {
        EXPECT_EQ(isConvergentMessage(type), k_convergent.contains(type)) << static_cast<int>(type);
    }
}

TEST(RecordedMessageTest, TheServerSetIsTheConvergentTypesPlusChatMatchLoadoutsEventsAndVoice) {
    std::set<MessageType> expected = k_convergent;
    expected.insert({MessageType::k_chat_line, MessageType::k_match_event,
                     MessageType::k_match_summary, MessageType::k_agent_loadouts,
                     MessageType::k_game_events, MessageType::k_voice_line});
    for (MessageType type : everyMessageType()) {
        EXPECT_EQ(isRecordedMessage(Role::k_server, type), expected.contains(type))
            << static_cast<int>(type);
    }
}

TEST(RecordedMessageTest, AVoiceLineIsRecordedByBothRoles) {
    EXPECT_TRUE(isRecordedMessage(Role::k_server, MessageType::k_voice_line));
    EXPECT_TRUE(isRecordedMessage(Role::k_client, MessageType::k_voice_line));
}

TEST(RecordedMessageTest, TheClientSetIsTheServerSetPlusHitConfirmAndTeamAssigned) {
    for (MessageType type : everyMessageType()) {
        bool const extra =
            type == MessageType::k_hit_confirm || type == MessageType::k_team_assigned;
        EXPECT_EQ(isRecordedMessage(Role::k_client, type),
                  isRecordedMessage(Role::k_server, type) || extra)
            << static_cast<int>(type);
        if (extra) EXPECT_FALSE(isRecordedMessage(Role::k_server, type));
    }
}

// A respawn refusal is the receiving thread's own business: no recording carries it, so a
// recording plays back as if it never arrived.
TEST(RecordedMessageTest, ARespawnRefusalIsRecordedByNeitherRole) {
    EXPECT_FALSE(isRecordedMessage(Role::k_server, MessageType::k_respawn_refused));
    EXPECT_FALSE(isRecordedMessage(Role::k_client, MessageType::k_respawn_refused));
}

TEST(StreamMemoryTest, IgnoresARespawnRefusal) {
    StreamMemory memory;
    memory.observeMessage(encodeRespawnRefused(RespawnRefusalReason::k_no_lives));
    EXPECT_TRUE(memory.convergentMessages().empty());
}

// --- StreamMemory -------------------------------------------------------------------------------

TEST(StreamMemoryTest, StartsEmptyWithNoViewer) {
    StreamMemory const memory;
    EXPECT_TRUE(memory.convergentMessages().empty());
    EXPECT_FALSE(memory.viewer().has_value());
}

TEST(StreamMemoryTest, ANewerConvergentDatagramReplacesTheOlderOfItsType) {
    StreamMemory memory;
    std::vector<std::byte> const older = encodeStats({ScoreEntryData{}});
    std::vector<std::byte> const newer = encodeStats({});
    ASSERT_NE(older, newer);
    memory.observeMessage(older);
    memory.observeMessage(newer);
    std::vector<std::vector<std::byte>> const held = memory.convergentMessages();
    ASSERT_EQ(held.size(), 1u);
    EXPECT_EQ(held[0], newer);
}

TEST(StreamMemoryTest, DifferentTypesCoexistInAscendingTypeOrder) {
    StreamMemory memory;
    std::vector<std::byte> const stats = encodeStats({});
    std::vector<std::byte> const roster = encodeRoster({});
    memory.observeMessage(stats);
    memory.observeMessage(roster);
    std::vector<std::vector<std::byte>> const held = memory.convergentMessages();
    ASSERT_EQ(held.size(), 2u);
    EXPECT_EQ(held[0], roster);  // k_roster < k_stats
    EXPECT_EQ(held[1], stats);
}

TEST(StreamMemoryTest, NonConvergentAndGarbageDatagramsAreIgnored) {
    StreamMemory memory;
    std::vector<std::byte> const roster = encodeRoster({});
    memory.observeMessage(roster);
    memory.observeMessage(chatLine("hi"));
    memory.observeMessage(encodeHitConfirm(HitConfirmData{4, false}));
    memory.observeMessage(k_garbage);
    memory.observeMessage({});
    std::vector<std::vector<std::byte>> const held = memory.convergentMessages();
    ASSERT_EQ(held.size(), 1u);
    EXPECT_EQ(held[0], roster);
}

TEST(StreamMemoryTest, TheViewerCanBeSetAndCleared) {
    StreamMemory memory;
    memory.setViewer(42);
    EXPECT_EQ(memory.viewer(), 42u);
    memory.setViewer(std::nullopt);
    EXPECT_FALSE(memory.viewer().has_value());
}

// --- Recorder: time -----------------------------------------------------------------------------

TEST(RecorderTest, TimeStartsAtZeroAndAdvancesOneTickPerTickCall) {
    Recorder recorder(Role::k_server, Fidelity::k_high);
    EXPECT_QUANTITY_EQ(recorder.now(), tickTime(0));
    StreamMemory const memory;
    for (std::int64_t n = 0; n < 4; ++n) {
        recorder.recordServerTick(worldAt(n), nullptr, {}, memory);
        EXPECT_QUANTITY_EQ(recorder.now(), tickTime(n));
        for (Record const& r : recorder.takeRecords()) EXPECT_QUANTITY_EQ(r.time, tickTime(n));
    }
}

TEST(RecorderTest, ClientRecordsInheritThePrecedingTickCallsTime) {
    Recorder recorder(Role::k_client, Fidelity::k_high);
    for (std::int64_t n = 0; n < 3; ++n) {
        recorder.beginClientTick();
        recorder.recordReceivedMessage(chatLine("x"));
        recorder.recordViewer(5);
        std::vector<Record> const records = recorder.takeRecords();
        ASSERT_EQ(records.size(), 2u);
        for (Record const& r : records) EXPECT_QUANTITY_EQ(r.time, tickTime(n));
    }
}

TEST(RecorderTest, TakeRecordsReturnsEachRecordOnce) {
    Recorder recorder(Role::k_server, Fidelity::k_low);
    StreamMemory const memory;
    recorder.recordServerTick(worldAt(0), nullptr, {}, memory);
    EXPECT_FALSE(recorder.takeRecords().empty());
    EXPECT_TRUE(recorder.takeRecords().empty());
}

// --- Recorder: server low -----------------------------------------------------------------------

std::vector<Record> runServer(Recorder& recorder, StreamMemory const& memory, std::int64_t ticks,
                              bool with_input) {
    std::vector<Record> all;
    for (std::int64_t n = 0; n < ticks; ++n) {
        WorldInput const input = inputAt(n);
        recorder.recordServerTick(worldAt(n), with_input ? &input : nullptr, {}, memory);
        std::vector<Record> r = recorder.takeRecords();
        all.insert(all.end(), r.begin(), r.end());
    }
    return all;
}

StreamMemory memoryWithTwoConvergent(std::optional<std::uint64_t> viewer) {
    StreamMemory memory;
    memory.observeMessage(encodeStats({}));
    memory.observeMessage(encodeRoster({}));
    memory.setViewer(viewer);
    return memory;
}

// Every key is followed, at its own time, by the memory's convergent datagrams then the viewer.
void expectKeyframeGroups(std::vector<Record> const& records, StreamMemory const& memory) {
    std::vector<std::vector<std::byte>> const convergent = memory.convergentMessages();
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (records[i].kind != RecordKind::k_world_key) continue;
        std::size_t j = i + 1;
        for (std::vector<std::byte> const& dg : convergent) {
            ASSERT_LT(j, records.size());
            EXPECT_EQ(records[j].kind, RecordKind::k_message);
            EXPECT_EQ(records[j].payload, dg);
            EXPECT_QUANTITY_EQ(records[j].time, records[i].time);
            ++j;
        }
        if (memory.viewer()) {
            ASSERT_LT(j, records.size());
            EXPECT_EQ(records[j].kind, RecordKind::k_viewer);
            EXPECT_EQ(records[j].payload, viewerPayload(*memory.viewer()));
            EXPECT_QUANTITY_EQ(records[j].time, records[i].time);
        } else if (j < records.size()) {
            EXPECT_NE(records[j].kind, RecordKind::k_viewer);
        }
    }
}

void checkServerLow(std::optional<std::uint64_t> viewer) {
    std::int64_t const ticks = (2 * k_keyframe_period_ticks) + 1;
    StreamMemory const memory = memoryWithTwoConvergent(viewer);
    Recorder recorder(Role::k_server, Fidelity::k_low);
    std::vector<Record> const records = runServer(recorder, memory, ticks, /*with_input=*/true);

    std::vector<std::int64_t> world_ticks;
    std::vector<std::int64_t> key_ticks;
    for (Record const& r : records) {
        EXPECT_FALSE(isInput(r.kind)) << "low records no inputs";
        if (isWorld(r.kind)) world_ticks.push_back(tickOf(r));
        if (r.kind == RecordKind::k_world_key) key_ticks.push_back(tickOf(r));
    }
    std::vector<std::int64_t> expected_world;
    for (std::int64_t n = 0; n < ticks; n += k_low_period_ticks) expected_world.push_back(n);
    EXPECT_EQ(world_ticks, expected_world);
    EXPECT_EQ(key_ticks,
              (std::vector<std::int64_t>{0, k_keyframe_period_ticks, 2 * k_keyframe_period_ticks}));
    expectKeyframeGroups(records, memory);
}

TEST(RecorderTest, ServerLowSamplesTheWorldOnThePeriodWithKeysOnTheKeyframePeriod) {
    checkServerLow(std::uint64_t{77});
}

TEST(RecorderTest, ServerLowWithoutAViewerWritesNoViewerRecords) { checkServerLow(std::nullopt); }

// --- Recorder: server high ----------------------------------------------------------------------

TEST(RecorderTest, ServerHighChainsRebuildEveryWorldAndEveryGivenInput) {
    std::int64_t const ticks = k_keyframe_period_ticks + 3;
    StreamMemory const memory = memoryWithTwoConvergent(std::nullopt);
    Recorder recorder(Role::k_server, Fidelity::k_high);
    ChainDecoder decoder;
    std::int64_t worlds = 0;
    std::int64_t inputs = 0;
    for (std::int64_t n = 0; n < ticks; ++n) {
        WorldInput const input = inputAt(n);
        bool const with_input = (n % 2) == 0;
        recorder.recordServerTick(worldAt(n), with_input ? &input : nullptr, {}, memory);
        for (Record const& r : recorder.takeRecords()) {
            std::optional<std::vector<std::byte>> const full = decoder.feed(r);
            if (isWorld(r.kind)) {
                ++worlds;
                ASSERT_TRUE(full.has_value()) << n;
                EXPECT_EQ(*full, recordedWorld(worldAt(n))) << n;
            } else if (isInput(r.kind)) {
                ++inputs;
                EXPECT_TRUE(with_input) << "an input record on a tick without an input: " << n;
                ASSERT_TRUE(full.has_value()) << n;
                EXPECT_EQ(*full, serializeWorldInput(input)) << n;
            }
        }
    }
    EXPECT_EQ(worlds, ticks);
    EXPECT_EQ(inputs, (ticks + 1) / 2);
    EXPECT_EQ(decoder.orphanDeltas(), 0u);
}

TEST(RecorderTest, ServerHighKeysLandOnZeroAndTheKeyframeMultiples) {
    StreamMemory const memory;
    Recorder recorder(Role::k_server, Fidelity::k_high);
    std::vector<Record> const records =
        runServer(recorder, memory, (2 * k_keyframe_period_ticks) + 1, /*with_input=*/true);
    std::vector<std::int64_t> world_keys;
    std::vector<std::int64_t> input_keys;
    for (Record const& r : records) {
        if (r.kind == RecordKind::k_world_key) world_keys.push_back(tickOf(r));
        if (r.kind == RecordKind::k_input_key) input_keys.push_back(tickOf(r));
    }
    std::vector<std::int64_t> const expected{0, k_keyframe_period_ticks,
                                             2 * k_keyframe_period_ticks};
    EXPECT_EQ(world_keys, expected);
    EXPECT_EQ(input_keys, expected);
}

TEST(RecorderTest, AForcedWorldKeyLandsOnTheNextWorldWithItsGroupAndKeepsThePeriodicKeys) {
    StreamMemory memory;
    memory.setViewer(7);
    Recorder recorder(Role::k_server, Fidelity::k_high);
    std::int64_t const forced_at = 3;
    std::vector<Record> records;
    for (std::int64_t n = 0; n <= k_keyframe_period_ticks; ++n) {
        if (n == forced_at) recorder.forceWorldKey();
        recorder.recordServerTick(worldAt(n), nullptr, {}, memory);
        std::vector<Record> taken = recorder.takeRecords();
        records.insert(records.end(), taken.begin(), taken.end());
    }
    std::vector<std::int64_t> world_keys;
    std::vector<std::int64_t> viewer_ticks;
    for (Record const& r : records) {
        if (r.kind == RecordKind::k_world_key) world_keys.push_back(tickOf(r));
        if (r.kind == RecordKind::k_viewer) viewer_ticks.push_back(tickOf(r));
    }
    std::vector<std::int64_t> const expected{0, forced_at, k_keyframe_period_ticks};
    EXPECT_EQ(world_keys, expected);
    EXPECT_EQ(viewer_ticks, expected) << "each key restates the viewer";
}

// --- Recorder: messages -------------------------------------------------------------------------

TEST(RecorderTest, ServerRecordsAllowedMessagesInOrderAndSkipsTheRest) {
    StreamMemory const memory;  // empty: the key brings no messages of its own
    Recorder recorder(Role::k_server, Fidelity::k_low);
    std::vector<std::byte> const chat = chatLine("gg");
    std::vector<std::byte> const roster = encodeRoster({});
    std::vector<std::vector<std::byte>> const fed = {
        chat, encodePing(1), k_garbage, encodeHitConfirm(HitConfirmData{2, false}), roster, {}};
    recorder.recordServerTick(worldAt(0), nullptr, fed, memory);
    std::vector<std::vector<std::byte>> messages;
    for (Record const& r : recorder.takeRecords()) {
        if (r.kind == RecordKind::k_message) messages.push_back(r.payload);
    }
    EXPECT_EQ(messages, (std::vector<std::vector<std::byte>>{chat, roster}));
}

TEST(RecorderTest, ClientReceivedMessagesFollowTheClientWhitelist) {
    Recorder recorder(Role::k_client, Fidelity::k_low);
    recorder.beginClientTick();
    std::vector<std::byte> const hit = encodeHitConfirm(HitConfirmData{2, false});
    std::vector<std::byte> const chat = chatLine("hi");
    for (std::vector<std::byte> const& dg :
         {hit, encodePing(3), chat, k_garbage, std::vector<std::byte>{}}) {
        recorder.recordReceivedMessage(dg);
    }
    std::vector<std::vector<std::byte>> messages;
    for (Record const& r : recorder.takeRecords()) {
        ASSERT_EQ(r.kind, RecordKind::k_message);
        messages.push_back(r.payload);
    }
    EXPECT_EQ(messages, (std::vector<std::vector<std::byte>>{hit, chat}));
}

TEST(RecorderTest, ClientViewerRecordCarriesTheAgentId) {
    Recorder recorder(Role::k_client, Fidelity::k_low);
    recorder.beginClientTick();
    recorder.recordViewer(0x0102030405060708ULL);
    std::vector<Record> const records = recorder.takeRecords();
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].kind, RecordKind::k_viewer);
    EXPECT_EQ(records[0].payload, viewerPayload(0x0102030405060708ULL));
}

// --- Recorder: client worlds and own ticks ------------------------------------------------------

void checkClientWorlds(Fidelity fidelity) {
    std::int64_t const ticks = k_keyframe_period_ticks + k_low_period_ticks + 1;
    std::int64_t const period = fidelity == Fidelity::k_high ? 1 : k_low_period_ticks;
    StreamMemory const memory = memoryWithTwoConvergent(std::uint64_t{9});
    Recorder recorder(Role::k_client, fidelity);
    ChainDecoder decoder;
    std::vector<std::int64_t> world_ticks;
    std::vector<std::int64_t> key_ticks;
    std::vector<Record> all;
    for (std::int64_t n = 0; n < ticks; ++n) {
        recorder.beginClientTick();
        recorder.recordPresentedWorld(worldAt(n), memory);
        for (Record const& r : recorder.takeRecords()) {
            all.push_back(r);
            std::optional<std::vector<std::byte>> const full = decoder.feed(r);
            if (!isWorld(r.kind)) continue;
            world_ticks.push_back(n);
            if (r.kind == RecordKind::k_world_key) key_ticks.push_back(n);
            ASSERT_TRUE(full.has_value());
            EXPECT_EQ(*full, recordedWorld(worldAt(n))) << n;
        }
    }
    std::vector<std::int64_t> expected;
    for (std::int64_t n = 0; n < ticks; n += period) expected.push_back(n);
    EXPECT_EQ(world_ticks, expected);
    EXPECT_EQ(key_ticks, (std::vector<std::int64_t>{0, k_keyframe_period_ticks}));
    expectKeyframeGroups(all, memory);
}

TEST(RecorderTest, ClientLowPresentsAWorldOnlyOnThePeriod) { checkClientWorlds(Fidelity::k_low); }

TEST(RecorderTest, ClientHighPresentsAWorldEveryTick) { checkClientWorlds(Fidelity::k_high); }

std::vector<AgentAction> actions(std::size_t count) {
    std::vector<AgentAction> out(count);
    for (std::size_t i = 0; i < count; ++i) out[i].seq = i + 1;
    return out;
}

TEST(RecorderTest, ClientLowRecordsNoOwnActions) {
    Recorder recorder(Role::k_client, Fidelity::k_low);
    recorder.beginClientTick();
    std::vector<AgentAction> const acts = actions(3);
    recorder.recordOwnActions(acts);
    EXPECT_TRUE(recorder.takeRecords().empty());
}

TEST(RecorderTest, ClientHighRecordsOwnActionsAsOneActionsMessage) {
    Recorder recorder(Role::k_client, Fidelity::k_high);
    recorder.beginClientTick();
    std::vector<AgentAction> const acts = actions(2);
    recorder.recordOwnActions(acts);
    std::vector<Record> const records = recorder.takeRecords();
    ASSERT_EQ(records.size(), 1u);
    EXPECT_EQ(records[0].kind, RecordKind::k_message);
    EXPECT_EQ(messageType(records[0].payload), MessageType::k_actions);
    EXPECT_EQ(records[0].payload, encodeActions(acts));
}

TEST(RecorderTest, ClientHighEmptyOwnActionsRecordNothing) {
    Recorder recorder(Role::k_client, Fidelity::k_high);
    recorder.beginClientTick();
    recorder.recordOwnActions({});
    EXPECT_TRUE(recorder.takeRecords().empty());
}

TEST(RecorderTest, ClientHighSplitsManyActionsAcrossMessagesInOrder) {
    Recorder recorder(Role::k_client, Fidelity::k_high);
    recorder.beginClientTick();
    std::vector<AgentAction> const acts = actions((2 * k_max_actions_per_message) + 1);
    recorder.recordOwnActions(acts);
    std::vector<Record> const records = recorder.takeRecords();
    EXPECT_GE(records.size(), 3u);
    std::vector<std::uint64_t> seqs;
    for (Record const& r : records) {
        ASSERT_EQ(r.kind, RecordKind::k_message);
        std::vector<AgentAction> const decoded = decodeActions(r.payload);
        EXPECT_LE(decoded.size(), k_max_actions_per_message);
        for (AgentAction const& a : decoded) seqs.push_back(a.seq);
    }
    std::vector<std::uint64_t> expected;
    for (AgentAction const& a : acts) expected.push_back(a.seq);
    EXPECT_EQ(seqs, expected);
}

void expectSameRecords(std::vector<Record> const& shared, std::vector<Record> const& own,
                       std::int64_t n) {
    ASSERT_EQ(shared.size(), own.size()) << n;
    for (std::size_t i = 0; i < own.size(); ++i) {
        EXPECT_EQ(shared[i].kind, own[i].kind) << n << " record " << i;
        EXPECT_EQ(shared[i].time.numerical_value_in(ns), own[i].time.numerical_value_in(ns))
            << n << " record " << i;
        EXPECT_EQ(shared[i].payload, own[i].payload) << n << " record " << i;
    }
}

// Recorders of both fidelities fed one shared TickBytes per tick write exactly the records they
// write when each serializes the tick itself, on the server and on the client side.
TEST(RecorderTest, SharedTickBytesGiveTheSameRecordsAsPerRecorderSerialization) {
    std::int64_t const ticks = k_keyframe_period_ticks + k_low_period_ticks + 2;
    StreamMemory const memory = memoryWithTwoConvergent(std::uint64_t{7});
    WorldPresentation const presentation;
    for (Role const role : {Role::k_server, Role::k_client}) {
        std::vector<Recorder> shared;
        std::vector<Recorder> own;
        for (Fidelity const fidelity : {Fidelity::k_low, Fidelity::k_high, Fidelity::k_low}) {
            shared.emplace_back(role, fidelity);
            own.emplace_back(role, fidelity);
        }
        for (std::int64_t n = 0; n < ticks; ++n) {
            WorldState const world = worldAt(n);
            WorldInput const input = inputAt(n);
            WorldInput const* const applied = (n % 3) == 0 ? nullptr : &input;
            TickBytes bytes(world, presentation, applied);
            for (std::size_t r = 0; r < own.size(); ++r) {
                if (role == Role::k_server) {
                    shared[r].recordServerTick(bytes, {}, memory);
                    own[r].recordServerTick(world, applied, {}, memory, presentation);
                } else {
                    shared[r].beginClientTick();
                    own[r].beginClientTick();
                    shared[r].recordPresentedWorld(bytes, memory);
                    own[r].recordPresentedWorld(world, memory, presentation);
                }
                expectSameRecords(shared[r].takeRecords(), own[r].takeRecords(), n);
            }
        }
    }
}

}  // namespace
}  // namespace unbound::replay
