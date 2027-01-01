/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/frame_assembly.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/bounds_grid_tuning.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/spawn_zone_mesh.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/follow_layout.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/shell/hud_state.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/replay_label.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/follow_announcement.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/spectator_list.hpp"

// frame_assembly.hpp's Doxygen: the fps window, the snapshot arrival stamp, the bot suit memory,
// the layout choice, the spectator HUD pointer and its drags, the sub-tick advance, displayName,
// the replay label and assembleFrame's scene and overlays.
namespace unbound::shell {
namespace {

constexpr std::int64_t k_second_ns = 1'000'000'000;
constexpr float k_w = 1920.0F;
constexpr float k_h = 1080.0F;

render::HudElement parseOk(std::string const& line) {
    auto result = render::parseHudElement(line, 0);
    if (!std::holds_alternative<render::HudElement>(result)) {
        ADD_FAILURE() << "expected a clean parse for: " << line;
        return render::HudElement{};
    }
    return std::get<render::HudElement>(result);
}

PlayerState bot(std::uint64_t id, suit::SuitType suit) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    return p;
}

class FrameAssemblyTest : public ::testing::Test {
   protected:
    FrameAssemblyTest() {
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_in.now_ns = k_second_ns;
        m_in.display_width = k_w;
        m_in.display_height = k_h;
        m_in.held_keys.assign(512, false);
        m_view = std::make_shared<SessionView>();
        m_view->team_count = 2;
        m_in.view = m_view;
        m_context.match = &m_match;
        m_reload.spectator_hud_layout.elements = {
            parseOk("type=player_list anchor=left pivot=left offset=12,0 size=380,300 team=0 "
                    "team_bg=1"),
            parseOk("type=timeline anchor=bottom offset=0,-12 size=900,28"),
            parseOk("type=transport anchor=bottom offset=0,-58 size=240,36"),
            parseOk("type=speed_dial anchor=bottom offset=300,-58 size=150,32"),
        };
        // team_bg above is what the teamless derivation clears, so the three layouts all differ.
        m_reload.teamless_spectator_hud_layout =
            render::teamlessSpectatorLayout(m_reload.spectator_hud_layout);
        m_reload.hud_layout.elements = {
            parseOk("type=score anchor=top offset=0,8 size=440,56"),
            parseOk("type=chat anchor=bottom-left offset=12,-40 size=300,120 mirror=follow"),
            parseOk("type=text anchor=top offset=0,90 text=watching when=follow"),
        };
    }

    // A replay with an active playback: the spectator HUD is on and its playback elements hit.
    void replayOn() {
        m_session.replay_mode = true;
        m_view->replay_playback.active = true;
        m_view->replay_playback.start_ns = k_second_ns;
        m_view->replay_playback.end_ns = 101 * k_second_ns;
        m_view->replay_playback.position_ns = 5 * k_second_ns;
        begin();
        drawLayout();
    }

    // The drawn layout as an assembleFrame on the current state would have left it, without
    // touching the seeded rows: what the HUD pointer hits.
    void drawLayout() {
        m_state.drawn_layout =
            resolveFollowLayout(activeHudLayout(m_state, m_reload), m_state.followed_team);
    }

    // The HUD draws the state's drawn layout, resolved from `source` for the team of the agent
    // the frame follows, or for no team while the player layout draws a kill-cam or highlight.
    void expectDrawnFrom(FrameAssembly const& a, render::HudLayout const& source,
                         char const* what) {
        EXPECT_EQ(a.hud.layout, &m_state.drawn_layout) << what;
        EXPECT_EQ(&drawnHudLayout(m_state), &m_state.drawn_layout) << what;
        ASSERT_FALSE(source.elements.empty()) << what << ": nothing to compare";
        std::optional<std::uint8_t> team;
        bool const replayed_player_hud =
            m_state.follow_hud_active && (m_death.killcam_on || m_view->highlight.active);
        if (a.hud.followed != nullptr && !replayed_player_hud) team = a.hud.followed->spawn.team_id;
        EXPECT_EQ(m_state.followed_team, team) << what;
        render::HudLayout const want = resolveFollowLayout(source, team);
        ASSERT_EQ(m_state.drawn_layout.elements.size(), want.elements.size()) << what;
        for (std::size_t i = 0; i < want.elements.size(); ++i) {
            EXPECT_EQ(render::serializeHudElement(m_state.drawn_layout.elements[i]),
                      render::serializeHudElement(want.elements[i]))
                << what << " " << i;
        }
    }

    // The header names "the view's world tick" without saying which of SessionView::world_tick
    // and LocalPlayerView::world_tick; both carry the same published tick, so both are set.
    void setWorldTick(std::int64_t ticks) {
        m_view->world_tick = tickFromNanos(ticks * k_physics_tick_ns);
        m_view->local.world_tick = m_view->world_tick;
    }

    void begin() { beginAssemblyFrame(m_state, *m_view, m_session, m_death, false, m_in.now_ns); }

    render::HudRect rect(std::size_t i) const {
        return render::resolveHudRect(m_reload.spectator_hud_layout.elements[i],
                                      static_cast<int>(k_w), static_cast<int>(k_h), 0.0F, 0.0F);
    }

    HudPointerOutput press(float x, float y) {
        HudPointerInputs pointer;
        pointer.press = std::make_pair(x, y);
        pointer.mouse_x = x;
        return updateHudPointer(m_state, m_in, pointer, m_ids, m_requests);
    }

    HudPointerOutput drag(float mouse_x) {
        HudPointerInputs pointer;
        pointer.mouse_x = mouse_x;
        return updateHudPointer(m_state, m_in, pointer, m_ids, m_requests);
    }

    // The spawn screen up on a map with one team-1 zone: the assembly shows the spawn zones.
    void spawnScreenWithAZone() {
        SpawnZone zone;
        zone.footprint.radius_mm = 1000.0;
        zone.team_id = 1;
        m_map.spawn_zones = {zone};
        m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    }

    FrameAssembly assemble() {
        return assembleFrame(m_state, m_in, m_context, m_screen, m_cameras, m_death, m_funnel,
                             m_reload);
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    FrameInputs m_in;
    std::shared_ptr<SessionView> m_view;
    GameMap m_map = flatFloor();
    OverviewLevels m_overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels m_structures;
    std::vector<MapObjective> m_flag_stands;
    MatchHudView m_match;
    AssemblyContext m_context{.map = m_map,
                              .overview_levels = m_overview_levels,
                              .overview_structures = m_structures,
                              .flag_stands = m_flag_stands};
    AssemblyState m_state = makeAssemblyState(k_second_ns);
    DeathState m_death;
    HotReloadState m_reload;
    ScreenState m_screen;
    CameraState m_cameras;
    FunnelState m_funnel;
    RequestState m_ids;
    ShellRequests m_requests;
};

// -- the large scoreboard -------------------------------------------------------------------

// A view with one scored player and three watchers.
class LargeScoreboardAssemblyTest : public FrameAssemblyTest {
   protected:
    LargeScoreboardAssemblyTest() {
        PlayerScore row;
        row.agent_id = 7;
        row.team_id = 1;
        m_view->stats =
            std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
        m_watchers.total = 3;
        m_watchers.names = {"Ann", "Bob"};
        m_view->spectators = std::make_shared<SpectatorList const>(m_watchers);
        begin();
    }

    void holdTab(bool held) { m_in.held_keys[k_key_tab] = held; }

    void expectFilled(FrameAssembly const& a) const {
        ASSERT_EQ(a.overlays.scoreboard.size(), 1U);
        EXPECT_EQ(a.overlays.scoreboard[0].team_id, 1);
        EXPECT_EQ(a.overlays.spectators, m_watchers);
    }

    SpectatorList m_watchers;
};

TEST_F(LargeScoreboardAssemblyTest, TheOpenBoardFillsRowsAndSpectatorsButShowsNoTabBoard) {
    ASSERT_TRUE(assemble().overlays.scoreboard.empty());
    m_context.large_scoreboard_open = true;
    for (bool const tab : {false, true}) {
        holdTab(tab);
        FrameAssembly const a = assemble();
        EXPECT_FALSE(a.overlays.show_scoreboard) << tab;
        expectFilled(a);
    }
}

TEST_F(LargeScoreboardAssemblyTest, ASpentTabShowsNoTabBoard) {
    holdTab(true);
    FrameAssembly const fresh = assemble();
    EXPECT_TRUE(fresh.overlays.show_scoreboard);
    expectFilled(fresh);

    m_context.tab_spent = true;
    FrameAssembly const spent = assemble();
    EXPECT_FALSE(spent.overlays.show_scoreboard);
    EXPECT_TRUE(spent.overlays.scoreboard.empty());
    EXPECT_EQ(spent.overlays.spectators, SpectatorList{});
}

TEST_F(LargeScoreboardAssemblyTest, ACameraTracksBoardYieldsToTheOpenLargeOne) {
    m_context.track_scoreboard = true;
    m_context.tab_spent = true;
    FrameAssembly const closed = assemble();
    EXPECT_TRUE(closed.overlays.show_scoreboard) << "a spent Tab does not hide the track's board";
    expectFilled(closed);

    m_context.large_scoreboard_open = true;
    FrameAssembly const open = assemble();
    EXPECT_FALSE(open.overlays.show_scoreboard);
    expectFilled(open);
}

// -- makeAssemblyState / beginAssemblyFrame -------------------------------------------------

TEST_F(FrameAssemblyTest, FirstStateIsEmptyWithTheFpsWindowStartingNow) {
    AssemblyState const s = makeAssemblyState(7 * k_second_ns);
    EXPECT_EQ(s.fps_window_start_ns, 7 * k_second_ns);
    EXPECT_EQ(s.frame_count, 0);
    EXPECT_TRUE(s.bot_suit_memory.empty());
    EXPECT_TRUE(s.spectator_rows.empty());
    EXPECT_FALSE(s.scrub_timeline_index.has_value());
    EXPECT_FALSE(s.scrub_speed_index.has_value());
}

TEST_F(FrameAssemblyTest, FpsIsTheFrameCountOverTheWindowOnceASecondHasPassed) {
    double const before = m_state.fps;
    for (int i = 1; i <= 9; ++i) {
        m_in.now_ns = k_second_ns + i * (k_second_ns / 10);
        begin();
        EXPECT_EQ(m_state.fps, before) << "window not full yet at frame " << i;
    }
    m_in.now_ns = 2 * k_second_ns;
    begin();
    EXPECT_NEAR(m_state.fps, 10.0, 1e-9);
    EXPECT_EQ(m_state.fps_window_start_ns, 2 * k_second_ns);
}

TEST_F(FrameAssemblyTest, MaxFpsIsTheRefreshUnderVsyncElseTheConfiguredCap) {
    m_config.max_render_fps = 200.0;
    m_in.display_refresh_hz = 144.0;
    m_config.vsync = true;
    begin();
    EXPECT_EQ(assemble().hud.max_fps, 144.0);
    m_config.vsync = false;
    EXPECT_EQ(assemble().hud.max_fps, 200.0);
}

TEST_F(FrameAssemblyTest, MaxFpsIsZeroUnderVsyncWhenTheRefreshIsUnknown) {
    m_config.vsync = true;
    m_in.display_refresh_hz = 0.0;
    begin();
    EXPECT_EQ(assemble().hud.max_fps, 0.0);
}

TEST_F(FrameAssemblyTest, FpsDividesByTheElapsedSecondsNotByOne) {
    // From a window start at 1 s: a frame at 1.5 s (0.5 s elapsed, open), then one at 2.5 s
    // closes the window at 1.5 s elapsed with 2 frames: 2 / 1.5, not 2 / 1.
    m_in.now_ns = k_second_ns + k_second_ns / 2;
    begin();
    m_in.now_ns = 2 * k_second_ns + k_second_ns / 2;
    begin();
    EXPECT_NEAR(m_state.fps, 2.0 / 1.5, 1e-9);
    EXPECT_EQ(m_state.fps_window_start_ns, 2 * k_second_ns + k_second_ns / 2);
}

TEST_F(FrameAssemblyTest, ANewWorldTickStampsTheArrivalAndTheSameTickDoesNot) {
    setWorldTick(1);
    m_in.now_ns = 3 * k_second_ns;
    begin();
    EXPECT_EQ(m_state.snapshot_arrival_ns, 3 * k_second_ns);
    m_in.now_ns = 3 * k_second_ns + 5'000'000;
    begin();
    EXPECT_EQ(m_state.snapshot_arrival_ns, 3 * k_second_ns);
    setWorldTick(2);
    begin();
    EXPECT_EQ(m_state.snapshot_arrival_ns, 3 * k_second_ns + 5'000'000);
}

TEST_F(FrameAssemblyTest, LastSnapshotFollowsTheLocalWorldTick) {
    setWorldTick(3);
    begin();
    EXPECT_EQ(m_state.last_snapshot_ns, toNanos(m_view->local.world_tick));
    setWorldTick(4);
    begin();
    EXPECT_EQ(m_state.last_snapshot_ns, toNanos(m_view->local.world_tick));
}

TEST_F(FrameAssemblyTest, EveryOtherAgentIsRememberedWithItsLatestSuitAndNeverForgotten) {
    m_view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{bot(5, suit::SuitType::k_light), bot(6, suit::SuitType::k_heavy)});
    begin();
    m_view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{bot(5, suit::SuitType::k_medium)});
    begin();
    ASSERT_EQ(m_state.bot_suit_memory.count(5), 1U);
    ASSERT_EQ(m_state.bot_suit_memory.count(6), 1U);
    EXPECT_EQ(m_state.bot_suit_memory.at(5), suit::SuitType::k_medium);
    EXPECT_EQ(m_state.bot_suit_memory.at(6), suit::SuitType::k_heavy);
}

TEST_F(FrameAssemblyTest, PlayerWithABodyGetsThePlayerHud) {
    m_view->local.has_body = true;
    begin();
    EXPECT_FALSE(m_state.spectator_hud_active);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.hud_layout);
}

TEST_F(FrameAssemblyTest, WatcherGetsTheSpectatorHud) {
    m_view->team_count = 2;
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    begin();
    EXPECT_TRUE(m_state.spectator_hud_active);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.spectator_hud_layout);
}

TEST_F(FrameAssemblyTest, TeamlessWatcherGetsTheTeamlessSpectatorHud) {
    m_view->team_count = 0;
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    begin();
    EXPECT_TRUE(m_state.teamless);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.teamless_spectator_hud_layout);
}

TEST_F(FrameAssemblyTest, TeamlessIsTrueOnlyWithoutNumberedTeams) {
    m_view->team_count = 0;
    begin();
    EXPECT_TRUE(m_state.teamless);
    m_view->team_count = 2;
    begin();
    EXPECT_FALSE(m_state.teamless);
    m_view->team_count = 4;
    begin();
    EXPECT_FALSE(m_state.teamless);
}

TEST_F(FrameAssemblyTest, SpectatorHudLayoutIsTheTeamlessOneOnlyWhileTeamless) {
    m_session.replay_mode = true;
    m_view->team_count = 0;
    begin();
    EXPECT_EQ(&spectatorHudLayout(m_state, m_reload), &m_reload.teamless_spectator_hud_layout);
    m_view->team_count = 2;
    begin();
    EXPECT_EQ(&spectatorHudLayout(m_state, m_reload), &m_reload.spectator_hud_layout);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.spectator_hud_layout);
}

TEST_F(FrameAssemblyTest, TeamlessHiddenSpectatorHudIsEmpty) {
    m_view->team_count = 0;
    m_reload.teamless_spectator_hud_layout =
        render::teamlessSpectatorLayout(m_reload.spectator_hud_layout);
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    begin();
    m_state.hud_hidden = true;
    render::HudLayout const& active = activeHudLayout(m_state, m_reload);
    EXPECT_TRUE(active.elements.empty());
}

TEST_F(FrameAssemblyTest, TeamlessPlayerWithABodyKeepsThePlayerHud) {
    m_view->team_count = 0;
    m_view->local.has_body = true;
    begin();
    EXPECT_FALSE(m_state.spectator_hud_active);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.hud_layout);
}

TEST_F(FrameAssemblyTest, FunnelOwedBodilessPlayerKeepsThePlayerHud) {
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_owed;
    begin();
    EXPECT_FALSE(m_state.spectator_hud_active);
}

TEST_F(FrameAssemblyTest, ReplayGetsTheSpectatorHud) {
    m_session.replay_mode = true;
    m_view->local.has_body = true;
    begin();
    EXPECT_TRUE(m_state.spectator_hud_active);
}

TEST_F(FrameAssemblyTest, KillCamAndDeathCamGetTheSpectatorHud) {
    m_view->local.has_body = true;
    m_death.killcam_on = true;
    begin();
    EXPECT_TRUE(m_state.spectator_hud_active);
    m_death.killcam_on = false;
    m_death.death_cam = DeathCam{};
    m_death.death_cam_posed = true;
    begin();
    EXPECT_TRUE(m_state.spectator_hud_active);
    m_death.death_cam_posed = false;
    begin();
    EXPECT_FALSE(m_state.spectator_hud_active);
}

TEST_F(FrameAssemblyTest, AHighlightGetsTheSpectatorHudEvenWithABody) {
    m_view->local.has_body = true;
    m_view->highlight.active = true;
    begin();
    EXPECT_TRUE(m_state.spectator_hud_active);
    m_view->highlight.active = false;
    begin();
    EXPECT_FALSE(m_state.spectator_hud_active);
}

// -- updateHudPointer / endHudDrags ---------------------------------------------------------

TEST_F(FrameAssemblyTest, PressDoesNothingWhileTheSpectatorHudIsOff) {
    m_view->local.has_body = true;
    m_view->replay_playback.active = true;
    begin();
    m_state.drawn_layout = m_reload.spectator_hud_layout;
    render::HudRect const r = rect(2);
    HudPointerOutput const out = press(r.x + r.w / 2.0F, r.y + r.h / 2.0F);
    EXPECT_FALSE(out.hit);
    EXPECT_FALSE(out.follow_agent.has_value());
    EXPECT_FALSE(m_requests.playback.has_value());
}

TEST_F(FrameAssemblyTest, PressOnAPlayerRowAsksToFollowThatAgent) {
    replayOn();
    render::SpectatorRow row;
    row.agent_id = 42;
    row.name = "p42";
    m_state.spectator_rows = {row};
    render::HudElement const& list = m_reload.spectator_hud_layout.elements[0];
    auto const laid = render::playerListRows(rect(0), list.font_px, 1);
    ASSERT_EQ(laid.size(), 1U);
    HudPointerOutput const out =
        press(laid[0].row.x + laid[0].row.w / 2.0F, laid[0].row.y + laid[0].row.h / 2.0F);
    EXPECT_TRUE(out.hit);
    ASSERT_TRUE(out.follow_agent.has_value());
    EXPECT_EQ(*out.follow_agent, 42U);
    EXPECT_FALSE(m_requests.playback.has_value());
}

TEST_F(FrameAssemblyTest, PressOnPlayPauseIssuesTogglePause) {
    replayOn();
    auto const buttons = render::transportButtons(rect(2));
    HudPointerOutput const out =
        press(buttons[2].x + buttons[2].w / 2.0F, buttons[2].y + buttons[2].h / 2.0F);
    EXPECT_TRUE(out.hit);
    EXPECT_FALSE(out.follow_agent.has_value());
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_toggle_pause);
}

TEST_F(FrameAssemblyTest, PressOnAJumpButtonIssuesJumpByItsDelta) {
    replayOn();
    auto const buttons = render::transportButtons(rect(2));
    for (std::size_t i : {std::size_t{0}, std::size_t{1}, std::size_t{3}, std::size_t{4}}) {
        m_requests = {};
        EXPECT_TRUE(
            press(buttons[i].x + buttons[i].w / 2.0F, buttons[i].y + buttons[i].h / 2.0F).hit);
        ASSERT_TRUE(m_requests.playback.has_value()) << i;
        EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_jump_by) << i;
        EXPECT_EQ(m_requests.playback->ns, render::k_transport_jump_ns[i]) << i;
    }
}

TEST_F(FrameAssemblyTest, SpeedDialButtonsIssueSlowerResetAndFaster) {
    replayOn();
    render::SpeedDialLayout const l = render::speedDialLayout(rect(3));
    PlaybackCommandKind const want[3] = {
        PlaybackCommandKind::k_slower, PlaybackCommandKind::k_reset, PlaybackCommandKind::k_faster};
    for (std::size_t i = 0; i < 3; ++i) {
        m_requests = {};
        render::HudRect const b = l.buttons[i];
        EXPECT_TRUE(press(b.x + b.w / 2.0F, b.y + b.h / 2.0F).hit) << i;
        ASSERT_TRUE(m_requests.playback.has_value()) << i;
        EXPECT_EQ(m_requests.playback->kind, want[i]) << i;
    }
}

