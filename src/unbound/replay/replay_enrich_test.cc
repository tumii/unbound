/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/net/game_events.hpp"
#include "src/unbound/replay/recorder.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/round_backfill.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// `replay_enrich IN OUT` run as a subprocess: its exit codes and the file it writes.
namespace unbound::replay {
namespace {

constexpr std::int64_t k_tick_ns = 10'000'000;

std::string binary() {
    char const* b = std::getenv("REPLAY_ENRICH");
    return b == nullptr ? std::string{} : std::string(b);
}

std::string tmpPath(std::string const& name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    return std::string(tmp == nullptr ? "." : tmp) + "/" + name;
}

int run(std::string const& args) {
    int const status = std::system((binary() + args + " >/dev/null 2>&1").c_str());
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// A server-high replay: a chaingun round fired at tick 3 that first shows up at tick 8.
std::vector<std::byte> lateRoundFile() {
    Recorder recorder(Role::k_server, Fidelity::k_high);
    StreamMemory const memory;
    for (std::int64_t n = 0; n < 12; ++n) {
        WorldState w;
        w.tick = tickFromNanos(n * k_tick_ns);
        w.agents = {makeAgent(0.0, 0.0, 1)};
        std::vector<std::vector<std::byte>> messages;
        if (n == 3) {
            NetGameEvent fire;
            fire.kind = NetEventKind::k_fire;
            fire.tick = tickFromNanos(3 * k_tick_ns);
            fire.owner = 1;
            fire.projectile_id = 77;
            fire.weapon = weapon::WeaponType::k_chaingun_m;
            fire.position = Vec3Point<ExactLength>{exactLengthFromMm(0), exactLengthFromMm(1000),
                                                   exactLengthFromMm(0)};
            messages.push_back(encodeGameEvents({fire}));
        }
        if (n >= 8) {
            ProjectileState p;
            p.spawn.id = 77;
            p.spawn.owner = 1;
            p.spawn.spawn_timestamp = tickFromNanos(3 * k_tick_ns);
            p.spawn.weapon = weapon::WeaponType::k_chaingun_m;
            p.live.position = Vec3Point<ExactLength>{exactLengthFromMm(500 * (n - 3)),
                                                     exactLengthFromMm(1000), exactLengthFromMm(0)};
            p.live.prev_position = p.live.position;
            w.projectiles = {p};
        }
        recorder.recordServerTick(w, nullptr, messages, memory);
    }
    std::vector<std::byte> file = encodeHeader(Header{Role::k_server, Fidelity::k_high, "flat", 0});
    for (Record const& r : recorder.takeRecords()) {
        std::vector<std::byte> const one = encodeRecord(r);
        file.insert(file.end(), one.begin(), one.end());
    }
    return file;
}

void writeFile(std::string const& path, std::vector<std::byte> const& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<char const*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    ASSERT_TRUE(out.good());
}

std::vector<std::byte> readFile(std::string const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

TEST(ReplayEnrichTest, AnyArgumentCountOtherThanTwoExitsTwo) {
    ASSERT_FALSE(binary().empty());
    EXPECT_EQ(run(""), 2);
    EXPECT_EQ(run(" " + tmpPath("only.replay.ubd")), 2);
    EXPECT_EQ(run(" a b c"), 2);
}

TEST(ReplayEnrichTest, AMissingInputExitsOneAndCreatesNoOutput) {
    ASSERT_FALSE(binary().empty());
    std::string const out = tmpPath("never.replay.ubd");
    EXPECT_EQ(run(" " + tmpPath("missing.replay.ubd") + " " + out), 1);
    EXPECT_FALSE(std::filesystem::exists(out));
}

TEST(ReplayEnrichTest, WritesTheBackfilledReplay) {
    ASSERT_FALSE(binary().empty());
    std::vector<std::byte> const input = lateRoundFile();
    std::string const in = tmpPath("in.replay.ubd");
    std::string const out = tmpPath("out.replay.ubd");
    writeFile(in, input);
    ASSERT_EQ(run(" " + in + " " + out), 0);

    BackfillResult const expected = backfillRounds(decodeReplay(input));
    ASSERT_GT(expected.stats.insertions, 0u);
    DecodedReplay const written = decodeReplay(readFile(out));
    EXPECT_EQ(written.header.map_stem, expected.replay.header.map_stem);
    ASSERT_EQ(written.records.size(), expected.replay.records.size());
    for (std::size_t i = 0; i < written.records.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(written.records[i].kind, expected.replay.records[i].kind);
        EXPECT_QUANTITY_EQ(expected.replay.records[i].time, written.records[i].time);
        EXPECT_EQ(written.records[i].payload, expected.replay.records[i].payload);
    }
}

TEST(ReplayEnrichTest, InPlaceEnrichmentIsAllowed) {
    ASSERT_FALSE(binary().empty());
    std::vector<std::byte> const input = lateRoundFile();
    std::string const path = tmpPath("same.replay.ubd");
    writeFile(path, input);
    ASSERT_EQ(run(" " + path + " " + path), 0);
    BackfillResult const expected = backfillRounds(decodeReplay(input));
    DecodedReplay const written = decodeReplay(readFile(path));
    ASSERT_EQ(written.records.size(), expected.replay.records.size());
    for (std::size_t i = 0; i < written.records.size(); ++i) {
        EXPECT_EQ(written.records[i].payload, expected.replay.records[i].payload) << i;
    }
}

}  // namespace
}  // namespace unbound::replay
