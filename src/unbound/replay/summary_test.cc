/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/summary.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/recorder.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// summary.hpp: summarize's tallies (they add up to the file) and formatSummary's line format.
namespace unbound::replay {
namespace {

WorldState worldAt(std::int64_t n) {
    WorldState w;
    w.agents = {makeAgent(static_cast<double>(n) * 10.0, 5000.0, 7)};
    return w;
}

Header header() { return Header{Role::k_server, Fidelity::k_high, "cave", 0}; }

// A real high recording over `ticks` ticks, with chat and roster messages and an input chain.
std::vector<Record> recorded(std::int64_t ticks) {
    Recorder recorder(Role::k_server, Fidelity::k_high);
    StreamMemory memory;
    memory.observeMessage(encodeRoster({}));
    memory.setViewer(7);
    std::vector<Record> out;
    for (std::int64_t n = 0; n < ticks; ++n) {
        WorldInput input;
        input.agent_inputs.resize(1);
        input.agent_inputs[0].controls.move_left = (n % 2) == 0;
        std::vector<std::vector<std::byte>> const messages = {
            encodeChatLine(ChatLine{7, ChatScope::k_all, "n" + std::to_string(n)})};
        recorder.recordServerTick(worldAt(n), &input, messages, memory);
        std::vector<Record> r = recorder.takeRecords();
        out.insert(out.end(), r.begin(), r.end());
    }
    return out;
}

std::vector<std::byte> fileOf(std::vector<Record> const& records) {
    std::vector<std::byte> out = encodeHeader(header());
    for (Record const& r : records) {
        std::vector<std::byte> const bytes = encodeRecord(r);
        out.insert(out.end(), bytes.begin(), bytes.end());
    }
    return out;
}

std::size_t kindBytes(Summary const& s) {
    std::size_t sum = 0;
    for (Tally const& t : s.kinds) sum += t.bytes;
    return sum;
}

std::size_t chainRecords(Summary const& s) {
    return s.kinds[static_cast<std::size_t>(RecordKind::k_world_key)].count +
           s.kinds[static_cast<std::size_t>(RecordKind::k_world_delta)].count +
           s.kinds[static_cast<std::size_t>(RecordKind::k_input_key)].count +
           s.kinds[static_cast<std::size_t>(RecordKind::k_input_delta)].count;
}

TEST(SummaryTest, TalliesAddUpToTheFileMinusTheHeader) {
    std::vector<Record> records = recorded(12);
    records.push_back(Record{RecordKind::k_message, records.back().time, {}});  // empty message
    std::vector<std::byte> const file = fileOf(records);
    Summary const s = summarize(file);

    EXPECT_EQ(s.file_bytes, file.size());
    EXPECT_FALSE(s.truncated);
    EXPECT_EQ(s.header.map_stem, "cave");
    EXPECT_EQ(kindBytes(s), file.size() - encodeHeader(header()).size());
    std::size_t count = 0;
    for (Tally const& t : s.kinds) count += t.count;
    EXPECT_EQ(count, records.size());

    // Messages by type: every non-empty k_message, the empty one only under kinds.
    Tally const& messages = s.kinds[static_cast<std::size_t>(RecordKind::k_message)];
    std::size_t message_count = 0;
    std::size_t message_bytes = 0;
    for (auto const& [type, tally] : s.messages) {
        message_count += tally.count;
        message_bytes += tally.bytes;
    }
    EXPECT_EQ(message_count + 1, messages.count);
    EXPECT_EQ(message_bytes + k_record_header_bytes, messages.bytes);
    EXPECT_TRUE(s.messages.contains(static_cast<std::uint8_t>(MessageType::k_chat_line)));
    EXPECT_TRUE(s.messages.contains(static_cast<std::uint8_t>(MessageType::k_roster)));

    EXPECT_EQ(s.decoded_chain_records + s.orphan_deltas, chainRecords(s));
    EXPECT_EQ(s.orphan_deltas, 0u);
    EXPECT_QUANTITY_EQ(s.first_time, records.front().time);
    EXPECT_QUANTITY_EQ(s.last_time, records.back().time);
}

TEST(SummaryTest, OrphanDeltasAreCountedNotDecoded) {
    std::vector<Record> records = recorded(6);
    // Drop everything up to and including the first world and input keys: a ring-like start.
    std::size_t first_delta = 0;
    while (records[first_delta].kind != RecordKind::k_world_delta) ++first_delta;
    records.erase(records.begin(), records.begin() + static_cast<std::ptrdiff_t>(first_delta));
    Summary const s = summarize(fileOf(records));
    EXPECT_GT(s.orphan_deltas, 0u);
    EXPECT_EQ(s.decoded_chain_records + s.orphan_deltas, chainRecords(s));
}

TEST(SummaryTest, ATruncatedTailIsReportedAndLeftOutOfTheTallies) {
    std::vector<std::byte> file = fileOf(recorded(4));
    std::size_t const complete = file.size();
    std::vector<std::byte> const tail = encodeRecord(
        Record{RecordKind::k_message, recorded(4).back().time, {std::byte{1}, std::byte{2}}});
    file.insert(file.end(), tail.begin(), tail.end() - 1);
    Summary const s = summarize(file);
    EXPECT_TRUE(s.truncated);
    EXPECT_EQ(s.file_bytes, file.size());
    EXPECT_EQ(kindBytes(s), complete - encodeHeader(header()).size());
}

TEST(SummaryTest, ACorruptedDeltaThrows) {
    std::vector<Record> records = recorded(4);
    for (Record& r : records) {
        if (r.kind == RecordKind::k_world_delta) {
            r.payload.resize(r.payload.size() / 2);
            break;
        }
    }
    EXPECT_THROW((void)summarize(fileOf(records)), std::runtime_error);
}

TEST(SummaryTest, AnUndecodableFileThrows) {
    std::vector<std::byte> file = fileOf(recorded(2));
    file[0] ^= std::byte{0xFF};
    EXPECT_THROW((void)summarize(file), std::runtime_error);
}

TEST(FormatSummaryTest, LinesAreInTheDocumentedOrderAndFormat) {
    Summary s;
    s.header = Header{Role::k_client, Fidelity::k_low, "cave", 0};
    s.first_time = NanosecondI64{0 * ns};
    s.last_time = NanosecondI64{std::int64_t{1'500'000'000} * ns};
    s.file_bytes = 600;
    s.truncated = true;
    s.orphan_deltas = 2;
    s.kinds[static_cast<std::size_t>(RecordKind::k_world_key)] = Tally{1, 100};
    s.kinds[static_cast<std::size_t>(RecordKind::k_message)] = Tally{3, 60};
    s.kinds[static_cast<std::size_t>(RecordKind::k_viewer)] = Tally{1, 21};
    s.messages[27] = Tally{1, 20};
    s.messages[11] = Tally{2, 40};
    EXPECT_EQ(formatSummary(s),
              "role: client\n"
              "fidelity: low\n"
              "map: cave\n"
              "duration_s: 1.5\n"
              "bytes: 600\n"
              "bytes_per_min: 24000\n"
              "truncated: yes\n"
              "orphan_deltas: 2\n"
              "kind world_key: 1 records, 100 bytes\n"
              "kind message: 3 records, 60 bytes\n"
              "kind viewer: 1 records, 21 bytes\n"
              "message 11: 2 records, 40 bytes\n"
              "message 27: 1 records, 20 bytes\n");
}

TEST(FormatSummaryTest, ASingleTickFileHasZeroDurationAndZeroRate) {
    Summary s;
    s.header = Header{Role::k_server, Fidelity::k_high, "m", 0};
    s.first_time = NanosecondI64{std::int64_t{k_physics_tick_ns} * ns};
    s.last_time = s.first_time;
    s.file_bytes = 99;
    std::string const text = formatSummary(s);
    EXPECT_NE(text.find("duration_s: 0.0\n"), std::string::npos) << text;
    EXPECT_NE(text.find("bytes_per_min: 0\n"), std::string::npos) << text;
    EXPECT_NE(text.find("truncated: no\n"), std::string::npos) << text;
    EXPECT_EQ(text.find("kind "), std::string::npos) << "no kind line for zero counts";
}

}  // namespace
}  // namespace unbound::replay
