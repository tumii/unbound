/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/funnel.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/loadout_notice.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/spawn_marker.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/suit_cap.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_second_ns = 1'000'000'000;

// flatFloor with one spawn zone per team: team 1 on the -x half, team 2 on the +x half.
GameMap twoTeamFloor() {
    GameMap map = flatFloor();
    SpawnZone one;
    one.footprint.center_x_mm = -4000.0;
    one.footprint.radius_mm = 2000.0;
    one.team_id = 1;
    SpawnZone two = one;
    two.footprint.center_x_mm = 4000.0;
    two.team_id = 2;
    map.spawn_zones = {one, two};
    return map;
}

// Inside team 1's zone, away from its centre and the map centre.
Vec3d const k_in_one{-4000.0, 500.0, 0.0};
// Inside team 2's zone.
Vec3d const k_in_two{4000.0, 500.0, 0.0};

void expectDirection(Vec3d const& got, Vec3d const& want) {
    EXPECT_NEAR(got.x, want.x, 1e-6);
    EXPECT_NEAR(got.y, want.y, 1e-6);
    EXPECT_NEAR(got.z, want.z, 1e-6);
}

class FunnelTest : public ::testing::Test {
   protected:
    FunnelTest() {
        m_session.net_mode = ShellNetMode::k_local;
        m_config.spawn_reservation_distance_m = 3.0;
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_in.now_ns = 5 * k_second_ns;
        m_funnel = makeFunnelState(m_session, m_config);
        m_funnel.join_funnel.team_count = 2;
        m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
        setNoBody();
    }

    std::shared_ptr<SessionView> freshView() {
        auto view = std::make_shared<SessionView>();
        view->team_count = 2;
        view->spawn_markers = std::make_shared<std::vector<SpawnMarkerTag> const>(m_markers);
        m_in.view = view;
        return view;
    }

    void setNoBody() { (void)freshView(); }

    void setLiveBody() {
        auto view = freshView();
        view->local.has_body = true;
        view->local.state.live.vitals.armor = 500;
        m_funnel.join_funnel.has_body = true;
    }

    void setHeldBody(bool ready) {
        auto view = freshView();
        view->local.has_body = true;
        view->local.state.live.vitals.armor = 500;
        view->local.state.spawn.hold_until_release = true;
        view->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
        view->local.spawn_hold_left = 1'000'000 * ns;
        view->local.spawn_release_ready = ready;
    }

    // Team 1 picked and its loadout confirmed: the funnel may ask for a spawn.
    void walkToSpawnStep() {
        m_funnel.join_funnel.team = 1;
        m_funnel.join_funnel.loadout_confirmed = true;
    }

    void command(ShellCommand const& cmd) {
        applyFunnelCommand(m_funnel, m_screen, m_death, cmd, m_in, m_context, m_ids, m_requests);
    }

    void panels() {
        applyFunnelPanelActions(m_funnel, m_screen, m_death, m_in, m_context, m_ids, m_requests);
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    FrameInputs m_in;
    GameMap m_map = twoTeamFloor();
    FunnelContext m_context{.map = m_map};
    FunnelState m_funnel;
    DeathState m_death;
    ScreenState m_screen;
    RequestState m_ids;
    ShellRequests m_requests;
    std::vector<SpawnMarkerTag> m_markers;

    // How many respawn requests (each carrying the body it publishes) were issued so far.
    [[nodiscard]] std::uint64_t respawnsIssued() const { return m_ids.next_respawn - 1; }
};

// --- team, auto and spectate ---

TEST_F(FunnelTest, PickTeamIssuesATeamRequestAndAdvancesToTheLoadoutStep) {
    command(PickTeam{2});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 2);
    EXPECT_FALSE(m_requests.team->spectate);
    EXPECT_FALSE(m_requests.team->auto_pick);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_loadout);
}

TEST_F(FunnelTest, PickTeamTheModeLacksIssuesNothing) {
    command(PickTeam{3});
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
}

TEST_F(FunnelTest, AutoTeamAsksTheServerAndAdoptsItsAnswer) {
    command(AutoTeam{});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_TRUE(m_requests.team->auto_pick);
    EXPECT_TRUE(m_funnel.join_funnel.auto_pending);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());

    auto view = freshView();
    view->local.server_team = 2;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_FALSE(m_funnel.join_funnel.auto_pending);
}

TEST_F(FunnelTest, SpectateIssuesASpectateRequestAndWatches) {
    command(Spectate{});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_TRUE(m_requests.team->spectate);
    EXPECT_TRUE(m_funnel.join_funnel.watching);
}

TEST_F(FunnelTest, ForcedTeamMoveIsAdoptedFromTheView) {
    walkToSpawnStep();
    auto view = freshView();
    view->local.server_team = 2;
    view->local.forced_team_moves = m_funnel.seen_forced_team_moves + 1;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
}

TEST_F(FunnelTest, ServerTeamKeepsTheLastPlayableTeamWhileTheViewSpectates) {
    auto view = freshView();
    view->local.server_team = 2;
    syncFunnelFromView(m_funnel, *view);
    ASSERT_EQ(m_funnel.server_team, 2);
    view = freshView();
    view->local.server_team = k_spectator_team;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_EQ(m_funnel.server_team, 2);
}

TEST_F(FunnelTest, ModeChangeReturnsToTheTeamStepAndForgetsTheRealSpawn) {
    walkToSpawnStep();
    m_death.had_real_spawn = true;
    auto view = freshView();
    view->team_count = 0;
    view->match.mode = ModeKind::k_ffa;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
    EXPECT_EQ(m_funnel.join_funnel.team_count, 0);
    EXPECT_FALSE(m_death.had_real_spawn);
}

// --- mode change through beginFunnelFrame ---

// Spot, pending respawn and death fields all set, as after a spawn and a death.
void setSpotAndDeath(FunnelState& funnel, DeathState& death, std::int64_t now_ns) {
    funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    funnel.published_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    funnel.reopen_with_spot = true;
    death.had_real_spawn = true;
    death.awaiting_respawn = true;
    death.after_death = true;
    death.death_answer_pending = true;
    death.respawn_refused = true;
    death.vanish_wait_until_ns = now_ns;
    death.killcam_grace_until_ns = now_ns;
    death.death_cam = DeathCam{};
}

void expectSpotAndDeathCleared(FunnelState const& funnel, DeathState const& death) {
    EXPECT_FALSE(funnel.remembered_spawn.has_value());
    EXPECT_FALSE(funnel.published_spawn.has_value());
    EXPECT_FALSE(funnel.reopen_with_spot);
    EXPECT_FALSE(death.had_real_spawn);
    EXPECT_FALSE(death.awaiting_respawn);
    EXPECT_FALSE(death.after_death);
    EXPECT_FALSE(death.death_answer_pending);
    EXPECT_FALSE(death.respawn_refused);
    EXPECT_FALSE(death.vanish_wait_until_ns.has_value());
    EXPECT_FALSE(death.killcam_grace_until_ns.has_value());
    EXPECT_FALSE(death.death_cam.has_value());
}

TEST_F(FunnelTest, ModeChangeCtfToTdmKeepsTeamTwo) {
    m_funnel.join_funnel.team = 2;
    m_funnel.join_funnel.loadout_confirmed = true;
    m_screen.app_mode = AppMode::k_playing;
    setSpotAndDeath(m_funnel, m_death, m_in.now_ns);
    auto view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    expectSpotAndDeathCleared(m_funnel, m_death);
}

TEST_F(FunnelTest, ModeChangeTdmToFfaDropsTheTeam) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setSpotAndDeath(m_funnel, m_death, m_in.now_ns);
    auto view = freshView();
    view->team_count = 0;
    view->match.mode = ModeKind::k_ffa;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    expectSpotAndDeathCleared(m_funnel, m_death);
}

TEST_F(FunnelTest, ModeChangeWhileWatchingDropsTheTeamAndTheWatch) {
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.watching = true;
    m_screen.app_mode = AppMode::k_playing;
    setSpotAndDeath(m_funnel, m_death, m_in.now_ns);
    auto view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.watching);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    expectSpotAndDeathCleared(m_funnel, m_death);
}

// --- restartFunnelForMapChange ---

TEST_F(FunnelTest, MapChangeFromPlayRestartsAtTheTeamStepWithNoSpot) {
    walkToSpawnStep();
    m_funnel.join_funnel.has_body = true;
    m_screen.app_mode = AppMode::k_playing;
    setSpotAndDeath(m_funnel, m_death, m_in.now_ns);
    m_death.death_cam.reset();
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
    expectSpotAndDeathCleared(m_funnel, m_death);
}

TEST_F(FunnelTest, MapChangeDuringTheDeathCamRestartsAtTheTeamStepWithNoSpot) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setSpotAndDeath(m_funnel, m_death, m_in.now_ns);
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
    expectSpotAndDeathCleared(m_funnel, m_death);
}

TEST_F(FunnelTest, MapChangeOnTheSpawnScreenForgetsTheRememberedSpot) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    m_funnel.reopen_with_spot = true;
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
    expectSpotAndDeathCleared(m_funnel, m_death);
}

TEST_F(FunnelTest, AfterAMapChangeTheRespawnKeyPublishesNoSpawn) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setSpotAndDeath(m_funnel, m_death, m_in.now_ns);
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(FunnelTest, MapChangeDropsThePickedRole) {
    walkToSpawnStep();
    m_funnel.join_funnel.roles = true;
    m_funnel.join_funnel.role = PlayerRole::k_defense;
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_FALSE(m_funnel.join_funnel.role.has_value());
}

TEST_F(FunnelTest, ModeChangeToDuelDropsTheTeam) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    auto view = freshView();
    view->match.mode = ModeKind::k_duel;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// A mode change to tdm alone would keep team 1; a map change with it, in either order, drops it.
TEST_F(FunnelTest, ModeAndMapChangeInOneFrameEndWithoutATeam) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    auto view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    followSessionMap(m_funnel, m_screen, *view);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
}

TEST_F(FunnelTest, ModeChangeThenMapChangeNextFrameEndWithoutATeam) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    auto view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
}

TEST_F(FunnelTest, MapChangeThenModeChangeNextFrameEndWithoutATeam) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    auto view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->local.mode_changes = m_funnel.seen_mode_changes;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_team);
}

TEST_F(FunnelTest, TutorialModeChangeShowsTheSpawnScreenForThatFrame) {
    m_session.tutorial_active = true;
    auto view = freshView();
    view->local.server_team = 2;
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(FunnelTest, TutorialReassertsTeamAndLoadoutAfterAMapChange) {
    m_session.tutorial_active = true;
    auto view = freshView();
    view->local.server_team = 2;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    ASSERT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    ASSERT_FALSE(m_funnel.join_funnel.team.has_value());
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_TRUE(ui::canRequestSpawn(m_funnel.join_funnel));
}

TEST_F(FunnelTest, TeamCountWithoutThePickedTeamReturnsToTheTeamStep) {
    m_funnel.join_funnel.team = 2;
    m_funnel.join_funnel.loadout_confirmed = true;
    auto view = freshView();
    view->team_count = 0;
    view->local.mode_changes = m_funnel.seen_mode_changes;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
}

TEST_F(FunnelTest, TutorialFramePutsTheScreenInPlay) {
    m_session.tutorial_active = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *m_in.view, m_session);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, TutorialFrameKeepsASpawnScreenTheMapKeyOpened) {
    m_session.tutorial_active = true;
    m_screen.spawn_screen_by_map_key = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *m_in.view, m_session);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    m_screen.spawn_screen_by_map_key = false;
    beginFunnelFrame(m_funnel, m_screen, m_death, *m_in.view, m_session);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, TutorialFrameAdoptsThePlayableServerTeamAndSkipsTheLoadoutStep) {
    m_session.tutorial_active = true;
    m_funnel.join_funnel.watching = true;
    auto view = freshView();
    view->local.server_team = 2;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_FALSE(m_funnel.join_funnel.watching);
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_TRUE(ui::canRequestSpawn(m_funnel.join_funnel));
}

TEST_F(FunnelTest, TutorialFrameWithAnUnplayableServerTeamLeavesTheFunnelAlone) {
    m_session.tutorial_active = true;
    auto view = freshView();
    view->local.server_team = 0;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_FALSE(m_requests.team.has_value());
}