TEST_F(FrameAssemblyTest, PressOnTheTimelineJumpsAndDraggingKeepsSeekingUntilTheDragEnds) {
    replayOn();
    render::HudRect const r = rect(1);
    render::HudElement const& e = m_reload.spectator_hud_layout.elements[1];
    float const y = r.y + r.h / 2.0F;
    float const x1 = r.x + r.w * 0.25F;
    EXPECT_TRUE(press(x1, y).hit);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_jump_to);
    EXPECT_EQ(m_requests.playback->ns,
              render::timelineSeekNs(e, m_view->replay_playback, static_cast<int>(k_w),
                                     static_cast<int>(k_h), x1));

    m_requests = {};
    float const x2 = r.x + r.w * 0.75F;
    (void)drag(x2);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_jump_to);
    EXPECT_EQ(m_requests.playback->ns,
              render::timelineSeekNs(e, m_view->replay_playback, static_cast<int>(k_w),
                                     static_cast<int>(k_h), x2));

    m_requests = {};
    (void)drag(x2);
    EXPECT_FALSE(m_requests.playback.has_value()) << "an unchanged time is not re-sent";

    endHudDrags(m_state);
    (void)drag(r.x + r.w * 0.5F);
    EXPECT_FALSE(m_requests.playback.has_value());
}

TEST_F(FrameAssemblyTest, TimelineDragEndsWhenPlaybackStops) {
    replayOn();
    render::HudRect const r = rect(1);
    (void)press(r.x + r.w * 0.25F, r.y + r.h / 2.0F);
    m_requests = {};
    m_view->replay_playback.active = false;
    (void)drag(r.x + r.w * 0.75F);
    EXPECT_FALSE(m_requests.playback.has_value());
    m_view->replay_playback.active = true;
    (void)drag(r.x + r.w * 0.6F);
    EXPECT_FALSE(m_requests.playback.has_value()) << "the failed drag ended";
}

TEST_F(FrameAssemblyTest, PressOnTheSpeedBarSetsTheSpeedAndDragsIt) {
    replayOn();
    render::SpeedDialLayout const l = render::speedDialLayout(rect(3));
    float const y = l.bar.y + l.bar.h / 2.0F;
    EXPECT_TRUE(press(l.bar.x + 1.0F, y).hit);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_set_speed);
    int const first = m_requests.playback->percent;

    m_requests = {};
    (void)drag(l.bar.x + l.bar.w - 1.0F);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_set_speed);
    EXPECT_GT(m_requests.playback->percent, first);

    endHudDrags(m_state);
    m_requests = {};
    (void)drag(l.bar.x + 1.0F);
    EXPECT_FALSE(m_requests.playback.has_value());
}

// -- updateHudPointer at a UI scale: presses are window px, the layout is logical -------------

constexpr float k_logical_w = 1280.0F;
constexpr float k_logical_h = 720.0F;

TEST_F(FrameAssemblyTest, ScaledPressOnAPlayerRowFollowsAndTheUnscaledPressDoesNot) {
    m_in.display_width = k_logical_w;
    m_in.display_height = k_logical_h;
    replayOn();
    render::SpectatorRow row;
    row.agent_id = 42;
    row.name = "p42";
    m_state.spectator_rows = {row};
    // A list in the bottom-right corner: 1.5 times a point inside it lies past the logical screen.
    m_reload.spectator_hud_layout.elements = {
        parseOk("type=player_list anchor=bottom-right offset=-12,-12 size=200,100 team=0")};
    drawLayout();
    render::HudElement const& list = m_reload.spectator_hud_layout.elements[0];
    render::HudRect const list_rect =
        render::resolveHudRect(list, k_logical_w, k_logical_h, 0.0F, 0.0F);
    auto const laid = render::playerListRows(list_rect, list.font_px, 1);
    ASSERT_EQ(laid.size(), 1U);
    float const cx = laid[0].row.x + laid[0].row.w / 2.0F;
    float const cy = laid[0].row.y + laid[0].row.h / 2.0F;
    float const scale = 1.5F;
    // The unscaled press must land outside every element for the second half to mean anything.
    for (render::HudElement const& e : m_reload.spectator_hud_layout.elements) {
        render::HudRect const r = render::resolveHudRect(e, k_logical_w, k_logical_h, 0.0F, 0.0F);
        bool const inside = cx * scale >= r.x && cx * scale <= r.x + r.w && cy * scale >= r.y &&
                            cy * scale <= r.y + r.h;
        ASSERT_FALSE(inside);
    }

    m_in.ui_scale = scale;
    HudPointerOutput const scaled = press(cx * scale, cy * scale);
    EXPECT_TRUE(scaled.hit);
    ASSERT_TRUE(scaled.follow_agent.has_value());
    EXPECT_EQ(*scaled.follow_agent, 42U);

    m_in.ui_scale = 1.0F;
    HudPointerOutput const unscaled = press(cx * scale, cy * scale);
    EXPECT_FALSE(unscaled.hit);
    EXPECT_FALSE(unscaled.follow_agent.has_value());
}

TEST_F(FrameAssemblyTest, ScaledTimelineScrubSeeksAtTheLogicalMouseX) {
    m_in.display_width = k_logical_w;
    m_in.display_height = k_logical_h;
    float const scale = 1.5F;
    m_in.ui_scale = scale;
    replayOn();
    render::HudElement const& e = m_reload.spectator_hud_layout.elements[1];
    render::HudRect const r = render::resolveHudRect(e, k_logical_w, k_logical_h, 0.0F, 0.0F);
    float const y = r.y + r.h / 2.0F;
    float const x1 = r.x + r.w * 0.25F;
    EXPECT_TRUE(press(x1 * scale, y * scale).hit);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_jump_to);
    EXPECT_EQ(m_requests.playback->ns,
              render::timelineSeekNs(e, m_view->replay_playback, static_cast<int>(k_logical_w),
                                     static_cast<int>(k_logical_h), x1));

    m_requests = {};
    float const x2 = r.x + r.w * 0.75F;
    (void)drag(x2 * scale);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_jump_to);
    EXPECT_EQ(m_requests.playback->ns,
              render::timelineSeekNs(e, m_view->replay_playback, static_cast<int>(k_logical_w),
                                     static_cast<int>(k_logical_h), x2));
}

// -- advanceSubTick -------------------------------------------------------------------------

TEST_F(FrameAssemblyTest, SubTickIsTheWallFractionOfANewSnapshot) {
    m_state.snapshot_arrival_ns = k_second_ns;
    std::int64_t const tick = 16'000'000;
    double const f = advanceSubTick(m_state, 100, k_second_ns + tick / 4, tick);
    EXPECT_DOUBLE_EQ(f, subTickFraction(k_second_ns + tick / 4, k_second_ns, tick));
}

TEST_F(FrameAssemblyTest, SubTickNeverFallsBackWithinTheSameSnapshot) {
    m_state.snapshot_arrival_ns = k_second_ns;
    std::int64_t const tick = 16'000'000;
    double const first = advanceSubTick(m_state, 100, k_second_ns + tick / 2, tick);
    // A slower time scale stretches the tick mid-way: the raw fraction drops.
    double const second = advanceSubTick(m_state, 100, k_second_ns + tick / 2 + 1, 4 * tick);
    EXPECT_GE(second, first);
}

TEST_F(FrameAssemblyTest, SubTickRestartsLowerOnANewSnapshot) {
    m_state.snapshot_arrival_ns = k_second_ns;
    std::int64_t const tick = 16'000'000;
    double const first = advanceSubTick(m_state, 100, k_second_ns + tick * 3 / 4, tick);
    m_state.snapshot_arrival_ns = k_second_ns + tick;
    double const next = advanceSubTick(m_state, 200, k_second_ns + tick + tick / 8, tick);
    EXPECT_LT(next, first);
    EXPECT_DOUBLE_EQ(next,
                     subTickFraction(k_second_ns + tick + tick / 8, k_second_ns + tick, tick));
}

// -- displayName ----------------------------------------------------------------------------

TEST_F(FrameAssemblyTest, DisplayNamePrefersTheRosterName) {
    std::vector<AgentIdentity> roster{AgentIdentity{7, "alice"}};
    std::vector<PlayerState> bots{bot(7, suit::SuitType::k_heavy)};
    EXPECT_EQ(displayName(m_state, roster, bots, 7), "alice");
}

TEST_F(FrameAssemblyTest, DisplayNameOfALiveBotIsItsSuitBotName) {
    std::vector<PlayerState> bots{bot(8, suit::SuitType::k_heavy)};
    EXPECT_EQ(displayName(m_state, {}, bots, 8),
              std::string(botDisplayName(suit::SuitType::k_heavy)));
}

TEST_F(FrameAssemblyTest, DisplayNameOfAPrunedBotComesFromTheSuitMemory) {
    m_view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{bot(9, suit::SuitType::k_medium)});
    begin();
    m_view->others = std::make_shared<std::vector<PlayerState> const>();
    begin();
    EXPECT_EQ(displayName(m_state, {}, {}, 9),
              std::string(botDisplayName(suit::SuitType::k_medium)));
}

TEST_F(FrameAssemblyTest, DisplayNameOfAnUnknownAgentIsGeneric) {
    EXPECT_EQ(displayName(m_state, {}, {}, 1234), "agent 1234");
}

// -- replayLabelFor -------------------------------------------------------------------------

TEST_F(FrameAssemblyTest, RecordingWithoutASaveShowsRec) {
    replay::Status status;
    status.recording = replay::Fidelity{};
    ReplayLabelView const v = replayLabelFor(m_state, status, k_second_ns);
    EXPECT_FALSE(v.saved);
    EXPECT_EQ(v.text, app::replayLabel(status, false));
    EXPECT_FALSE(v.text.empty());
}

TEST_F(FrameAssemblyTest, NoRecordingAndNoSaveShowsNothing) {
    EXPECT_EQ(replayLabelFor(m_state, replay::Status{}, k_second_ns).text, "");
}

TEST_F(FrameAssemblyTest, ASaveShowsSavedForTheSavedLabelTimeThenGoesBack) {
    replay::Status status;
    status.recording = replay::Fidelity{};
    status.last_saved = "r.rpl";
    (void)replayLabelFor(m_state, status, k_second_ns);
    status.saves = 1;
    std::int64_t const t0 = 2 * k_second_ns;
    ReplayLabelView const at_save = replayLabelFor(m_state, status, t0);
    EXPECT_TRUE(at_save.saved);
    EXPECT_EQ(at_save.text, app::replayLabel(status, true));

    std::int64_t const ms = 1'000'000;
    EXPECT_TRUE(replayLabelFor(m_state, status, t0 + k_saved_label_ms * ms - 1).saved);
    ReplayLabelView const after = replayLabelFor(m_state, status, t0 + k_saved_label_ms * ms);
    EXPECT_FALSE(after.saved);
    EXPECT_EQ(after.text, app::replayLabel(status, false));
}

TEST_F(FrameAssemblyTest, ASecondSaveRestartsTheSavedLabel) {
    replay::Status status;
    status.saves = 1;
    std::int64_t const ms = 1'000'000;
    (void)replayLabelFor(m_state, status, k_second_ns);
    status.saves = 2;
    std::int64_t const t1 = k_second_ns + k_saved_label_ms * ms - 10;
    (void)replayLabelFor(m_state, status, t1);
    EXPECT_TRUE(replayLabelFor(m_state, status, t1 + k_saved_label_ms * ms - 1).saved);
}

TEST_F(FrameAssemblyTest, ANewRecordingSessionsFirstSaveShowsSavedAtTheSameCount) {
    std::int64_t const ms = 1'000'000;
    replay::Status first;
    first.session = 1;
    first.saves = 1;
    (void)replayLabelFor(m_state, first, k_second_ns);
    std::int64_t const later = k_second_ns + 2 * k_saved_label_ms * ms;
    ASSERT_FALSE(replayLabelFor(m_state, first, later).saved);

    replay::Status second;
    second.session = 2;
    (void)replayLabelFor(m_state, second, later + 1);
    second.saves = 1;
    EXPECT_TRUE(replayLabelFor(m_state, second, later + 2).saved);
}

TEST_F(FrameAssemblyTest, ANewRecordingSessionWithoutASaveShowsNoSaved) {
    std::int64_t const ms = 1'000'000;
    replay::Status first;
    first.session = 1;
    first.saves = 3;
    (void)replayLabelFor(m_state, first, k_second_ns);
    std::int64_t const later = k_second_ns + 2 * k_saved_label_ms * ms;

    replay::Status second;
    second.session = 2;
    EXPECT_FALSE(replayLabelFor(m_state, second, later).saved);
}

// -- assembleFrame / buildAssembledScene ----------------------------------------------------

TEST_F(FrameAssemblyTest, EgoWithABodyIsInTheWorldUnlessAKillCamIsOn) {
    m_view->local.has_body = true;
    begin();
    EXPECT_TRUE(assemble().ego_in_world);
    m_death.killcam_on = true;
    EXPECT_FALSE(assemble().ego_in_world);
}

TEST_F(FrameAssemblyTest, EgoWithABodyIsNotInTheWorldDuringAHighlight) {
    m_view->local.has_body = true;
    m_view->highlight.active = true;
    begin();
    EXPECT_FALSE(assemble().ego_in_world);
}

TEST_F(FrameAssemblyTest, EgoWithoutABodyIsNotInTheWorld) {
    m_view->local.has_body = false;
    begin();
    EXPECT_FALSE(assemble().ego_in_world);
}

TEST_F(FrameAssemblyTest, TeamPanelActiveVeilsTheMapAndDimsTheOwnZones) {
    spawnScreenWithAZone();
    m_funnel.server_team = 1;
    begin();
    FrameAssembly const a = assemble();
    ASSERT_TRUE(a.overlays.show_spawn_zones);
    EXPECT_EQ(a.overlays.spawn_zone_team, 1);
    EXPECT_TRUE(a.overlays.spawn_zone_own_dimmed);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil, ui::k_map_inactive_veil_alpha);
}

// A home zone and one spawn zone per map zone: a flag zone and a capture zone authored for team 1.
TEST_F(FrameAssemblyTest, SpawnZonesShowTheLiveOwnersWhenTheyFitTheMapElseTheAuthoredOnes) {
    spawnScreenWithAZone();
    MapZone flag;
    flag.kind = MapZoneKind::k_flag;
    MapZone capture;
    capture.owner_team = 1;
    m_map.zones = {flag, capture};
    for (std::int32_t const zone_index : {0, 1}) {
        SpawnZone linked;
        linked.footprint.radius_mm = 1000.0;
        linked.zone_index = zone_index;
        m_map.spawn_zones.push_back(linked);
    }
    using Teams = std::vector<std::uint8_t>;
    auto const shown = [this](Teams const& owners) {
        m_view->match.zone_owners = owners;
        begin();
        FrameAssembly const a = assemble();
        EXPECT_TRUE(a.overlays.show_spawn_zones);
        return a.overlays.spawn_zone_effective_teams;
    };
    EXPECT_EQ(shown({2, 2}), (Teams{1, 2, 2}));
    Teams const authored{1, k_zone_neutral, 1};
    EXPECT_EQ(shown({}), authored);
    EXPECT_EQ(shown({2}), authored);
    EXPECT_EQ(shown({2, 2, 2}), authored);

    m_screen.app_mode = AppMode::k_playing;
    begin();
    EXPECT_EQ(assemble().overlays.spawn_zone_effective_teams, authored);
}

// A team-1 home zone and a spawn zone linked to a flag zone, whose owner is live.
TEST_F(FrameAssemblyTest, EveryScreenHasTheLiveTeamOfEachSpawnZone) {
    spawnScreenWithAZone();
    MapZone flag;
    flag.kind = MapZoneKind::k_flag;
    m_map.zones = {flag};
    SpawnZone linked;
    linked.footprint.radius_mm = 1000.0;
    linked.zone_index = 0;
    m_map.spawn_zones.push_back(linked);
    using Teams = std::vector<std::uint8_t>;
    for (AppMode const mode :
         {AppMode::k_connecting, AppMode::k_playing, AppMode::k_birds_eye_select_spawn}) {
        SCOPED_TRACE(static_cast<int>(mode));
        m_screen.app_mode = mode;
        m_view->match.zone_owners = {};
        begin();
        EXPECT_EQ(assemble().overlays.spawn_zone_effective_teams, (Teams{1, k_zone_neutral}));
        m_view->match.zone_owners = {2};
        begin();
        EXPECT_EQ(assemble().overlays.spawn_zone_effective_teams, (Teams{1, 2}));
    }
}

// A team-1 home zone and the spawn zone of a side base nobody owns.
TEST_F(FrameAssemblyTest, ANeutralSideBaseIsClosedToATeamOnlyInAModeWithoutZoneFlags) {
    spawnScreenWithAZone();
    MapZone flag;
    flag.kind = MapZoneKind::k_flag;
    m_map.zones = {flag};
    SpawnZone linked;
    linked.footprint.radius_mm = 1000.0;
    linked.zone_index = 0;
    m_map.spawn_zones.push_back(linked);
    // The side base's team on the spawn screen of a viewer on `viewer`.
    auto const side_base = [this](std::uint8_t viewer, std::uint8_t owner) {
        m_funnel.server_team = viewer;
        m_view->match.zone_owners = {owner};
        begin();
        FrameAssembly const a = assemble();
        EXPECT_EQ(a.overlays.spawn_zone_team, viewer) << "test setup";
        EXPECT_EQ(a.overlays.spawn_zone_effective_teams.at(0), 1) << "the home zone never closes";
        return a.overlays.spawn_zone_effective_teams.at(1);
    };
    for (ModeKind const mode : {ModeKind::k_ctf, ModeKind::k_tdm}) {
        for (bool const announced : {false, true}) {
            SCOPED_TRACE(std::string(modeName(mode)) + (announced ? ", announced" : ""));
            m_view->match.mode = mode;
            m_view->match.mode_announced = announced;
            bool const closed = announced && mode == ModeKind::k_tdm;
            for (std::uint8_t const viewer : {std::uint8_t{1}, std::uint8_t{2}}) {
                std::uint8_t const team = side_base(viewer, 0);
                EXPECT_EQ(team, closed ? k_zone_closed : k_zone_neutral);
                EXPECT_EQ(render3d::spawnZoneShown(team, viewer), !closed);
            }
            for (std::uint8_t const viewer : {std::uint8_t{0}, k_spectator_team}) {
                EXPECT_EQ(side_base(viewer, 0), k_zone_neutral) << int{viewer};
            }
            for (std::uint8_t const owner : {std::uint8_t{1}, std::uint8_t{2}}) {
                EXPECT_EQ(side_base(1, owner), owner) << "an owned one never closes";
            }
        }
    }
}

TEST_F(FrameAssemblyTest, AMapWithoutSpawnZonesHasNoSpawnZoneTeamsOnAnyScreen) {
    m_map.spawn_zones.clear();
    for (AppMode const mode :
         {AppMode::k_connecting, AppMode::k_playing, AppMode::k_birds_eye_select_spawn}) {
        SCOPED_TRACE(static_cast<int>(mode));
        m_screen.app_mode = mode;
        begin();
        EXPECT_TRUE(assemble().overlays.spawn_zone_effective_teams.empty());
    }
}

TEST_F(FrameAssemblyTest, AHoveredTeamLightsItsZonesWhileTheTeamPanelIsActive) {
    spawnScreenWithAZone();
    m_funnel.hovered_team = 2;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.overlays.spawn_zone_team, 2);
    EXPECT_FALSE(a.overlays.spawn_zone_own_dimmed);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil, ui::k_map_inactive_veil_alpha);
}

TEST_F(FrameAssemblyTest, TheLoadoutStepVeilsAndDimsAndIgnoresTheHover) {
    spawnScreenWithAZone();
    m_funnel.join_funnel.team = 1;
    m_funnel.hovered_team = 2;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.overlays.spawn_zone_team, 1);
    EXPECT_TRUE(a.overlays.spawn_zone_own_dimmed);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil, ui::k_map_inactive_veil_alpha);
}

TEST_F(FrameAssemblyTest, AnActiveMapIgnoresTheHoverAndHasNoInactiveVeil) {
    spawnScreenWithAZone();
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.loadout_confirmed = true;
    m_funnel.hovered_team = 2;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.overlays.spawn_zone_team, 1);
    EXPECT_FALSE(a.overlays.spawn_zone_own_dimmed);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil, 0.0F);
}

