/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The shipped slow-motion example track previewed live through stepShell: its speed keys become
// k_set_speed commands into and out of the slow stretch, and a spectator key hands back.
#include <gtest/gtest.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/shell.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::shell {
namespace {

constexpr char const* k_track_path = "tools/capture/examples/demo_b_slowmo.track.ubd";
constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_frame_ns = 16'000'000;
constexpr KeyCode k_spec_next_key = 10;

std::shared_ptr<CameraTrack const> loadExample(char const* path = k_track_path) {
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    std::string const text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    CameraTrackParse p = parseCameraTrack(text);
    EXPECT_TRUE(p.track.has_value()) << p.error;
    return std::make_shared<CameraTrack const>(p.track.value_or(CameraTrack{}));
}

class ReplayTrackPreviewSmokeTest : public ::testing::Test {
   protected:
    ReplayTrackPreviewSmokeTest() {
        m_session.replay_mode = true;
        m_session.config_dir = ::testing::TempDir();
        m_tracked = m_session;
        m_tracked.camera_track = loadExample();
        m_bindings.spec_next.keys[0] = k_spec_next_key;
        m_state = makeShellState(m_tracked, m_config);
        m_plain = makeShellState(m_session, m_config);
    }

    // A replay view at recording time `shown_ms` (displayed exactly there with fraction 1),
    // agents 0 (the track's) and 1, playing at m_percent.
    std::shared_ptr<SessionView> view(std::int64_t shown_ms) const {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        v->local.has_body = false;
        v->local.bodiless_kind = ui::BodilessKind::k_watching;
        v->replay_playback.active = true;
        v->replay_playback.viewer = 0;
        v->replay_playback.start_ns = 0;
        v->replay_playback.end_ns = 10'000 * k_ms;
        v->replay_playback.position_ns = shown_ms * k_ms;
        v->replay_playback.percent = m_percent;
        std::vector<PlayerState> others;
        for (std::uint64_t const id : {std::uint64_t{0}, std::uint64_t{1}}) {
            PlayerState agent;
            agent.spawn.agent_id = id;
            agent.spawn.team_id = 1;
            agent.live.vitals.armor = 500;
            others.push_back(agent);
        }
        v->others = std::make_shared<std::vector<PlayerState> const>(std::move(others));
        return v;
    }

    // One frame at `shown_ms` for the tracked session and a trackless twin: {plain, tracked}.
    std::pair<ShellOutputs, ShellOutputs> frame(std::int64_t shown_ms,
                                                std::vector<ShellEvent> events = {}) {
        m_now_ns += k_frame_ns;
        FrameInputs in;
        in.now_ns = m_now_ns;
        in.epoch_now_ns = m_now_ns;
        in.events = std::move(events);
        in.display_width = 1280.0F;
        in.display_height = 720.0F;
        in.window_width = 1280;
        in.window_height = 720;
        in.view = view(shown_ms);
        in.config = &m_config;
        in.bindings = &m_bindings;
        in.input_bindings = &m_input_bindings;
        in.session = &m_session;
        in.map = ShellMap{&m_map, &m_overview_levels, &m_structures, &m_flag_stands, 0.0};
        in.backend_3d = true;
        in.supports_mouselook = true;
        in.sub_tick_override = 1.0;
        FrameInputs with = in;
        with.session = &m_tracked;
        std::pair<ShellOutputs, ShellOutputs> out;
        out.first = stepShell(m_plain, in);
        out.second = stepShell(m_state, with);
        return out;
    }