TEST_F(FunnelTest, TutorialFrameAdoptsEveryPlayableTeamUpToTheTeamCount) {
    m_session.tutorial_active = true;
    for (std::uint8_t server_team : {std::uint8_t{1}, std::uint8_t{2}}) {
        m_funnel.join_funnel.team.reset();
        m_funnel.join_funnel.loadout_confirmed = false;
        auto view = freshView();
        view->local.server_team = server_team;
        beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
        EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{server_team});
        EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    }
    EXPECT_FALSE(m_requests.team.has_value());
}

TEST_F(FunnelTest, TutorialFrameIgnoresAServerTeamBeyondTheTeamCount) {
    m_session.tutorial_active = true;
    auto view = freshView();
    view->local.server_team = static_cast<std::uint8_t>(view->team_count + 1);
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
}

TEST_F(FunnelTest, TutorialFrameReadoptsTheServerTeamEveryFrame) {
    m_session.tutorial_active = true;
    auto view = freshView();
    view->local.server_team = 2;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    m_funnel.join_funnel.team = std::uint8_t{1};
    m_funnel.join_funnel.loadout_confirmed = false;
    m_funnel.join_funnel.watching = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_FALSE(m_funnel.join_funnel.watching);
    EXPECT_FALSE(m_requests.team.has_value());
}

TEST_F(FunnelTest, NonTutorialFrameNeverAdoptsTheServerTeam) {
    for (std::uint8_t server_team : {std::uint8_t{0}, std::uint8_t{2}}) {
        auto view = freshView();
        view->local.server_team = server_team;
        beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
        EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
        EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
        EXPECT_FALSE(m_requests.team.has_value());
    }
}

TEST_F(FunnelTest, TutorialPickWhileDeadIssuesOneReserveOnlyRequestAtThePoint) {
    m_session.tutorial_active = true;
    m_screen.spawn_screen_by_map_key = true;
    auto view = freshView();
    view->local.server_team = 2;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    ASSERT_FALSE(m_funnel.join_funnel.has_body);
    command(MapPress{100.0F, 100.0F, k_in_two});
    command(MapRelease{100.0F, 100.0F, k_in_two});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    ASSERT_TRUE(m_funnel.remembered_spawn.has_value());
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.x, k_in_two.x);
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.y, k_in_two.y);
}

TEST_F(FunnelTest, TutorialPickWhileAliveIssuesOneReserveOnlyRequestAtThePoint) {
    m_session.tutorial_active = true;
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    m_in.view = [&] {
        auto view = std::make_shared<SessionView>(*m_in.view);
        view->local.server_team = 2;
        return view;
    }();
    beginFunnelFrame(m_funnel, m_screen, m_death, *m_in.view, m_session);
    command(MapKey{});
    ASSERT_TRUE(m_funnel.map_edit_mode);
    command(MapPress{100.0F, 100.0F, k_in_two});
    command(MapRelease{100.0F, 100.0F, k_in_two});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    ASSERT_TRUE(m_funnel.remembered_spawn.has_value());
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.x, k_in_two.x);
}

// In a tutorial session a pick only reserves: the director, not a RespawnRequest, moves the body.
TEST_F(FunnelTest, TutorialPublishIsReserveOnlyAndPublishesNoSpawn) {
    m_session.tutorial_active = true;
    walkToSpawnStep();
    ASSERT_FALSE(m_funnel.map_edit_mode);
    bool const published =
        publishRespawn(m_funnel, m_screen, m_in, m_context, false, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, AfterPick::k_close);
    EXPECT_FALSE(published);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(takeFunnelAppEffects(m_funnel).published_spawn.has_value());
}

TEST_F(FunnelTest, TutorialMapEditPublishIsReserveOnlyAndEndsMapEdit) {
    m_session.tutorial_active = true;
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    command(MapKey{});
    bool const published =
        publishRespawn(m_funnel, m_screen, m_in, m_context, true, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, AfterPick::k_close);
    EXPECT_FALSE(published);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_FALSE(takeFunnelAppEffects(m_funnel).published_spawn.has_value());
}

TEST_F(FunnelTest, NetworkedPublishCarriesTheSessionsActiveSliceAndPublishesTheSpawn) {
    m_session.net_mode = ShellNetMode::k_joined_client;
    m_funnel.client_reservation_distance_m = m_config.spawn_reservation_distance_m;
    m_context.active_slice = Slice{Vec3d{10.0, 20.0, 30.0}, Vec3d{0.0, 0.0, 1.0}};
    walkToSpawnStep();
    Vec3d const direction{1.0, 0.0, 0.0};
    bool const published = publishRespawn(m_funnel, m_screen, m_in, m_context, false, k_in_one,
                                          direction, m_ids, m_requests, AfterPick::k_close);
    EXPECT_TRUE(published);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only);
    EXPECT_DOUBLE_EQ(m_requests.respawn->slice.origin.x, m_context.active_slice.origin.x);
    EXPECT_DOUBLE_EQ(m_requests.respawn->slice.origin.y, m_context.active_slice.origin.y);
    EXPECT_DOUBLE_EQ(m_requests.respawn->slice.origin.z, m_context.active_slice.origin.z);
    expectDirection(m_requests.respawn->slice.direction, m_context.active_slice.direction);
    std::optional<Slice> const published_spawn = takeFunnelAppEffects(m_funnel).published_spawn;
    ASSERT_TRUE(published_spawn.has_value());
    EXPECT_DOUBLE_EQ(published_spawn->origin.x, k_in_one.x);
    expectDirection(published_spawn->direction, direction);
}

// --- session values ---

TEST_F(FunnelTest, JoinedClientUsesTheServersAnnouncedRespawnDelayAndReservation) {
    m_session.net_mode = ShellNetMode::k_joined_client;
    auto view = freshView();
    view->session.respawn_delay_s = m_config.respawn_delay_s + 4.0;
    view->session.spawn_reservation_distance_m = m_config.spawn_reservation_distance_m + 2.0;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_DOUBLE_EQ(sessionRespawnDelayS(m_funnel, m_session), view->session.respawn_delay_s);
    EXPECT_DOUBLE_EQ(sessionReservationDistanceMm(m_funnel, m_session, m_config),
                     view->session.spawn_reservation_distance_m * 1000.0);
}

TEST_F(FunnelTest, LocalPlayUsesTheConfigsRespawnDelayAndReservation) {
    auto view = freshView();
    view->session.respawn_delay_s = m_config.respawn_delay_s + 4.0;
    view->session.spawn_reservation_distance_m = m_config.spawn_reservation_distance_m + 2.0;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_DOUBLE_EQ(sessionRespawnDelayS(m_funnel, m_session), m_config.respawn_delay_s);
    EXPECT_DOUBLE_EQ(sessionReservationDistanceMm(m_funnel, m_session, m_config),
                     m_config.spawn_reservation_distance_m * 1000.0);
}

// respawn_delay_s is restart-to-apply: a settings edit after launch leaves local play's delay at
// the launch value the session thread was started with.
TEST_F(FunnelTest, LocalPlayKeepsTheLaunchRespawnDelayAfterAConfigEdit) {
    double const launch_delay_s = m_config.respawn_delay_s;
    m_config.respawn_delay_s = launch_delay_s + 4.0;
    beginFunnelFrame(m_funnel, m_screen, m_death, *freshView(), m_session);
    EXPECT_DOUBLE_EQ(sessionRespawnDelayS(m_funnel, m_session), launch_delay_s);
}

TEST_F(FunnelTest, PickingTeamIsThePickElseTheServerTeam) {
    m_funnel.server_team = 2;
    EXPECT_EQ(pickingTeam(m_funnel), 2);
    m_funnel.join_funnel.team = 1;
    EXPECT_EQ(pickingTeam(m_funnel), 1);
}

// --- the spawn pick ---

TEST_F(FunnelTest, PressInsideTheOwnZoneStartsALivePickWithoutARequest) {
    walkToSpawnStep();
    command(MapPress{100.0F, 200.0F, k_in_one});
    EXPECT_TRUE(m_funnel.have_live_pick);
    EXPECT_DOUBLE_EQ(m_funnel.pending_spawn_point.x, k_in_one.x);
    EXPECT_DOUBLE_EQ(m_funnel.pending_spawn_point.y, k_in_one.y);
    EXPECT_FLOAT_EQ(m_funnel.drag_anchor_px_x, 100.0F);
    EXPECT_FLOAT_EQ(m_funnel.drag_anchor_px_y, 200.0F);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
    EXPECT_FALSE(m_requests.respawn.has_value());
}

TEST_F(FunnelTest, PressInTheOtherTeamsZoneIsRefused) {
    walkToSpawnStep();
    command(MapPress{100.0F, 200.0F, k_in_two});
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_zone);
    EXPECT_FALSE(m_requests.respawn.has_value());
}

TEST_F(FunnelTest, PressOutsideTheMapIsRefusedAsOutOfBounds) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, Vec3d{-1.0e6, 0.0, 0.0}});
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_bounds);
}

TEST_F(FunnelTest, PressOverNothingChangesNothing) {
    walkToSpawnStep();
    command(MapPress{100.0F, 200.0F, std::nullopt});
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
}

TEST_F(FunnelTest, PressNextToATeammatesMarkerIsRefusedAsReserved) {
    walkToSpawnStep();
    m_markers.push_back(SpawnMarkerTag{42, 1, k_in_one, Vec3d{1.0, 0.0, 0.0}});
    setNoBody();
    command(MapPress{0.0F, 0.0F, Vec3d{k_in_one.x + 500.0, k_in_one.y, 0.0}});
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_reserved_nearby);
}

TEST_F(FunnelTest, OwnMarkerNeverRefusesTheOwnPick) {
    walkToSpawnStep();
    m_markers.push_back(SpawnMarkerTag{42, 1, k_in_one, Vec3d{1.0, 0.0, 0.0}});
    freshView()->local.agent_id = 42;
    command(MapPress{0.0F, 0.0F, Vec3d{k_in_one.x + 500.0, k_in_one.y, 0.0}});
    EXPECT_TRUE(m_funnel.have_live_pick);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
}

// The listen host's and local play's ego id: "0 is a real id" (LocalPlayerView::agent_id).
constexpr std::uint64_t k_host_id = 0;
// net/messages.hpp's k_unspawned_agent_id, the id an unspawned joiner's reservation carries;
// shell may not depend on net, so the sentinel is restated here.
constexpr std::uint64_t k_unspawned_id = 0xFFFFFFFFFFFFFFFFULL;

// acceptSpawnPick skips exactly the marker whose agent_id equals the view's local.agent_id, and
// none while that is empty. The point lies 1 m from a team-1 marker, inside the 3 m reservation.
class SpawnPickSkipTest : public FunnelTest {
   protected:
    bool pickNextTo(std::uint64_t marker_id, std::optional<std::uint64_t> local_id) {
        walkToSpawnStep();
        m_markers.push_back(SpawnMarkerTag{marker_id, 1, k_in_one, Vec3d{1.0, 0.0, 0.0}});
        freshView()->local.agent_id = local_id;
        return acceptSpawnPick(m_funnel, m_in, m_context,
                               Vec3d{k_in_one.x + 1000.0, k_in_one.y, 0.0});
    }
};

TEST_F(SpawnPickSkipTest, WithoutAnAgentIdTheHostsMarkerRefuses) {
    EXPECT_FALSE(pickNextTo(k_host_id, std::nullopt));
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_reserved_nearby);
}

TEST_F(SpawnPickSkipTest, WithoutAnAgentIdAnUnspawnedJoinersMarkerRefuses) {
    EXPECT_FALSE(pickNextTo(k_unspawned_id, std::nullopt));
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_reserved_nearby);
}

TEST_F(SpawnPickSkipTest, TheOwnRealIdsMarkerIsSkipped) {
    EXPECT_TRUE(pickNextTo(5, 5));
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
}

TEST_F(SpawnPickSkipTest, TheListenHostsOwnMarkerUnderIdZeroIsSkipped) {
    EXPECT_TRUE(pickNextTo(k_host_id, k_host_id));
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
}