TEST_F(FrameAssemblyTest, TheInactiveVeilReplacesARefusedPicksVeil) {
    spawnScreenWithAZone();
    m_funnel.spawn_veil_at_ns = m_in.now_ns;
    begin();
    EXPECT_FLOAT_EQ(assemble().overlays.spawn_zone_veil, ui::k_map_inactive_veil_alpha);
}

TEST_F(FrameAssemblyTest, ScoreRowsFillWhileTheTeamPanelIsActiveWithoutTheCentredBoard) {
    spawnScreenWithAZone();
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    FrameAssembly const a = assemble();
    EXPECT_FALSE(a.overlays.scoreboard.empty());
    EXPECT_FALSE(a.overlays.show_scoreboard);
}

TEST_F(FrameAssemblyTest, NoScoreRowsOnceTheTeamPanelIsDoneUntilTabIsHeld) {
    spawnScreenWithAZone();
    m_funnel.join_funnel.team = 1;
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    EXPECT_TRUE(assemble().overlays.scoreboard.empty());

    m_in.held_keys[k_key_tab] = true;
    FrameAssembly const held = assemble();
    EXPECT_FALSE(held.overlays.scoreboard.empty());
    EXPECT_TRUE(held.overlays.show_scoreboard);
}

TEST_F(FrameAssemblyTest, TheTeamPanelFillsNoScoreRowsInPlay) {
    m_screen.app_mode = AppMode::k_playing;
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    EXPECT_TRUE(assemble().overlays.scoreboard.empty());
}

TEST_F(FrameAssemblyTest, ScoreboardShowsWhileTabIsHeldAtThePump) {
    m_view->local.has_body = true;
    begin();
    EXPECT_FALSE(assemble().overlays.show_scoreboard);
    m_in.held_keys[k_key_tab] = true;
    FrameAssembly const held = assemble();
    EXPECT_TRUE(held.overlays.show_scoreboard);
    EXPECT_TRUE(buildAssembledScene(held, ColorPalette{}).show_scoreboard);
}

TEST_F(FrameAssemblyTest, TabHeldInTheOpenChatFieldShowsNoScoreboard) {
    m_view->local.has_body = true;
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    m_in.held_keys[k_key_tab] = true;
    m_context.chat_input_open = true;
    FrameAssembly const open = assemble();
    EXPECT_FALSE(open.overlays.show_scoreboard);
    EXPECT_TRUE(open.overlays.scoreboard.empty());

    m_context.chat_input_open = false;
    FrameAssembly const closed = assemble();
    EXPECT_TRUE(closed.overlays.show_scoreboard);
    EXPECT_FALSE(closed.overlays.scoreboard.empty());
}

TEST_F(FrameAssemblyTest, ATrackScoreboardShowsTheBoardWithoutTab) {
    m_view->local.has_body = true;
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    m_context.track_scoreboard = true;
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.overlays.show_scoreboard);
    EXPECT_FALSE(a.overlays.scoreboard.empty());
    EXPECT_TRUE(buildAssembledScene(a, ColorPalette{}).show_scoreboard);
}

TEST_F(FrameAssemblyTest, ATrackScoreboardShowsTheBoardWhileTheChatFieldIsOpen) {
    m_view->local.has_body = true;
    begin();
    m_context.track_scoreboard = true;
    m_context.chat_input_open = true;
    m_in.held_keys[k_key_tab] = true;
    EXPECT_TRUE(assemble().overlays.show_scoreboard);
}

TEST_F(FrameAssemblyTest, NeitherTabNorATrackScoreboardHidesTheBoard) {
    m_view->local.has_body = true;
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    m_context.track_scoreboard = false;
    FrameAssembly const a = assemble();
    EXPECT_FALSE(a.overlays.show_scoreboard);
    EXPECT_TRUE(a.overlays.scoreboard.empty());
}

TEST_F(FrameAssemblyTest, TheOpenChatFieldLeavesTheSpawnColumnScoreRows) {
    spawnScreenWithAZone();
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    begin();
    m_context.chat_input_open = true;
    FrameAssembly const a = assemble();
    EXPECT_FALSE(a.overlays.scoreboard.empty());
    EXPECT_FALSE(a.overlays.show_scoreboard);
}

// -- the scoreboard's watchers: assembleFrame's `spectators` and `scoreboard_clickable` --------

SpectatorList threeWatchers() {
    SpectatorList list;
    list.total = 3;
    list.names = {"Ann", "Bob"};
    return list;
}

TEST_F(FrameAssemblyTest, TheViewsWatchersReachTheSceneWhileTabIsHeld) {
    m_view->local.has_body = true;
    m_view->spectators = std::make_shared<SpectatorList const>(threeWatchers());
    m_in.held_keys[k_key_tab] = true;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.overlays.spectators, threeWatchers());
    EXPECT_EQ(buildAssembledScene(a, ColorPalette{}).spectators, threeWatchers());
}

TEST_F(FrameAssemblyTest, WithoutTheBoardTheSceneListsNoWatchers) {
    m_view->local.has_body = true;
    m_view->spectators = std::make_shared<SpectatorList const>(threeWatchers());
    begin();
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.overlays.spectators, SpectatorList{});
    EXPECT_EQ(buildAssembledScene(a, ColorPalette{}).spectators, SpectatorList{});
}

TEST_F(FrameAssemblyTest, ATrackScoreboardListsTheWatchersToo) {
    m_view->spectators = std::make_shared<SpectatorList const>(threeWatchers());
    m_context.track_scoreboard = true;
    begin();
    EXPECT_EQ(buildAssembledScene(assemble(), ColorPalette{}).spectators, threeWatchers());
}

TEST_F(FrameAssemblyTest, TheSpawnScreensCompactBoardListsNoWatchers) {
    spawnScreenWithAZone();
    PlayerScore row;
    row.agent_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    m_view->spectators = std::make_shared<SpectatorList const>(threeWatchers());
    begin();
    FrameAssembly const compact = assemble();
    ASSERT_FALSE(compact.overlays.scoreboard.empty());
    EXPECT_EQ(compact.overlays.spectators, SpectatorList{});

    m_in.held_keys[k_key_tab] = true;
    EXPECT_EQ(assemble().overlays.spectators, threeWatchers()) << "the Tab board over it does";
}

TEST_F(FrameAssemblyTest, TabHeldInTheOpenChatFieldListsNoWatchers) {
    m_view->local.has_body = true;
    m_view->spectators = std::make_shared<SpectatorList const>(threeWatchers());
    m_in.held_keys[k_key_tab] = true;
    m_context.chat_input_open = true;
    begin();
    EXPECT_EQ(assemble().overlays.spectators, SpectatorList{});
}

TEST_F(FrameAssemblyTest, TheBoardTakesClicksOnlyWithAFreeCursorAndNoBodyToFireShownOrHidden) {
    begin();
    for (bool const tab : {false, true}) {
        m_in.held_keys[k_key_tab] = tab;
        for (bool const relative : {false, true}) {
            for (bool const fires : {false, true}) {
                m_context.relative_mouse = relative;
                m_context.body_takes_fire = fires;
                FrameAssembly const a = assemble();
                bool const want = !relative && !fires;
                ASSERT_EQ(a.overlays.show_scoreboard, tab);
                EXPECT_EQ(a.overlays.scoreboard_clickable, want) << tab << relative << fires;
                EXPECT_EQ(buildAssembledScene(a, ColorPalette{}).scoreboard_clickable, want)
                    << tab << relative << fires;
            }
        }
    }
}

// FrameScene::spectators_start_open is the scene viewer's alone.
TEST_F(FrameAssemblyTest, TheGameNeverStartsTheSpectatorsGroupOpen) {
    m_view->spectators = std::make_shared<SpectatorList const>(threeWatchers());
    m_in.held_keys[k_key_tab] = true;
    begin();
    EXPECT_FALSE(buildAssembledScene(assemble(), ColorPalette{}).spectators_start_open);
}

// ui::TutorialView::show_teams: while false in a tutorial the scoreboard is one table (every row
// team 0); once true, and outside a tutorial, rows keep their teams.
TEST_F(FrameAssemblyTest, TutorialScoreboardIsOneTableUntilTeamsShow) {
    PlayerScore ego_row;
    ego_row.agent_id = 1;
    ego_row.team_id = 2;
    PlayerScore boss_row;
    boss_row.agent_id = 2;
    boss_row.team_id = 1;
    m_view->stats = std::make_shared<std::vector<PlayerScore> const>(
        std::vector<PlayerScore>{ego_row, boss_row});
    m_view->local.has_body = true;
    m_in.held_keys[k_key_tab] = true;
    begin();

    auto const teams = [](FrameAssembly const& a) {
        std::vector<int> out;
        for (ScoreRow const& row : a.overlays.scoreboard) out.push_back(row.team_id);
        std::ranges::sort(out);
        return out;
    };
    EXPECT_EQ(teams(assemble()), (std::vector<int>{1, 2})) << "outside a tutorial";

    ui::TutorialView tutorial;
    tutorial.active = true;
    tutorial.show_teams = false;
    m_context.tutorial = &tutorial;
    EXPECT_EQ(teams(assemble()), (std::vector<int>{0, 0}));

    tutorial.show_teams = true;
    EXPECT_EQ(teams(assemble()), (std::vector<int>{1, 2}));
}

// ui::TutorialView::props become the scene's course props: one per prop, same centre, a weapon
// prop's weapon, a suit prop's suit; none outside a tutorial.
TEST_F(FrameAssemblyTest, TutorialPropsBecomeCoursePropsAndNoneOutsideATutorial) {
    m_view->local.has_body = true;
    begin();
    EXPECT_TRUE(assemble().overlays.course_props.empty()) << "outside a tutorial";

    ui::TutorialView tutorial;
    tutorial.active = true;
    ui::TutorialProp pistol;
    pistol.center_x_mm = 1000.0;
    pistol.center_y_mm = -2000.0;
    pistol.center_z_mm = 3000.0;
    pistol.weapon = static_cast<std::uint8_t>(weapon::WeaponType::k_pistol);
    ui::TutorialProp heavy;
    heavy.center_x_mm = -500.0;
    heavy.center_y_mm = 700.0;
    heavy.center_z_mm = 1200.0;
    heavy.suit = static_cast<std::uint8_t>(suit::SuitType::k_heavy);
    heavy.is_suit = true;
    tutorial.props = {pistol, heavy};
    m_context.tutorial = &tutorial;

    FrameAssembly const a = assemble();
    std::vector<CourseProp> const& props = a.overlays.course_props;
    ASSERT_EQ(props.size(), 2U);
    EXPECT_DOUBLE_EQ(props[0].center_mm.x, 1000.0);
    EXPECT_DOUBLE_EQ(props[0].center_mm.y, -2000.0);
    EXPECT_DOUBLE_EQ(props[0].center_mm.z, 3000.0);
    EXPECT_EQ(props[0].weapon, weapon::WeaponType::k_pistol);
    EXPECT_FALSE(props[0].suit.has_value());
    EXPECT_DOUBLE_EQ(props[1].center_mm.x, -500.0);
    EXPECT_DOUBLE_EQ(props[1].center_mm.y, 700.0);
    EXPECT_DOUBLE_EQ(props[1].center_mm.z, 1200.0);
    EXPECT_EQ(props[1].suit, std::optional<suit::SuitType>{suit::SuitType::k_heavy});
    EXPECT_EQ(props[1].weapon, weapon::WeaponType::k_none);
    EXPECT_EQ(buildAssembledScene(a, ColorPalette{}).course_props.size(), 2U);
}

// A TutorialProp's outline half extents and floor z are copied to its CourseProp.
TEST_F(FrameAssemblyTest, TutorialPropOutlineFieldsAreCopiedToTheCourseProp) {
    m_view->local.has_body = true;
    begin();
    ui::TutorialView tutorial;
    tutorial.active = true;
    ui::TutorialProp outlined;
    outlined.center_x_mm = 1000.0;
    outlined.weapon = static_cast<std::uint8_t>(weapon::WeaponType::k_grenade_impact_shock);
    outlined.half_x_mm = 1500.0;
    outlined.half_y_mm = 1250.0;
    outlined.floor_z_mm = 4200.0;
    ui::TutorialProp bare;
    bare.suit = static_cast<std::uint8_t>(suit::SuitType::k_light);
    bare.is_suit = true;
    tutorial.props = {outlined, bare};
    m_context.tutorial = &tutorial;

    FrameAssembly const a = assemble();
    std::vector<CourseProp> const& props = a.overlays.course_props;
    ASSERT_EQ(props.size(), 2U);
    EXPECT_DOUBLE_EQ(props[0].outline_half_x_mm, 1500.0);
    EXPECT_DOUBLE_EQ(props[0].outline_half_y_mm, 1250.0);
    EXPECT_DOUBLE_EQ(props[0].floor_z_mm, 4200.0);
    EXPECT_DOUBLE_EQ(props[1].outline_half_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(props[1].outline_half_y_mm, 0.0);
}

// ui::TutorialView::show_flags gates the flag highlights: false only inside a tutorial whose
// show_flags is false.
TEST_F(FrameAssemblyTest, FlagMarkersHideOnlyInATutorialWithShowFlagsFalse) {
    m_view->local.has_body = true;
    begin();
    EXPECT_TRUE(assemble().overlays.show_flag_markers) << "outside a tutorial";

    ui::TutorialView tutorial;
    tutorial.active = true;
    tutorial.show_flags = false;
    m_context.tutorial = &tutorial;
    FrameAssembly const hidden = assemble();
    EXPECT_FALSE(hidden.overlays.show_flag_markers);
    EXPECT_FALSE(buildAssembledScene(hidden, ColorPalette{}).show_flag_markers);

    tutorial.show_flags = true;
    FrameAssembly const shown = assemble();
    EXPECT_TRUE(shown.overlays.show_flag_markers);
    EXPECT_TRUE(buildAssembledScene(shown, ColorPalette{}).show_flag_markers);
}

// The overview (minimap and map screen) shows no flags inside a tutorial whose show_flags is
// false; with show_flags true, and outside a tutorial, every flag of the view is in it.
TEST_F(FrameAssemblyTest, OverviewFlagsAreEmptyOnlyInATutorialWithShowFlagsFalse) {
    FlagState deep;
    deep.spawn.team_id = 0;
    FlagState core;
    core.spawn.team_id = 1;
    m_view->flags =
        std::make_shared<std::vector<FlagState> const>(std::vector<FlagState>{deep, core});
    m_view->local.has_body = true;
    begin();
    (void)assemble();
    ASSERT_EQ(m_state.overview_frame.flags.size(), 2U) << "outside a tutorial";
    EXPECT_EQ(m_state.overview_frame.flags[0].team_id, 0) << "the view's flags, in order";
    EXPECT_EQ(m_state.overview_frame.flags[1].team_id, 1);

    ui::TutorialView tutorial;
    tutorial.active = true;
    tutorial.show_flags = false;
    m_context.tutorial = &tutorial;
    (void)assemble();
    EXPECT_TRUE(m_state.overview_frame.flags.empty());

    tutorial.show_flags = true;
    (void)assemble();
    EXPECT_EQ(m_state.overview_frame.flags.size(), 2U);
}

// Equal in r, g and b (sign tints ignore alpha).
bool sameColor(RenderColor a, RenderColor b) { return a.r == b.r && a.g == b.g && a.b == b.b; }

// ui::TutorialView::lit_sign becomes the scene's sign tints: one glowing target-coloured entry
// while set, none while unset and none outside a tutorial.
TEST_F(FrameAssemblyTest, TutorialLitSignBecomesAGlowingTintAndNoneOtherwise) {
    m_view->local.has_body = true;
    begin();
    EXPECT_TRUE(assemble().overlays.sign_tints.empty()) << "outside a tutorial";

    ui::TutorialView tutorial;
    tutorial.active = true;
    m_context.tutorial = &tutorial;
    FrameAssembly const unlit = assemble();
    EXPECT_TRUE(unlit.overlays.sign_tints.empty());
    EXPECT_TRUE(buildAssembledScene(unlit, ColorPalette{}).sign_tints.empty());

    tutorial.lit_sign = 7;
    FrameAssembly const lit = assemble();
    for (std::vector<SignTint> const& tints :
         {lit.overlays.sign_tints, buildAssembledScene(lit, ColorPalette{}).sign_tints}) {
        ASSERT_EQ(tints.size(), 1U);
        EXPECT_EQ(tints[0].sign_index, 7U);
        EXPECT_TRUE(tints[0].glow);
        EXPECT_TRUE(sameColor(tints[0].color, k_course_target_color));
    }
}

// Done signs come first in the view's order, black and unlit, then the lit one.
TEST_F(FrameAssemblyTest, TutorialDoneSignsPrecedeTheLitSignInTheDoneColour) {
    m_view->local.has_body = true;
    begin();
    ui::TutorialView tutorial;
    tutorial.active = true;
    tutorial.done_signs = {2, 5};
    tutorial.lit_sign = 9;
    m_context.tutorial = &tutorial;
    FrameAssembly const assembled = assemble();
    for (std::vector<SignTint> const& tints :
         {assembled.overlays.sign_tints,
          buildAssembledScene(assembled, ColorPalette{}).sign_tints}) {
        ASSERT_EQ(tints.size(), 3U);
        EXPECT_EQ(tints[0].sign_index, 2U);
        EXPECT_EQ(tints[1].sign_index, 5U);
        EXPECT_EQ(tints[2].sign_index, 9U);
        for (std::size_t i = 0; i < 2; ++i) {
            EXPECT_TRUE(sameColor(tints[i].color, k_course_done_sign_color)) << i;
            EXPECT_FALSE(tints[i].glow) << i;
        }
        EXPECT_TRUE(sameColor(tints[2].color, k_course_target_color));
        EXPECT_TRUE(tints[2].glow);
    }

    tutorial.lit_sign.reset();
    FrameAssembly const done_only = assemble();
    ASSERT_EQ(done_only.overlays.sign_tints.size(), 2U);
    EXPECT_FALSE(done_only.overlays.sign_tints[1].glow);
}

// The goal box is drawn in the same colour as the active letter.
TEST_F(FrameAssemblyTest, TheCourseMarkerIsTheTargetColour) {
    m_view->local.has_body = true;
    begin();
    ui::TutorialView tutorial;
    tutorial.active = true;
    tutorial.marker = ui::TutorialMarker{0.0, 0.0, 1000.0, 500.0, 500.0, 500.0};
    m_context.tutorial = &tutorial;
    FrameAssembly const assembled = assemble();
    ASSERT_EQ(assembled.overlays.course_markers.size(), 1U);
    EXPECT_TRUE(sameColor(assembled.overlays.course_markers[0].color, k_course_target_color));
}

// ui::TutorialView::glows become the scene's course glows in order: centre, radius and colour
// copied, alpha 1; none outside a tutorial.
TEST_F(FrameAssemblyTest, TutorialGlowsBecomeCourseGlowsAndNoneOutsideATutorial) {
    m_view->local.has_body = true;
    begin();
    EXPECT_TRUE(assemble().overlays.course_glows.empty()) << "outside a tutorial";

    ui::TutorialView tutorial;
    tutorial.active = true;
    ui::TutorialGlow a;
    a.center_x_mm = 1000.0;
    a.center_y_mm = -2000.0;
    a.center_z_mm = 3000.0;
    a.radius_mm = 4500.0;
    a.red = 1.0F;
    a.green = 0.5F;
    a.blue = 0.25F;
    ui::TutorialGlow b;
    b.center_x_mm = -7.0;
    b.radius_mm = 10.0;
    b.green = 1.0F;
    tutorial.glows = {a, b};
    m_context.tutorial = &tutorial;

    FrameAssembly const assembled = assemble();
    std::vector<CourseGlow> const& glows = assembled.overlays.course_glows;
    ASSERT_EQ(glows.size(), 2U);
    EXPECT_DOUBLE_EQ(glows[0].center_mm.x, 1000.0);
    EXPECT_DOUBLE_EQ(glows[0].center_mm.y, -2000.0);
    EXPECT_DOUBLE_EQ(glows[0].center_mm.z, 3000.0);
    EXPECT_DOUBLE_EQ(glows[0].radius_mm, 4500.0);
    EXPECT_FLOAT_EQ(glows[0].color.r, 1.0F);
    EXPECT_FLOAT_EQ(glows[0].color.g, 0.5F);
    EXPECT_FLOAT_EQ(glows[0].color.b, 0.25F);
    EXPECT_FLOAT_EQ(glows[0].color.a, 1.0F);
    EXPECT_DOUBLE_EQ(glows[1].center_mm.x, -7.0);
    EXPECT_DOUBLE_EQ(glows[1].radius_mm, 10.0);
    EXPECT_FLOAT_EQ(glows[1].color.g, 1.0F);
    EXPECT_FLOAT_EQ(glows[1].color.a, 1.0F);
    EXPECT_EQ(buildAssembledScene(assembled, ColorPalette{}).course_glows.size(), 2U);
}

TEST_F(FrameAssemblyTest, MatchViewIsCopiedFromTheContext) {
    m_match.show = true;
    m_match.phase_name = "live";
    m_view->local.has_body = true;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.overlays.match.show);
    EXPECT_EQ(a.overlays.match.phase_name, "live");
    EXPECT_EQ(buildAssembledScene(a, ColorPalette{}).match.phase_name, "live");
}

