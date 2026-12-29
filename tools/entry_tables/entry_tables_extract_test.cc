/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>
#include <sys/wait.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/world.hpp"

// `entry_tables extract` run as a subprocess on a recording of two seconds written by the test.
namespace unbound::replay {
namespace {

constexpr std::int64_t k_ms = 1'000'000;

std::vector<std::byte> twoSeconds() {
    std::vector<std::byte> file = encodeHeader(Header{Role::k_server, Fidelity::k_low, "flat", 0});
    for (std::int64_t t = 0; t <= 2'000 * k_ms; t += 50 * k_ms) {
        WorldState w;
        w.tick = tickFromNanos(t);
        w.agents.resize(1);
        w.agents.front().spawn.agent_id = 1;
        std::vector<std::byte> const record = encodeRecord(Record{
            RecordKind::k_world_key, NanosecondI64{t * ns},
            serializeWorldState(w, SnapshotSections::k_full | SnapshotSections::k_loadouts)});
        file.insert(file.end(), record.begin(), record.end());
    }
    return file;
}

struct Outcome {
    int exit_code = -1;
    std::string printed;
};

class ExtractTest : public ::testing::Test {
   protected:
    void SetUp() override {
        std::filesystem::remove(m_out);
        std::vector<std::byte> const bytes = twoSeconds();
        std::ofstream out(m_replay, std::ios::binary);
        out.write(reinterpret_cast<char const*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        ASSERT_TRUE(out.good());
    }
    // Extracts one second from second `start` on.
    [[nodiscard]] Outcome extract(std::string const& start) const {
        Outcome outcome;
        char const* binary = std::getenv("ENTRY_TABLES");
        if (binary == nullptr) return outcome;
        std::string const command =
            std::string(binary) + " extract " + m_replay + " " + m_out + " " + start + " 1 2>&1";
        FILE* pipe = popen(command.c_str(), "r");
        if (pipe == nullptr) return outcome;
        std::array<char, 512> buf{};
        while (std::fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
            outcome.printed += buf.data();
        }
        int const status = pclose(pipe);
        if (WIFEXITED(status)) outcome.exit_code = WEXITSTATUS(status);
        return outcome;
    }
    std::string const m_replay = ::testing::TempDir() + "/two_seconds.replay.ubd";
    std::string const m_out = ::testing::TempDir() + "/out.agents.ubd";
};

TEST_F(ExtractTest, AStartInsideTheRecordingWritesTheFile) {
    Outcome const outcome = extract("1");
    EXPECT_EQ(outcome.exit_code, 0) << outcome.printed;
    EXPECT_TRUE(std::filesystem::exists(m_out));
}

TEST_F(ExtractTest, AStartPastTheEndFailsNamesTheSecondAndWritesNothing) {
    for (std::string const start : {"3", "100000"}) {
        SCOPED_TRACE(start);
        Outcome const outcome = extract(start);
        EXPECT_EQ(outcome.exit_code, 1);
        EXPECT_NE(outcome.printed.find("second " + start), std::string::npos) << outcome.printed;
        EXPECT_FALSE(std::filesystem::exists(m_out));
    }
}

}  // namespace
}  // namespace unbound::replay