TEST_F(SpawnPickSkipTest, AnotherAgentsMarkerRefusesAPlayerWithAnId) {
    EXPECT_FALSE(pickNextTo(k_host_id, 5));
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_reserved_nearby);
}

TEST_F(FunnelTest, AcceptedPickClearsAnEarlierRefusal) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    ASSERT_NE(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
    EXPECT_TRUE(acceptSpawnPick(m_funnel, m_in, m_context, k_in_one));
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
}

TEST_F(FunnelTest, NetworkedSessionWithoutFreeHeadingFlattensThePickOntoTheSlice) {
    m_session.net_mode = ShellNetMode::k_joined_client;
    m_funnel.client_reservation_distance_m = m_config.spawn_reservation_distance_m;
    m_context.free_heading = false;
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_one});
    ASSERT_TRUE(m_funnel.have_live_pick);
    EXPECT_DOUBLE_EQ(m_funnel.pending_spawn_point.y, 0.0);
    EXPECT_DOUBLE_EQ(m_funnel.pending_spawn_point.x, k_in_one.x);
}

TEST_F(FunnelTest, PressDragReleaseConfirmsFacingTheDrag) {
    walkToSpawnStep();
    command(MapPress{100.0F, 100.0F, k_in_one});
    Vec3d const release{k_in_one.x, k_in_one.y + 1000.0, 0.0};
    command(MapRelease{100.0F, 100.0F + ui::k_spawn_drag_threshold_px, release});
    EXPECT_FALSE(m_funnel.have_live_pick);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only);
    expectDirection(m_requests.respawn->direction, Vec3d{0.0, 1.0, 0.0});
    EXPECT_EQ(respawnsIssued(), 1U);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(m_death.awaiting_respawn);
    ASSERT_TRUE(m_funnel.remembered_spawn.has_value());
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.x, k_in_one.x);
    expectDirection(m_funnel.remembered_spawn->direction, Vec3d{0.0, 1.0, 0.0});
}

TEST_F(FunnelTest, DragDistanceIsTheEuclideanPixelDistanceFromThePressAnchor) {
    walkToSpawnStep();
    float const axis_px = 0.75F * ui::k_spawn_drag_threshold_px;
    ASSERT_GE(std::sqrt(2.0F) * axis_px, ui::k_spawn_drag_threshold_px);
    command(MapPress{100.0F, 200.0F, k_in_one});
    Vec3d const release{k_in_one.x, k_in_one.y + 1000.0, 0.0};
    command(MapRelease{100.0F + axis_px, 200.0F + axis_px, release});
    ASSERT_TRUE(m_requests.respawn.has_value());
    expectDirection(m_requests.respawn->direction, Vec3d{0.0, 1.0, 0.0});
}

TEST_F(FunnelTest, ReleaseBelowTheThresholdFromTheAnchorIsAPlainClick) {
    walkToSpawnStep();
    float const short_px = 0.5F * ui::k_spawn_drag_threshold_px;
    command(MapPress{100.0F, 200.0F, k_in_one});
    Vec3d const release{k_in_one.x, k_in_one.y + 1000.0, 0.0};
    command(MapRelease{100.0F + short_px, 200.0F, release});
    ASSERT_TRUE(m_requests.respawn.has_value());
    expectDirection(m_requests.respawn->direction, ui::directionTowardMapCentre(k_in_one));
}

TEST_F(FunnelTest, PlainClickConfirmsFacingTheMapCentre) {
    walkToSpawnStep();
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    expectDirection(m_requests.respawn->direction, ui::directionTowardMapCentre(k_in_one));
}

TEST_F(FunnelTest, ConfirmBeforeTheLoadoutStepPublishesNothing) {
    m_funnel.join_funnel.team = 1;  // loadout not confirmed
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
}

TEST_F(FunnelTest, LocalPlaySpawnIsPublishedForTheAppOnce) {
    walkToSpawnStep();
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_DOUBLE_EQ(m_requests.respawn->slice.origin.x, k_in_one.x);
    FunnelAppEffects const first = takeFunnelAppEffects(m_funnel);
    ASSERT_TRUE(first.published_spawn.has_value());
    EXPECT_DOUBLE_EQ(first.published_spawn->origin.x, k_in_one.x);
    EXPECT_FALSE(takeFunnelAppEffects(m_funnel).published_spawn.has_value());
}

TEST_F(FunnelTest, RespawnAfterARealSpawnHoldsUntilRelease) {
    walkToSpawnStep();
    m_context.respawn_hold = k_second_ns * ns;
    bool const published =
        publishRespawn(m_funnel, m_screen, m_in, m_context, true, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, AfterPick::k_close);
    EXPECT_TRUE(published);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->hold_until_release);
}

TEST_F(FunnelTest, FirstSpawnDoesNotHoldUntilRelease) {
    walkToSpawnStep();
    m_context.respawn_hold = k_second_ns * ns;
    (void)publishRespawn(m_funnel, m_screen, m_in, m_context, false, k_in_one, Vec3d{1.0, 0.0, 0.0},
                         m_ids, m_requests, AfterPick::k_close);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->hold_until_release);
}

TEST_F(FunnelTest, PublishedBodyStandsAtThePickWithTheLoadoutAndTheContextsHold) {
    walkToSpawnStep();
    m_context.respawn_hold = 3 * k_second_ns * ns;
    ASSERT_TRUE(publishRespawn(m_funnel, m_screen, m_in, m_context, true, k_in_one,
                               Vec3d{1.0, 0.0, 0.0}, m_ids, m_requests, AfterPick::k_close));
    ASSERT_TRUE(m_requests.respawn.has_value());
    PlayerState const& body = m_requests.respawn->initial_state;
    EXPECT_EQ(toMillimeters(body.live.body.position.x), static_cast<std::int64_t>(k_in_one.x));
    EXPECT_EQ(toMillimeters(body.live.body.position.y), static_cast<std::int64_t>(k_in_one.y));
    EXPECT_EQ(body.spawn.suit_type, m_funnel.pending_loadout.suit);
    EXPECT_EQ(body.live.vitals.spawn_hold_remaining_ns, m_context.respawn_hold);
}

TEST_F(FunnelTest, EndOfFrameInPlaySpendsARefusalButNotOnTheSpawnScreen) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    endFunnelFrame(m_funnel, m_screen);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_zone);
    m_screen.app_mode = AppMode::k_playing;
    endFunnelFrame(m_funnel, m_screen);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
}

// --- the spawn veil ---

TEST_F(FunnelTest, PressOutsideEveryZoneStartsTheVeilAtTheFrameTime) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    ASSERT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(m_funnel.spawn_veil_at_ns, std::optional<std::int64_t>{m_in.now_ns});
}

TEST_F(FunnelTest, PressRefusedOutOfBoundsLeavesTheVeilUnset) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, Vec3d{-1.0e6, 0.0, 0.0}});
    ASSERT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_bounds);
    EXPECT_FALSE(m_funnel.spawn_veil_at_ns.has_value());
}

TEST_F(FunnelTest, PressRefusedAsReservedLeavesTheVeilUnset) {
    walkToSpawnStep();
    m_markers.push_back(SpawnMarkerTag{42, 1, k_in_one, Vec3d{1.0, 0.0, 0.0}});
    setNoBody();
    command(MapPress{0.0F, 0.0F, Vec3d{k_in_one.x + 500.0, k_in_one.y, 0.0}});
    ASSERT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_reserved_nearby);
    EXPECT_FALSE(m_funnel.spawn_veil_at_ns.has_value());
}

TEST_F(FunnelTest, PressOverNothingLeavesARunningVeilAlone) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    std::int64_t const refused_at = m_in.now_ns;
    m_in.now_ns += k_second_ns;
    command(MapPress{0.0F, 0.0F, std::nullopt});
    EXPECT_EQ(m_funnel.spawn_veil_at_ns, std::optional<std::int64_t>{refused_at});
}

TEST_F(FunnelTest, RepeatedOutsidePressRestartsTheVeil) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    m_in.now_ns += k_second_ns;
    command(MapPress{0.0F, 0.0F, k_in_two});
    EXPECT_EQ(m_funnel.spawn_veil_at_ns, std::optional<std::int64_t>{m_in.now_ns});
}

TEST_F(FunnelTest, AcceptedPressClearsTheVeil) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    ASSERT_TRUE(m_funnel.spawn_veil_at_ns.has_value());
    command(MapPress{0.0F, 0.0F, k_in_one});
    ASSERT_TRUE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_funnel.spawn_veil_at_ns.has_value());
}

TEST_F(FunnelTest, LeavingTheSpawnPicksClearsTheVeil) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    ASSERT_TRUE(m_funnel.spawn_veil_at_ns.has_value());
    leaveSpawnPicks(m_funnel);
    EXPECT_FALSE(m_funnel.spawn_veil_at_ns.has_value());
}

TEST_F(FunnelTest, EndOfFrameInPlayClearsTheVeilButNotOnTheSpawnScreen) {
    walkToSpawnStep();
    command(MapPress{0.0F, 0.0F, k_in_two});
    endFunnelFrame(m_funnel, m_screen);
    EXPECT_TRUE(m_funnel.spawn_veil_at_ns.has_value());
    m_screen.app_mode = AppMode::k_playing;
    endFunnelFrame(m_funnel, m_screen);
    EXPECT_FALSE(m_funnel.spawn_veil_at_ns.has_value());
}

TEST_F(FunnelTest, MapPanStartAndEnd) {
    command(MapPanStart{});
    EXPECT_TRUE(m_funnel.map_pan_active);
    command(MapPanEnd{});
    EXPECT_FALSE(m_funnel.map_pan_active);
}

// --- RespawnKey ---

TEST_F(FunnelTest, RespawnKeyWithALiveBodyInPlayAsksToDie) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    command(RespawnKey{});
    EXPECT_TRUE(m_requests.suicide.has_value());
    EXPECT_FALSE(m_requests.respawn.has_value());
}

TEST_F(FunnelTest, RespawnKeyWithoutABodyRespawnsAtTheRememberedSpot) {
    walkToSpawnStep();
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.suicide.has_value());
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_DOUBLE_EQ(m_requests.respawn->slice.origin.x, k_in_one.x);
}

TEST_F(FunnelTest, RespawnKeyWithoutABodyOrSpotDoesNothing) {
    walkToSpawnStep();
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.suicide.has_value());
    EXPECT_FALSE(m_requests.respawn.has_value());
}

TEST_F(FunnelTest, RespawnKeyWaitsForThePendingAutoTeam) {
    walkToSpawnStep();
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    m_funnel.team_panel_open = true;
    command(AutoTeam{});
    ASSERT_TRUE(m_funnel.join_funnel.auto_pending);
    m_requests = {};
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.suicide.has_value());
}

TEST_F(FunnelTest, RespawnKeyOnTheSpawnScreenReleasesAReadyHeldBody) {
    walkToSpawnStep();
    setHeldBody(true);
    m_funnel.have_live_pick = true;
    command(RespawnKey{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_requests.suicide.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.have_live_pick);
}

TEST_F(FunnelTest, RespawnKeyOnTheSpawnScreenLatchesForAHeldBodyNotReady) {
    walkToSpawnStep();
    setHeldBody(false);
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_TRUE(m_death.spawn_release_latched);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, RespawnKeyOnTheSpawnScreenDuringAFirstSpawnCountdownKeepsTheCountdown) {
    walkToSpawnStep();
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    setLiveBody();
    auto view = std::make_shared<SessionView>(*m_in.view);
    view->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    m_in.view = view;
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.respawn.has_value()) << "the countdown is not restarted";
    EXPECT_FALSE(m_requests.suicide.has_value());
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, RespawnKeyInPlayWithAHeldBodyDoesNothing) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setHeldBody(true);
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_requests.suicide.has_value());
    EXPECT_FALSE(m_death.spawn_release_latched);
}

TEST_F(FunnelTest, RespawnKeyInPlayWithADeathAnswerPendingLatches) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    m_death.death_answer_pending = true;
    command(RespawnKey{});
    EXPECT_FALSE(m_requests.suicide.has_value());
    EXPECT_TRUE(m_death.spawn_release_latched);
}

// --- MapKey and the map-edit re-pick ---