TEST_F(FrameAssemblyTest, DeathCamPoseOverridesTheCameraOnlyWithoutAKillCam) {
    m_view->local.has_body = false;
    begin();
    EXPECT_FALSE(assemble().scene.camera_override.has_value());

    CameraPose const pose{Vec3d{1000.0, 2000.0, 9000.0}, 0.5, -1.2};
    m_death.death_cam = DeathCam{};
    m_context.death_cam_pose = pose;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.scene.fly_active);
    ASSERT_TRUE(a.scene.camera_override.has_value());
    EXPECT_DOUBLE_EQ(a.scene.camera_override->position_mm.x, pose.position_mm.x);
    EXPECT_DOUBLE_EQ(a.scene.camera_override->position_mm.y, pose.position_mm.y);
    EXPECT_DOUBLE_EQ(a.scene.camera_override->position_mm.z, pose.position_mm.z);
    EXPECT_DOUBLE_EQ(a.scene.camera_override->yaw_rad, pose.yaw_rad);
    EXPECT_DOUBLE_EQ(a.scene.camera_override->pitch_rad, pose.pitch_rad);

    m_death.killcam_on = true;
    begin();
    EXPECT_FALSE(assemble().scene.camera_override.has_value());
}

TEST_F(FrameAssemblyTest, TimingIsCopiedIntoTheSceneAndTheHud) {
    m_view->local.has_body = true;
    setWorldTick(5);
    m_in.now_ns = 4 * k_second_ns;
    begin();
    m_in.now_ns += 3'000'000;
    m_state.fps = 59.5;
    m_context.tick_wall_ns = 20'000'000;
    m_context.sub_tick_frac = 0.25;
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.hud.fps, 59.5);
    EXPECT_EQ(a.scene.now_ns, m_in.now_ns);
    EXPECT_EQ(a.scene.snapshot_ns, toNanos(m_view->local.world_tick));
    EXPECT_EQ(a.scene.snapshot_arrival_ns, 4 * k_second_ns);
    EXPECT_EQ(a.scene.tick_wall_ns, 20'000'000);
    EXPECT_DOUBLE_EQ(a.scene.agent_frac, 0.25);
    EXPECT_DOUBLE_EQ(a.scene.pose_frac, 0.25);
}

// -- ego gender ----------------------------------------------------------------------------

TEST_F(FrameAssemblyTest, PlayerGenderFemaleDrawsAFemaleEgo) {
    m_config.player_gender = "female";
    begin();
    EXPECT_EQ(assemble().scene.ego_gender, Gender::k_female);
}

TEST_F(FrameAssemblyTest, PlayerGenderMaleDrawsAMaleEgo) {
    m_config.player_gender = "female";
    begin();
    ASSERT_EQ(assemble().scene.ego_gender, Gender::k_female);
    m_config.player_gender = "male";
    begin();
    EXPECT_EQ(assemble().scene.ego_gender, Gender::k_male);
}

TEST_F(FrameAssemblyTest, AnInvalidOrEmptyPlayerGenderDrawsAMaleEgo) {
    for (char const* token : {"x", "", "Female"}) {
        m_config.player_gender = token;
        begin();
        EXPECT_EQ(assemble().scene.ego_gender, Gender::k_male) << "'" << token << "'";
    }
}

// -- debug spectate -------------------------------------------------------------------------

class DebugSpectateAssemblyTest : public FrameAssemblyTest {
   protected:
    DebugSpectateAssemblyTest() {
        PlayerState ego = bot(42, suit::SuitType::k_medium);
        ego.live.vitals.armor = 500;
        ego.spawn.team_id = 1;
        PlayerState other = bot(5, suit::SuitType::k_light);
        other.live.vitals.armor = 500;
        other.spawn.team_id = 1;
        m_view->local.has_body = true;
        m_view->local.state = ego;
        m_view->others =
            std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{other});
        m_cameras.debug_spectate = true;
        m_config.player_name = "me";
    }

    void follow(std::uint64_t id) {
        m_cameras.spectate.following = true;
        m_cameras.spectate.target_id = id;
    }
};

TEST_F(DebugSpectateAssemblyTest, TheEgoIsDrawnAsAnAgentInThirdPerson) {
    beginAssemblyFrame(m_state, *m_view, m_session, m_death, true, m_in.now_ns);
    follow(42);
    FrameAssembly const a = assemble();
    EXPECT_FALSE(a.scene.ego_has_body);
    EXPECT_EQ(a.scene.view_mode, ViewMode::k_third);
    std::size_t ego_count = 0;
    for (PlayerState const& agent : a.scene.bots) {
        if (agent.spawn.agent_id == 42) ++ego_count;
    }
    EXPECT_EQ(ego_count, 1U);
    ASSERT_FALSE(a.scene.roster.empty());
    EXPECT_EQ(a.scene.roster.front().agent_id, 42U);
    EXPECT_EQ(a.scene.roster.front().name, "me");
    EXPECT_EQ(a.scene.roster.front().body_color.r, m_config.player_color_r);
    EXPECT_EQ(a.scene.roster.front().body_color.g, m_config.player_color_g);
    EXPECT_EQ(a.scene.roster.front().effect_color.b, m_config.effect_color_b);
}

TEST_F(DebugSpectateAssemblyTest, TheEgosRosterTagCarriesTheConfiguredGender) {
    for (Gender const gender : {Gender::k_female, Gender::k_male}) {
        m_config.player_gender = std::string(genderName(gender));
        beginAssemblyFrame(m_state, *m_view, m_session, m_death, true, m_in.now_ns);
        follow(42);
        FrameAssembly const a = assemble();
        EXPECT_EQ(a.scene.ego_gender, gender);
        ASSERT_FALSE(a.scene.roster.empty());
        EXPECT_EQ(a.scene.roster.front().agent_id, 42U);
        EXPECT_EQ(a.scene.roster.front().gender, gender);
    }
}

TEST_F(DebugSpectateAssemblyTest, OutsideDebugSpectateTheEgoIsTheEgo) {
    m_cameras.debug_spectate = false;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.scene.ego_has_body);
    for (PlayerState const& agent : a.scene.bots) EXPECT_NE(agent.spawn.agent_id, 42U);
}

TEST_F(DebugSpectateAssemblyTest, FollowingTheEgoPointsTheHudAtTheStoredTargets) {
    beginAssemblyFrame(m_state, *m_view, m_session, m_death, true, m_in.now_ns);
    follow(42);
    FrameAssembly const a = assemble();
    ASSERT_NE(a.hud.followed, nullptr);
    EXPECT_EQ(a.hud.followed->spawn.agent_id, 42U);
    bool points_into_state = false;
    for (PlayerState const& agent : m_state.spectator_targets) {
        if (&agent == a.hud.followed) points_into_state = true;
    }
    EXPECT_TRUE(points_into_state);
}

TEST_F(DebugSpectateAssemblyTest, TheFollowedPointerOutlivesTheViewUntilTheNextAssembly) {
    beginAssemblyFrame(m_state, *m_view, m_session, m_death, true, m_in.now_ns);
    follow(5);
    FrameAssembly const a = assemble();
    ASSERT_NE(a.hud.followed, nullptr);
    // Drop the view the targets came from: the pointer stays readable.
    m_view.reset();
    m_in.view.reset();
    EXPECT_EQ(a.hud.followed->spawn.agent_id, 5U);
    EXPECT_EQ(a.hud.followed->live.vitals.armor, 500);
}

TEST_F(DebugSpectateAssemblyTest, NoFollowWithoutSpectatorCameras) {
    m_cameras.debug_spectate = false;
    begin();
    follow(5);
    EXPECT_EQ(assemble().hud.followed, nullptr);
}

TEST_F(FrameAssemblyTest, SpectatorRowsAreBuiltOnlyWhileTheSpectatorHudIsOn) {
    m_view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{bot(5, suit::SuitType::k_light), bot(6, suit::SuitType::k_heavy)});
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    begin();
    FrameAssembly const watching = assemble();
    EXPECT_EQ(m_state.spectator_rows.size(), 2U);
    EXPECT_TRUE(watching.hud.spectator_layout);

    m_view->local.has_body = true;
    begin();
    (void)assemble();
    EXPECT_TRUE(m_state.spectator_rows.empty());
}

// -- follow HUD -------------------------------------------------------------------------------

// assembleFrame's follow HUD rule: a spectator following agent 5 (present among the targets) in
// a first- or third-person view draws the player layout; freelook, free fly, no spectator frame,
// a frame following someone else and debug spectate keep the spectator layout.
class FollowHudTest : public FrameAssemblyTest {
   protected:
    static constexpr std::uint64_t k_followed = 5;

    // Two live agents (ui::followedAgent drops a dead target).
    FollowHudTest() {
        m_view->team_count = 2;
        PlayerState a = bot(k_followed, suit::SuitType::k_light);
        PlayerState b = bot(6, suit::SuitType::k_heavy);
        a.live.vitals.armor = 500;
        b.live.vitals.armor = 500;
        m_view->others =
            std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{a, b});
    }

    void watcher() {
        m_view->local.has_body = false;
        m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    }

    // The spectator cameras on agent 5, and this frame's spectator frame following `id` in `view`.
    void following(ui::FollowView view, std::uint64_t id = k_followed) {
        m_cameras.spectating = true;
        m_cameras.spectate.following = true;
        m_cameras.spectate.target_id = k_followed;
        ui::SpectatorFrame frame;
        frame.follow_id = id;
        frame.view = view;
        m_context.spectator_frame = frame;
    }

    // The two agents again, the followed one on `followed_team` and the other on `other_team`.
    void teams(std::uint8_t followed_team, std::uint8_t other_team) {
        std::vector<PlayerState> agents = *m_view->others;
        agents[0].spawn.team_id = followed_team;
        agents[1].spawn.team_id = other_team;
        m_view->others = std::make_shared<std::vector<PlayerState> const>(std::move(agents));
    }

    std::vector<std::string> drawnLines() const {
        std::vector<std::string> lines;
        for (render::HudElement const& e : drawnHudLayout(m_state).elements) {
            lines.push_back(render::serializeHudElement(e));
        }
        return lines;
    }

    // A press on the middle of the first row of the drawn player list `i`.
    HudPointerOutput pressFirstRow(std::size_t i) {
        render::HudElement const& list = drawnHudLayout(m_state).elements.at(i);
        auto const laid = render::playerListRows(render::resolveHudRect(list, k_w, k_h, 0.0F, 0.0F),
                                                 list.font_px, 1);
        if (laid.empty()) {
            ADD_FAILURE() << "the list has no room for a row";
            return {};
        }
        return press(laid[0].row.x + laid[0].row.w / 2.0F, laid[0].row.y + laid[0].row.h / 2.0F);
    }

    void expectPlayerLayout(FrameAssembly const& a, char const* what) {
        EXPECT_TRUE(m_state.follow_hud_active) << what;
        expectDrawnFrom(a, m_reload.hud_layout, what);
        EXPECT_FALSE(a.hud.spectator_layout) << what;
        EXPECT_NE(a.hud.spectator_rows, nullptr) << what;
        ASSERT_NE(a.hud.followed, nullptr) << what;
        EXPECT_EQ(a.hud.followed->spawn.agent_id, k_followed) << what;
        EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.hud_layout) << what;
    }

    void expectSpectatorLayout(FrameAssembly const& a, char const* what) {
        EXPECT_FALSE(m_state.follow_hud_active) << what;
        expectDrawnFrom(a, m_reload.spectator_hud_layout, what);
        EXPECT_TRUE(a.hud.spectator_layout) << what;
        EXPECT_NE(a.hud.spectator_rows, nullptr) << what;
        EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.spectator_hud_layout) << what;
    }

    // The centres of the spectator layout's single player-list row and of the play/pause button,
    // with one row for agent 5 seeded as if the last frame had drawn it.
    std::vector<std::pair<float, float>> spectatorPressSpots() {
        render::SpectatorRow row;
        row.agent_id = k_followed;
        row.name = "p5";
        m_state.spectator_rows = {row};
        render::HudElement const& list = m_reload.spectator_hud_layout.elements[0];
        auto const laid = render::playerListRows(rect(0), list.font_px, 1);
        EXPECT_EQ(laid.size(), 1U);
        std::vector<std::pair<float, float>> spots;
        if (!laid.empty()) {
            spots.emplace_back(laid[0].row.x + laid[0].row.w / 2.0F,
                               laid[0].row.y + laid[0].row.h / 2.0F);
        }
        auto const buttons = render::transportButtons(rect(2));
        spots.emplace_back(buttons[2].x + buttons[2].w / 2.0F, buttons[2].y + buttons[2].h / 2.0F);
        return spots;
    }
};

TEST_F(FollowHudTest, AWatcherInFirstPersonGetsThePlayerLayout) {
    watcher();
    begin();
    following(ui::FollowView::k_first);
    expectPlayerLayout(assemble(), "first");
}

TEST_F(FollowHudTest, AWatcherInThirdPersonGetsThePlayerLayout) {
    watcher();
    begin();
    following(ui::FollowView::k_third);
    expectPlayerLayout(assemble(), "third");
}

TEST_F(FollowHudTest, AWatcherInFreelookKeepsTheSpectatorLayout) {
    watcher();
    begin();
    following(ui::FollowView::k_freelook);
    expectSpectatorLayout(assemble(), "freelook");
}

TEST_F(FollowHudTest, ATeamlessWatcherInFreelookGetsTheTeamlessSpectatorLayout) {
    m_view->team_count = 0;
    watcher();
    begin();
    following(ui::FollowView::k_freelook);
    FrameAssembly const a = assemble();
    EXPECT_FALSE(m_state.follow_hud_active);
    expectDrawnFrom(a, m_reload.teamless_spectator_hud_layout, "drawn");
    EXPECT_TRUE(a.hud.spectator_layout);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.teamless_spectator_hud_layout);
}

TEST_F(FollowHudTest, ATeamlessWatcherInFirstPersonGetsThePlayerLayout) {
    m_view->team_count = 0;
    watcher();
    begin();
    following(ui::FollowView::k_first);
    expectPlayerLayout(assemble(), "teamless first");
}

TEST_F(FollowHudTest, AReplayInFirstPersonGetsThePlayerLayout) {
    m_session.replay_mode = true;
    m_view->replay_playback.active = true;
    m_view->local.has_body = true;
    begin();
    following(ui::FollowView::k_first);
    expectPlayerLayout(assemble(), "replay");
}

TEST_F(FollowHudTest, AKillCamInFirstPersonGetsThePlayerLayout) {
    m_view->local.has_body = true;
    m_view->replay_playback.active = true;
    m_view->replay_playback.live = true;
    m_death.killcam_on = true;
    begin();
    following(ui::FollowView::k_first);
    expectPlayerLayout(assemble(), "kill-cam");
}

TEST_F(FollowHudTest, FreeFlyKeepsTheSpectatorLayout) {
    watcher();
    begin();
    m_cameras.spectating = true;
    ui::SpectatorFrame frame;
    frame.camera_override = CameraPose{};
    m_context.spectator_frame = frame;
    expectSpectatorLayout(assemble(), "free fly");
}

TEST_F(FollowHudTest, NoSpectatorFrameKeepsTheSpectatorLayout) {
    watcher();
    begin();
    following(ui::FollowView::k_first);
    m_context.spectator_frame.reset();
    expectSpectatorLayout(assemble(), "no frame");
}

TEST_F(FollowHudTest, AFrameFollowingAnotherAgentKeepsTheSpectatorLayout) {
    watcher();
    begin();
    following(ui::FollowView::k_first, 6);
    expectSpectatorLayout(assemble(), "other agent");
}

TEST_F(FollowHudTest, DebugSpectateOnTheEgoInFirstPersonKeepsTheSpectatorLayout) {
    m_view->local.has_body = true;
    m_view->local.state = bot(42, suit::SuitType::k_medium);
    m_view->local.state.live.vitals.armor = 500;
    m_cameras.debug_spectate = true;
    beginAssemblyFrame(m_state, *m_view, m_session, m_death, true, m_in.now_ns);
    m_cameras.spectate.following = true;
    m_cameras.spectate.target_id = 42;
    ui::SpectatorFrame frame;
    frame.follow_id = 42;
    frame.view = ui::FollowView::k_first;
    m_context.spectator_frame = frame;
    FrameAssembly const a = assemble();
    EXPECT_FALSE(m_state.follow_hud_active);
    expectDrawnFrom(a, m_reload.spectator_hud_layout, "drawn");
    EXPECT_TRUE(a.hud.spectator_layout);
}

TEST_F(FollowHudTest, APlayerWithABodyKeepsThePlayerLayoutWithoutTheFollowHud) {
    m_view->local.has_body = true;
    begin();
    FrameAssembly const a = assemble();
    EXPECT_FALSE(m_state.follow_hud_active);
    expectDrawnFrom(a, m_reload.hud_layout, "drawn");
    EXPECT_FALSE(a.hud.spectator_layout);
}

TEST_F(FollowHudTest, TheSpectatorLayoutsControlsAreNotHitInAFollowViewAndAreHitInFreelook) {
    replayOn();
    following(ui::FollowView::k_first);
    (void)assemble();
    ASSERT_TRUE(m_state.follow_hud_active);
    for (auto const& [x, y] : spectatorPressSpots()) {
        HudPointerOutput const out = press(x, y);
        EXPECT_FALSE(out.hit) << x << "," << y;
        EXPECT_FALSE(out.follow_agent.has_value()) << x << "," << y;
        EXPECT_FALSE(m_requests.playback.has_value()) << x << "," << y;
    }

    following(ui::FollowView::k_freelook);
    (void)assemble();
    ASSERT_FALSE(m_state.follow_hud_active);
    auto const spots = spectatorPressSpots();
    ASSERT_EQ(spots.size(), 2U);
    HudPointerOutput const row = press(spots[0].first, spots[0].second);
    EXPECT_TRUE(row.hit);
    EXPECT_EQ(row.follow_agent, std::optional<std::uint64_t>{k_followed});
    HudPointerOutput const play = press(spots[1].first, spots[1].second);
    EXPECT_TRUE(play.hit);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_toggle_pause);
}

TEST_F(FollowHudTest, SpectatorRowsAreBuiltUnderTheFollowHudAndInFreelook) {
    watcher();
    begin();
    for (ui::FollowView const view :
         {ui::FollowView::k_first, ui::FollowView::k_third, ui::FollowView::k_freelook}) {
        following(view);
        FrameAssembly const a = assemble();
        ASSERT_EQ(a.hud.spectator_rows, &m_state.spectator_rows);
        std::vector<std::uint64_t> ids;
        for (render::SpectatorRow const& row : *a.hud.spectator_rows) {
            ids.push_back(row.agent_id);
            EXPECT_EQ(row.followed, row.agent_id == k_followed) << row.agent_id;
        }
        std::ranges::sort(ids);
        EXPECT_EQ(ids, (std::vector<std::uint64_t>{k_followed, 6}));
    }
}

TEST_F(FollowHudTest, TheSpectatorRowsMarkOnlyTheFollowedAgent) {
    watcher();
    begin();
    following(ui::FollowView::k_freelook);
    (void)assemble();
    ASSERT_EQ(m_state.spectator_rows.size(), 2U);
    for (render::SpectatorRow const& row : m_state.spectator_rows) {
        EXPECT_EQ(row.followed, row.agent_id == k_followed) << row.agent_id;
    }
}

TEST_F(FollowHudTest, TheFollowAnnouncementShowsTheNameUntilItsAlphaReachesZero) {
    watcher();
    begin();
    following(ui::FollowView::k_freelook);
    m_cameras.follow_announcement = ui::FollowAnnouncement{k_followed, m_in.now_ns};
    FrameAssembly const fresh = assemble();
    ASSERT_TRUE(fresh.hud.follow_announcement.has_value());
    EXPECT_EQ(fresh.hud.follow_announcement->name,
              std::string(botDisplayName(suit::SuitType::k_light)));
    EXPECT_FLOAT_EQ(fresh.hud.follow_announcement->alpha, 1.0F);

    m_cameras.follow_announcement->started_ns =
        m_in.now_ns - ui::k_follow_announce_hold_ns - ui::k_follow_announce_fade_ns;
    EXPECT_FALSE(assemble().hud.follow_announcement.has_value());
}

