/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/model_viewer.hpp"

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/app/model_run.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/screenshot.hpp"
#include "src/unbound/serve/frame_server.hpp"
#include "src/unbound/serve/http_test_client.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"

// app/model_viewer.hpp without a renderer: the arguments, the ready file, and the serve loop over
// loopback with a fake draw.
namespace unbound::app {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

bool const k_g_choices_installed = [] {
    installLoadoutChoices();
    return true;
}();

constexpr std::uint16_t k_panel_port = 7788;
/// How long a case waits for something that must happen. Far above what it takes.
constexpr milliseconds k_patience{20'000};
/// An idle limit no case reaches.
constexpr milliseconds k_no_idle_limit{600'000};

// --- parseModelViewerArgs ---

std::string argsError(std::vector<std::string> const& args) {
    auto const parsed = parseModelViewerArgs(args);
    EXPECT_TRUE(std::holds_alternative<std::string>(parsed)) << "parsed";
    return std::holds_alternative<std::string>(parsed) ? std::get<std::string>(parsed)
                                                       : std::string{};
}

TEST(ParseModelViewerArgsTest, BothFlagsInEitherOrder) {
    for (std::vector<std::string> const& args :
         {std::vector<std::string>{"--panel-port", "7788", "--ready-file", "a/ready"},
          std::vector<std::string>{"--ready-file", "a/ready", "--panel-port", "7788"}}) {
        auto const parsed = parseModelViewerArgs(args);
        ASSERT_TRUE(std::holds_alternative<ModelViewerArgs>(parsed))
            << std::get<std::string>(parsed);
        EXPECT_EQ(std::get<ModelViewerArgs>(parsed).panel_port, 7788);
        EXPECT_EQ(std::get<ModelViewerArgs>(parsed).ready_file, "a/ready");
    }
}

TEST(ParseModelViewerArgsTest, ThePortIsAPlainDecimalFrom1To65535) {
    for (std::string const value : {"1", "65535"}) {
        auto const parsed = parseModelViewerArgs({"--panel-port", value, "--ready-file", "r"});
        ASSERT_TRUE(std::holds_alternative<ModelViewerArgs>(parsed)) << value;
        EXPECT_EQ(std::to_string(std::get<ModelViewerArgs>(parsed).panel_port), value);
    }
    for (std::string const value : {"0", "65536", "99999999999999999999", "-1", "+80", "", " 80",
                                    "80 ", "8o", "0x50", "80.0"}) {
        EXPECT_EQ(argsError({"--panel-port", value, "--ready-file", "r"}),
                  "invalid panel-port '" + value + "'");
    }
}

TEST(ParseModelViewerArgsTest, ErrorsAreVerbatim) {
    EXPECT_EQ(argsError({"--port", "1"}), "unknown flag '--port'");
    EXPECT_EQ(argsError({"panel-port", "1"}), "unknown flag 'panel-port'");
    EXPECT_EQ(argsError({"--panel-port"}), "missing value for '--panel-port'");
    EXPECT_EQ(argsError({"--panel-port", "1", "--ready-file"}), "missing value for '--ready-file'");
    EXPECT_EQ(argsError({"--panel-port", "1", "--panel-port", "1"}),
              "duplicate flag '--panel-port'");
    EXPECT_EQ(argsError({"--ready-file", "a", "--ready-file", "a"}),
              "duplicate flag '--ready-file'");
    EXPECT_EQ(argsError({"--ready-file", "", "--panel-port", "1"}), "invalid ready-file ''");
    EXPECT_EQ(argsError({}), "--panel-port is required");
    EXPECT_EQ(argsError({"--ready-file", "r"}), "--panel-port is required");
    EXPECT_EQ(argsError({"--panel-port", "1"}), "--ready-file is required");
}

TEST(ParseModelViewerArgsTest, TheFirstOffenderDecidesAndATokenAfterAFlagIsItsValue) {
    EXPECT_EQ(argsError({"--panel-port", "x", "--bogus", "1"}), "invalid panel-port 'x'");
    EXPECT_EQ(argsError({"--bogus", "1", "--panel-port", "x"}), "unknown flag '--bogus'");
    auto const parsed = parseModelViewerArgs({"--ready-file", "--panel-port", "--panel-port", "2"});
    ASSERT_TRUE(std::holds_alternative<ModelViewerArgs>(parsed));
    EXPECT_EQ(std::get<ModelViewerArgs>(parsed).ready_file, "--panel-port");
}

// --- writeReadyFile ---

std::filesystem::path freshDir(std::string const& name) {
    char const* tmp = std::getenv("TEST_TMPDIR");
    std::filesystem::path const dir = std::filesystem::path(tmp != nullptr ? tmp : ".") / name;
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    return dir;
}

std::string contentOf(std::filesystem::path const& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

TEST(WriteReadyFileTest, CreatesTheDirectoryAndWritesTheLine) {
    std::filesystem::path const dir = freshDir("ready_new") / "a" / "b";
    ASSERT_TRUE(writeReadyFile((dir / "ready").string(), "port 1234"));
    EXPECT_EQ(contentOf(dir / "ready"), "port 1234\n");
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(dir), {}), 1)
        << "nothing is left beside it";
}

TEST(WriteReadyFileTest, ReplacesTheWholeOldContent) {
    std::filesystem::path const path = freshDir("ready_over") / "ready";
    ASSERT_TRUE(writeReadyFile(path.string(), "error a much longer line than the next"));
    ASSERT_TRUE(writeReadyFile(path.string(), "port 1"));
    EXPECT_EQ(contentOf(path), "port 1\n");
}

TEST(WriteReadyFileTest, IsFalseForAPathThatCannotBeWritten) {
    std::filesystem::path const dir = freshDir("ready_bad");
    std::ofstream(dir / "file") << "x";
    EXPECT_FALSE(writeReadyFile((dir / "file" / "ready").string(), "port 1"))
        << "a file where the directory should be";
    EXPECT_EQ(contentOf(dir / "file"), "x");
}

// --- runModelViewer, as far as it goes without a renderer ---

TEST(RunModelViewerTest, BadArgumentsExitTwoWithTheParsersMessageAndNoFile) {
    std::filesystem::path const ready = freshDir("viewer_bad_args") / "ready";
    std::vector<std::string> const args = {"--ready-file", ready.string(), "--panel-port", "0"};
    std::ostringstream err;
    EXPECT_EQ(runModelViewer(args, err), 2);
    EXPECT_NE(err.str().find("model-view: " + argsError(args)), std::string::npos) << err.str();
    EXPECT_FALSE(std::filesystem::exists(ready));
}

// --- serveModelFrames ---

/// \brief What the fake draw saw of one scene.
struct Seen {
    std::uint64_t agent_id = 0;
    suit::SuitType suit{};
    std::uint8_t slot = 0;
    CameraPose camera;
    std::int64_t pose_ns = 0;
};

/// \brief A 2 x 1 picture that tells two scenes apart: the suit, the slot in hand, the agent.
std::vector<std::uint8_t> pictureOf(Seen const& seen) {
    return {static_cast<std::uint8_t>(seen.suit),
            seen.slot,
            static_cast<std::uint8_t>(seen.agent_id),
            255,
            static_cast<std::uint8_t>(seen.camera.yaw_rad * 40.0 + 128.0),
            0,
            13,
            255};
}

struct Answer {
    std::string status_line;
    std::string head;
    std::string body;

    /// The value of header `name` as the server spells it, or "<missing>".
    [[nodiscard]] std::string header(std::string const& name) const {
        std::size_t const at = head.find("\r\n" + name + ": ");
        if (at == std::string::npos) return "<missing>";
        std::size_t const begin = at + name.size() + 4;
        return head.substr(begin, head.find("\r\n", begin) - begin);
    }
};

/// \brief serveModelFrames on a thread of its own, with a draw that remembers its scenes.
class ServeModelFramesTest : public ::testing::Test {
   protected:
    void SetUp() override {
        try {
            m_server = std::make_unique<FrameServer>(k_panel_port);
        } catch (std::exception const& e) {
            GTEST_SKIP() << "no loopback TCP here: " << e.what();
        }
        m_port = m_server->port();
    }
    void TearDown() override { stop(); }

    void serve(milliseconds idle_limit = k_no_idle_limit) {
        m_thread = std::thread([this, idle_limit] {
            serveModelFrames(
                *m_server, [this](FrameScene const& scene) { return draw(scene); },
                [this] { return m_stop.load(); }, idle_limit);
            m_returned = true;
        });
    }

    void stop() {
        m_stop = true;
        if (m_thread.joinable()) m_thread.join();
    }

    bool returnsInTime() {
        auto const deadline = Clock::now() + k_patience;
        while (!m_returned && Clock::now() < deadline) {
            std::this_thread::sleep_for(milliseconds(5));
        }
        return m_returned;
    }

    ScreenshotPtr draw(FrameScene const& scene) {
        std::this_thread::sleep_for(m_draw_takes);
        std::lock_guard const lock(m_mutex);
        m_seen.push_back({scene.ego.spawn.agent_id, scene.ego.spawn.suit_type,
                          scene.ego.live.slots.current,
                          scene.camera_override.value_or(CameraPose{}), scene.pose_ns});
        if (m_no_picture) return nullptr;
        return std::make_unique<ScreenshotPixels>(ScreenshotPixels{pictureOf(m_seen.back()), 2, 1});
    }

    /// \brief The answer to one request of the panel's page, on a connection of its own.
    Answer ask(std::string const& method, std::string const& target, std::string const& body = {}) {
        std::optional<std::string> const response =
            httpRequestWithHeaders(m_port, method, target,
                                   "Host: 127.0.0.1:" + std::to_string(m_port) +
                                       "\r\nOrigin: http://127.0.0.1:7788\r\nConnection: close\r\n",
                                   body);
        EXPECT_TRUE(response.has_value()) << method << " " << target;
        if (!response) return {};
        std::size_t const head_end = response->find("\r\n\r\n");
        EXPECT_NE(head_end, std::string::npos) << *response;
        if (head_end == std::string::npos) return {};
        return {response->substr(0, response->find("\r\n")), response->substr(0, head_end + 2),
                response->substr(head_end + 4)};
    }
    Answer frame(std::string const& spec) { return ask("POST", "/frame", spec); }

    Seen lastSeen() {
        std::lock_guard const lock(m_mutex);
        return m_seen.empty() ? Seen{} : m_seen.back();
    }
    std::size_t seenCount() {
        std::lock_guard const lock(m_mutex);
        return m_seen.size();
    }

    std::unique_ptr<FrameServer> m_server;
    std::uint16_t m_port = 0;
    std::atomic<bool> m_stop = false;
    std::atomic<bool> m_returned = false;
    std::atomic<bool> m_no_picture = false;
    milliseconds m_draw_takes{0};
    std::mutex m_mutex;
    std::vector<Seen> m_seen;
    std::thread m_thread;
};

bool hasStatus(Answer const& answer, std::string const& code) {
    return answer.status_line.find(" " + code + " ") != std::string::npos;
}

std::string bytesOf(std::vector<std::uint8_t> const& bytes) { return {bytes.begin(), bytes.end()}; }

TEST_F(ServeModelFramesTest, AFrameIsTheDrawnPixelsWithItsSizeAndTimes) {
    m_draw_takes = milliseconds(20);
    serve();
    Answer const answer = frame("suit = heavy\nsettle_ms = 0\n");
    EXPECT_TRUE(hasStatus(answer, "200")) << answer.status_line;
    EXPECT_EQ(answer.header("Content-Type"), "application/octet-stream");
    EXPECT_EQ(answer.header("X-Frame-Width"), "2");
    EXPECT_EQ(answer.header("X-Frame-Height"), "1");
    EXPECT_EQ(answer.body, bytesOf(pictureOf(lastSeen())));
    EXPECT_EQ(lastSeen().suit, suit::SuitType::k_heavy);

    std::string const micros = answer.header("X-Frame-Micros");
    std::size_t const comma = micros.find(',');
    ASSERT_NE(comma, std::string::npos) << micros;
    ASSERT_EQ(micros.find_first_not_of("0123456789,"), std::string::npos) << micros;
    EXPECT_GE(std::stoll("0" + micros.substr(comma + 1)), 20'000) << "the draw slept 20 ms";
}

TEST_F(ServeModelFramesTest, ABadLineAndAConflictAre400WithTheirMessage) {
    serve();
    Answer const bad_line = frame("suit = heavy\ncolour = red\n");
    EXPECT_TRUE(hasStatus(bad_line, "400")) << bad_line.status_line;
    EXPECT_EQ(bad_line.header("Content-Type"), "text/plain");
    EXPECT_EQ(bad_line.body, "line 2: unknown key 'colour'\n");
    Answer const conflict = frame("suit = light\nin_hand = weapon_3\n");
    EXPECT_TRUE(hasStatus(conflict, "400")) << conflict.status_line;
    EXPECT_EQ(conflict.header("Content-Type"), "text/plain");
    EXPECT_EQ(conflict.body, "in_hand names an empty slot\n");
    EXPECT_EQ(seenCount(), 0U) << "nothing was drawn";
    EXPECT_TRUE(hasStatus(frame("suit = light"), "200"));
}

TEST_F(ServeModelFramesTest, NoPictureIs500) {
    m_no_picture = true;
    serve();
    Answer const answer = frame("");
    EXPECT_TRUE(hasStatus(answer, "500")) << answer.status_line;
    EXPECT_EQ(answer.header("Content-Type"), "text/plain");
    EXPECT_EQ(answer.body, "no picture\n");
    m_no_picture = false;
    EXPECT_TRUE(hasStatus(frame(""), "200"));
}

TEST_F(ServeModelFramesTest, AnythingButPostFrameIs404) {
    serve();
    for (auto const& [method, target] : std::vector<std::pair<std::string, std::string>>{
             {"GET", "/frame"}, {"PUT", "/frame"}, {"POST", "/"}, {"POST", "/frames"}}) {
        Answer const answer = ask(method, target);
        EXPECT_TRUE(hasStatus(answer, "404")) << method << " " << target;
        EXPECT_EQ(answer.header("Content-Type"), "text/plain");
        EXPECT_EQ(answer.body, "unknown endpoint\n");
    }
    EXPECT_EQ(seenCount(), 0U);
}

// The first frame is at the settled time; one after a pause shows the suit later, by the longest
// step at most.
TEST_F(ServeModelFramesTest, TheSuitLivesOnBetweenTwoFrames) {
    serve();
    std::string const spec = "settle_ms = 50\n";
    EXPECT_TRUE(hasStatus(frame(spec), "200"));
    Seen const first = lastSeen();
    EXPECT_EQ(first.pose_ns, 50'000'000);
    std::this_thread::sleep_for(milliseconds(20));
    EXPECT_TRUE(hasStatus(frame(spec), "200"));
    Seen const second = lastSeen();
    EXPECT_EQ(second.agent_id, first.agent_id);
    EXPECT_GE(second.pose_ns, first.pose_ns + 20'000'000);
    std::this_thread::sleep_for(2 * std::chrono::nanoseconds(k_model_run_max_step_ns));
    EXPECT_TRUE(hasStatus(frame(spec), "200"));
    // The remainder of the second frame counts too, so the bound is one step above it.
    EXPECT_LE(lastSeen().pose_ns, second.pose_ns + k_model_run_max_step_ns);
    EXPECT_GT(lastSeen().pose_ns, second.pose_ns);
}

TEST_F(ServeModelFramesTest, ReturnsAfterTheIdleLimit) {
    auto const began = Clock::now();
    serve(milliseconds(150));
    EXPECT_TRUE(returnsInTime());
    EXPECT_GE(Clock::now() - began, milliseconds(150));
}

// The requests together take longer than the limit; no pause between two of them does.
TEST_F(ServeModelFramesTest, EachRequestStartsTheIdleLimitAnew) {
    serve(milliseconds(3000));
    for (int i = 0; i < 4; ++i) {
        EXPECT_TRUE(hasStatus(ask("GET", "/"), "404")) << i;
        std::this_thread::sleep_for(milliseconds(1000));
    }
    EXPECT_FALSE(m_returned);
}

TEST_F(ServeModelFramesTest, ARefusedRequestDoesNotKeepItAlive) {
    serve(milliseconds(300));
    // Each request on a thread of its own: after the return nobody answers it.
    std::vector<std::thread> pages;
    auto const deadline = Clock::now() + k_patience;
    while (!m_returned && Clock::now() < deadline) {
        pages.emplace_back([port = m_port] {
            (void)httpRequestWithHeaders(port, "GET", "/",
                                         "Host: 127.0.0.1\r\nOrigin: http://example.com\r\n");
        });
        std::this_thread::sleep_for(milliseconds(50));
    }
    EXPECT_TRUE(m_returned);
    stop();
    m_server.reset();  // closes what is still open, so every page's request ends
    for (std::thread& page : pages) page.join();
}

TEST_F(ServeModelFramesTest, ReturnsWhenStopTurnsTrue) {
    serve();
    EXPECT_TRUE(hasStatus(frame("settle_ms = 0"), "200"));
    EXPECT_FALSE(m_returned);
    m_stop = true;
    EXPECT_TRUE(returnsInTime());
}

// Smoke: a page asks for a picture, turns the camera, changes the suit and switches the slot, then
// the viewer is told to stop.
TEST_F(ServeModelFramesTest, SmokeAPageTurnsChangesAndSwitchesTheSuit) {
    serve();
    std::string const heavy = "suit = heavy\nsettle_ms = 0\n";
    std::string const light = "suit = light\nsettle_ms = 0\ncamera_at = 3500,0,1600\n";
    std::vector<Seen> seen;
    std::vector<std::string> pictures;
    for (std::string const& spec :
         {heavy, heavy + "camera_at = 3500,0,1600\n", light, light + "in_hand = melee\n"}) {
        // Time for at least one tick, so the slot switch is under way in its own frame.
        std::this_thread::sleep_for(milliseconds(30));
        Answer const answer = frame(spec);
        ASSERT_TRUE(hasStatus(answer, "200")) << answer.status_line << answer.body;
        seen.push_back(lastSeen());
        EXPECT_EQ(answer.body, bytesOf(pictureOf(seen.back())));
        pictures.push_back(answer.body);
    }
    EXPECT_EQ(seen[1].agent_id, seen[0].agent_id);
    EXPECT_NE(seen[1].camera.yaw_rad, seen[0].camera.yaw_rad);
    EXPECT_EQ(seen[2].suit, suit::SuitType::k_light);
    EXPECT_NE(seen[2].agent_id, seen[1].agent_id);
    EXPECT_EQ(seen[3].agent_id, seen[2].agent_id);
    EXPECT_EQ(seen[3].slot, static_cast<std::uint8_t>(InventorySlot::k_melee));
    EXPECT_NE(seen[2].slot, seen[3].slot);
    for (std::size_t i = 1; i < pictures.size(); ++i) EXPECT_NE(pictures[i], pictures[i - 1]);
    m_stop = true;
    EXPECT_TRUE(returnsInTime());
}

}  // namespace
}  // namespace unbound::app