TEST_F(FunnelTest, MapKeyWithALiveBodyOpensTheSpawnScreenKeepingTheBody) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    m_funnel.spawn_exit_refused_at_ns = 0;
    command(MapKey{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_screen.spawn_screen_by_map_key);
    EXPECT_TRUE(m_funnel.map_edit_mode);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
    EXPECT_FALSE(m_funnel.spawn_exit_refused_at_ns.has_value());
    EXPECT_FALSE(m_requests.suicide.has_value());
}

TEST_F(FunnelTest, MapKeyWithoutABodyIsAPlainReopen) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    command(MapKey{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_funnel.map_edit_mode);
}

TEST_F(FunnelTest, MapAgainWhileAliveReservesWithoutARespawn) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(MapKey{});
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_map});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(takeFunnelAppEffects(m_funnel).published_spawn.has_value());
}

TEST_F(FunnelTest, MapEditPickReservesWithoutARespawn) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    command(MapKey{});
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_FALSE(m_death.awaiting_respawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    ASSERT_TRUE(m_funnel.remembered_spawn.has_value());
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.x, k_in_one.x);
}

// A body in its spawn countdown that is not held for release (a first spawn). Its body exists,
// so had_real_spawn is already set; the re-pick is still a first spawn's request.
TEST_F(FunnelTest, MapKeyDuringTheSpawnCountdownKeepsTheBodyAndARepickReplacesIt) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    m_context.respawn_hold = k_second_ns * ns;
    m_death.had_real_spawn = true;
    setLiveBody();
    auto view = std::make_shared<SessionView>(*m_in.view);
    view->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    m_in.view = view;
    command(MapKey{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_requests.respawn.has_value()) << "M alone never drops the body";
    EXPECT_FALSE(m_requests.suicide.has_value());
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only) << "the re-pick restarts the countdown";
    EXPECT_FALSE(m_requests.respawn->hold_until_release)
        << "a first spawn's re-pick releases by itself, like the first spawn";
}

// A re-pick of a body held for SPAWN NOW is a new request of that kind: it waits for release too.
TEST_F(FunnelTest, ARepickOfAHeldBodyStillWaitsForRelease) {
    walkToSpawnStep();
    m_context.respawn_hold = k_second_ns * ns;
    m_death.had_real_spawn = true;
    setHeldBody(false);
    command(MapKey{});
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only);
    EXPECT_TRUE(m_requests.respawn->hold_until_release);
}

// --- the spawn-screen exit ---

TEST_F(FunnelTest, EscapeWithoutASpotNagsAndStays) {
    walkToSpawnStep();
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    EXPECT_EQ(m_funnel.spawn_exit_refused_at_ns, std::optional<std::int64_t>{m_in.now_ns});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_requests.respawn.has_value());
}

TEST_F(FunnelTest, EscapeBeforeTheFunnelIsWalkedNags) {
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    EXPECT_TRUE(m_funnel.spawn_exit_refused_at_ns.has_value());
    EXPECT_FALSE(m_requests.respawn.has_value());
}

TEST_F(FunnelTest, EscapeWhileWatchingReturnsToPlay) {
    m_funnel.join_funnel.watching = true;
    m_funnel.spawn_exit_refused_at_ns = 0;
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.spawn_exit_refused_at_ns.has_value());
}

TEST_F(FunnelTest, EscapeDeadWithASpotConfirmsIt) {
    walkToSpawnStep();
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, EscapeWhileAliveReturnsWithoutConfirming) {
    walkToSpawnStep();
    m_screen.app_mode = AppMode::k_playing;
    setLiveBody();
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(MapKey{});
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, EscapeWithABodyWaitingReturnsWithoutConfirming) {
    walkToSpawnStep();
    setHeldBody(false);
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

// --- loadout choice and the notice ---

TEST_F(FunnelTest, SavedLoadoutPickConfirmsTheStepAndShowsTheNoticeAtTheFrameTime) {
    m_funnel.join_funnel.team = 1;
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    chooseSavedLoadout(m_funnel, m_screen, m_death, *m_in.view, 3, heavy, "Tank", m_in.now_ns, true,
                       false);
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{3});
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    ASSERT_TRUE(m_funnel.loadout_notice.has_value());
    EXPECT_EQ(m_funnel.loadout_notice->text, app::loadoutSelectedText("Tank"));
    EXPECT_EQ(m_funnel.loadout_notice->shown_at_ns, m_in.now_ns);
    EXPECT_FALSE(m_funnel.loadout_notice->refused);
    EXPECT_TRUE(m_funnel.loadout_notice->reason.empty());
}

TEST_F(FunnelTest, SavedLoadoutPickBeforeATeamShowsNoNotice) {
    chooseSavedLoadout(m_funnel, m_screen, m_death, *m_in.view, 2,
                       defaultLoadout(suit::SuitType::k_medium), "Mid", m_in.now_ns, true, false);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
}

TEST_F(FunnelTest, SavedLoadoutPickWhileWatchingShowsNoNotice) {
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.watching = true;
    chooseSavedLoadout(m_funnel, m_screen, m_death, *m_in.view, 2,
                       defaultLoadout(suit::SuitType::k_medium), "Mid", m_in.now_ns, true, false);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
}

TEST_F(FunnelTest, LoadoutWithoutARowClearsTheRowIndex) {
    m_funnel.join_funnel.team = 1;
    m_funnel.pending_loadout_index = 4;
    EXPECT_TRUE(chooseLoadout(m_funnel, m_death, *m_in.view, std::nullopt,
                              defaultLoadout(suit::SuitType::k_medium)));
    EXPECT_FALSE(m_funnel.pending_loadout_index.has_value());
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_medium);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
}

TEST_F(FunnelTest, EachAcceptedLoadoutPickAddsOneToThePickCount) {
    m_funnel.join_funnel.team = 1;
    std::uint32_t const before = m_funnel.loadout_picks;
    ASSERT_TRUE(
        chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_heavy)));
    EXPECT_EQ(m_funnel.loadout_picks, before + 1);
    ASSERT_TRUE(chooseLoadout(m_funnel, m_death, *m_in.view, std::nullopt,
                              defaultLoadout(suit::SuitType::k_heavy)));
    EXPECT_EQ(m_funnel.loadout_picks, before + 2) << "the same loadout again still counts";
    chooseSavedLoadout(m_funnel, m_screen, m_death, *m_in.view, 2,
                       defaultLoadout(suit::SuitType::k_medium), "Mid", m_in.now_ns, true, false);
    EXPECT_EQ(m_funnel.loadout_picks, before + 3);
}

TEST_F(FunnelTest, LoadoutPickWhileHeldAsksForAHeldRepick) {
    walkToSpawnStep();
    setHeldBody(false);
    (void)chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_heavy));
    EXPECT_TRUE(m_death.loadout_repick_pending);
}

TEST_F(FunnelTest, LoadoutPickWithoutAHeldBodyAsksForNoRepick) {
    walkToSpawnStep();
    (void)chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_heavy));
    EXPECT_FALSE(m_death.loadout_repick_pending);
}

TEST_F(FunnelTest, LoadoutPickInATimedHoldAsksForARepick) {
    walkToSpawnStep();
    auto view = freshView();
    view->local.has_body = true;
    view->local.state.live.vitals.armor = 500;
    view->local.state.live.vitals.spawn_hold_remaining_ns = 1 * ns;
    view->local.state.spawn.hold_until_release = false;
    EXPECT_TRUE(
        chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)));
    EXPECT_TRUE(m_death.loadout_repick_pending);
}

TEST_F(FunnelTest, LoadoutPickWithNoBodyAndARespawnAwaitedAsksForARepick) {
    walkToSpawnStep();
    m_death.awaiting_respawn = true;
    EXPECT_TRUE(
        chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_light)));
    EXPECT_TRUE(m_death.loadout_repick_pending);
}

TEST_F(FunnelTest, LoadoutPickWithNoBodyAndADeathAnswerPendingAsksForARepick) {
    walkToSpawnStep();
    m_death.death_answer_pending = true;
    EXPECT_TRUE(
        chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_light)));
    EXPECT_TRUE(m_death.loadout_repick_pending);
    EXPECT_FALSE(m_death.loadout_reservation_pending);
}

TEST_F(FunnelTest, LoadoutPickWithALiveReleasedBodyAndNothingAwaitedAsksForNoRepick) {
    walkToSpawnStep();
    setLiveBody();
    EXPECT_TRUE(
        chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_medium)));
    EXPECT_FALSE(m_death.loadout_repick_pending);
}

// Heavy closed for team 1.
std::shared_ptr<SessionView> heavyClosed(std::shared_ptr<SessionView> view) {
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    view->match.team_population[1] = 1;
    view->match.local_team = 1;
    return view;
}

TEST_F(FunnelTest, RefusedLoadoutPickWhileHeldLeavesTheRepickFlagAsItWas) {
    m_funnel.join_funnel.team = 1;
    for (bool const before : {false, true}) {
        setHeldBody(false);
        auto view = heavyClosed(std::make_shared<SessionView>(*m_in.view));
        m_death.loadout_repick_pending = before;
        EXPECT_FALSE(
            chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)));
        EXPECT_EQ(m_death.loadout_repick_pending, before);
    }
}

TEST_F(FunnelTest, RefusedLoadoutPickWithARespawnAwaitedLeavesTheRepickFlagAsItWas) {
    m_funnel.join_funnel.team = 1;
    m_death.awaiting_respawn = true;
    auto view = heavyClosed(freshView());
    EXPECT_FALSE(
        chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)));
    EXPECT_FALSE(m_death.loadout_repick_pending);
}

// --- the loadout pick's pending flags over the local body ---

enum class PickBody : std::uint8_t { k_alive, k_held, k_awaited, k_none, k_armor_zero };

class LoadoutPickFlagsTest : public FunnelTest, public ::testing::WithParamInterface<PickBody> {
   protected:
    void setBody(PickBody body) {
        m_death.awaiting_respawn = false;
        switch (body) {
            case PickBody::k_alive:
                setLiveBody();
                break;
            case PickBody::k_held:
                setHeldBody(false);
                break;
            case PickBody::k_awaited:
                setNoBody();
                m_death.awaiting_respawn = true;
                break;
            case PickBody::k_none:
                setNoBody();
                break;
            case PickBody::k_armor_zero: {
                auto view = freshView();
                view->local.has_body = true;
                view->local.state.live.vitals.armor = 0;
                break;
            }
        }
    }
};

TEST_P(LoadoutPickFlagsTest, ATakenPickSetsTheFlagTheBodyCallsFor) {
    walkToSpawnStep();
    setBody(GetParam());
    ASSERT_TRUE(
        chooseLoadout(m_funnel, m_death, *m_in.view, 1, defaultLoadout(suit::SuitType::k_heavy)));
    bool const repick = GetParam() == PickBody::k_held || GetParam() == PickBody::k_awaited;
    bool const reservation = GetParam() == PickBody::k_alive;
    EXPECT_EQ(m_death.loadout_repick_pending, repick);
    EXPECT_EQ(m_death.loadout_reservation_pending, reservation);
}

TEST_P(LoadoutPickFlagsTest, ARefusedPickChangesNeitherFlag) {
    m_funnel.join_funnel.team = 1;
    for (bool const before : {false, true}) {
        setBody(GetParam());
        auto view = heavyClosed(std::make_shared<SessionView>(*m_in.view));
        m_death.loadout_repick_pending = before;
        m_death.loadout_reservation_pending = before;
        EXPECT_FALSE(
            chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)));
        EXPECT_EQ(m_death.loadout_repick_pending, before);
        EXPECT_EQ(m_death.loadout_reservation_pending, before);
    }
}

INSTANTIATE_TEST_SUITE_P(Bodies, LoadoutPickFlagsTest,
                         ::testing::Values(PickBody::k_alive, PickBody::k_held, PickBody::k_awaited,
                                           PickBody::k_none, PickBody::k_armor_zero));

// --- publishLoadoutReservation ---