TEST_F(FollowHudTest, NoFollowAnnouncementWhileAModalScreenHasFocus) {
    watcher();
    begin();
    following(ui::FollowView::k_freelook);
    m_cameras.follow_announcement = ui::FollowAnnouncement{k_followed, m_in.now_ns};
    m_context.modal_open = true;
    EXPECT_FALSE(assemble().hud.follow_announcement.has_value());
    m_context.modal_open = false;
    EXPECT_TRUE(assemble().hud.follow_announcement.has_value());
}

// Smoke: a replay followed in first person driven through beginAssemblyFrame, updateHudPointer
// and assembleFrame for two frames (a press does nothing), then switched to freelook.
TEST_F(FollowHudTest, SmokeAReplayFollowedInFirstPersonThenFreelook) {
    replayOn();
    following(ui::FollowView::k_first);
    expectPlayerLayout(assemble(), "frame 1");

    begin();
    for (auto const& [x, y] : spectatorPressSpots()) {
        HudPointerOutput const out = press(x, y);
        EXPECT_FALSE(out.hit) << x << "," << y;
        EXPECT_FALSE(out.follow_agent.has_value()) << x << "," << y;
    }
    EXPECT_FALSE(m_requests.playback.has_value());
    expectPlayerLayout(assemble(), "frame 2");

    begin();
    following(ui::FollowView::k_freelook);
    FrameAssembly const back = assemble();
    expectSpectatorLayout(back, "freelook");
    ASSERT_NE(back.hud.spectator_rows, nullptr);
    EXPECT_FALSE(back.hud.spectator_rows->empty());
}

// -- the drawn layout ------------------------------------------------------------------------

TEST_F(FrameAssemblyTest, TheDrawnLayoutIsEmptyBeforeTheFirstAssembly) {
    EXPECT_TRUE(drawnHudLayout(m_state).elements.empty());
}

TEST_F(FollowHudTest, EveryViewDrawsItsLayoutResolvedForTheFollowedTeam) {
    m_reload.spectator_hud_layout.elements.push_back(
        parseOk("type=chat anchor=left offset=12,0 size=300,120 mirror=follow when=follow"));
    watcher();
    begin();
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::string const what = "team " + std::to_string(team);
        teams(team, static_cast<std::uint8_t>(3 - team));
        following(ui::FollowView::k_first);
        expectPlayerLayout(assemble(), (what + " first").c_str());
        following(ui::FollowView::k_third);
        expectPlayerLayout(assemble(), (what + " third").c_str());
        following(ui::FollowView::k_freelook);
        expectSpectatorLayout(assemble(), (what + " freelook").c_str());
        EXPECT_EQ(m_state.followed_team, std::optional<std::uint8_t>{team});
    }
}

TEST_F(FollowHudTest, FollowKeysShowAndMirrorOnlyForTheFollowedTeam) {
    m_reload.spectator_hud_layout.elements = m_reload.hud_layout.elements;
    watcher();
    begin();
    for (ui::FollowView const view : {ui::FollowView::k_first, ui::FollowView::k_freelook}) {
        for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
            teams(team, 1);
            following(view);
            (void)assemble();
            auto const& drawn = drawnHudLayout(m_state).elements;
            ASSERT_EQ(drawn.size(), 3U);
            EXPECT_EQ(drawn[1].anchor, team == 2 ? render::HudAnchor::k_bottom_right
                                                 : render::HudAnchor::k_bottom_left);
            EXPECT_TRUE(drawn[2].enabled);
        }
    }
    // Free fly: nobody is followed.
    m_cameras.spectate = {};
    m_context.spectator_frame = ui::SpectatorFrame{};
    FrameAssembly const fly = assemble();
    ASSERT_EQ(fly.hud.followed, nullptr);
    EXPECT_FALSE(m_state.followed_team.has_value());
    auto const& drawn = drawnHudLayout(m_state).elements;
    ASSERT_EQ(drawn.size(), 3U);
    EXPECT_EQ(drawn[1].anchor, render::HudAnchor::k_bottom_left);
    EXPECT_FALSE(drawn[2].enabled);
}

TEST_F(FollowHudTest, TheSameInputsKeepTheDrawnLayoutAndItsAddress) {
    watcher();
    begin();
    teams(2, 1);
    following(ui::FollowView::k_first);
    FrameAssembly const first = assemble();
    std::vector<std::string> const lines = drawnLines();
    FrameAssembly const second = assemble();
    EXPECT_EQ(second.hud.layout, first.hud.layout);
    EXPECT_EQ(drawnLines(), lines);
}

TEST_F(FollowHudTest, AChangeOfOnlyTheFollowedAgentsTeamRedrawsTheLayout) {
    watcher();
    begin();
    teams(1, 1);
    following(ui::FollowView::k_first);
    expectPlayerLayout(assemble(), "team 1");
    std::vector<std::string> const team1 = drawnLines();
    teams(2, 1);
    expectPlayerLayout(assemble(), "team 2");
    EXPECT_NE(drawnLines(), team1);
}

TEST_F(FollowHudTest, NewLinesAreDrawnOnceTheLayoutsGenerationRises) {
    watcher();
    begin();
    following(ui::FollowView::k_first);
    (void)assemble();
    std::vector<std::string> const before = drawnLines();
    m_reload.hud_layout.elements.push_back(parseOk("type=fps anchor=top-left offset=8,8"));
    (void)assemble();
    EXPECT_EQ(drawnLines(), before) << "an edit without a new generation is not seen";
    ++m_reload.layouts_generation;
    expectPlayerLayout(assemble(), "new generation");
    EXPECT_EQ(drawnLines().size(), before.size() + 1);
}

TEST_F(FollowHudTest, APressOnAPlayerLayoutRowFollowsInAFollowViewOnly) {
    m_reload.hud_layout.elements = {
        parseOk("type=player_list anchor=right pivot=right offset=-44,0 size=300,180 team=0")};
    watcher();
    begin();
    following(ui::FollowView::k_first);
    (void)assemble();
    ASSERT_TRUE(m_state.follow_hud_active);
    ASSERT_FALSE(m_state.spectator_rows.empty());
    HudPointerOutput const out = pressFirstRow(0);
    EXPECT_TRUE(out.hit);
    EXPECT_EQ(out.follow_agent, std::optional{m_state.spectator_rows[0].agent_id});

    // The player has a body again: the rows and the layout are still last frame's.
    m_view->local.has_body = true;
    begin();
    ASSERT_FALSE(m_state.spectator_hud_active);
    ASSERT_FALSE(m_state.spectator_rows.empty());
    HudPointerOutput const off = pressFirstRow(0);
    EXPECT_FALSE(off.hit);
    EXPECT_FALSE(off.follow_agent.has_value());
}

TEST_F(FollowHudTest, APressHitsTheFollowedTeamsListWhereItWasDrawn) {
    m_reload.hud_layout.elements = {parseOk(
        "type=player_list anchor=right offset=-44,0 size=300,180 team=follow mirror=follow")};
    watcher();
    begin();
    teams(1, 2);
    following(ui::FollowView::k_first);
    (void)assemble();
    EXPECT_EQ(pressFirstRow(0).follow_agent, std::optional<std::uint64_t>{k_followed});
    teams(2, 1);
    (void)assemble();
    ASSERT_EQ(drawnHudLayout(m_state).elements[0].anchor, render::HudAnchor::k_left);
    EXPECT_EQ(pressFirstRow(0).follow_agent, std::optional<std::uint64_t>{k_followed});
}

TEST_F(FollowHudTest, APressHitsTheLastAssembledLayoutWhateverHudHiddenSaysNow) {
    replayOn();
    following(ui::FollowView::k_freelook);
    (void)assemble();
    auto const spots = spectatorPressSpots();
    ASSERT_EQ(spots.size(), 2U);
    m_state.hud_hidden = true;
    EXPECT_TRUE(press(spots[1].first, spots[1].second).hit) << "drawn, hidden since";
    (void)assemble();
    m_state.hud_hidden = false;
    m_requests = {};
    EXPECT_FALSE(press(spots[1].first, spots[1].second).hit) << "hidden, shown since";
    EXPECT_FALSE(m_requests.playback.has_value());
}

// The timeline scrub (element 1) and the speed-bar drag (element 3) across a replaced drawn
// layout. The player layout is a copy of the spectator layout, so only the drag rule, never a
// missing element, can end a drag.
class HudDragTest : public FollowHudTest {
   protected:
    static constexpr std::size_t k_timeline = 1;
    static constexpr std::size_t k_speed = 3;

    HudDragTest() {
        m_reload.hud_layout = m_reload.spectator_hud_layout;
        teams(1, 2);
    }

    render::HudRect bar(std::size_t element) const {
        return element == k_speed ? render::speedDialLayout(rect(k_speed)).bar : rect(k_timeline);
    }

    // A replay in freelook on agent 5 whose drag on `element` started on the last drawn frame.
    void startDrag(std::size_t element) {
        m_state = makeAssemblyState(k_second_ns);
        m_view->team_count = 2;
        replayOn();
        following(ui::FollowView::k_freelook);
        (void)assemble();
        render::HudRect const b = bar(element);
        m_requests = {};
        ASSERT_TRUE(press(b.x + b.w * 0.25F, b.y + b.h / 2.0F).hit);
        ASSERT_TRUE(m_requests.playback.has_value());
    }

    // One frame: the pointer at `fraction` of the bar without a press, then the assembly.
    // Returns whether the drag issued its command.
    bool dragFrame(std::size_t element, float fraction) {
        begin();
        m_requests = {};
        render::HudRect const b = bar(element);
        (void)drag(b.x + b.w * fraction);
        bool const issued = m_requests.playback.has_value();
        if (issued) {
            EXPECT_EQ(m_requests.playback->kind, element == k_speed
                                                     ? PlaybackCommandKind::k_set_speed
                                                     : PlaybackCommandKind::k_jump_to);
        }
        (void)assemble();
        return issued;
    }
};

TEST_F(HudDragTest, ADragLastsWhileTheDrawnLayoutStays) {
    for (std::size_t const element : {k_timeline, k_speed}) {
        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        EXPECT_TRUE(dragFrame(element, 0.5F)) << element;
        EXPECT_TRUE(dragFrame(element, 0.75F)) << element;
    }
}

TEST_F(HudDragTest, ADragSurvivesAChangeOfOnlyTheFollowedTeam) {
    for (std::size_t const element : {k_timeline, k_speed}) {
        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        ASSERT_EQ(m_state.followed_team, std::optional<std::uint8_t>{1});
        m_cameras.spectate.target_id = 6;
        m_context.spectator_frame->follow_id = 6;
        (void)assemble();
        ASSERT_EQ(m_state.followed_team, std::optional<std::uint8_t>{2});
        EXPECT_TRUE(dragFrame(element, 0.75F)) << element;
    }
}

TEST_F(HudDragTest, ADragSurvivesAChangeOfOnlyTheWatchersTeam) {
    TeamKnowledge const agents{.side = {1, 42}};
    RoundKnowledge const rounds{.side = {1, 42}};
    for (std::size_t const element : {k_timeline, k_speed}) {
        m_in.knowledge = nullptr;
        m_in.round_knowledge = nullptr;
        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        m_in.knowledge = &agents;
        m_in.round_knowledge = &rounds;
        (void)assemble();
        EXPECT_TRUE(dragFrame(element, 0.75F)) << element;
    }
}

TEST_F(HudDragTest, ADragEndsForGoodWhenAnotherSourceLayoutIsDrawn) {
    for (std::size_t const element : {k_timeline, k_speed}) {
        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        following(ui::FollowView::k_first);
        (void)assemble();
        ASSERT_TRUE(m_state.follow_hud_active);
        EXPECT_FALSE(dragFrame(element, 0.5F)) << "player " << element;
        following(ui::FollowView::k_freelook);
        (void)assemble();
        EXPECT_FALSE(dragFrame(element, 0.75F)) << "back " << element;

        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        m_view->team_count = 0;
        begin();
        (void)assemble();
        EXPECT_FALSE(dragFrame(element, 0.5F)) << "teamless " << element;

        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        m_state.hud_hidden = true;
        (void)assemble();
        EXPECT_FALSE(dragFrame(element, 0.5F)) << "hidden " << element;
        m_state.hud_hidden = false;
        (void)assemble();
        EXPECT_FALSE(dragFrame(element, 0.75F)) << "shown again " << element;
    }
}

TEST_F(HudDragTest, ADragEndsWhenTheLayoutsAreParsedAgain) {
    for (std::size_t const element : {k_timeline, k_speed}) {
        ASSERT_NO_FATAL_FAILURE(startDrag(element));
        ++m_reload.layouts_generation;
        (void)assemble();
        EXPECT_FALSE(dragFrame(element, 0.5F)) << element;
    }
}

// GameConfig{}'s shipped layouts on the logical reference screen; agent 5 is on team 2, agent 6
// on team 1.
class ShippedFollowHudTest : public FollowHudTest {
   protected:
    static constexpr std::array<char const*, 4> k_pov{"pov_team", "pov_timeline", "pov_transport",
                                                      "pov_speed"};
    using Team = std::optional<std::uint8_t>;

    ShippedFollowHudTest() {
        m_reload.hud_layout = render::parseHudLayout(app::hudLinesFromConfig(m_config));
        m_reload.spectator_hud_layout =
            render::parseHudLayout(app::spectatorHudLinesFromConfig(m_config));
        EXPECT_TRUE(m_reload.hud_layout.errors.empty());
        EXPECT_TRUE(m_reload.spectator_hud_layout.errors.empty());
        m_in.display_width = k_logical_w;
        m_in.display_height = k_logical_h;
        teams(2, 1);
    }

    // The live playback a kill-cam or highlight publishes.
    void livePlayback() {
        m_view->replay_playback.active = true;
        m_view->replay_playback.live = true;
        m_view->replay_playback.start_ns = k_second_ns;
        m_view->replay_playback.end_ns = 11 * k_second_ns;
        m_view->replay_playback.position_ns = 5 * k_second_ns;
    }

    // Agent 5 followed in `view` during a kill-cam or a highlight, assembled.
    FrameAssembly replayed(bool highlight, ui::FollowView view) {
        m_death.killcam_on = !highlight;
        m_view->highlight.active = highlight;
        livePlayback();
        begin();
        following(view);
        return assemble();
    }

    static render::HudElement named(render::HudLayout const& layout, std::string const& name) {
        auto const it = std::ranges::find(layout.elements, name, &render::HudElement::name);
        EXPECT_NE(it, layout.elements.end()) << name;
        return it == layout.elements.end() ? render::HudElement{} : *it;
    }
    render::HudElement drawn(std::string const& name) const {
        return named(drawnHudLayout(m_state), name);
    }
    static render::HudRect rectOf(render::HudElement const& e) {
        return render::resolveHudRect(e, k_logical_w, k_logical_h, 0.0F, 0.0F);
    }

    HudPointerOutput pressMiddle(render::HudRect const& r) {
        return press(r.x + r.w / 2.0F, r.y + r.h / 2.0F);
    }
    HudPointerOutput pressFirstRowOf(render::HudElement const& list) {
        auto const laid = render::playerListRows(rectOf(list), list.font_px, 1);
        if (laid.empty()) {
            ADD_FAILURE() << "the list has no room for a row";
            return {};
        }
        return pressMiddle(laid[0].row);
    }
};

TEST_F(ShippedFollowHudTest, AFirstPersonKillCamOrHighlightDrawsAndHitsNoPovElement) {
    for (bool const highlight : {false, true}) {
        SCOPED_TRACE(highlight ? "highlight" : "kill-cam");
        FrameAssembly const a = replayed(highlight, ui::FollowView::k_first);
        ASSERT_TRUE(m_state.follow_hud_active);
        ASSERT_NE(a.hud.followed, nullptr);
        ASSERT_FALSE(m_state.spectator_rows.empty());
        EXPECT_EQ(m_state.followed_team, Team{});
        for (char const* name : k_pov) EXPECT_FALSE(drawn(name).enabled) << name;

        render::HudLayout const would_be = resolveFollowLayout(m_reload.hud_layout, 2);
        m_requests = {};
        HudPointerOutput const row = pressFirstRowOf(named(would_be, "pov_team"));
        EXPECT_FALSE(row.hit);
        EXPECT_FALSE(row.follow_agent.has_value());
        EXPECT_FALSE(pressMiddle(rectOf(named(would_be, "pov_transport"))).hit);
        EXPECT_FALSE(m_requests.playback.has_value());
    }
}

TEST_F(ShippedFollowHudTest, AFreelookKillCamOrHighlightKeepsTheMirroredSpectatorStack) {
    render::HudLayout const team1 = resolveFollowLayout(m_reload.spectator_hud_layout, 1);
    for (bool const highlight : {false, true}) {
        SCOPED_TRACE(highlight ? "highlight" : "kill-cam");
        (void)replayed(highlight, ui::FollowView::k_freelook);
        ASSERT_FALSE(m_state.follow_hud_active);
        EXPECT_EQ(m_state.followed_team, Team{2});
        for (char const* name : {"status_box", "shield", "health", "energy", "weapons_box",
                                 "weapons", "speed_bar", "chat"}) {
            render::HudElement const e = drawn(name);
            EXPECT_TRUE(e.enabled) << name;
            render::HudRect const authored = rectOf(named(team1, name));
            EXPECT_NEAR(rectOf(e).x, k_logical_w - authored.x - authored.w, 1e-3F) << name;
        }
    }
}

TEST_F(ShippedFollowHudTest, OutsideAKillCamAFirstPersonFollowDrawsThePovElements) {
    watcher();
    livePlayback();
    begin();
    following(ui::FollowView::k_first);
    (void)assemble();
    ASSERT_TRUE(m_state.follow_hud_active);
    EXPECT_EQ(m_state.followed_team, Team{2});
    for (char const* name : k_pov) EXPECT_TRUE(drawn(name).enabled) << name;
}

TEST_F(ShippedFollowHudTest, TheFollowedTeamAndThePovElementsReturnWhenTheReplayEnds) {
    watcher();
    for (bool const highlight : {false, true}) {
        SCOPED_TRACE(highlight ? "highlight" : "kill-cam");
        (void)replayed(highlight, ui::FollowView::k_first);
        ASSERT_EQ(m_state.followed_team, Team{});
        m_death.killcam_on = false;
        m_view->highlight.active = false;
        begin();
        (void)assemble();
        ASSERT_TRUE(m_state.follow_hud_active);
        EXPECT_EQ(m_state.followed_team, Team{2});
        for (char const* name : k_pov) EXPECT_TRUE(drawn(name).enabled) << name;
    }
}

// Smoke: the shipped layouts in a replay following a team-2 agent, in third person (the player
// layout's followed-player elements draw and take presses) and in freelook (the spectator layout,
// mirrored), then as a player with a body sees them.
TEST_F(ShippedFollowHudTest, SmokeTheShippedLayoutsDrawAndHitForAFollowedTeamTwoAgent) {
    replayOn();
    following(ui::FollowView::k_third);
    FrameAssembly const pov = assemble();
    ASSERT_TRUE(m_state.follow_hud_active);
    EXPECT_EQ(pov.hud.layout, &m_state.drawn_layout);
    EXPECT_TRUE(drawn("pov_team").enabled);
    EXPECT_EQ(drawn("pov_team").team, 2);
    EXPECT_EQ(pressFirstRowOf(drawn("pov_team")).follow_agent,
              std::optional<std::uint64_t>{k_followed});
    EXPECT_FALSE(m_requests.playback.has_value());
    EXPECT_TRUE(pressMiddle(rectOf(drawn("pov_transport"))).hit);
    ASSERT_TRUE(m_requests.playback.has_value());
    EXPECT_EQ(m_requests.playback->kind, PlaybackCommandKind::k_toggle_pause);

    following(ui::FollowView::k_freelook);
    (void)assemble();
    ASSERT_FALSE(m_state.follow_hud_active);
    EXPECT_TRUE(drawn("status_box").enabled);
    EXPECT_GT(rectOf(drawn("status_box")).x, k_logical_w / 2.0F) << "under the team-2 list";
    EXPECT_LT(rectOf(drawn("chat")).x, k_logical_w / 2.0F) << "on the other side";
    EXPECT_EQ(pressFirstRowOf(drawn("team1")).follow_agent, std::optional<std::uint64_t>{6});

    m_session.replay_mode = false;
    m_view->replay_playback.active = false;
    m_view->local.has_body = true;
    m_cameras = CameraState{};
    m_context.spectator_frame.reset();
    begin();
    FrameAssembly const playing = assemble();
    EXPECT_FALSE(playing.hud.spectator_layout);
    EXPECT_EQ(playing.hud.spectator_rows, nullptr);
    for (char const* name : k_pov) {
        EXPECT_FALSE(drawn(name).enabled) << name;
    }
}

