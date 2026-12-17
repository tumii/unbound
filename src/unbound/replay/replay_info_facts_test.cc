/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/playtest_facts.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"

// `replay_info --facts FILE` end to end: a replay file with a roster, kills, a grab and fires is
// written to disk, the binary runs on it, and its stdout lines are compared with
// formatPlaytestFacts of findPlaytestFacts; then the error exits.
namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_s = 1'000 * k_ms;

std::vector<std::byte> replayFile() {
    std::vector<Record> records;
    for (std::int64_t t = 0; t <= 6 * k_s; t += 100 * k_ms) {
        WorldState w;
        w.tick = tickFromNanos(t);
        w.agents = {makeAgent(0.0, 1000.0, 1, suit::SuitType::k_heavy)};
        if (t >= 2 * k_s) w.agents.push_back(makeAgent(4000.0, 3000.0, 2));
        records.push_back(Record{
            RecordKind::k_world_key, NanosecondI64{t * ns},
            serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
    }
    MatchEventData kill;
    kill.kind = MatchEventKind::k_kill;
    kill.subject_agent = 2;
    kill.other_agent = 1;
    kill.detail = static_cast<std::uint8_t>(weapon::WeaponType::k_railgun);
    kill.value = k_kill_value_midair;
    kill.distance_mm = 12'000;
    MatchEventData grab;
    grab.kind = MatchEventKind::k_flag_taken;
    grab.subject_agent = 2;
    grab.winner_team = 1;
    grab.value = 40'000;
    NetGameEvent fire;
    fire.kind = NetEventKind::k_fire;
    fire.weapon = weapon::WeaponType::k_chaingun_s;
    std::vector<std::pair<std::int64_t, std::vector<std::byte>>> const messages = {
        {500 * k_ms, encodeRoster({AgentIdentity{1, "ada"}, AgentIdentity{2, "b\"o"}})},
        {3 * k_s, encodeMatchEvent(kill)},
        {4 * k_s, encodeMatchEvent(grab)},
        {5 * k_s, encodeGameEvents({fire, fire})},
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

struct RunResult {
    int exit_code = -1;
    std::vector<std::string> lines;
};

RunResult run(std::string const& command) {
    RunResult r;
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) return r;
    std::string current;
    std::array<char, 512> buf{};
    while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
        current += buf.data();
        if (!current.empty() && current.back() == '\n') {
            current.pop_back();
            r.lines.push_back(current);
            current.clear();
        }
    }
    if (!current.empty()) r.lines.push_back(current);
    int const status = pclose(pipe);
    r.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return r;
}

std::string binary() {
    char const* b = std::getenv("REPLAY_INFO");
    return b == nullptr ? std::string() : std::string(b);
}

TEST(ReplayInfoFactsTest, PrintsFormatPlaytestFactsOfTheFile) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    ASSERT_FALSE(binary().empty());
    ASSERT_NE(tmp, nullptr);
    std::string const path = std::string(tmp) + "/facts.replay.ubd";
    std::vector<std::byte> const bytes = replayFile();
    {
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<char const*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        ASSERT_TRUE(out.good());
    }
    ReplayReader reader(decodeReplay(bytes));
    std::vector<std::string> const want = formatPlaytestFacts(findPlaytestFacts(reader));
    ASSERT_GE(want.size(), 5u);  // a kill, two spawns, a grab, a fires line

    RunResult const r = run(binary() + " --facts " + path);
    EXPECT_EQ(r.exit_code, 0);
    EXPECT_EQ(r.lines, want);
}

TEST(ReplayInfoFactsTest, AMissingFileExitsOne) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    ASSERT_NE(tmp, nullptr);
    RunResult const r =
        run(binary() + " --facts " + std::string(tmp) + "/no_such.replay.ubd 2>/dev/null");
    EXPECT_EQ(r.exit_code, 1);
}

// `replay_info --facts` alone reads "--facts" as FILE (exit 1, as `--kills` alone does); the
// usage line is checked on the argument counts that give it.
TEST(ReplayInfoFactsTest, AWrongArgumentCountExitsTwoWithTheUsageLineNamingFacts) {
    RunResult const r = run(binary() + " --facts a b 2>&1");
    EXPECT_EQ(r.exit_code, 2);
    EXPECT_NE(std::find(r.lines.begin(), r.lines.end(),
                        "usage: replay_info [--highlights|--kills|--facts] FILE"),
              r.lines.end());
}

}  // namespace
}  // namespace unbound::replay