class LoadoutReservationTest : public FunnelTest {
   protected:
    LoadoutReservationTest() {
        walkToSpawnStep();
        setLiveBody();
        m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_heavy);
        m_funnel.remembered_spawn = Slice{Vec3d{-4100.0, 700.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    }

    bool publish() {
        return publishLoadoutReservation(m_funnel, m_in, m_context, m_ids, m_requests);
    }
};

TEST_F(LoadoutReservationTest, BeforeTheFunnelMaySpawnItIssuesNothing) {
    setNoBody();
    m_funnel.join_funnel.has_body = false;
    m_funnel.join_funnel.loadout_confirmed = false;  // team picked, loadout step open
    ASSERT_FALSE(ui::canRequestSpawn(m_funnel.join_funnel)) << "setup";
    EXPECT_FALSE(publish());
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(LoadoutReservationTest, WithoutARememberedSpotItIssuesNothing) {
    m_funnel.remembered_spawn.reset();
    EXPECT_FALSE(publish());
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(LoadoutReservationTest, IssuesOneReserveOnlyRequestAtTheRememberedSpot) {
    Slice const spot = *m_funnel.remembered_spawn;
    ASSERT_TRUE(publish());
    ASSERT_TRUE(m_requests.respawn.has_value());
    RespawnRequest const& r = *m_requests.respawn;
    EXPECT_TRUE(r.reserve_only);
    EXPECT_FALSE(r.hold_until_release);
    EXPECT_EQ(r.loadout.suit, m_funnel.pending_loadout.suit);
    EXPECT_EQ(r.loadout.weapons, m_funnel.pending_loadout.weapons);
    expectDirection(r.direction, spot.direction);
    EXPECT_EQ(respawnsIssued(), 1U);
    EXPECT_EQ(toMillimeters(r.initial_state.live.body.position.x),
              static_cast<std::int64_t>(spot.origin.x));
    EXPECT_EQ(toMillimeters(r.initial_state.live.body.position.y),
              static_cast<std::int64_t>(spot.origin.y));
    EXPECT_EQ(r.initial_state.spawn.suit_type, m_funnel.pending_loadout.suit);
}

TEST_F(LoadoutReservationTest, LeavesTheSpotsAndMapEditAsTheyWere) {
    m_funnel.published_spawn = Slice{Vec3d{-3900.0, 200.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    m_funnel.map_edit_mode = true;
    FunnelState const before = m_funnel;
    ASSERT_TRUE(publish());
    ASSERT_TRUE(m_funnel.remembered_spawn.has_value());
    ASSERT_TRUE(m_funnel.published_spawn.has_value());
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.x, before.remembered_spawn->origin.x);
    EXPECT_DOUBLE_EQ(m_funnel.remembered_spawn->origin.y, before.remembered_spawn->origin.y);
    expectDirection(m_funnel.remembered_spawn->direction, before.remembered_spawn->direction);
    EXPECT_DOUBLE_EQ(m_funnel.published_spawn->origin.x, before.published_spawn->origin.x);
    EXPECT_DOUBLE_EQ(m_funnel.published_spawn->origin.y, before.published_spawn->origin.y);
    expectDirection(m_funnel.published_spawn->direction, before.published_spawn->direction);
    EXPECT_TRUE(m_funnel.map_edit_mode);
}

// --- suit caps ---

PlayerState teammateIn(std::uint8_t team, suit::SuitType s) {
    PlayerState p;
    p.spawn.team_id = team;
    p.spawn.suit_type = s;
    return p;
}

TEST_F(FunnelTest, ChooseLoadoutRefusesAClosedSuitAndChangesNothing) {
    m_funnel.join_funnel.team = 1;
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    view->match.team_population[1] = 1;
    view->match.local_team = 1;
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_medium);
    std::uint32_t const picks = m_funnel.loadout_picks;

    EXPECT_FALSE(
        chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)));
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_medium);
    EXPECT_EQ(m_funnel.loadout_picks, picks);
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);

    EXPECT_TRUE(
        chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_medium)));
}

// The bodiless, id-less local player and one teammate on team 1 (n = 2 + 1), heavy at one
// third: one heavy fits.
TEST_F(FunnelTest, ChooseLoadoutRefusesASuitWhoseCapTeammatesAlreadyFill) {
    m_funnel.join_funnel.team = 1;
    auto view = freshView();
    view->match.suit_cap_thirds = {3, 2, 1};
    view->match.team_count = 2;
    view->match.team_population[1] = 2;
    view->match.local_team = 1;
    view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{teammateIn(1, suit::SuitType::k_heavy)});
    EXPECT_FALSE(
        chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)));

    view->others = std::make_shared<std::vector<PlayerState> const>(
        std::vector<PlayerState>{teammateIn(2, suit::SuitType::k_heavy)});
    EXPECT_TRUE(chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_heavy)))
        << "a heavy on the other team does not count";
}

// The reason line chooseSavedLoadout and confirmRespawn contract for `suit` on `team`, built from
// the same public helpers the contract names.
std::string expectedCapReason(SessionView const& view, std::uint8_t team, suit::SuitType suit) {
    std::uint8_t const thirds = view.match.suit_cap_thirds[static_cast<std::size_t>(suit)];
    std::size_t const n = ui::suitCapTeamSize(
        view.match, ui::localBodyTeam(view.local.has_body, view.local.state), team);
    std::size_t const taken =
        view.others ? ui::bodiesInSuit(*view.others, team, suit) : std::size_t{0};
    return app::suitCapReasonText(suit, thirds, suitCap(thirds, n), taken);
}

TEST_F(FunnelTest, RefusedSavedPickShowsARefusedNoticeWithTheCapReasonAndChangesNothingElse) {
    m_funnel.join_funnel.team = 1;
    auto view = heavyClosed(freshView());
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_medium);
    m_funnel.pending_loadout_index = 2;
    std::uint32_t const picks = m_funnel.loadout_picks;
    AppMode const mode = m_screen.app_mode;

    chooseSavedLoadout(m_funnel, m_screen, m_death, *view, 3,
                       defaultLoadout(suit::SuitType::k_heavy), "Tank", m_in.now_ns, true, false);

    ASSERT_TRUE(m_funnel.loadout_notice.has_value());
    EXPECT_EQ(m_funnel.loadout_notice->text, app::loadoutRefusedText("Tank"));
    EXPECT_EQ(m_funnel.loadout_notice->shown_at_ns, m_in.now_ns);
    EXPECT_TRUE(m_funnel.loadout_notice->refused);
    EXPECT_EQ(m_funnel.loadout_notice->reason,
              expectedCapReason(*view, 1, suit::SuitType::k_heavy));
    EXPECT_EQ(m_funnel.loadout_notice->reason,
              std::string(suit::displayName(suit::SuitType::k_heavy)) + " suits are disabled");
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_medium);
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{2});
    EXPECT_EQ(m_funnel.loadout_picks, picks);
    EXPECT_EQ(m_screen.app_mode, mode);
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
}

TEST_F(FunnelTest, RefusedSavedPickBeforeATeamShowsNoNotice) {
    auto view = heavyClosed(freshView());
    chooseSavedLoadout(m_funnel, m_screen, m_death, *view, 3,
                       defaultLoadout(suit::SuitType::k_heavy), "Tank", m_in.now_ns, true, false);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
}

TEST_F(FunnelTest, RefusedSavedPickWhileWatchingShowsNoNotice) {
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.watching = true;
    auto view = heavyClosed(freshView());
    chooseSavedLoadout(m_funnel, m_screen, m_death, *view, 3,
                       defaultLoadout(suit::SuitType::k_heavy), "Tank", m_in.now_ns, true, false);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
}

// Heavy at one third, two on team 1 plus the uncounted local player, one teammate already heavy.
TEST_F(FunnelTest, RefusedSavedPickOnAFullCapReportsTheCapAndTheTakenCount) {
    m_funnel.join_funnel.team = 1;
    auto view = freshView();
    view->match.suit_cap_thirds = {3, 3, 1};
    view->match.team_count = 2;
    view->match.team_population[1] = 2;
    view->match.local_team = 1;
    view->others = std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{
        teammateIn(1, suit::SuitType::k_heavy), teammateIn(1, suit::SuitType::k_light),
        teammateIn(2, suit::SuitType::k_heavy)});
    std::size_t const n = ui::suitCapTeamSize(view->match, std::nullopt, 1);
    std::size_t const taken = ui::bodiesInSuit(*view->others, 1, suit::SuitType::k_heavy);
    ASSERT_EQ(taken, 1U);
    ASSERT_GE(taken, suitCap(1, n)) << "the fixture must fill the cap";

    chooseSavedLoadout(m_funnel, m_screen, m_death, *view, 3,
                       defaultLoadout(suit::SuitType::k_heavy), "Tank", m_in.now_ns, true, false);

    ASSERT_TRUE(m_funnel.loadout_notice.has_value());
    EXPECT_TRUE(m_funnel.loadout_notice->refused);
    EXPECT_EQ(m_funnel.loadout_notice->reason,
              app::suitCapReasonText(suit::SuitType::k_heavy, 1, suitCap(1, n), taken));
}

TEST_F(FunnelTest, AcceptedSavedPickUnderACapShowsAnAmberNoticeWithoutAReason) {
    m_funnel.join_funnel.team = 1;
    auto view = heavyClosed(freshView());
    chooseSavedLoadout(m_funnel, m_screen, m_death, *view, 2,
                       defaultLoadout(suit::SuitType::k_medium), "Mid", m_in.now_ns, true, false);
    ASSERT_TRUE(m_funnel.loadout_notice.has_value());
    EXPECT_EQ(m_funnel.loadout_notice->text, app::loadoutSelectedText("Mid"));
    EXPECT_FALSE(m_funnel.loadout_notice->refused);
    EXPECT_TRUE(m_funnel.loadout_notice->reason.empty());
}

TEST_F(FunnelTest, ConfirmRespawnWithACappedPendingLoadoutRewindsToTheLoadoutStep) {
    walkToSpawnStep();
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_heavy);
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    view->match.team_population[1] = 1;
    view->match.local_team = 1;

    confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one,
                   ui::directionTowardMapCentre(k_in_one), m_ids, m_requests, AfterPick::k_close);
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(takeFunnelAppEffects(m_funnel).published_spawn.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
    ASSERT_TRUE(m_funnel.loadout_notice.has_value());
    EXPECT_EQ(m_funnel.loadout_notice->text, app::suitFullText(suit::SuitType::k_heavy));
    EXPECT_EQ(m_funnel.loadout_notice->shown_at_ns, m_in.now_ns);
    EXPECT_TRUE(m_funnel.loadout_notice->refused);
    EXPECT_FALSE(m_funnel.loadout_notice->reason.empty());
    EXPECT_EQ(m_funnel.loadout_notice->reason,
              expectedCapReason(*view, 1, suit::SuitType::k_heavy));
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_loadout);
}

TEST_F(FunnelTest, ConfirmRespawnWithAnAllowedPendingLoadoutPublishes) {
    walkToSpawnStep();
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_medium);
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    view->match.team_population[1] = 1;
    view->match.local_team = 1;

    confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one,
                   ui::directionTowardMapCentre(k_in_one), m_ids, m_requests, AfterPick::k_close);
    EXPECT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
}

TEST_F(FunnelTest, ChooseLoadoutWithoutATeamPickInADuelDoesNotRefuseAClosedSuit) {
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    ASSERT_FALSE(m_funnel.join_funnel.team.has_value());
    EXPECT_TRUE(
        chooseLoadout(m_funnel, m_death, *view, 1, defaultLoadout(suit::SuitType::k_light)));
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_light);
}

TEST_F(FunnelTest, ConfirmRespawnWithoutATeamPickInADuelShowsNoSuitFullNotice) {
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_light);
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    ASSERT_FALSE(m_funnel.join_funnel.team.has_value());
    confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one,
                   ui::directionTowardMapCentre(k_in_one), m_ids, m_requests, AfterPick::k_close);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value() &&
                 m_funnel.loadout_notice->text == app::suitFullText(suit::SuitType::k_light));
}

TEST_F(FunnelTest, PublishedSpawnCarriesThePendingLoadout) {
    walkToSpawnStep();
    (void)chooseLoadout(m_funnel, m_death, *m_in.view, 2, defaultLoadout(suit::SuitType::k_heavy));
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_EQ(m_requests.respawn->loadout.suit, suit::SuitType::k_heavy);
}