// -- the team watcher --------------------------------------------------------------------------

using Ids = std::vector<std::uint64_t>;

// Team 1's player 42 with a team-mate (5), an enemy it holds one quarter on (6), one it holds an
// empty entry on (7) and one without an entry (8). Of each kind of object there is an own one, a
// known enemy's, an enemy's with an unknown entry and an enemy's without an entry, in that order.
class TeamWatcherTest : public FrameAssemblyTest {
   protected:
    static constexpr KnowledgeSide k_side{1, 42};
    static constexpr std::uint64_t k_mate = 5;
    static constexpr std::uint64_t k_known = 6;

    TeamWatcherTest() {
        setWorldTick(1000);
        m_view->local.server_team = 1;
        m_view->local.agent_id = k_side.agent_id;
        m_view->local.state = agent(k_side.agent_id, 1);
        m_view->others =
            published<PlayerState>({agent(k_mate, 1), agent(k_known, 2), agent(7, 2), agent(8, 2)});
        m_view->projectiles =
            published<ProjectileState>({round(10, 1), round(11, 2), round(12, 2), round(13, 2)});
        m_view->ended_rounds =
            published<EndedRound>({ended(20, 1), ended(21, 2), ended(22, 2), ended(23, 2)});
        m_view->deployables = published<DeployableState>(
            {deployable(30, 1), deployable(31, 2), deployable(32, 2), deployable(33, 2)});
        m_view->explosions =
            published<Explosion>({blast(40, 1), blast(41, 2), blast(42, 2), blast(43, 2)});
        m_view->rubber_patches = published<RubberPatch>({RubberPatch{}, RubberPatch{}});
        m_view->flags = published<FlagState>({FlagState{}, FlagState{}});
        AgentIdentity hidden;
        hidden.agent_id = 8;
        m_view->roster = published<AgentIdentity>({hidden});

        m_agents.side = k_side;
        m_agents.updated_at = m_view->world_tick;
        m_agents.agents = {AgentKnowledge{.agent_id = k_known, .gathered = k_info_quarter_duration},
                           AgentKnowledge{.agent_id = 7}};
        m_rounds.side = k_side;
        m_rounds.updated_at = m_view->world_tick;
        m_rounds.rounds = {entry(11, true), entry(12, false), entry(21, true), entry(22, false)};
        m_rounds.deployables = {entry(31, true), entry(32, false)};
        ObjectKnowledge own = entry(40, true);
        own.subject = false;
        m_rounds.explosions = {own, entry(41, true), entry(42, false)};
        m_in.knowledge = &m_agents;
        m_in.round_knowledge = &m_rounds;
    }

    template <class T>
    static std::shared_ptr<std::vector<T> const> published(std::vector<T> values) {
        return std::make_shared<std::vector<T> const>(std::move(values));
    }
    static PlayerState agent(std::uint64_t id, std::uint8_t team) {
        PlayerState a = bot(id, suit::SuitType::k_light);
        a.spawn.team_id = team;
        a.live.vitals.armor = 500;
        return a;
    }
    static ObjectKnowledge entry(std::uint64_t id, bool known) {
        return ObjectKnowledge{
            .id = id, .owner = k_known, .team_id = 2, .subject = true, .known = known};
    }
    // Rail rounds, live and ended: the overview shows them as beams too.
    static ProjectileState round(std::uint64_t id, std::uint8_t team) {
        ProjectileState p;
        p.spawn.id = id;
        p.spawn.owner = team == 1 ? k_mate : k_known;
        p.spawn.owner_team = team;
        p.spawn.weapon = weapon::WeaponType::k_railgun;
        p.live.position.x = static_cast<std::int64_t>(id) * mm;
        return p;
    }
    static EndedRound ended(std::uint64_t id, std::uint8_t team) {
        EndedRound r;
        r.id = id;
        r.owner = team == 1 ? k_mate : k_known;
        r.owner_team = team;
        r.weapon = weapon::WeaponType::k_railgun;
        return r;
    }
    static DeployableState deployable(std::uint64_t id, std::uint8_t team) {
        DeployableState d;
        d.spawn.id = id;
        d.spawn.owner = team == 1 ? k_mate : k_known;
        d.spawn.team_id = team;
        return d;
    }
    static Explosion blast(std::uint64_t id, std::uint8_t team) {
        Explosion e;
        e.projectile_id = id;
        e.owner = team == 1 ? k_mate : k_known;
        e.source_weapon = weapon::WeaponType::k_disc_launcher_s;
        e.position.x = static_cast<std::int64_t>(id) * mm;
        return e;
    }

    // Dead under the death cam in a ctf match: the re-spawned body is held.
    void underTheDeathCam() {
        m_view->match.mode = ModeKind::k_ctf;
        m_view->local.has_body = true;
        m_death.death_cam = DeathCam{};
        m_death.death_cam_posed = true;
        begin();
        ASSERT_TRUE(m_state.spectator_hud_active);
    }
    // A shootout player waiting for its turn.
    void waitingForItsTurn() {
        m_view->match.mode = ModeKind::k_shootout;
        m_view->local.has_body = false;
        m_view->local.bodiless_kind = ui::BodilessKind::k_waiting_turn;
        begin();
        ASSERT_TRUE(m_state.spectator_hud_active);
    }

    // On the spawn map, off the spectator HUD, with no body, a spawn-held one or a live one.
    void onTheSpawnMap(bool has_body, bool held) {
        m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
        m_view->local.has_body = has_body;
        m_view->local.bodiless_kind = ui::BodilessKind::k_owed;
        m_view->local.state.live.vitals.spawn_hold_remaining_ns =
            held ? NanosecondI64{k_second_ns * ns} : NanosecondI64{0 * ns};
        begin();
        ASSERT_FALSE(m_state.spectator_hud_active);
    }

    void followMate(ui::FollowView view) { follow(k_mate, view); }
    void follow(std::uint64_t id, ui::FollowView view) {
        m_cameras.spectating = true;
        m_cameras.spectate.following = true;
        m_cameras.spectate.target_id = id;
        ui::SpectatorFrame frame;
        frame.follow_id = id;
        frame.view = view;
        m_context.spectator_frame = frame;
    }

    template <class List, class IdOf>
    static Ids idsOf(List const& list, IdOf id_of) {
        Ids ids;
        for (auto const& x : list) ids.push_back(static_cast<std::uint64_t>(id_of(x)));
        return ids;
    }
    static Ids agentIds(std::vector<PlayerState> const& agents) {
        return idsOf(agents, [](PlayerState const& a) { return a.spawn.agent_id; });
    }
    Ids rowIds() const {
        return idsOf(m_state.spectator_rows,
                     [](render::SpectatorRow const& r) { return r.agent_id; });
    }

    // The scene's four object lists hold exactly these ids, in this order.
    static void expectObjects(FrameAssembly const& a, Ids const& rounds, Ids const& ended_rounds,
                              Ids const& deployables, Ids const& blasts) {
        EXPECT_EQ(idsOf(a.scene.projectiles, [](auto const& p) { return p.spawn.id; }), rounds);
        EXPECT_EQ(idsOf(a.scene.ended_rounds, [](auto const& r) { return r.id; }), ended_rounds);
        EXPECT_EQ(idsOf(a.scene.deployables, [](auto const& d) { return d.spawn.id; }),
                  deployables);
        EXPECT_EQ(idsOf(a.scene.explosions, [](auto const& e) { return e.projectile_id; }), blasts);
    }
    // The minimap's shots, beams and blasts; shots and blasts stand at x = their id in mm.
    void expectOverviewObjects(Ids const& shots, Ids const& beams, Ids const& blasts) const {
        OverviewFrame const& o = m_state.overview_frame;
        EXPECT_EQ(idsOf(o.shots, [](auto const& s) { return s.x_mm; }), shots);
        EXPECT_EQ(idsOf(o.beams, [](auto const& b) { return b.round_id; }), beams);
        EXPECT_EQ(idsOf(o.blasts, [](auto const& b) { return b.x_mm; }), blasts);
    }

    std::vector<bool> drawnEnabled() const {
        std::vector<bool> enabled;
        for (render::HudElement const& e : drawnHudLayout(m_state).elements) {
            enabled.push_back(e.enabled);
        }
        return enabled;
    }

    TeamKnowledge m_agents;
    RoundKnowledge m_rounds;
};

TEST_F(TeamWatcherTest, TheDeathCamDrawsTeammatesAndKnownEnemiesOnly) {
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    FrameAssembly const a = assemble();
    EXPECT_EQ(agentIds(a.scene.bots), (Ids{k_mate, k_known}));
    EXPECT_EQ(agentIds(m_state.overview_agents), (Ids{k_side.agent_id, k_mate, k_known}));
    EXPECT_EQ(a.scene.knowledge, &m_agents);
}

TEST_F(TeamWatcherTest, AWaitingShootoutPlayerSeesTeammatesAndKnownEnemiesOnly) {
    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    FrameAssembly const a = assemble();
    EXPECT_EQ(agentIds(a.scene.bots), (Ids{k_mate, k_known}));
    EXPECT_EQ(agentIds(m_state.overview_agents), (Ids{k_mate, k_known}));
}

TEST_F(TeamWatcherTest, AnEnemyAppearsWithItsFirstQuarter) {
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    (void)assemble();
    m_agents.agents[1].gathered = k_info_quarter_duration;
    EXPECT_EQ(agentIds(assemble().scene.bots), (Ids{k_mate, k_known, 7}));
    EXPECT_EQ(agentIds(m_state.overview_agents), (Ids{k_side.agent_id, k_mate, k_known, 7}));
}

TEST_F(TeamWatcherTest, UnknownEnemyObjectsAreInNeitherTheSceneNorTheMinimap) {
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    FrameAssembly const a = assemble();
    expectObjects(a, {10, 11}, {20, 21}, {30, 31}, {40, 41});
    expectOverviewObjects({10, 11}, {10, 11, 20, 21}, {40, 41});
}

TEST_F(TeamWatcherTest, RubberPatchesFlagsAndTheRosterAreNotFiltered) {
    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.scene.rubber_patches.size(), m_view->rubber_patches->size());
    EXPECT_EQ(a.scene.flags.size(), m_view->flags->size());
    EXPECT_EQ(m_state.overview_frame.flags.size(), m_view->flags->size());
    ASSERT_EQ(a.scene.roster.size(), 1U);
    EXPECT_EQ(a.scene.roster[0].agent_id, 8U);
}

TEST_F(TeamWatcherTest, WithoutATeamWatcherTheSceneListsEqualTheViews) {
    struct Case {
        char const* what;
        bool spectator_hud;
        std::function<void()> set;
    };
    std::vector<Case> const cases{
        {"playing with a body", false, [this] { m_view->local.has_body = true; }},
        {"a spectator", true,
         [this] {
             m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
             m_view->local.server_team = k_spectator_team;
             m_in.knowledge = nullptr;
             m_in.round_knowledge = nullptr;
         }},
        {"a kill-cam", true,
         [this] {
             m_death.killcam_on = true;
             m_in.knowledge = nullptr;
             m_in.round_knowledge = nullptr;
         }},
        {"a highlight", true,
         [this] {
             m_death.killcam_on = false;
             m_view->highlight.active = true;
         }},
        {"a replay filtered by its POV agent's knowledge", true,
         [this] {
             m_view->highlight.active = false;
             m_session.replay_mode = true;
             m_in.knowledge = &m_agents;
         }},
        {"round knowledge alone", true,
         [this] {
             m_in.knowledge = nullptr;
             m_in.round_knowledge = &m_rounds;
         }},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(c.what);
        m_view->local.has_body = false;
        c.set();
        begin();
        ASSERT_EQ(m_state.spectator_hud_active, c.spectator_hud);
        FrameAssembly const a = assemble();
        EXPECT_EQ(agentIds(a.scene.bots), agentIds(*m_view->others));
        EXPECT_TRUE(a.scene.withheld_agents.empty());
        EXPECT_TRUE(a.scene.withheld_deployables.empty());
        expectObjects(a, {10, 11, 12, 13}, {20, 21, 22, 23}, {30, 31, 32, 33}, {40, 41, 42, 43});
        expectOverviewObjects({10, 11, 12, 13}, {10, 11, 12, 13, 20, 21, 22, 23}, {40, 41, 42, 43});
        Ids everyone = agentIds(*m_view->others);
        if (a.ego_in_world) everyone.insert(everyone.begin(), k_side.agent_id);
        EXPECT_EQ(agentIds(m_state.overview_agents), everyone);
    }
}

TEST_F(TeamWatcherTest, DebugSpectateDrawsTheWholeViewAndTheEgo) {
    m_view->local.has_body = true;
    m_cameras.debug_spectate = true;
    beginAssemblyFrame(m_state, *m_view, m_session, m_death, true, m_in.now_ns);
    FrameAssembly const a = assemble();
    EXPECT_EQ(agentIds(a.scene.bots), (Ids{k_mate, k_known, 7, 8, k_side.agent_id}));
    EXPECT_TRUE(a.scene.withheld_agents.empty());
    EXPECT_TRUE(a.scene.withheld_deployables.empty());
    expectObjects(a, {10, 11, 12, 13}, {20, 21, 22, 23}, {30, 31, 32, 33}, {40, 41, 42, 43});
}

TEST_F(TeamWatcherTest, TheSceneListsTheAgentsAndDeployablesItLeavesOut) {
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    FrameAssembly const cam = assemble();
    EXPECT_EQ(agentIds(cam.scene.withheld_agents), (Ids{7, 8}));
    EXPECT_EQ(cam.scene.withheld_deployables, (Ids{32, 33}));

    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    FrameAssembly const waiting = assemble();
    EXPECT_EQ(agentIds(waiting.scene.withheld_agents), (Ids{7, 8}));
    EXPECT_EQ(waiting.scene.withheld_deployables, (Ids{32, 33}));
}

TEST_F(TeamWatcherTest, AnAgentIsNoLongerWithheldOnceKnownOrGoneFromTheView) {
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    m_agents.agents[1].gathered = k_info_quarter_duration;
    EXPECT_EQ(agentIds(assemble().scene.withheld_agents), (Ids{8}));
    m_view->others = published<PlayerState>({agent(k_mate, 1), agent(k_known, 2)});
    EXPECT_TRUE(assemble().scene.withheld_agents.empty()) << "a body out of the view: it died";
}

TEST_F(TeamWatcherTest, TheSpectatorHudListsOnlyTheOwnTeam) {
    m_reload.spectator_hud_layout.elements = {
        parseOk("type=player_list anchor=left size=380,300 team=0"),
        parseOk("type=player_list anchor=left size=380,300 team=1"),
        parseOk("type=player_list anchor=right size=380,300 team=2"),
        parseOk("type=player_list anchor=right size=380,300 team=" +
                std::to_string(int{render::k_hud_max_team})),
        parseOk("type=player_list anchor=left size=380,300 team=1 enabled=0"),
        parseOk("type=timeline anchor=bottom offset=0,-12 size=900,28"),
    };
    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    (void)assemble();
    EXPECT_EQ(rowIds(), (Ids{k_mate}));
    EXPECT_EQ(drawnEnabled(), (std::vector<bool>{true, true, false, false, false, true}));
}

TEST_F(TeamWatcherTest, AFollowViewsPlayerLayoutListsOnlyTheOwnTeam) {
    m_reload.hud_layout.elements = {
        parseOk("type=player_list anchor=left size=300,180 team=follow"),
        parseOk("type=player_list anchor=right size=300,180 team=2"),
        parseOk("type=player_list anchor=right size=300,180 team=0"),
    };
    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    followMate(ui::FollowView::k_first);
    (void)assemble();
    ASSERT_TRUE(m_state.follow_hud_active);
    EXPECT_EQ(rowIds(), (Ids{k_mate}));
    EXPECT_EQ(drawnEnabled(), (std::vector<bool>{true, false, true}));
}

TEST_F(TeamWatcherTest, TheEnemysListGoesWhenTheWatchStartsAndReturnsWhenItEnds) {
    m_reload.spectator_hud_layout.elements = {
        parseOk("type=player_list anchor=right size=380,300 team=2")};
    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    for (bool const watching : {false, true, false}) {
        m_in.round_knowledge = watching ? &m_rounds : nullptr;
        (void)assemble();
        EXPECT_EQ(drawnEnabled(), (std::vector<bool>{!watching})) << watching;
        EXPECT_EQ(rowIds(), watching ? (Ids{k_mate}) : (Ids{k_mate, k_known, 7, 8})) << watching;
    }
}

TEST_F(TeamWatcherTest, AWatcherOfATeamlessSideKeepsOnlyItsOwnRowAndEveryList) {
    m_reload.spectator_hud_layout.elements = {
        parseOk("type=player_list anchor=left size=380,300 team=0"),
        parseOk("type=player_list anchor=right size=380,300 team=2")};
    m_agents.side = KnowledgeSide{0, k_side.agent_id};
    m_rounds.side = m_agents.side;
    m_view->team_count = 0;
    m_view->local.server_team = 0;
    m_reload.teamless_spectator_hud_layout = m_reload.spectator_hud_layout;
    ASSERT_NO_FATAL_FAILURE(waitingForItsTurn());
    FrameAssembly const a = assemble();
    EXPECT_EQ(agentIds(a.scene.bots), (Ids{k_known})) << "a team-mate is an enemy of a lone side";
    EXPECT_TRUE(rowIds().empty()) << "no body, no own row";
    EXPECT_EQ(drawnEnabled(), (std::vector<bool>{true, true}));

    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    (void)assemble();
    EXPECT_EQ(rowIds(), (Ids{k_side.agent_id}));
}

// The player of a teamless match: knowledge side, view and spectator layout agree on it.
class TeamlessWatcherTest : public TeamWatcherTest {
   protected:
    TeamlessWatcherTest() {
        m_agents.side = KnowledgeSide{0, k_side.agent_id};
        m_rounds.side = m_agents.side;
        m_view->team_count = 0;
        m_view->local.server_team = 0;
        m_view->local.state.spawn.team_id = 0;
        m_view->others =
            published<PlayerState>({agent(k_mate, 0), agent(k_known, 0), agent(7, 0), agent(8, 0)});
    }
};

// A flag in the hands of `holder`.
FlagState carriedBy(std::uint64_t holder) {
    FlagState flag;
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = holder;
    return flag;
}

TEST_F(TeamlessWatcherTest, TheRowsAreTheOwnOneAndTheFlagCarriers) {
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    (void)assemble();
    EXPECT_EQ(rowIds(), (Ids{k_side.agent_id})) << "nobody carries a flag";

    m_view->flags = published<FlagState>({carriedBy(k_known)});
    EXPECT_TRUE(assemble().watcher);
    EXPECT_EQ(rowIds(), (Ids{k_known, k_side.agent_id}));

    m_view->flags = published<FlagState>({carriedBy(7), carriedBy(k_known)});
    (void)assemble();
    EXPECT_EQ(rowIds(), (Ids{k_known, 7, k_side.agent_id}));

    FlagState dropped = carriedBy(k_known);
    dropped.live.phase = FlagPhase::k_dropped;
    m_view->flags = published<FlagState>({dropped});
    (void)assemble();
    EXPECT_EQ(rowIds(), (Ids{k_side.agent_id})) << "the flag was dropped";
}

// The score table lists every player, the bodiless one included.
TEST_F(TeamlessWatcherTest, WithoutABodyTheScoreTableAddsOnlyTheOwnRow) {
    std::vector<PlayerScore> stats;
    for (std::uint64_t const id : {k_mate, k_known, std::uint64_t{7}, k_side.agent_id}) {
        PlayerScore score;
        score.agent_id = id;
        score.present = true;
        stats.push_back(score);
    }
    m_view->stats = published<PlayerScore>(std::move(stats));
    m_view->flags = published<FlagState>({carriedBy(k_known)});
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_waiting_turn;
    begin();
    ASSERT_TRUE(m_state.spectator_hud_active);
    EXPECT_TRUE(assemble().watcher);
    ASSERT_EQ(rowIds(), (Ids{k_known, k_side.agent_id}));
    EXPECT_EQ(m_state.spectator_rows[1].status, render::SpectatorStatus::k_dead);
}