    // Steps a few frames at `shown_ms`, the view applying each k_set_speed on the next frame;
    // appends every issued speed to m_sent.
    void playAt(std::int64_t shown_ms) {
        for (int i = 0; i < 3; ++i) {
            ShellOutputs const out = frame(shown_ms).second;
            if (!out.requests.playback) continue;
            ASSERT_EQ(out.requests.playback->kind, PlaybackCommandKind::k_set_speed) << shown_ms;
            m_sent.push_back(out.requests.playback->percent);
            m_percent = out.requests.playback->percent;
        }
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    ShellSession m_tracked;
    GameMap m_map = flatFloor();
    OverviewLevels m_overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels m_structures;
    std::vector<MapObjective> m_flag_stands;
    ShellState m_state;
    ShellState m_plain;
    std::int64_t m_now_ns = 0;
    int m_percent = 100;
    std::vector<int> m_sent;
};

TEST_F(ReplayTrackPreviewSmokeTest, TheSpeedEasesIntoTheSlowStretchAndBackToAHundred) {
    ASSERT_FALSE(m_tracked.camera_track->speed_keys.empty());
    for (std::int64_t const ms : {0, 300, 600}) playAt(ms);
    ASSERT_FALSE(m_sent.empty());
    for (std::size_t i = 1; i < m_sent.size(); ++i) {
        EXPECT_LE(m_sent[i], m_sent[i - 1]) << i;
    }
    EXPECT_LT(m_sent.back(), 100);
    std::size_t const into = m_sent.size();
    playAt(1500);
    ASSERT_EQ(m_sent.size(), into + 1);
    EXPECT_EQ(m_sent.back(), 100);
    EXPECT_FALSE(m_state.camera_track.released);
}

TEST_F(ReplayTrackPreviewSmokeTest, ASpectatorKeyInTheSlowStretchEndsTheShotsAndTheCommands) {
    for (std::int64_t const ms : {0, 300, 600}) playAt(ms);
    ShellOutputs const shot = frame(600).second;
    ASSERT_TRUE(shot.frame.scene.camera_override.has_value());
    auto const [plain, released] = frame(600, {KeyEvent{k_spec_next_key, true, false, 0}});
    EXPECT_TRUE(m_state.camera_track.released);
    EXPECT_FALSE(released.requests.playback.has_value());
    for (std::int64_t const ms : {600, 1500}) {
        auto const [p, r] = frame(ms);
        EXPECT_FALSE(r.requests.playback.has_value()) << ms;
        EXPECT_EQ(r.frame.scene.camera_override.has_value(),
                  p.frame.scene.camera_override.has_value())
            << ms;
        EXPECT_EQ(r.frame.scene.fly_active, p.frame.scene.fly_active) << ms;
        EXPECT_EQ(r.frame.scene.follow_first_person, p.frame.scene.follow_first_person) << ms;
    }
}

// The shipped scoreboard example track through the same rig: the track holds the board open
// inside its on stretch until a speed key releases it.
class ReplayTrackScoreboardSmokeTest : public ReplayTrackPreviewSmokeTest {
   protected:
    static constexpr KeyCode k_faster_key = 11;

    ReplayTrackScoreboardSmokeTest() {
        m_tracked.camera_track = loadExample("tools/capture/examples/scoreboard.track.ubd");
        m_bindings.spec_faster.keys[0] = k_faster_key;
        m_state = makeShellState(m_tracked, m_config);
    }
};

TEST_F(ReplayTrackScoreboardSmokeTest, TheTrackShowsTheBoardUntilASpeedKeyReleasesIt) {
    for (int i = 0; i < 3; ++i) frame(1000);
    auto const [plain, tracked] = frame(1000);
    EXPECT_FALSE(plain.frame.overlays.show_scoreboard);
    EXPECT_TRUE(tracked.frame.overlays.show_scoreboard);

    auto const [p, released] = frame(1000, {KeyEvent{k_faster_key, true, false, 0}});
    ASSERT_TRUE(m_state.camera_track.released);
    EXPECT_FALSE(released.frame.overlays.show_scoreboard);
    for (int i = 0; i < 2; ++i) {
        EXPECT_FALSE(frame(1000).second.frame.overlays.show_scoreboard) << i;
    }
}

}  // namespace
}  // namespace unbound::shell