// --- the panel actions ---

TEST_F(FunnelTest, PanelTeamButtonActsAsPickTeam) {
    m_in.panel_actions.pick_team = 1;
    panels();
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 1);
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{1});
}

TEST_F(FunnelTest, PanelAutoAndSpectateButtonsActAsTheirCommands) {
    m_in.panel_actions.auto_team = true;
    panels();
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_TRUE(m_requests.team->auto_pick);

    m_requests = {};
    m_in.panel_actions = {};
    m_in.panel_actions.spectate = true;
    panels();
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_TRUE(m_requests.team->spectate);
    EXPECT_TRUE(m_funnel.join_funnel.watching);
}

TEST_F(FunnelTest, PanelSavedRowIsASavedPickAtThisFramesTime) {
    m_funnel.join_funnel.team = 1;
    m_in.panel_actions.funnel_loadout =
        PanelLoadoutPick{5, defaultLoadout(suit::SuitType::k_heavy), "Tank"};
    panels();
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{5});
    ASSERT_TRUE(m_funnel.loadout_notice.has_value());
    EXPECT_EQ(m_funnel.loadout_notice->text, app::loadoutSelectedText("Tank"));
    EXPECT_EQ(m_funnel.loadout_notice->shown_at_ns, m_in.now_ns);
}

TEST_F(FunnelTest, PanelLoadoutScreenSelectTakesItsRowWithoutANotice) {
    m_funnel.join_funnel.team = 1;
    m_in.panel_actions.loadout_screen_select =
        PanelLoadoutPick{6, defaultLoadout(suit::SuitType::k_medium), ""};
    panels();
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{6});
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_medium);
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
}

TEST_F(FunnelTest, TutorialDropsPanelTeamAutoAndSpectateEachAloneAndTogether) {
    m_session.tutorial_active = true;
    for (int variant = 0; variant < 4; ++variant) {
        m_requests = {};
        m_in.panel_actions = {};
        if (variant == 0 || variant == 3) m_in.panel_actions.pick_team = 1;
        if (variant == 1 || variant == 3) m_in.panel_actions.auto_team = true;
        if (variant == 2 || variant == 3) m_in.panel_actions.spectate = true;
        panels();
        EXPECT_FALSE(m_requests.team.has_value()) << variant;
        EXPECT_FALSE(m_funnel.join_funnel.team.has_value()) << variant;
        EXPECT_FALSE(m_funnel.join_funnel.auto_pending) << variant;
        EXPECT_FALSE(m_funnel.join_funnel.watching) << variant;
    }
}

TEST_F(FunnelTest, TutorialPanelLoadoutActionsStillAct) {
    m_session.tutorial_active = true;
    m_funnel.join_funnel.team = 1;
    m_in.panel_actions.loadout_screen_select =
        PanelLoadoutPick{6, defaultLoadout(suit::SuitType::k_medium), ""};
    panels();
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{6});
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);

    m_in.panel_actions = {};
    m_in.panel_actions.funnel_loadout =
        PanelLoadoutPick{5, defaultLoadout(suit::SuitType::k_heavy), "Tank"};
    panels();
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{5});
    EXPECT_TRUE(m_funnel.loadout_notice.has_value());
}

TEST_F(FunnelTest, NoPanelActionsChangeNothing) {
    panels();
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_funnel.loadout_notice.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.team.has_value());
}

// --- the map-view reset ---

TEST_F(FunnelTest, SessionMapKnownWhileConnectingOpensTheSpawnScreenOnce) {
    m_screen.app_mode = AppMode::k_connecting;
    m_funnel.map_pan_active = true;
    auto view = freshView();
    view->session.map_name = "arena";
    followSessionMap(m_funnel, m_screen, *view);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_funnel.map_pan_active);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);

    EXPECT_TRUE(takeFunnelAppEffects(m_funnel).reset_map_view);
    EXPECT_FALSE(m_funnel.map_view_reset_pending);
    EXPECT_FALSE(takeFunnelAppEffects(m_funnel).reset_map_view);
}

TEST_F(FunnelTest, ConnectingWithoutAMapNameStaysConnecting) {
    m_screen.app_mode = AppMode::k_connecting;
    followSessionMap(m_funnel, m_screen, *m_in.view);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_connecting);
    EXPECT_FALSE(m_funnel.map_view_reset_pending);
}

TEST_F(FunnelTest, MapChangeInPlayOpensTheSpawnScreen) {
    m_screen.app_mode = AppMode::k_playing;
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
}

TEST_F(FunnelTest, NoMapChangeInPlayDoesNothing) {
    m_screen.app_mode = AppMode::k_playing;
    followSessionMap(m_funnel, m_screen, *m_in.view);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.map_view_reset_pending);
}

TEST_F(FunnelTest, SpawnScreenOpenedEndsPicksAndNagAndAsksForAReset) {
    m_funnel.have_live_pick = true;
    m_funnel.map_pan_active = true;
    m_funnel.map_edit_mode = true;
    m_funnel.spawn_exit_refused_at_ns = 0;
    noteSpawnScreenOpened(m_funnel);
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_funnel.map_pan_active);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_FALSE(m_funnel.spawn_exit_refused_at_ns.has_value());
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
}

// --- watching and the rest ---

TEST_F(FunnelTest, StartWatchingEndsMapEditAndPlays) {
    m_funnel.map_edit_mode = true;
    startWatching(m_funnel, m_screen);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, ReplayStartsWatching) {
    ShellSession replay;
    replay.replay_mode = true;
    EXPECT_TRUE(makeFunnelState(replay, m_config).join_funnel.watching);
    EXPECT_FALSE(makeFunnelState(m_session, m_config).join_funnel.watching);
}

// --- the panels ---

TEST_F(FunnelTest, FunnelPanelsOfGivesTheTeamChoiceOutsideATutorial) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    ui::FunnelPanels const got = funnelPanelsOf(m_funnel, m_session);
    ui::FunnelPanels const want = ui::funnelPanels({m_funnel.join_funnel, true, true});
    EXPECT_EQ(got.team, want.team);
    EXPECT_EQ(got.map_active, want.map_active);
    EXPECT_EQ(got.team, ui::PanelState::k_active);
}

TEST_F(FunnelTest, FunnelPanelsOfGivesNoTeamChoiceInATutorial) {
    m_session.tutorial_active = true;
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    ui::FunnelPanels const got = funnelPanelsOf(m_funnel, m_session);
    ui::FunnelPanels const want = ui::funnelPanels({m_funnel.join_funnel, true, false});
    EXPECT_EQ(got.team, want.team);
    EXPECT_EQ(got.map_active, want.map_active);
    EXPECT_EQ(got.team, ui::PanelState::k_locked);
}

TEST_F(FunnelTest, OpenTeamPanelReopensADoneTeamPanel) {
    walkToSpawnStep();
    m_in.panel_actions.open_team_panel = true;
    panels();
    EXPECT_TRUE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, OpenTeamPanelIsIgnoredWhileTheTeamPanelIsActive) {
    m_in.panel_actions.open_team_panel = true;
    panels();
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, OpenTeamPanelIsIgnoredInATutorial) {
    m_session.tutorial_active = true;
    walkToSpawnStep();
    m_in.panel_actions.open_team_panel = true;
    panels();
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, OpenTeamPanelRunsBeforeTheTeamButton) {
    walkToSpawnStep();
    m_in.panel_actions.open_team_panel = true;
    m_in.panel_actions.pick_team = 1;
    panels();
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, TeamButtonRunsBeforeTheSavedLoadoutRow) {
    m_in.panel_actions.pick_team = 1;
    m_in.panel_actions.funnel_loadout = PanelLoadoutPick{1, Loadout{}, "row"};
    panels();
    EXPECT_EQ(m_funnel.join_funnel.team, std::optional<std::uint8_t>{1});
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_TRUE(m_funnel.loadout_notice.has_value());
}

TEST_F(FunnelTest, HoveredTeamFollowsEveryPanelActionSet) {
    m_in.panel_actions.hovered_team = 2;
    panels();
    EXPECT_EQ(m_funnel.hovered_team, std::optional<std::uint8_t>{2});
    m_in.panel_actions.hovered_team.reset();
    panels();
    EXPECT_FALSE(m_funnel.hovered_team.has_value());
}

// --- team picks on a reopened panel ---

TEST_F(FunnelTest, SameTeamPickOnlyClosesTheTeamPanel) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(PickTeam{1});
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_TRUE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_TRUE(m_funnel.remembered_spawn.has_value());
}

TEST_F(FunnelTest, SameTeamButtonOnlyClosesTheTeamPanel) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    m_in.panel_actions.pick_team = 1;
    panels();
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, SameTeamPickWhileWatchingIssuesATeamRequest) {
    walkToSpawnStep();
    m_funnel.join_funnel.watching = true;
    command(PickTeam{1});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 1);
}

TEST_F(FunnelTest, SameTeamPickWithAnAutoPendingIssuesATeamRequest) {
    walkToSpawnStep();
    m_funnel.join_funnel.auto_pending = true;
    command(PickTeam{1});
    EXPECT_TRUE(m_requests.team.has_value());
}

TEST_F(FunnelTest, OtherTeamPickRewindsToTheLoadoutStepAndForgetsTheSpot) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    m_funnel.reopen_with_spot = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    command(PickTeam{2});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 2);
    EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
    EXPECT_FALSE(m_funnel.reopen_with_spot);
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, RefusedTeamPickLeavesTheTeamPanelOpen) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    command(PickTeam{3});
    EXPECT_TRUE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, AutoTeamClosesTheTeamPanel) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    command(AutoTeam{});
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, SpectateClosesTheTeamPanel) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    command(Spectate{});
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, ADuelistsForfeitClosesTheTeamPanelAndStaysOnTheScreen) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    auto view = freshView();
    view->match.mode = ModeKind::k_duel;
    view->match.round_based = true;
    view->match.team_count = 2;
    view->match.local_agent_id = 7;
    view->match.queue = {7, 8};
    command(Spectate{});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_TRUE(m_requests.team->spectate);
    EXPECT_FALSE(m_funnel.join_funnel.watching);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// --- the view moves the team ---

TEST_F(FunnelTest, AnAutoAnswerClosesTheTeamPanel) {
    walkToSpawnStep();
    command(AutoTeam{});
    m_funnel.team_panel_open = true;
    auto view = freshView();
    view->local.server_team = 1;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_FALSE(m_funnel.team_panel_open);
}

TEST_F(FunnelTest, AForcedMoveToAnotherTeamClosesThePanelAndForgetsTheSpot) {
    walkToSpawnStep();
    m_funnel.team_panel_open = true;
    m_funnel.reopen_with_spot = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    auto view = freshView();
    view->local.server_team = 2;
    view->local.forced_team_moves = m_funnel.seen_forced_team_moves + 1;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, AForcedMoveToTheSameTeamKeepsTheSpot) {
    walkToSpawnStep();
    m_funnel.reopen_with_spot = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    auto view = freshView();
    view->local.server_team = 1;
    view->local.forced_team_moves = m_funnel.seen_forced_team_moves + 1;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_TRUE(m_funnel.remembered_spawn.has_value());
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, AForcedMoveThatChangesOnlyTheFunnelClosesThePanel) {
    walkToSpawnStep();
    m_funnel.join_funnel.auto_pending = true;
    m_funnel.team_panel_open = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    auto view = freshView();
    view->local.server_team = k_spectator_team;
    view->local.forced_team_moves = m_funnel.seen_forced_team_moves + 1;
    syncFunnelFromView(m_funnel, *view);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_TRUE(m_funnel.remembered_spawn.has_value());
}

TEST_F(FunnelTest, AModeChangeForgetsTheSpot) {
    walkToSpawnStep();
    m_funnel.reopen_with_spot = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    auto view = freshView();
    view->local.mode_changes = m_funnel.seen_mode_changes + 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, ATeamTheCountLacksForgetsTheSpot) {
    m_funnel.join_funnel.team = 2;
    m_funnel.remembered_spawn = Slice{k_in_two, Vec3d{1.0, 0.0, 0.0}};
    auto view = freshView();
    view->team_count = 0;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
}