TEST_F(TeamlessWatcherTest, TheFollowedCarriersRowIsMarkedInEveryFollowView) {
    m_view->flags = published<FlagState>({carriedBy(k_known)});
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    for (ui::FollowView const view :
         {ui::FollowView::k_first, ui::FollowView::k_third, ui::FollowView::k_freelook}) {
        SCOPED_TRACE(static_cast<int>(view));
        follow(k_known, view);
        FrameAssembly const a = assemble();
        ASSERT_NE(a.hud.followed, nullptr);
        EXPECT_EQ(a.hud.followed->spawn.agent_id, k_known);
        ASSERT_EQ(rowIds(), (Ids{k_known, k_side.agent_id}));
        EXPECT_TRUE(m_state.spectator_rows[0].followed);
        EXPECT_FALSE(m_state.spectator_rows[1].followed);
    }
}

TEST_F(TeamWatcherTest, ANumberedWatchersRowsDoNotGainAnEnemyCarrier) {
    m_view->flags = published<FlagState>({carriedBy(k_known)});
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    EXPECT_TRUE(assemble().watcher);
    EXPECT_EQ(rowIds(), (Ids{k_mate, k_side.agent_id}));
}

// -- which frames are a team watcher's ----------------------------------------------------------

// The death cam's pose shows for the first time after this frame's start was taken: the spectator
// HUD is still off, the scene is filtered already.
TEST_F(TeamWatcherTest, TheFirstFrameOfADeathCamIsFiltered) {
    m_view->local.has_body = true;
    begin();
    ASSERT_FALSE(m_state.spectator_hud_active);
    m_death.death_cam = DeathCam{};
    m_death.death_cam_posed = true;
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.watcher);
    EXPECT_EQ(agentIds(a.scene.bots), (Ids{k_mate, k_known}));
    expectObjects(a, {10, 11}, {20, 21}, {30, 31}, {40, 41});
    expectOverviewObjects({10, 11}, {10, 11, 20, 21}, {40, 41});
}

TEST_F(TeamWatcherTest, TheSpawnMapWithoutALiveBodyShowsOnlyWhatTheSideKnows) {
    for (bool const held_body : {false, true}) {
        SCOPED_TRACE(held_body ? "held body" : "no body");
        ASSERT_NO_FATAL_FAILURE(onTheSpawnMap(held_body, held_body));
        EXPECT_TRUE(assemble().watcher);
        expectOverviewObjects({10, 11}, {10, 11, 20, 21}, {40, 41});
        Ids known{k_mate, k_known};
        if (held_body) known.insert(known.begin(), k_side.agent_id);
        EXPECT_EQ(agentIds(m_state.overview_agents), known);
    }
}

TEST_F(TeamWatcherTest, TheSpawnMapWithALiveBodyShowsEveryRoundAndBlast) {
    ASSERT_NO_FATAL_FAILURE(onTheSpawnMap(/*has_body=*/true, /*held=*/false));
    EXPECT_FALSE(assemble().watcher);
    expectOverviewObjects({10, 11, 12, 13}, {10, 11, 12, 13, 20, 21, 22, 23}, {40, 41, 42, 43});
}

TEST_F(TeamWatcherTest, OnTheSpawnMapThePlayerLayoutLosesTheOtherTeamsList) {
    m_reload.hud_layout.elements = {
        parseOk("type=player_list anchor=left size=300,180 team=1"),
        parseOk("type=player_list anchor=right size=300,180 team=2"),
        parseOk("type=player_list anchor=right size=300,180 team=0"),
    };
    ASSERT_NO_FATAL_FAILURE(onTheSpawnMap(/*has_body=*/false, /*held=*/false));
    (void)assemble();
    EXPECT_EQ(drawnEnabled(), (std::vector<bool>{true, false, true}));

    ASSERT_NO_FATAL_FAILURE(onTheSpawnMap(/*has_body=*/true, /*held=*/false));
    (void)assemble();
    EXPECT_EQ(drawnEnabled(), (std::vector<bool>{true, true, true})) << "a live body";
}

TEST_F(TeamWatcherTest, ATeamlessWatchersOwnRowIsTheOnlyOneInAFollowViewToo) {
    m_agents.side = KnowledgeSide{0, k_side.agent_id};
    m_rounds.side = m_agents.side;
    m_view->team_count = 0;
    m_view->local.server_team = 0;
    ASSERT_NO_FATAL_FAILURE(underTheDeathCam());
    EXPECT_TRUE(assemble().watcher);
    EXPECT_EQ(rowIds(), (Ids{k_side.agent_id}));
    m_view->local.has_body = false;
    EXPECT_TRUE(assemble().watcher);
    EXPECT_TRUE(rowIds().empty()) << "no body, no own row";
}

TEST_F(TeamWatcherTest, WatcherSaysWhetherTheFrameIsATeamWatchers) {
    struct Case {
        char const* what;
        bool watcher;
        std::function<void()> set;
    };
    std::vector<Case> const cases{
        {"a living player", false, [this] { m_view->local.has_body = true; }},
        {"the death cam", true, [this] { underTheDeathCam(); }},
        {"the death cam without agent knowledge", false, [this] { m_in.knowledge = nullptr; }},
        {"the death cam without round knowledge", false,
         [this] {
             m_in.knowledge = &m_agents;
             m_in.round_knowledge = nullptr;
         }},
        {"debug spectate under the death cam", false,
         [this] {
             m_in.round_knowledge = &m_rounds;
             m_cameras.debug_spectate = true;
         }},
        {"the wait for a shootout turn", true,
         [this] {
             m_cameras.debug_spectate = false;
             m_death = DeathState{};
             waitingForItsTurn();
         }},
        {"the spawn map without a body", true, [this] { onTheSpawnMap(false, false); }},
        {"the spawn map with a held body", true, [this] { onTheSpawnMap(true, true); }},
        {"the spawn map with a live body", false, [this] { onTheSpawnMap(true, false); }},
        {"debug spectate on the spawn map", false,
         [this] {
             onTheSpawnMap(false, false);
             m_cameras.debug_spectate = true;
         }},
        {"a playback, which has no round knowledge", false,
         [this] {
             m_cameras.debug_spectate = false;
             m_screen.app_mode = AppMode::k_playing;
             m_view->replay_playback.active = true;
             m_view->replay_playback.live = true;
             m_death.killcam_on = true;
             m_in.knowledge = nullptr;
             m_in.round_knowledge = nullptr;
         }},
    };
    for (Case const& c : cases) {
        SCOPED_TRACE(c.what);
        ASSERT_NO_FATAL_FAILURE(c.set());
        beginAssemblyFrame(m_state, *m_view, m_session, m_death, m_cameras.debug_spectate,
                           m_in.now_ns);
        FrameAssembly const a = assemble();
        EXPECT_EQ(a.watcher, c.watcher);
        EXPECT_EQ(a.scene.withheld_agents.empty(), !c.watcher);
    }
}

// -- the hidden spectator HUD ----------------------------------------------------------------

TEST_F(FollowHudTest, AHiddenSpectatorHudDrawsAnEmptyLayoutWithoutRows) {
    watcher();
    begin();
    ASSERT_TRUE(m_state.spectator_hud_active);
    FrameAssembly const shown = assemble();
    EXPECT_FALSE(shown.hud_hidden);
    EXPECT_FALSE(m_reload.spectator_hud_layout.elements.empty());

    m_state.hud_hidden = true;
    EXPECT_TRUE(activeHudLayout(m_state, m_reload).elements.empty());
    FrameAssembly const hidden = assemble();
    EXPECT_TRUE(hidden.hud_hidden);
    ASSERT_NE(hidden.hud.layout, nullptr);
    EXPECT_TRUE(hidden.hud.layout->elements.empty());
    EXPECT_FALSE(hidden.hud.spectator_layout);
    EXPECT_EQ(hidden.hud.spectator_rows, nullptr);
    EXPECT_TRUE(m_state.spectator_rows.empty());
    EXPECT_FALSE(hidden.hud.follow_announcement.has_value());
}

TEST_F(FrameAssemblyTest, TheHiddenFlagWithoutTheSpectatorHudDrawsThePlayerLayoutAndClears) {
    m_view->local.has_body = true;
    m_state.hud_hidden = true;
    begin();
    ASSERT_FALSE(m_state.spectator_hud_active);
    EXPECT_FALSE(m_state.hud_hidden);
    EXPECT_EQ(&activeHudLayout(m_state, m_reload), &m_reload.hud_layout);
    FrameAssembly const a = assemble();
    EXPECT_FALSE(a.hud_hidden);
    expectDrawnFrom(a, m_reload.hud_layout, "drawn");
}

TEST_F(FrameAssemblyTest, TheHiddenFlagSurvivesAFrameWithTheSpectatorHudOn) {
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    m_state.hud_hidden = true;
    begin();
    ASSERT_TRUE(m_state.spectator_hud_active);
    EXPECT_TRUE(m_state.hud_hidden);
}

TEST_F(FollowHudTest, AHiddenSpectatorHudStaysEmptyDuringAFirstPersonFollow) {
    watcher();
    begin();
    following(ui::FollowView::k_first);
    m_cameras.follow_announcement = ui::FollowAnnouncement{k_followed, m_in.now_ns};
    m_state.hud_hidden = true;
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.hud_hidden);
    ASSERT_NE(a.hud.layout, nullptr);
    EXPECT_TRUE(a.hud.layout->elements.empty());
    EXPECT_FALSE(a.hud.spectator_layout);
    EXPECT_EQ(a.hud.spectator_rows, nullptr);
    EXPECT_FALSE(a.hud.follow_announcement.has_value());
    EXPECT_TRUE(activeHudLayout(m_state, m_reload).elements.empty());
}

TEST_F(FollowHudTest, APressOnAPlayerRowDoesNothingWhileTheHudIsHidden) {
    replayOn();
    auto const spots = spectatorPressSpots();
    ASSERT_EQ(spots.size(), 2U);
    m_state.hud_hidden = true;
    drawLayout();
    for (auto const& [x, y] : spots) {
        HudPointerOutput const out = press(x, y);
        EXPECT_FALSE(out.hit) << x << "," << y;
        EXPECT_FALSE(out.follow_agent.has_value()) << x << "," << y;
    }
    EXPECT_FALSE(m_requests.playback.has_value());

    m_state.hud_hidden = false;
    drawLayout();
    HudPointerOutput const shown = press(spots[0].first, spots[0].second);
    EXPECT_TRUE(shown.hit);
    EXPECT_EQ(shown.follow_agent, std::optional<std::uint64_t>{k_followed});
}

TEST_F(FrameAssemblyTest, AssembledSceneCarriesTheOverlays) {
    m_view->local.has_body = true;
    begin();
    FrameAssembly a = assemble();
    a.overlays.glow_percent = 37;
    a.overlays.show_spawn_zones = true;
    FrameScene const scene = buildAssembledScene(a, ColorPalette{});
    EXPECT_EQ(scene.glow_percent, 37);
    EXPECT_TRUE(scene.show_spawn_zones);
}

TEST_F(FrameAssemblyTest, AssembledSceneCopiesEveryOverlayField) {
    begin();
    FrameAssembly a = assemble();
    SceneOverlays& o = a.overlays;
    o.ego_attach_face = Vec3<double>{1.0, 2.0, 3.0};
    o.suit_model = render::SuitModel::k_mesh;
    o.self_view = render::SelfView::k_high;
    o.body_motion = false;
    o.death_debris = false;
    o.glow_percent = 41;
    o.local_lights = 3;
    o.bounds_grid_distance_m = 17;
    o.first_person_tilt_percent = 55;
    o.have_live_pick = true;
    o.live_pick_point = Vec3d{100.0, 200.0, 0.0};
    o.show_spawn_zones = true;
    o.spawn_zone_team = 2;
    o.spawn_zone_own_dimmed = true;
    o.spawn_zone_veil = 0.25F;
    o.spawn_zone_effective_teams = {1, 2};
    SpawnMarker marker;
    marker.name = "m";
    marker.exclusion_radius_mm = 5.0;
    o.spawn_markers = {marker};
    CourseMarker course;
    course.center_mm = Vec3d{7.0, 0.0, 0.0};
    o.course_markers = {course};
    CourseProp prop;
    prop.floor_z_mm = 9.0;
    o.course_props = {prop};
    CourseGlow glow;
    glow.radius_mm = 11.0;
    o.course_glows = {glow};
    SignTint tint;
    tint.sign_index = 4;
    tint.glow = true;
    o.sign_tints = {tint};
    o.show_flag_markers = false;
    o.show_scoreboard = true;
    ScoreRow row;
    row.name = "r";
    o.scoreboard = {row};
    o.match.phase_name = "live";

    FrameScene const scene = buildAssembledScene(a, ColorPalette{});
    ASSERT_TRUE(scene.ego_attach_face.has_value());
    EXPECT_DOUBLE_EQ(scene.ego_attach_face->z, 3.0);
    EXPECT_EQ(scene.suit_model, render::SuitModel::k_mesh);
    EXPECT_EQ(scene.self_view, render::SelfView::k_high);
    EXPECT_FALSE(scene.body_motion);
    EXPECT_FALSE(scene.death_debris);
    EXPECT_EQ(scene.glow_percent, 41);
    EXPECT_EQ(scene.local_lights, 3);
    EXPECT_EQ(scene.bounds_grid_distance_m, 17);
    EXPECT_EQ(scene.first_person_tilt_percent, 55);
    EXPECT_TRUE(scene.have_live_pick);
    EXPECT_DOUBLE_EQ(scene.live_pick_point.y, 200.0);
    EXPECT_TRUE(scene.show_spawn_zones);
    EXPECT_EQ(scene.spawn_zone_team, 2);
    EXPECT_TRUE(scene.spawn_zone_own_dimmed);
    EXPECT_FLOAT_EQ(scene.spawn_zone_veil, 0.25F);
    EXPECT_EQ(scene.spawn_zone_effective_teams, (std::vector<std::uint8_t>{1, 2}));
    ASSERT_EQ(scene.spawn_markers.size(), 1U);
    EXPECT_EQ(scene.spawn_markers[0].name, "m");
    EXPECT_DOUBLE_EQ(scene.spawn_markers[0].exclusion_radius_mm, 5.0);
    ASSERT_EQ(scene.course_markers.size(), 1U);
    EXPECT_DOUBLE_EQ(scene.course_markers[0].center_mm.x, 7.0);
    ASSERT_EQ(scene.course_props.size(), 1U);
    EXPECT_DOUBLE_EQ(scene.course_props[0].floor_z_mm, 9.0);
    ASSERT_EQ(scene.course_glows.size(), 1U);
    EXPECT_DOUBLE_EQ(scene.course_glows[0].radius_mm, 11.0);
    ASSERT_EQ(scene.sign_tints.size(), 1U);
    EXPECT_EQ(scene.sign_tints[0].sign_index, 4U);
    EXPECT_TRUE(scene.sign_tints[0].glow);
    EXPECT_FALSE(scene.show_flag_markers);
    EXPECT_TRUE(scene.show_scoreboard);
    ASSERT_EQ(scene.scoreboard.size(), 1U);
    EXPECT_EQ(scene.scoreboard[0].name, "r");
    EXPECT_EQ(scene.match.phase_name, "live");
}

TEST_F(FrameAssemblyTest, TheLiveSpawnPickReachesTheOverlays) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_funnel.have_live_pick = true;
    m_funnel.pending_spawn_point = Vec3d{1200.0, -800.0, 0.0};
    begin();
    FrameAssembly const a = assemble();
    EXPECT_TRUE(a.overlays.have_live_pick);
    EXPECT_DOUBLE_EQ(a.overlays.live_pick_point.x, 1200.0);
    EXPECT_DOUBLE_EQ(a.overlays.live_pick_point.y, -800.0);
}

TEST_F(FrameAssemblyTest, AViewSpawnMarkerOfARosterAgentCarriesItsName) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_session.net_mode = ShellNetMode::k_none;
    m_view->local.agent_id = 0;
    m_view->roster = std::make_shared<std::vector<AgentIdentity> const>(
        std::vector<AgentIdentity>{AgentIdentity{9, "bob"}});
    SpawnMarkerTag tag;
    tag.agent_id = 9;
    tag.origin = Vec3d{300.0, 400.0, 0.0};
    m_view->spawn_markers =
        std::make_shared<std::vector<SpawnMarkerTag> const>(std::vector<SpawnMarkerTag>{tag});
    begin();
    FrameAssembly const a = assemble();
    ASSERT_EQ(a.overlays.spawn_markers.size(), 1U);
    EXPECT_EQ(a.overlays.spawn_markers[0].name, "bob");
    EXPECT_DOUBLE_EQ(a.overlays.spawn_markers[0].origin.x, 300.0);
}

TEST_F(FrameAssemblyTest, OverviewAgentsAreTheEgoInTheWorldThenEveryOther) {
    m_view->local.has_body = true;
    m_view->local.state = bot(3, suit::SuitType::k_medium);
    m_view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{bot(5, suit::SuitType::k_light), bot(6, suit::SuitType::k_heavy)});
    begin();
    (void)assemble();
    ASSERT_EQ(m_state.overview_agents.size(), 3U);
    EXPECT_EQ(m_state.overview_agents[0].spawn.agent_id, 3U);
    EXPECT_EQ(m_state.overview_agents[1].spawn.agent_id, 5U);
    EXPECT_EQ(m_state.overview_agents[2].spawn.agent_id, 6U);

    m_view->local.has_body = false;
    begin();
    (void)assemble();
    ASSERT_EQ(m_state.overview_agents.size(), 2U);
    EXPECT_EQ(m_state.overview_agents[0].spawn.agent_id, 5U);
}

TEST_F(FrameAssemblyTest, AssembledSceneCarriesTheSpawnVeil) {
    begin();
    FrameAssembly a = assemble();
    a.overlays.show_spawn_zones = true;
    a.overlays.spawn_zone_veil = 0.5F;
    FrameScene const scene = buildAssembledScene(a, ColorPalette{});
    EXPECT_FLOAT_EQ(scene.spawn_zone_veil, 0.5F);
}

TEST_F(FrameAssemblyTest, SpawnVeilIsTheVeilAlphaOfItsAgeTimesTheMaximum) {
    spawnScreenWithAZone();
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.loadout_confirmed = true;
    std::int64_t const age = ui::k_spawn_veil_hold_ns + (ui::k_spawn_veil_fade_ns / 2);
    m_in.now_ns = 10 * k_second_ns;
    m_funnel.spawn_veil_at_ns = m_in.now_ns - age;
    begin();
    FrameAssembly const a = assemble();
    ASSERT_TRUE(a.overlays.show_spawn_zones);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil,
                    ui::spawnVeilAlpha(age) * ui::k_spawn_veil_max_alpha);
    m_funnel.spawn_veil_at_ns = m_in.now_ns;
    EXPECT_FLOAT_EQ(assemble().overlays.spawn_zone_veil, ui::k_spawn_veil_max_alpha);
}

TEST_F(FrameAssemblyTest, NoSpawnVeilWhileTheSpawnZonesAreHidden) {
    spawnScreenWithAZone();
    m_screen.app_mode = AppMode::k_playing;
    m_funnel.spawn_veil_at_ns = m_in.now_ns;
    begin();
    FrameAssembly const a = assemble();
    ASSERT_FALSE(a.overlays.show_spawn_zones);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil, 0.0F);
}

TEST_F(FrameAssemblyTest, NoSpawnVeilWithoutARefusedPress) {
    spawnScreenWithAZone();
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.loadout_confirmed = true;
    begin();
    FrameAssembly const a = assemble();
    ASSERT_TRUE(a.overlays.show_spawn_zones);
    EXPECT_FLOAT_EQ(a.overlays.spawn_zone_veil, 0.0F);
}

TEST_F(FrameAssemblyTest, TheConfigsSelfViewReachesTheScene) {
    m_view->local.has_body = true;
    m_config.self_view = "high";
    begin();
    EXPECT_EQ(buildAssembledScene(assemble(), ColorPalette{}).self_view, render::SelfView::k_high);
}

TEST_F(FrameAssemblyTest, AnUnparseableSelfViewFallsBackToMed) {
    m_view->local.has_body = true;
    m_config.self_view = "medium";
    begin();
    EXPECT_EQ(buildAssembledScene(assemble(), ColorPalette{}).self_view, render::SelfView::k_med);
}

