/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/kill_list.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/world.hpp"

// `replay_info --kills FILE` end to end: a replay file with kills, a self-kill and other match
// events is written to disk, the binary runs on it, and its `kill` lines are counted against the
// file's kills and compared with formatKillLine of findKills.
namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;

std::vector<std::byte> killEvent(std::uint64_t killer, std::uint64_t victim, std::uint8_t detail) {
    MatchEventData e;
    e.kind = MatchEventKind::k_kill;
    e.subject_agent = victim;
    e.other_agent = killer;
    e.detail = detail;
    return encodeMatchEvent(e);
}

std::vector<std::byte> replayFile() {
    std::vector<Record> records;
    for (std::int64_t t = 0; t <= 8 * k_s; t += 100 * k_ms) {
        WorldState w;
        w.tick = tickFromNanos(t);
        w.agents = {makeAgent(0.0, 1000.0, 1), makeAgent(4000.0, 3000.0, 2)};
        records.push_back(Record{
            RecordKind::k_world_key, NanosecondI64{t * ns},
            serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
    }
    MatchEventData capture;
    capture.kind = MatchEventKind::k_flag_captured;
    capture.subject_agent = 1;
    capture.winner_team = 1;
    std::vector<std::pair<std::int64_t, std::vector<std::byte>>> const messages = {
        {1 * k_s, killEvent(1, 2, static_cast<std::uint8_t>(weapon::WeaponType::k_railgun))},
        {2 * k_s, encodeMatchEvent(capture)},
        {3 * k_s, killEvent(2, 2, k_kill_detail_crater)},
        {5 * k_s, killEvent(2, 1, k_kill_detail_melee)},
        {7 * k_s, killEvent(1, 9, 254)},
    };
    for (auto const& [t, bytes] : messages) {
        records.push_back(Record{RecordKind::k_message, NanosecondI64{t * ns}, bytes});
    }
    std::stable_sort(records.begin(), records.end(),
                     [](Record const& a, Record const& b) { return a.time < b.time; });
    std::vector<std::byte> file = encodeHeader(Header{Role::k_server, Fidelity::k_high, "flat", 0});
    for (Record const& r : records) {
        std::vector<std::byte> const one = encodeRecord(r);
        file.insert(file.end(), one.begin(), one.end());
    }
    return file;
}

std::vector<std::string> runLines(std::string const& command) {
    std::vector<std::string> lines;
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) return lines;
    std::string current;
    std::array<char, 512> buf{};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
        current += buf.data();
        if (!current.empty() && current.back() == '\n') {
            current.pop_back();
            lines.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) lines.push_back(current);
    EXPECT_EQ(pclose(pipe), 0) << command;
    return lines;
}

TEST(ReplayInfoKillsTest, PrintsOneKillLinePerKillOfTheFileInOrder) {
    char const* binary = std::getenv("REPLAY_INFO");
    char const* tmp = std::getenv("TEST_TMPDIR");
    ASSERT_NE(binary, nullptr);
    ASSERT_NE(tmp, nullptr);
    std::string const path = std::string(tmp) + "/kills.replay.ubd";
    std::vector<std::byte> const bytes = replayFile();
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<char const*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        ASSERT_TRUE(out.good());
    }

    ReplayReader reader(decodeReplay(bytes));
    std::vector<KillRecord> const kills = findKills(reader);
    ASSERT_EQ(kills.size(), 4u);

    std::vector<std::string> const lines = runLines(std::string(binary) + " --kills " + path);
    std::vector<std::string> kill_lines;
    std::copy_if(lines.begin(), lines.end(), std::back_inserter(kill_lines),
                 [](std::string const& l) { return l.rfind("kill ", 0) == 0; });
    ASSERT_EQ(kill_lines.size(), kills.size());
    for (std::size_t i = 0; i < kills.size(); ++i) {
        EXPECT_EQ(kill_lines[i], formatKillLine(kills[i]));
    }
}

}  // namespace
}  // namespace unbound::replay