TEST_F(FunnelTest, ATutorialFrameWithAnUnchangedTeamKeepsTheSpot) {
    m_session.tutorial_active = true;
    m_screen.spawn_screen_by_map_key = true;
    walkToSpawnStep();
    m_funnel.reopen_with_spot = true;
    m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    auto view = freshView();
    view->local.server_team = 1;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_TRUE(m_funnel.remembered_spawn.has_value());
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

// --- AfterPick ---

TEST_F(FunnelTest, KeepOpenReserveOnlyPickLeavesMapEditAndTheScreen) {
    walkToSpawnStep();
    setLiveBody();
    m_funnel.map_edit_mode = true;
    bool const published =
        publishRespawn(m_funnel, m_screen, m_in, m_context, true, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, AfterPick::k_keep_open);
    EXPECT_FALSE(published);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_TRUE(m_funnel.map_edit_mode);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_funnel.remembered_spawn.has_value());
}

TEST_F(FunnelTest, CloseReserveOnlyPickEndsMapEditAndReturnsToPlay) {
    walkToSpawnStep();
    setLiveBody();
    m_funnel.map_edit_mode = true;
    bool const published =
        publishRespawn(m_funnel, m_screen, m_in, m_context, true, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, AfterPick::k_close);
    EXPECT_FALSE(published);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, ARealPublishIsTheSameForBothAfterPicks) {
    for (AfterPick const after : {AfterPick::k_close, AfterPick::k_keep_open}) {
        FunnelState funnel = m_funnel;
        funnel.join_funnel.team = 1;
        funnel.join_funnel.loadout_confirmed = true;
        ScreenState screen = m_screen;
        ShellRequests requests;
        EXPECT_TRUE(publishRespawn(funnel, screen, m_in, m_context, false, k_in_one,
                                   Vec3d{1.0, 0.0, 0.0}, m_ids, requests, after));
        ASSERT_TRUE(requests.respawn.has_value());
        EXPECT_FALSE(requests.respawn->reserve_only);
        EXPECT_TRUE(funnel.published_spawn.has_value());
        EXPECT_EQ(screen.app_mode, AppMode::k_birds_eye_select_spawn);
    }
}

TEST_F(FunnelTest, ConfirmRespawnKeepOpenNotesThePublishAndStaysOnTheScreen) {
    walkToSpawnStep();
    confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one, Vec3d{1.0, 0.0, 0.0},
                   m_ids, m_requests, AfterPick::k_keep_open);
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_death.awaiting_respawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(FunnelTest, ConfirmRespawnCloseReturnsToPlay) {
    walkToSpawnStep();
    confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one, Vec3d{1.0, 0.0, 0.0},
                   m_ids, m_requests, AfterPick::k_close);
    EXPECT_TRUE(m_death.awaiting_respawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, ConfirmRespawnOutOfLivesPublishesNothingForBothAfterPicks) {
    walkToSpawnStep();
    auto view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->match.phase = MatchPhase::k_live;
    view->match.team_count = 2;
    ASSERT_TRUE(ui::teamOutOfLives(view->match, 1));
    for (AfterPick const after : {AfterPick::k_close, AfterPick::k_keep_open}) {
        confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, after);
        EXPECT_FALSE(m_requests.respawn.has_value());
        EXPECT_FALSE(m_death.awaiting_respawn);
        EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    }
}

TEST_F(FunnelTest, ConfirmRespawnSuitFullRewindsForBothAfterPicks) {
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    view->match.team_population[1] = 1;
    view->match.local_team = 1;
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_heavy);
    for (AfterPick const after : {AfterPick::k_close, AfterPick::k_keep_open}) {
        walkToSpawnStep();
        confirmRespawn(m_funnel, m_screen, m_death, m_in, m_context, k_in_one, Vec3d{1.0, 0.0, 0.0},
                       m_ids, m_requests, after);
        EXPECT_FALSE(m_requests.respawn.has_value());
        EXPECT_FALSE(m_funnel.join_funnel.loadout_confirmed);
        EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    }
}

// --- the close rule ---

TEST_F(FunnelTest, SavedLoadoutPickClosesOnlyAnAutoClosingReopenOutsideATutorial) {
    for (bool const reopen : {false, true}) {
        for (bool const auto_close : {false, true}) {
            for (bool const tutorial : {false, true}) {
                FunnelState funnel = m_funnel;
                funnel.join_funnel.team = 1;
                funnel.reopen_with_spot = reopen;
                funnel.spawn_exit_refused_at_ns = 0;
                ScreenState screen;
                screen.app_mode = AppMode::k_birds_eye_select_spawn;
                chooseSavedLoadout(funnel, screen, m_death, *m_in.view, 2,
                                   defaultLoadout(suit::SuitType::k_medium), "Mid", m_in.now_ns,
                                   auto_close, tutorial);
                bool const closes = reopen && auto_close && !tutorial;
                EXPECT_EQ(screen.app_mode == AppMode::k_playing, closes)
                    << reopen << auto_close << tutorial;
                EXPECT_EQ(funnel.reopen_with_spot, reopen && !closes);
                EXPECT_EQ(funnel.spawn_exit_refused_at_ns.has_value(), !closes);
                EXPECT_EQ(funnel.pending_loadout_index, std::optional<int>{2});
            }
        }
    }
}

TEST_F(FunnelTest, SavedLoadoutPickOffTheSpawnScreenNeverTouchesTheMode) {
    for (AppMode const mode : {AppMode::k_playing, AppMode::k_connecting}) {
        m_screen.app_mode = mode;
        m_funnel.reopen_with_spot = true;
        chooseSavedLoadout(m_funnel, m_screen, m_death, *m_in.view, 2,
                           defaultLoadout(suit::SuitType::k_medium), "Mid", m_in.now_ns, true,
                           false);
        EXPECT_EQ(m_screen.app_mode, mode);
    }
}

TEST_F(FunnelTest, RefusedSavedLoadoutPickNeverCloses) {
    m_funnel.join_funnel.team = 1;
    m_funnel.reopen_with_spot = true;
    auto view = freshView();
    view->match.suit_cap_thirds = {0, 3, 0};
    view->match.team_count = 2;
    view->match.team_population[1] = 1;
    view->match.local_team = 1;
    chooseSavedLoadout(m_funnel, m_screen, m_death, *view, 2,
                       defaultLoadout(suit::SuitType::k_heavy), "Tank", m_in.now_ns, true, false);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

class FunnelReopenTest : public FunnelTest {
   protected:
    // Team and loadout done, a spot remembered, in play.
    void inPlayWithASpot() {
        walkToSpawnStep();
        m_screen.app_mode = AppMode::k_playing;
        m_funnel.remembered_spawn = Slice{k_in_one, Vec3d{1.0, 0.0, 0.0}};
    }

    void pressAndRelease() {
        command(MapPress{100.0F, 100.0F, k_in_one});
        command(MapRelease{100.0F, 100.0F, k_in_one});
    }

    void pickSavedRowFromThePanel() {
        m_in.panel_actions.funnel_loadout =
            PanelLoadoutPick{2, defaultLoadout(suit::SuitType::k_medium), "Mid"};
        panels();
    }
};

TEST_F(FunnelReopenTest, MapKeyWithACompleteFunnelAndASpotIsAReopen) {
    inPlayWithASpot();
    setLiveBody();
    command(MapKey{});
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelReopenTest, MapKeyWithoutASpotIsNoReopen) {
    inPlayWithASpot();
    m_funnel.remembered_spawn.reset();
    setLiveBody();
    command(MapKey{});
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelReopenTest, MapKeyWhileWatchingIsNoReopen) {
    inPlayWithASpot();
    m_funnel.join_funnel.watching = true;
    command(MapKey{});
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelReopenTest, AliveLoadoutPickReturnsToPlayWithTheBodyKeptAndTheLoadoutQueued) {
    inPlayWithASpot();
    setLiveBody();
    command(MapKey{});
    pickSavedRowFromThePanel();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_medium);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_FALSE(m_death.loadout_repick_pending);
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.suicide.has_value());
}

TEST_F(FunnelReopenTest, AliveSpawnPickReservesAndReturnsToPlay) {
    inPlayWithASpot();
    setLiveBody();
    command(MapKey{});
    command(MapPress{100.0F, 100.0F, k_in_one});
    command(MapRelease{100.0F, 100.0F, k_in_one});
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.map_edit_mode);
}

TEST_F(FunnelReopenTest, WithAutoCloseOffBothPicksStayAndAReservePickKeepsMapEdit) {
    m_config.auto_close_spawn_screen = false;
    inPlayWithASpot();
    setLiveBody();
    command(MapKey{});
    pickSavedRowFromThePanel();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    pressAndRelease();
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_funnel.map_edit_mode);

    command(SpawnScreenExit{ui::SpawnScreenExitKey::k_escape});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelReopenTest, HeldLoadoutPickReturnsToTheHoldWithTheRepickPending) {
    inPlayWithASpot();
    setHeldBody(true);
    m_funnel.join_funnel.has_body = true;
    command(MapKey{});
    ASSERT_TRUE(m_funnel.reopen_with_spot);
    pickSavedRowFromThePanel();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(m_death.loadout_repick_pending);
}