// Smoke: a dead player's own turret/protector (owner = its id and team) keeps its ego colours.
TEST_F(FrameAssemblyTest, ADeadLocalPlayersOwnDeployablesResolveToItsEgoColours) {
    m_view->local.has_body = false;
    m_view->local.bodiless_kind = ui::BodilessKind::k_owed;
    m_view->local.server_team = 2;
    m_view->local.agent_id = 7;
    begin();
    ColorPalette const palette = buildColorPalette(ColorSettings{}, ColorViewer{7, 2});
    FrameScene const scene = buildAssembledScene(assemble(), palette);
    RenderAgentColors const own = sceneAgentColors(scene, palette, 7, 2);
    auto same = [](RenderColor a, RenderColor b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    EXPECT_TRUE(same(own.team, scene.ego_colors.team) &&
                same(own.player, scene.ego_colors.player) &&
                same(own.effect, scene.ego_colors.effect));
}

// -- scene.aim_clamp ------------------------------------------------------------------------

// assembleFrame's \detail: `scene.aim_clamp` is `view.constraint.plane`.
TEST_F(FrameAssemblyTest, AClampedViewGivesTheSceneItsPlaneAsTheAimClamp) {
    Slice const plane{Vec3d{1500.0, -2500.0, 300.0}, Vec3d{0.8, 0.6, 0.0}};
    m_view->constraint = clampedTo(plane);
    begin();
    FrameAssembly const out = assemble();
    ASSERT_TRUE(out.scene.aim_clamp.has_value());
    EXPECT_DOUBLE_EQ(out.scene.aim_clamp->origin.x, plane.origin.x);
    EXPECT_DOUBLE_EQ(out.scene.aim_clamp->origin.y, plane.origin.y);
    EXPECT_DOUBLE_EQ(out.scene.aim_clamp->origin.z, plane.origin.z);
    EXPECT_DOUBLE_EQ(out.scene.aim_clamp->direction.x, plane.direction.x);
    EXPECT_DOUBLE_EQ(out.scene.aim_clamp->direction.y, plane.direction.y);
    EXPECT_DOUBLE_EQ(out.scene.aim_clamp->direction.z, plane.direction.z);
}

TEST_F(FrameAssemblyTest, AFreeHeadingViewGivesTheSceneNoAimClamp) {
    m_view->constraint = freeHeading();
    begin();
    EXPECT_FALSE(assemble().scene.aim_clamp.has_value());
}

// -- the own remembered spawn marker -------------------------------------------------------

// The spawn screen up (not playing), no marker in the view's list, and a remembered spawn.
class OwnSpawnMarkerTest : public FrameAssemblyTest {
   protected:
    OwnSpawnMarkerTest() {
        m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
        m_view->spawn_markers = std::make_shared<std::vector<SpawnMarkerTag> const>();
        m_funnel.remembered_spawn = Slice{Vec3d{1500.0, -2500.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
        m_config.player_name = "own-name";
    }
};

TEST_F(OwnSpawnMarkerTest, AnUnspawnedJoinedClientDrawsItsRememberedSpawn) {
    m_session.net_mode = ShellNetMode::k_none;
    m_view->local.agent_id = std::nullopt;
    begin();
    FrameAssembly const out = assemble();
    ASSERT_EQ(out.overlays.spawn_markers.size(), 1U);
    SpawnMarker const& own = out.overlays.spawn_markers.front();
    EXPECT_DOUBLE_EQ(own.origin.x, 1500.0);
    EXPECT_DOUBLE_EQ(own.origin.y, -2500.0);
    EXPECT_EQ(own.name, "own-name");
    EXPECT_EQ(own.exclusion_radius_mm, 0.0);
}

TEST_F(OwnSpawnMarkerTest, TheListenHostDrawsNoExtraMarker) {
    m_session.net_mode = ShellNetMode::k_none;
    m_view->local.agent_id = 0;  // "0 is a real id": the listen host's ego
    begin();
    EXPECT_TRUE(assemble().overlays.spawn_markers.empty());
}

TEST_F(OwnSpawnMarkerTest, LocalPlayDrawsItsRememberedSpawn) {
    m_session.net_mode = ShellNetMode::k_local;
    m_view->local.agent_id = 0;
    begin();
    FrameAssembly const out = assemble();
    ASSERT_EQ(out.overlays.spawn_markers.size(), 1U);
    EXPECT_DOUBLE_EQ(out.overlays.spawn_markers.front().origin.x, 1500.0);
    EXPECT_EQ(out.overlays.spawn_markers.front().name, "own-name");
    EXPECT_EQ(out.overlays.spawn_markers.front().exclusion_radius_mm, 0.0);
}

// -- spawn markers by side --------------------------------------------------------------------

// The spawn screen of a joined client (an agent id, so no remembered marker) whose view lists
// one marker on team 1 (agent 11) and one on team 2 (agent 12).
class SpawnMarkerSideTest : public FrameAssemblyTest {
   protected:
    SpawnMarkerSideTest() {
        m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
        m_session.net_mode = ShellNetMode::k_none;
        m_view->local.agent_id = 5;
        setMarkers({tag(11, 1, 300.0), tag(12, 2, -300.0)});
    }

    static SpawnMarkerTag tag(std::uint64_t id, std::uint8_t team, double x) {
        SpawnMarkerTag t;
        t.agent_id = id;
        t.team_id = team;
        t.origin = Vec3d{x, 0.0, 0.0};
        return t;
    }

    void setMarkers(std::vector<SpawnMarkerTag> tags) {
        m_view->spawn_markers =
            std::make_shared<std::vector<SpawnMarkerTag> const>(std::move(tags));
    }

    std::vector<double> drawnXs(std::uint8_t picking_team) {
        m_funnel.server_team = picking_team;
        EXPECT_EQ(pickingTeam(m_funnel), picking_team);
        begin();
        std::vector<double> xs;
        for (SpawnMarker const& m : assemble().overlays.spawn_markers) xs.push_back(m.origin.x);
        std::sort(xs.begin(), xs.end());
        return xs;
    }
};

TEST_F(SpawnMarkerSideTest, PickingTeamOneDrawsNoTeamTwoMarker) {
    EXPECT_EQ(drawnXs(1), (std::vector<double>{300.0}));
}

TEST_F(SpawnMarkerSideTest, PickingTeamTwoDrawsNoTeamOneMarker) {
    EXPECT_EQ(drawnXs(2), (std::vector<double>{-300.0}));
}

TEST_F(SpawnMarkerSideTest, PickingSpectatorsDrawsBothSides) {
    EXPECT_EQ(drawnXs(k_spectator_team), (std::vector<double>{-300.0, 300.0}));
}

TEST_F(SpawnMarkerSideTest, ATeamlessModeDrawsEveryMarker) {
    m_view->team_count = 0;
    setMarkers({tag(11, 0, 300.0), tag(12, 0, -300.0), tag(13, 0, 900.0)});
    EXPECT_EQ(drawnXs(0), (std::vector<double>{-300.0, 300.0, 900.0}));
}

TEST_F(SpawnMarkerSideTest, LocalPlaysRememberedSpawnIsDrawnWhateverThePickingTeam) {
    m_session.net_mode = ShellNetMode::k_local;
    m_view->local.agent_id = 0;
    setMarkers({});
    m_funnel.remembered_spawn = Slice{Vec3d{1500.0, -2500.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    for (std::uint8_t team :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, k_spectator_team}) {
        EXPECT_EQ(drawnXs(team), (std::vector<double>{1500.0})) << "picking team " << int{team};
    }
}

// -- local lights ---------------------------------------------------------------------------

TEST(LocalLightsDefaultTest, ConfigDefaultEqualsTheSceneDefault) {
    EXPECT_EQ(GameConfig{}.local_lights, FrameScene{}.local_lights);
}

TEST_F(FrameAssemblyTest, TheConfiguredLocalLightsReachTheOverlays) {
    m_config.local_lights = GameConfig{}.local_lights == 5 ? 6 : 5;
    begin();
    EXPECT_EQ(assemble().overlays.local_lights, m_config.local_lights);
}

TEST_F(FrameAssemblyTest, BuildAssembledSceneCopiesTheLocalLightsOverlayUnchanged) {
    begin();
    FrameAssembly assembled = assemble();
    for (int const value : {0, 7, 128}) {
        assembled.overlays.local_lights = value;
        EXPECT_EQ(buildAssembledScene(assembled, ColorPalette{}).local_lights, value);
    }
}

// Smoke: a graphics file's local_lights reaches the drawn scene through the app's entry points.
TEST_F(FrameAssemblyTest, SmokeGraphicsFileLocalLightsReachTheFrameScene) {
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_graphics, "local_lights = 7\n");
    ASSERT_TRUE(parsed.ok());
    m_config = parsed.config;
    begin();
    EXPECT_EQ(buildAssembledScene(assemble(), ColorPalette{}).local_lights, 7);
}

// -- boundary grid draw distance --------------------------------------------------------------

TEST(BoundsGridDistanceDefaultTest, ConfigSceneAndRenderDefaultsAgree) {
    EXPECT_EQ(GameConfig{}.bounds_grid_distance_m, FrameScene{}.bounds_grid_distance_m);
    EXPECT_EQ(FrameScene{}.bounds_grid_distance_m,
              unbound::render::k_bounds_grid_distance_default_m);
    EXPECT_GT(unbound::render::k_bounds_grid_distance_default_m, 0);
    EXPECT_LE(unbound::render::k_bounds_grid_distance_default_m,
              unbound::render::k_bounds_grid_distance_max_m);
}

// Smoke: the configured value reaches the drawn scene through assembleFrame and
// buildAssembledScene.
TEST_F(FrameAssemblyTest, SmokeNonDefaultBoundsGridDistanceReachesTheFrameScene) {
    m_config.bounds_grid_distance_m = GameConfig{}.bounds_grid_distance_m == 7 ? 8 : 7;
    begin();
    EXPECT_EQ(buildAssembledScene(assemble(), ColorPalette{}).bounds_grid_distance_m,
              m_config.bounds_grid_distance_m);
}

TEST_F(FrameAssemblyTest, SmokeZeroBoundsGridDistanceReachesTheFrameScene) {
    m_config.bounds_grid_distance_m = 0;
    begin();
    EXPECT_EQ(buildAssembledScene(assemble(), ColorPalette{}).bounds_grid_distance_m, 0);
}

// -- smoke: a teamless replay lists every player in one list ------------------------------------

// A replay with two agents and their stats rows, the HUD reloaded from the default config the
// way the app builds it; `teams` decides the session's team count and the agents' teams.
class TeamlessReplaySmokeTest : public FrameAssemblyTest {
   protected:
    void replayWith(std::uint8_t team_count, std::uint8_t team_a, std::uint8_t team_b) {
        char const* tmp = std::getenv("TEST_TMPDIR");
        m_reload = makeHotReloadState(GameConfig{}, tmp != nullptr ? tmp : ".", m_in.now_ns);
        m_session.replay_mode = true;
        m_view->team_count = team_count;
        PlayerState a = bot(7, suit::SuitType::k_light);
        PlayerState b = bot(8, suit::SuitType::k_heavy);
        a.spawn.team_id = team_a;
        b.spawn.team_id = team_b;
        a.live.vitals.armor = 500;
        b.live.vitals.armor = 500;
        m_view->others =
            std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{a, b});
        PlayerScore sa;
        sa.agent_id = 7;
        PlayerScore sb;
        sb.agent_id = 8;
        m_view->stats =
            std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{sa, sb});
        begin();
    }

    static bool lists(std::vector<render::SpectatorRow> const& rows, std::uint64_t id) {
        return std::ranges::any_of(
            rows, [id](render::SpectatorRow const& r) { return r.agent_id == id; });
    }
};

TEST_F(TeamlessReplaySmokeTest, SmokeATeamlessReplayListsBothPlayersInTheOneEnabledList) {
    replayWith(0, 0, 0);
    FrameAssembly const a = assemble();
    expectDrawnFrom(a, m_reload.teamless_spectator_hud_layout, "drawn");
    ASSERT_NE(a.hud.spectator_rows, nullptr);
    EXPECT_TRUE(lists(*a.hud.spectator_rows, 7));
    EXPECT_TRUE(lists(*a.hud.spectator_rows, 8));

    std::vector<render::HudElement const*> enabled_lists;
    for (render::HudElement const& e : a.hud.layout->elements) {
        if (e.type == render::HudElementType::k_player_list && e.enabled) {
            enabled_lists.push_back(&e);
        }
    }
    ASSERT_EQ(enabled_lists.size(), 1U);
    std::vector<render::SpectatorRow> const shown =
        render::rowsForTeam(*a.hud.spectator_rows, enabled_lists[0]->team);
    EXPECT_TRUE(lists(shown, 7));
    EXPECT_TRUE(lists(shown, 8));
}

TEST_F(TeamlessReplaySmokeTest, SmokeATwoTeamReplayDrawsTheParsedLayout) {
    replayWith(2, 1, 2);
    FrameAssembly const a = assemble();
    expectDrawnFrom(a, m_reload.spectator_hud_layout, "drawn");
}

// -- minimap level ----------------------------------------------------------------------------

// AssemblyState::minimap_level: overviewLevelAt's held level for the minimap's viewer (the
// followed agent), empty while there is none; on a flat floor 0 m / ceiling 20 m / roof 60 m map
// (level boundary 40 m) and on the baked cave fixture.
class MinimapLevelTest : public FrameAssemblyTest {
   protected:
    static constexpr std::uint64_t k_a = 5;
    static constexpr std::uint64_t k_b = 6;

    MinimapLevelTest() {
        GameMap map = flatFloor();
        map.layers.clear();
        for (double h : {0.0, 20'000.0, 60'000.0}) {
            map.layers.push_back(
                map_fixtures_detail::buildLayer(9, 9, 2000.0, [h](double, double) { return h; }));
        }
        buildRegionIndex(&map);
        useMap(std::move(map));
        m_view->local.has_body = false;
        m_view->local.bodiless_kind = ui::BodilessKind::k_watching;
    }

    void useMap(GameMap map) {
        m_map = std::move(map);
        m_overview_levels = buildOverviewLevels(m_map, 4, 4);
    }

    // Agents a and b live over the origin with their feet at za and zb.
    void agentsAt(std::int64_t za_mm, std::int64_t zb_mm) {
        PlayerState a = bot(k_a, suit::SuitType::k_light);
        PlayerState b = bot(k_b, suit::SuitType::k_heavy);
        a.live.vitals.armor = 500;
        b.live.vitals.armor = 500;
        a.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, za_mm * mm};
        b.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, zb_mm * mm};
        m_view->others =
            std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{a, b});
    }

    void follow(std::uint64_t id) {
        m_cameras.spectating = true;
        m_cameras.spectate.following = true;
        m_cameras.spectate.target_id = id;
        ui::SpectatorFrame frame;
        frame.follow_id = id;
        frame.view = ui::FollowView::k_third;
        m_context.spectator_frame = frame;
    }

    void frame() {
        begin();
        (void)assemble();
    }
};

TEST_F(MinimapLevelTest, AFollowedAgentOnTheFloorIsOnLevelZeroAndOnTheRoofOnLevelOne) {
    agentsAt(0, 0);
    follow(k_a);
    frame();
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{0u});
    EXPECT_EQ(m_state.minimap_level_agent, std::optional<std::uint64_t>{k_a});
    agentsAt(60'000, 0);
    frame();
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{1u});
}

TEST_F(MinimapLevelTest, WithoutAViewerTheLevelIsEmpty) {
    agentsAt(60'000, 0);
    follow(k_a);
    frame();
    ASSERT_TRUE(m_state.minimap_level.has_value());
    m_cameras = CameraState{};
    m_context.spectator_frame.reset();
    frame();
    EXPECT_FALSE(m_state.minimap_level.has_value());
    EXPECT_FALSE(m_state.minimap_level_agent.has_value());
}

TEST_F(MinimapLevelTest, TheFollowedAgentKeepsItsHeldLevelInsideTheBand) {
    agentsAt(60'000, 38'600);
    follow(k_a);
    frame();
    ASSERT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{1u});
    agentsAt(38'600, 38'600);  // probe 39.6 m: below the boundary, inside the held band
    frame();
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{1u});
}

TEST_F(MinimapLevelTest, ANewlyFollowedAgentIgnoresThePreviousAgentsHeldLevel) {
    agentsAt(60'000, 38'600);
    follow(k_a);
    frame();
    ASSERT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{1u});
    follow(k_b);  // probe 39.6 m: level 0 without a held level, 1 with the previous one
    frame();
    EXPECT_EQ(m_state.minimap_level_agent, std::optional<std::uint64_t>{k_b});
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{0u});
}

TEST_F(MinimapLevelTest, TheMinimapShowsTheFollowedAgentsLevelGrid) {
    agentsAt(0, 0);
    follow(k_a);
    begin();
    EXPECT_EQ(assemble().hud.overview_terrain, &m_overview_levels.at(0));
    agentsAt(60'000, 0);
    begin();
    EXPECT_EQ(assemble().hud.overview_terrain, &m_overview_levels.at(1));
}

TEST_F(MinimapLevelTest, TheMinimapShowsTheFollowedAgentsLevelStructures) {
    m_structures = buildOverviewStructureLevels(m_map, m_overview_levels.layers);
    ASSERT_EQ(m_structures.levels.size(), 2u);
    agentsAt(0, 0);
    follow(k_a);
    begin();
    EXPECT_EQ(assemble().hud.overview_structures, &m_structures.at(0));
    agentsAt(60'000, 0);
    begin();
    EXPECT_EQ(assemble().hud.overview_structures, &m_structures.at(1));
}

TEST_F(MinimapLevelTest, WithoutAViewerTheMinimapShowsTheDefaultLevelGrid) {
    GameMap map = m_map;
    map.spawn_layer = 2u;  // default level 1, so it differs from the floor level
    useMap(std::move(map));
    ASSERT_EQ(m_overview_levels.default_level, 1u);
    agentsAt(0, 0);
    begin();
    FrameAssembly const a = assemble();
    EXPECT_EQ(a.hud.overview_terrain, &m_overview_levels.at(m_overview_levels.default_level));
    EXPECT_FALSE(m_state.minimap_level.has_value());
    EXPECT_FALSE(m_state.minimap_level_agent.has_value());
}

TEST_F(MinimapLevelTest, TheEgoInTheWorldIsTheViewerWithoutAFollowedAgent) {
    m_view->local.has_body = true;
    m_view->local.state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 60'000 * mm};
    begin();
    FrameAssembly a = assemble();
    ASSERT_TRUE(a.ego_in_world);
    EXPECT_EQ(a.hud.overview_terrain, &m_overview_levels.at(1));
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{1u});
    m_view->local.state.live.body.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm};
    begin();
    a = assemble();
    EXPECT_EQ(a.hud.overview_terrain, &m_overview_levels.at(0));
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{0u});
}

TEST_F(MinimapLevelTest, AHeldLevelBeyondANewMapsLevelsCountsAsNone) {
    agentsAt(60'000, 0);
    follow(k_a);
    frame();
    ASSERT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{1u});
    GameMap one_level = flatFloor();
    buildRegionIndex(&one_level);
    useMap(std::move(one_level));
    ASSERT_EQ(m_overview_levels.terrains.size(), 1u);
    begin();
    EXPECT_EQ(assemble().hud.overview_terrain, &m_overview_levels.at(0));
    EXPECT_EQ(m_state.minimap_level, std::optional<std::uint32_t>{0u});
}

TEST_F(MinimapLevelTest, ClimbingTheCaveShaftSwitchesToTheTopOnceAboveTheBoundary) {
    useMap(loadMap("maps/ubdev_cave_fixture.map.ubd"));
    MilliMeterF64 const o = milliMetersF64(0.0);
    double const boundary_mm = overviewLevelBoundary(m_map, 0, o, o).numerical_value_in(mm);
    std::int64_t const top_m =
        static_cast<std::int64_t>(layerSurfaceAt(m_map, 2, o, o).height_mm.numerical_value_in(mm) /
                                  1000.0) +
        2;
    follow(k_a);
    int switches = 0;
    std::optional<std::uint32_t> last;
    std::int64_t switched_at_m = -1;
    for (std::int64_t z_m = 0; z_m <= top_m; ++z_m) {
        agentsAt(z_m * 1000, 0);
        frame();
        ASSERT_TRUE(m_state.minimap_level.has_value()) << z_m;
        if (last.has_value() && *last != *m_state.minimap_level) {
            ++switches;
            switched_at_m = z_m;
        }
        last = m_state.minimap_level;
    }
    EXPECT_EQ(switches, 1);
    EXPECT_EQ(last, std::optional<std::uint32_t>{1u});
    // The switch is at the first whole metre whose probe clears the boundary by the held band.
    double const switch_probe_mm =
        static_cast<double>(switched_at_m) * 1000.0 + k_overview_level_probe_mm;
    EXPECT_GE(switch_probe_mm, boundary_mm + k_overview_level_hysteresis_mm);
    EXPECT_LT(switch_probe_mm - 1000.0, boundary_mm + k_overview_level_hysteresis_mm);
}

}  // namespace
}  // namespace unbound::shell