TEST_F(FunnelReopenTest, SpectateWhileWatchingOnAnOpenedScreenClosesIt) {
    m_funnel.join_funnel.watching = true;
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_funnel.team_panel_open = true;
    command(Spectate{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_TRUE(m_requests.team.has_value());
}

TEST_F(FunnelReopenTest, SpectateWithABodyLeavesTheScreenToTheWatchStart) {
    inPlayWithASpot();
    setHeldBody(true);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    command(Spectate{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(FunnelReopenTest, HeldSpawnPickPublishesAndReturnsToPlay) {
    inPlayWithASpot();
    setHeldBody(true);
    m_funnel.join_funnel.has_body = true;
    command(MapKey{});
    pressAndRelease();
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only);
    EXPECT_TRUE(m_death.awaiting_respawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelReopenTest, TheLoadoutEditorsPickNeverLeavesTheScreen) {
    inPlayWithASpot();
    setLiveBody();
    command(MapKey{});
    m_in.panel_actions.loadout_screen_select =
        PanelLoadoutPick{2, defaultLoadout(suit::SuitType::k_medium), ""};
    panels();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(m_funnel.pending_loadout.suit, suit::SuitType::k_medium);
}

TEST_F(FunnelReopenTest, AScreenNotOpenedByMapKeyClosesOnASpawnPickAndNotOnALoadoutPick) {
    for (bool const auto_close : {false, true}) {
        m_config.auto_close_spawn_screen = auto_close;
        walkToSpawnStep();
        m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
        pickSavedRowFromThePanel();
        EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
        pressAndRelease();
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    }
}

TEST_F(FunnelReopenTest, ADeathLandingOnTheScreenIsNoReopen) {
    inPlayWithASpot();
    m_funnel.reopen_with_spot = true;
    openSpawnScreen(m_death, m_screen, m_funnel);
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelReopenTest, TheSettingHasNoEffectInATutorial) {
    m_session.tutorial_active = true;
    for (bool const auto_close : {false, true}) {
        m_config.auto_close_spawn_screen = auto_close;
        inPlayWithASpot();
        setLiveBody();
        command(MapKey{});
        pickSavedRowFromThePanel();
        EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
        pressAndRelease();
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
        EXPECT_FALSE(m_funnel.map_edit_mode);
    }
}

TEST_F(FunnelTest, LeaveSpawnPicksClearsThePanelAndTheReopen) {
    m_funnel.team_panel_open = true;
    m_funnel.reopen_with_spot = true;
    leaveSpawnPicks(m_funnel);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, FollowingAMapChangeIsNoReopen) {
    m_screen.app_mode = AppMode::k_playing;
    m_funnel.team_panel_open = true;
    m_funnel.reopen_with_spot = true;
    restartFunnelForMapChange(m_funnel, m_screen, m_death);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, TheSessionMapArrivingIsNoReopen) {
    m_screen.app_mode = AppMode::k_connecting;
    m_funnel.team_panel_open = true;
    m_funnel.reopen_with_spot = true;
    auto view = freshView();
    view->session.map_name = "arena";
    followSessionMap(m_funnel, m_screen, *view);
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, NotFollowingAnyMapLeavesThePanelAndTheReopen) {
    m_screen.app_mode = AppMode::k_playing;
    m_funnel.team_panel_open = true;
    m_funnel.reopen_with_spot = true;
    followSessionMap(m_funnel, m_screen, *m_in.view);
    EXPECT_TRUE(m_funnel.team_panel_open);
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

TEST_F(FunnelTest, StartWatchingEndsTheSpawnScreen) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    startWatching(m_funnel, m_screen);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(FunnelTest, OtherCommandsAreIgnored) {
    walkToSpawnStep();
    m_funnel.have_live_pick = true;
    command(Screenshot{});
    EXPECT_TRUE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// --- the role step ---

class FunnelRoleTest : public FunnelTest {
   protected:
    FunnelRoleTest() { m_funnel.join_funnel.roles = true; }
};

TEST_F(FunnelRoleTest, PickRoleIssuesTheRequestWithTheFunnelsTeamAndTheRole) {
    m_funnel.join_funnel.team = 2;
    command(PickRole{PlayerRole::k_defense});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 2);
    EXPECT_EQ(m_requests.team->role, PlayerRole::k_defense);
    EXPECT_FALSE(m_requests.team->spectate);
    EXPECT_FALSE(m_requests.team->auto_pick);
    EXPECT_EQ(m_funnel.join_funnel.role, std::optional<PlayerRole>{PlayerRole::k_defense});
}

TEST_F(FunnelRoleTest, PickRoleBeforeATeamIssuesNothing) {
    command(PickRole{PlayerRole::k_capper});
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.role.has_value());
}

TEST_F(FunnelRoleTest, PickingAnotherTeamRequestsFlexAndUnsetsTheRole) {
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.role = PlayerRole::k_offense;
    command(PickTeam{2});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 2);
    EXPECT_EQ(m_requests.team->role, PlayerRole::k_flex);
    EXPECT_FALSE(m_funnel.join_funnel.role.has_value());
    EXPECT_EQ(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_role);
}

TEST_F(FunnelRoleTest, AutoTeamRequestsFlex) {
    command(AutoTeam{});
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_TRUE(m_requests.team->auto_pick);
    EXPECT_EQ(m_requests.team->role, PlayerRole::k_flex);
}

TEST_F(FunnelRoleTest, PickingTheOwnTeamUnsetsTheRoleWithoutARequest) {
    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.role = PlayerRole::k_on_flag;
    m_funnel.team_panel_open = true;
    command(PickTeam{1});
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.role.has_value());
    EXPECT_FALSE(m_funnel.team_panel_open);
    EXPECT_TRUE(funnelPanelsOf(m_funnel, m_session).role_step);
}

TEST_F(FunnelRoleTest, PanelRoleButtonActsAsPickRole) {
    m_funnel.join_funnel.team = 1;
    m_in.panel_actions.pick_role = PlayerRole::k_capper;
    panels();
    ASSERT_TRUE(m_requests.team.has_value());
    EXPECT_EQ(m_requests.team->team_id, 1);
    EXPECT_EQ(m_requests.team->role, PlayerRole::k_capper);
}

TEST_F(FunnelRoleTest, PanelRoleButtonIsDroppedInATutorial) {
    m_session.tutorial_active = true;
    m_funnel.join_funnel.team = 1;
    m_in.panel_actions.pick_role = PlayerRole::k_capper;
    panels();
    EXPECT_FALSE(m_requests.team.has_value());
    EXPECT_FALSE(m_funnel.join_funnel.role.has_value());
}

TEST_F(FunnelTest, AnAnnouncedCtfViewOwesTheRoleStepAndTdmClearsIt) {
    auto view = freshView();
    view->match.mode = ModeKind::k_ctf;
    view->match.mode_announced = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_TRUE(m_funnel.join_funnel.roles);

    m_funnel.join_funnel.team = 1;
    m_funnel.join_funnel.role = PlayerRole::k_defense;
    view = freshView();
    view->match.mode = ModeKind::k_tdm;
    view->match.mode_announced = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.roles);
    EXPECT_FALSE(m_funnel.join_funnel.role.has_value());
}

TEST_F(FunnelTest, AnUnannouncedFrameKeepsTheRolesAndThePickedRole) {
    auto view = freshView();
    view->match.mode = ModeKind::k_ctf;
    view->match.mode_announced = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    ASSERT_TRUE(m_funnel.join_funnel.roles);
    ASSERT_TRUE(ui::pickTeam(&m_funnel.join_funnel, 1));
    ASSERT_TRUE(ui::pickRole(&m_funnel.join_funnel, PlayerRole::k_defense));

    view->match.mode_announced = false;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_TRUE(m_funnel.join_funnel.roles);
    EXPECT_EQ(m_funnel.join_funnel.role, std::optional<PlayerRole>{PlayerRole::k_defense});

    view->match.mode_announced = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_EQ(m_funnel.join_funnel.role, std::optional<PlayerRole>{PlayerRole::k_defense});
    EXPECT_NE(ui::joinStage(m_funnel.join_funnel), ui::JoinStage::k_pick_role);
    EXPECT_FALSE(funnelPanelsOf(m_funnel, m_session).role_step);
}

// A fresh funnel (roles false) stays without roles through an unannounced frame.
TEST_F(FunnelTest, AnUnannouncedOrTutorialCtfViewOwesNoRoleStep) {
    auto view = freshView();
    view->match.mode = ModeKind::k_ctf;
    view->match.mode_announced = false;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.roles);

    view->match.mode_announced = true;
    m_session.tutorial_active = true;
    beginFunnelFrame(m_funnel, m_screen, m_death, *view, m_session);
    EXPECT_FALSE(m_funnel.join_funnel.roles);
}

// --- zone owners and the lost spot ---

using Owners = std::vector<std::uint8_t>;

// Inside the flag zone of flagZoneFloor.
Vec3d const k_in_flag_zone{0.0, 300.0, 0.0};
// Inside its zone authored for team 1.
Vec3d const k_in_authored_zone{0.0, 5000.0, 0.0};

// twoTeamFloor with two zones and a spawn zone linked to each: a flag zone in the middle and a
// capture zone authored for team 1.
GameMap flagZoneFloor() {
    GameMap map = twoTeamFloor();
    SpawnZone linked;
    linked.footprint.radius_mm = 1000.0;
    linked.zone_index = 0;
    SpawnZone authored = linked;
    authored.footprint.center_y_mm = 5000.0;
    authored.zone_index = 1;
    map.spawn_zones.push_back(linked);
    map.spawn_zones.push_back(authored);
    MapZone flag;
    flag.kind = MapZoneKind::k_flag;
    flag.footprint = linked.footprint;
    MapZone capture;
    capture.footprint = authored.footprint;
    capture.owner_team = 1;
    map.zones = {flag, capture};
    return map;
}

TEST(ZoneOwnersForMapTest, GivesTheViewsOwnOwnersOnlyWhenThereIsOnePerZone) {
    GameMap const map = flagZoneFloor();
    SessionView view;
    EXPECT_TRUE(zoneOwnersForMap(view, map).empty()) << "before the first match state";
    for (Owners const& other : {Owners{2}, Owners{2, 1, 2}}) {
        view.match.zone_owners = other;
        EXPECT_TRUE(zoneOwnersForMap(view, map).empty()) << other.size();
    }
    view.match.zone_owners = {2, 1};
    std::span<std::uint8_t const> const owners = zoneOwnersForMap(view, map);
    EXPECT_EQ(Owners(owners.begin(), owners.end()), view.match.zone_owners);
    EXPECT_EQ(owners.data(), view.match.zone_owners.data()) << "it points into the view";
}

TEST(ZoneOwnersForMapTest, AMapWithoutZonesHasNoOwners) {
    GameMap const map = twoTeamFloor();
    SessionView view;
    EXPECT_TRUE(zoneOwnersForMap(view, map).empty());
    view.match.zone_owners = {1};
    EXPECT_TRUE(zoneOwnersForMap(view, map).empty()) << "left from another map";
}

class LostSpotTest : public FunnelTest {
   protected:
    LostSpotTest() {
        m_map = flagZoneFloor();
        walkToSpawnStep();
    }

    void setOwners(Owners const& owners) { freshView()->match.zone_owners = owners; }

    bool picks(Owners const& owners, Vec3d const& point) {
        setOwners(owners);
        return acceptSpawnPick(m_funnel, m_in, m_context, point);
    }

    // Whether a spot at `point` outlives forgetLostSpot; reopen_with_spot goes with it, and
    // nothing else changes.
    bool keeps(Owners const& owners, Vec3d const& point) {
        setOwners(owners);
        m_funnel.remembered_spawn = Slice{point, Vec3d{1.0, 0.0, 0.0}};
        m_funnel.published_spawn = m_funnel.remembered_spawn;
        m_funnel.reopen_with_spot = true;
        m_funnel.map_edit_mode = true;
        ui::JoinFunnel const join = m_funnel.join_funnel;

        forgetLostSpot(m_funnel, *m_in.view, m_map);

        EXPECT_EQ(m_funnel.reopen_with_spot, m_funnel.remembered_spawn.has_value());
        EXPECT_TRUE(m_funnel.map_edit_mode);
        EXPECT_TRUE(m_funnel.published_spawn.has_value());
        EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
        EXPECT_FALSE(m_funnel.map_view_reset_pending);
        EXPECT_EQ(m_funnel.join_funnel.team, join.team);
        EXPECT_EQ(m_funnel.join_funnel.loadout_confirmed, join.loadout_confirmed);
        return m_funnel.remembered_spawn.has_value();
    }
};

TEST_F(LostSpotTest, APickFollowsTheLiveOwners) {
    EXPECT_TRUE(picks({1, 2}, k_in_flag_zone));
    EXPECT_FALSE(picks({1, 2}, k_in_authored_zone));
}

TEST_F(LostSpotTest, OwnersOfAnotherLengthPickAsNoOwnersDo) {
    for (Owners const& owners : {Owners{}, Owners{1}, Owners{1, 2, 1}}) {
        SCOPED_TRACE(owners.size());
        EXPECT_FALSE(picks(owners, k_in_flag_zone)) << "nobody's until its flag is brought home";
        EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_zone);
        EXPECT_TRUE(picks(owners, k_in_authored_zone));
        EXPECT_TRUE(picks(owners, k_in_one));
    }
}

TEST_F(LostSpotTest, ASpotInAFlagZoneIsForgottenUnlessTheTeamOwnsTheZone) {
    EXPECT_TRUE(keeps({1, 1}, k_in_flag_zone));
    EXPECT_FALSE(keeps({0, 1}, k_in_flag_zone));
    EXPECT_FALSE(keeps({2, 1}, k_in_flag_zone));
}

TEST_F(LostSpotTest, ASpotInNoFlagZoneIsKept) {
    EXPECT_TRUE(keeps({2, 1}, k_in_one));
    EXPECT_TRUE(keeps({2, 2}, k_in_authored_zone)) << "the rule is about flag zones only";
}

TEST_F(LostSpotTest, WithoutOwnersThatFitTheMapTheSpotIsKept) {
    EXPECT_TRUE(keeps({}, k_in_flag_zone));
    EXPECT_TRUE(keeps({2}, k_in_flag_zone));
    EXPECT_TRUE(keeps({2, 1, 1}, k_in_flag_zone));
}

TEST_F(LostSpotTest, ThePickedTeamDecidesAndWithoutOneTheServersTeam) {
    m_funnel.join_funnel.team = 2;
    m_funnel.server_team = 1;
    EXPECT_TRUE(keeps({2, 1}, k_in_flag_zone));
    EXPECT_FALSE(keeps({1, 1}, k_in_flag_zone));
    m_funnel.join_funnel.team.reset();
    EXPECT_TRUE(keeps({1, 1}, k_in_flag_zone));
    EXPECT_FALSE(keeps({2, 1}, k_in_flag_zone));
}

TEST_F(LostSpotTest, WithoutARememberedSpotNothingHappens) {
    setOwners({2, 1});
    m_funnel.reopen_with_spot = true;
    forgetLostSpot(m_funnel, *m_in.view, m_map);
    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

}  // namespace
}  // namespace unbound::shell
