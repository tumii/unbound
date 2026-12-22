/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_assembly.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/loadout_notice.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/shell.hpp"
#include "src/unbound/shell/voice_timers.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/join_flow.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"
#include "src/unbound/ui/voice_grid.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/game/voice_rules.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;

// flatFloor with team 1's spawn zone on the -x half.
GameMap teamFloor() {
    GameMap map = flatFloor();
    SpawnZone one;
    one.footprint.center_x_mm = -4000.0;
    one.footprint.radius_mm = 2000.0;
    one.team_id = 1;
    map.spawn_zones = {one};
    return map;
}

Vec3d const k_pick{-4000.0, 500.0, 0.0};

// The join funnel, a spawn, a death and the release, driven only through stepShell.
class ShellSmokeTest : public ::testing::Test {
   protected:
    ShellSmokeTest() {
        m_session.net_mode = ShellNetMode::k_local;
        m_session.config_dir = ::testing::TempDir();
        m_config.respawn_delay_s = 3.0;
        m_bindings.loadout[0].keys[0] = k_key_1;
        m_state = makeShellState(m_session, m_config);
    }

    std::shared_ptr<SessionView> view(bool has_body) {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        v->local.has_body = has_body;
        if (has_body) {
            v->local.state.live.vitals.armor = 500;
            v->local.server_team = 1;
        }
        return v;
    }

    ShellOutputs frame(std::shared_ptr<SessionView const> v, std::vector<ShellEvent> events = {}) {
        m_now_ns += k_frame_ns;
        FrameInputs in;
        in.now_ns = m_now_ns;
        in.epoch_now_ns = m_now_ns;
        in.events = std::move(events);
        in.levels = m_levels;
        in.held_keys = m_held_keys;
        in.display_width = 1280.0F;
        in.display_height = 720.0F;
        in.window_width = 1280;
        in.window_height = 720;
        in.applied_relative_mouse = m_relative_mouse;
        in.view = std::move(v);
        in.config = &m_config;
        in.bindings = &m_bindings;
        in.input_bindings = &m_input_bindings;
        in.session = &m_session;
        in.map = ShellMap{&m_map, &m_overview_levels, &m_structures, &m_flag_stands, 0.0};
        in.panel_actions = std::exchange(m_panels, PanelActions{});
        in.map_changed = std::exchange(m_map_changed, false);
        ShellOutputs out = stepShell(m_state, in);
        m_relative_mouse = out.window.relative_mouse;
        return out;
    }

    static KeyEvent keyDown(KeyCode key) { return KeyEvent{key, true, false, 0}; }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    GameMap m_map = teamFloor();
    OverviewLevels m_overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels m_structures;
    std::vector<MapObjective> m_flag_stands;
    ShellState m_state;
    std::int64_t m_now_ns = 0;
    std::optional<bool> m_relative_mouse;
    ActionLevels m_levels{};
    std::vector<bool> m_held_keys;  ///< the keys held at the pump, by KeyCode
    PanelActions m_panels;          ///< the next frame's panel clicks
    bool m_map_changed = false;     ///< the next frame loads another map
};

TEST_F(ShellSmokeTest, JoinSpawnDieAndRelease) {
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);

    ShellOutputs const team = frame(view(false), {keyDown(k_key_1)});
    ASSERT_TRUE(team.requests.team.has_value());
    EXPECT_EQ(team.requests.team->team_id, 1);
    EXPECT_FALSE(team.requests.respawn.has_value());

    ShellOutputs const loadout = frame(view(false), {keyDown(k_key_1)});
    EXPECT_FALSE(loadout.requests.respawn.has_value());
    ASSERT_TRUE(m_state.funnel.pending_loadout_index.has_value());
    EXPECT_EQ(*m_state.funnel.pending_loadout_index, 1);

    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ShellOutputs const spawn = frame(view(false), {press, release});
    ASSERT_TRUE(spawn.requests.respawn.has_value());
    EXPECT_NEAR(spawn.requests.respawn->slice.origin.x, k_pick.x, 1e-6);
    EXPECT_NEAR(spawn.requests.respawn->slice.origin.y, k_pick.y, 1e-6);

    ShellOutputs const alive = frame(view(true));
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(alive.controls.input_live);

    ShellOutputs const dead = frame(view(false));
    EXPECT_FALSE(dead.requests.respawn.has_value()) << "the server answers a death; none is asked";

    auto held = view(true);
    held->local.state.spawn.hold_until_release = true;
    held->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
    held->local.spawn_release_ready = true;
    ShellOutputs const release_frame = frame(held, {keyDown(k_key_w)});
    EXPECT_TRUE(release_frame.requests.spawn_release.has_value());
    ASSERT_EQ(release_frame.routes.size(), 1U);
    bool spawn_now = false;
    for (ShellCommand const& command : release_frame.routes[0].commands) {
        spawn_now = spawn_now || std::holds_alternative<SpawnNow>(command);
    }
    EXPECT_TRUE(spawn_now);
}

// A player on the field holds Tab: the drawn scene has the board with the watchers the session
// published, and once Tab is up neither.
TEST_F(ShellSmokeTest, TabInPlayDrawsTheBoardWithWhoWatches) {
    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ASSERT_TRUE(frame(view(false), {press, release}).requests.respawn.has_value());

    SpectatorList watchers;
    watchers.total = 3;
    watchers.names = {"Ann", "Bob"};
    auto playing = view(true);
    PlayerScore row;
    row.agent_id = 0;
    row.team_id = 1;
    playing->stats =
        std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    playing->spectators = std::make_shared<SpectatorList const>(watchers);
    (void)frame(playing);
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    m_held_keys.assign(512, false);
    m_held_keys[k_key_tab] = true;
    FrameScene const held = buildAssembledScene(frame(playing).frame, m_state.palette);
    EXPECT_TRUE(held.show_scoreboard);
    EXPECT_EQ(held.scoreboard.size(), 1U);
    EXPECT_EQ(held.spectators, watchers);
    EXPECT_FALSE(held.scoreboard_clickable) << "a click here fires the weapon";
    EXPECT_FALSE(held.spectators_start_open);

    m_held_keys[k_key_tab] = false;
    FrameScene const up = buildAssembledScene(frame(playing).frame, m_state.palette);
    EXPECT_FALSE(up.show_scoreboard);
    EXPECT_EQ(up.spectators, SpectatorList{});
}

// A timed grab route in the published chat ring becomes an offense voice timer once the shell
// steps.
TEST_F(ShellSmokeTest, APublishedTimedGrabRouteStartsAnOffenseVoiceTimer) {
    auto v = view(true);
    ChatLineTag line;
    line.from_agent = 7;
    line.scope = ChatScope::k_team;
    line.text = "Grabbing, back to front, in 20s";
    line.received_at_ns = m_now_ns + k_frame_ns;
    line.voice_call =
        VoiceCall{VoiceLineId::k_grab_route, VoiceAudience::k_team,  VoicePlacement::k_radio,
                  VoiceDirection::k_front,   VoiceDirection::k_back, 4};
    v->chat = std::make_shared<std::vector<ChatLineTag> const>(std::vector<ChatLineTag>{line});
    frame(v);
    ASSERT_EQ(m_state.voice_timers.offense.size(), 1U);
    EXPECT_EQ(m_state.voice_timers.offense[0].speaker, 7U);
    EXPECT_TRUE(m_state.voice_timers.defense.empty());
}

// Each folded timer carries its speaker's team: from the stats row, else from the speaker's body,
// another agent's or the local player's own; an unknown speaker is team 0.
TEST_F(ShellSmokeTest, FoldedVoiceTimersCarryTheirSpeakersTeams) {
    constexpr std::uint64_t k_own = 5;
    constexpr std::uint64_t k_scored = 6;
    constexpr std::uint64_t k_bodied = 7;
    constexpr std::uint64_t k_unknown = 8;
    auto v = view(true);
    v->local.agent_id = k_own;
    v->local.state.spawn.agent_id = k_own;
    v->local.state.spawn.team_id = 1;
    PlayerScore row;
    row.agent_id = k_scored;
    row.team_id = 2;
    v->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
    PlayerState scored;
    scored.spawn.agent_id = k_scored;
    scored.spawn.team_id = 1;
    PlayerState bodied;
    bodied.spawn.agent_id = k_bodied;
    bodied.spawn.team_id = 3;
    v->others =
        std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{scored, bodied});
    std::vector<ChatLineTag> lines;
    for (std::uint64_t const speaker : {k_own, k_scored, k_bodied, k_unknown}) {
        ChatLineTag line;
        line.from_agent = speaker;
        line.scope = ChatScope::k_team;
        line.received_at_ns = m_now_ns + k_frame_ns;
        line.voice_call =
            VoiceCall{VoiceLineId::k_grab_route, VoiceAudience::k_team,  VoicePlacement::k_radio,
                      VoiceDirection::k_front,   VoiceDirection::k_back, 4};
        lines.push_back(line);
    }
    v->chat = std::make_shared<std::vector<ChatLineTag> const>(std::move(lines));
    (void)frame(v);

    std::vector<std::pair<std::uint64_t, int>> got;
    for (VoiceTimer const& timer : m_state.voice_timers.offense) {
        got.emplace_back(timer.speaker, timer.team);
    }
    EXPECT_EQ(got, (std::vector<std::pair<std::uint64_t, int>>{
                       {k_own, 1}, {k_scored, 2}, {k_bodied, 3}, {k_unknown, 0}}));
}

// A map change in play forgets map A's spot: K and M publish nothing on map B, and a fresh
// team, loadout and spot on map B publish exactly one spawn there.
TEST_F(ShellSmokeTest, MapChangeForgetsTheSpotUntilTheFunnelIsWalkedAgain) {
    KeyCode const k_key_k = 14;
    KeyCode const k_key_m = 16;
    m_bindings.respawn.keys[0] = k_key_k;
    m_bindings.map.keys[0] = k_key_m;

    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ASSERT_TRUE(frame(view(false), {press, release}).requests.respawn.has_value());
    (void)frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    ASSERT_TRUE(m_state.funnel.remembered_spawn.has_value());

    // Map B: team 1 spawns on the +x half, where map A had no zone.
    Vec3d const pick_b{4000.0, 500.0, 0.0};
    m_map = flatFloor();
    SpawnZone zone_b;
    zone_b.footprint.center_x_mm = pick_b.x;
    zone_b.footprint.radius_mm = 2000.0;
    zone_b.team_id = 1;
    m_map.spawn_zones = {zone_b};
    m_map_changed = true;
    ShellOutputs const changed = frame(view(false));
    EXPECT_FALSE(changed.requests.respawn.has_value());
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);

    ShellOutputs const k = frame(view(false), {keyDown(k_key_k)});
    EXPECT_FALSE(k.requests.respawn.has_value());
    ShellOutputs const m = frame(view(false), {keyDown(k_key_m)});
    EXPECT_FALSE(m.requests.respawn.has_value());
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(ui::joinStage(m_state.funnel.join_funnel), ui::JoinStage::k_pick_team);

    int spawns = 0;
    ShellOutputs const team = frame(view(false), {keyDown(k_key_1)});
    spawns += team.requests.respawn.has_value() ? 1 : 0;
    ShellOutputs const loadout = frame(view(false), {keyDown(k_key_1)});
    spawns += loadout.requests.respawn.has_value() ? 1 : 0;
    MouseButtonEvent press_b{k_button_left, true, 600.0F, 300.0F, 1, pick_b, std::nullopt};
    MouseButtonEvent release_b{k_button_left, false, 600.0F, 300.0F, 1, pick_b, std::nullopt};
    ShellOutputs const spawn = frame(view(false), {press_b, release_b});
    spawns += spawn.requests.respawn.has_value() ? 1 : 0;
    EXPECT_EQ(spawns, 1);
    ASSERT_TRUE(spawn.requests.respawn.has_value());
    EXPECT_NEAR(spawn.requests.respawn->slice.origin.x, pick_b.x, 1e-6);
    EXPECT_NEAR(spawn.requests.respawn->slice.origin.y, pick_b.y, 1e-6);
}

// In an announced CTF mode a team pick owes the role step; the role button's pick sends the
// team with the role and moves the funnel on to the loadout step.
TEST_F(ShellSmokeTest, CtfTeamThenRolePickReachesTheLoadoutStep) {
    auto ctf = [this] {
        auto v = view(false);
        v->match.mode = ModeKind::k_ctf;
        v->match.mode_announced = true;
        return v;
    };
    (void)frame(ctf());

    m_panels.pick_team = 1;
    (void)frame(ctf());
    (void)frame(ctf());
    EXPECT_TRUE(funnelPanelsOf(m_state.funnel, m_session).role_step);
    EXPECT_EQ(ui::joinStage(m_state.funnel.join_funnel), ui::JoinStage::k_pick_role);

    m_panels.pick_role = PlayerRole::k_defense;
    ShellOutputs const role = frame(ctf());
    ASSERT_TRUE(role.requests.team.has_value());
    EXPECT_EQ(role.requests.team->team_id, 1);
    EXPECT_EQ(role.requests.team->role, PlayerRole::k_defense);
    EXPECT_FALSE(funnelPanelsOf(m_state.funnel, m_session).role_step);
    EXPECT_EQ(ui::joinStage(m_state.funnel.join_funnel), ui::JoinStage::k_pick_loadout);
}

// The digits walk the whole funnel: a team, the role CTF owes, a loadout, and the spawn panel
// opens; a teamless view's digit 1 joins its one team.
TEST_F(ShellSmokeTest, DigitsWalkTeamRoleAndLoadoutThenATeamlessViewJoinsOnOne) {
    auto ctf = [this] {
        auto v = view(false);
        v->match.mode = ModeKind::k_ctf;
        v->match.mode_announced = true;
        return v;
    };
    (void)frame(ctf());

    ShellOutputs const team = frame(ctf(), {keyDown(k_key_1)});
    ASSERT_TRUE(team.requests.team.has_value());
    EXPECT_EQ(team.requests.team->team_id, 1);
    (void)frame(ctf());
    ASSERT_TRUE(funnelPanelsOf(m_state.funnel, m_session).role_step);

    ShellOutputs const role = frame(ctf(), {keyDown(KeyCode{k_key_1 + 1})});
    ASSERT_TRUE(role.requests.team.has_value());
    EXPECT_EQ(role.requests.team->team_id, 1);
    EXPECT_EQ(role.requests.team->role, PlayerRole::k_offense);
    EXPECT_FALSE(funnelPanelsOf(m_state.funnel, m_session).role_step);

    (void)frame(ctf(), {keyDown(KeyCode{k_key_1 + 2})});
    (void)frame(ctf());
    EXPECT_EQ(m_state.funnel.pending_loadout_index, std::optional<int>(3));
    EXPECT_EQ(funnelPanelsOf(m_state.funnel, m_session).spawn, ui::PanelState::k_active);

    m_state = makeShellState(m_session, m_config);
    auto teamless = [this] {
        auto v = view(false);
        v->team_count = 0;
        return v;
    };
    (void)frame(teamless());
    ShellOutputs const join = frame(teamless(), {keyDown(k_key_1)});
    ASSERT_TRUE(join.requests.team.has_value());
    EXPECT_EQ(join.requests.team->team_id, 0);
}

// A press outside every zone of the picked team veils the map at full strength; the veil is gone
// once its hold and fade have run.
TEST_F(ShellSmokeTest, PressOutsideTheZonesVeilsTheMapUntilTheFadeEnds) {
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    ShellOutputs const before = frame(view(false));
    ASSERT_TRUE(before.frame.overlays.show_spawn_zones);
    EXPECT_FLOAT_EQ(before.frame.overlays.spawn_zone_veil, 0.0F);

    Vec3d const outside{1000.0, 500.0, 0.0};
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, outside, std::nullopt};
    ShellOutputs const refused = frame(view(false), {press});
    ASSERT_EQ(m_state.funnel.spawn_pick_refused, SpawnPickRefusal::k_outside_zone);
    EXPECT_FLOAT_EQ(refused.frame.overlays.spawn_zone_veil, ui::k_spawn_veil_max_alpha);

    m_now_ns += ui::k_spawn_veil_hold_ns + ui::k_spawn_veil_fade_ns;
    ShellOutputs const faded = frame(view(false));
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FLOAT_EQ(faded.frame.overlays.spawn_zone_veil, 0.0F);
}

// The first walk closes on the spawn pick; M with a spot is a reopen a loadout key closes, unless
// the setting is off, and then Escape leaves.
TEST_F(ShellSmokeTest, FirstWalkThenReopensCloseOnALoadoutKeyAsTheSettingSays) {
    m_bindings.map.keys[0] = k_key_q;
    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ShellOutputs const spawn = frame(view(false), {press, release});
    ASSERT_TRUE(spawn.requests.respawn.has_value());
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    (void)frame(view(true));

    (void)frame(view(true), {keyDown(k_key_q)});
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_state.funnel.reopen_with_spot);
    (void)frame(view(true), {keyDown(k_key_1)});
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    m_config.auto_close_spawn_screen = false;
    (void)frame(view(true), {keyDown(k_key_q)});
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    (void)frame(view(true), {keyDown(k_key_1)});
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    (void)frame(view(true), {keyDown(k_key_escape)});
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
}

// A match that closes heavy: team 1 by its digit, then the digit of a saved heavy row. The frame's
// labels carry the refusal with the closed-suit reason, and the pick did not take.
TEST_F(ShellSmokeTest, RefusedHeavyRowKeyLabelsTheRefusalWithTheDisabledReason) {
    m_bindings.loadout[1].keys[0] = k_key_2;
    loadoutToConfig(m_config, 2, "Heavy", defaultLoadout(suit::SuitType::k_heavy));
    auto closed = view(false);
    closed->match.suit_cap_thirds = {3, 3, 0};
    closed->match.team_count = 2;
    closed->match.team_population[1] = 1;
    closed->match.local_team = 1;

    (void)frame(closed, {keyDown(k_key_1)});
    ShellOutputs const pick = frame(closed, {keyDown(k_key_2)});
    ASSERT_TRUE(pick.labels.loadout_notice.has_value());
    EXPECT_TRUE(pick.labels.loadout_notice->refused);
    EXPECT_EQ(pick.labels.loadout_notice->text, app::loadoutRefusedText("Heavy"));
    EXPECT_EQ(pick.labels.loadout_notice->reason,
              std::string(suit::displayName(suit::SuitType::k_heavy)) + " suits are disabled");
    EXPECT_FALSE(pick.requests.respawn.has_value());
    EXPECT_NE(m_state.funnel.pending_loadout_index, std::optional<int>{2});
}

// The spectate digit 8 on a fresh join ends the spawn screen on its own frame.
TEST_F(ShellSmokeTest, SpectateOnAFreshJoinClosesTheScreen) {
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    ShellOutputs const spectate = frame(view(false), {keyDown(k_key_8)});
    ASSERT_TRUE(spectate.requests.team.has_value());
    EXPECT_TRUE(spectate.requests.team->spectate);
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
}

// A held body, M, a loadout key: the screen closes into the hold and the re-spawn carries the pick.
TEST_F(ShellSmokeTest, HeldLoadoutKeyOnAReopenRespawnsWithTheNewLoadout) {
    m_bindings.map.keys[0] = k_key_q;
    m_bindings.loadout[1].keys[0] = k_key_2;
    loadoutToConfig(m_config, 2, "Heavy", defaultLoadout(suit::SuitType::k_heavy));
    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ASSERT_TRUE(frame(view(false), {press, release}).requests.respawn.has_value());

    auto const held = [this] {
        auto v = view(true);
        v->local.state.spawn.hold_until_release = true;
        v->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        return v;
    };
    (void)frame(held());
    (void)frame(held(), {keyDown(k_key_q)});
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    ASSERT_TRUE(m_state.funnel.reopen_with_spot);
    ShellOutputs const pick = frame(held(), {keyDown(k_key_2)});
    ASSERT_TRUE(pick.requests.respawn.has_value());
    EXPECT_FALSE(pick.requests.respawn->reserve_only);
    EXPECT_EQ(pick.requests.respawn->loadout.suit, suit::SuitType::k_heavy);
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
}

// The first spawn arrives in a timed hold; a pick on the loadout screen in play re-spawns it at the
// spot with the new loadout, not held for SPAWN NOW.
TEST_F(ShellSmokeTest, LoadoutPickInPlayDuringATimedHoldRespawnsWithTheNewLoadout) {
    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ASSERT_TRUE(frame(view(false), {press, release}).requests.respawn.has_value());

    auto const timed = [this] {
        auto v = view(true);
        v->local.state.spawn.hold_until_release = false;
        v->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        return v;
    };
    (void)frame(timed());
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    m_panels.loadout_screen_select =
        PanelLoadoutPick{1, defaultLoadout(suit::SuitType::k_heavy), "Heavy"};
    ShellOutputs const pick = frame(timed());
    ASSERT_TRUE(pick.requests.respawn.has_value());
    EXPECT_FALSE(pick.requests.respawn->reserve_only);
    EXPECT_EQ(pick.requests.respawn->loadout.suit, suit::SuitType::k_heavy);
    EXPECT_NEAR(pick.requests.respawn->slice.origin.x, k_pick.x, 1e-6);
    EXPECT_NEAR(pick.requests.respawn->slice.origin.y, k_pick.y, 1e-6);
    EXPECT_FALSE(pick.requests.respawn->hold_until_release);
    EXPECT_FALSE(m_state.death.loadout_repick_pending);
}

// A death the server answers with a body held for SPAWN NOW, M and a saved row on the funnel panel:
// one held re-spawn with the new loadout, whether or not the screen closes on the pick.
TEST_F(ShellSmokeTest, SavedRowPickOnTheSpawnScreenRespawnsTheHeldBodyWithTheNewLoadout) {
    m_bindings.map.keys[0] = k_key_q;
    for (bool const auto_close : {true, false}) {
        SCOPED_TRACE(auto_close ? "auto close" : "stays open");
        m_config.auto_close_spawn_screen = auto_close;
        m_state = makeShellState(m_session, m_config);
        (void)frame(view(false), {keyDown(k_key_1)});
        (void)frame(view(false), {keyDown(k_key_1)});
        MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        ASSERT_TRUE(frame(view(false), {press, release}).requests.respawn.has_value());
        (void)frame(view(true));
        ShellOutputs const dead = frame(view(false));
        ASSERT_FALSE(dead.requests.respawn.has_value());

        auto const held = [this] {
            auto v = view(true);
            v->local.state.spawn.hold_until_release = true;
            v->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
            return v;
        };
        (void)frame(held());
        if (m_state.screen.app_mode != AppMode::k_birds_eye_select_spawn) {
            (void)frame(held(), {keyDown(k_key_q)});
        }
        ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
        m_panels.funnel_loadout =
            PanelLoadoutPick{1, defaultLoadout(suit::SuitType::k_light), "Light"};
        ShellOutputs const pick = frame(held());
        ASSERT_TRUE(pick.requests.respawn.has_value());
        EXPECT_FALSE(pick.requests.respawn->reserve_only);
        EXPECT_EQ(pick.requests.respawn->loadout.suit, suit::SuitType::k_light);
        EXPECT_NEAR(pick.requests.respawn->slice.origin.x, k_pick.x, 1e-6);
        EXPECT_TRUE(pick.requests.respawn->hold_until_release);
    }
}

// A shootout fighter dies and waits for its turn: no held re-spawn, no spawn screen, no death
// prompt, and the spectator camera goes to the teammate now at the front of the line.
TEST_F(ShellSmokeTest, WaitingForAShootoutTurnWatchesTheTeamsFighter) {
    constexpr std::uint64_t k_teammate = 5;
    (void)frame(view(false), {keyDown(k_key_1)});
    (void)frame(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ASSERT_TRUE(frame(view(false), {press, release}).requests.respawn.has_value());
    (void)frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    auto const waiting = [this] {
        auto v = view(false);
        v->local.server_team = 1;
        v->local.bodiless_kind = ui::BodilessKind::k_waiting_turn;
        v->match.phase = MatchPhase::k_live;
        v->match.local_team = 1;
        v->match.shootout_lines[1] = {k_teammate, 42};
        PlayerState teammate;
        teammate.spawn.agent_id = k_teammate;
        teammate.spawn.team_id = 1;
        teammate.live.vitals.armor = 500;
        v->others =
            std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{teammate});
        return v;
    };
    for (int i = 0; i < 5; ++i) {
        ShellOutputs const out = frame(waiting());
        EXPECT_FALSE(out.requests.respawn.has_value()) << "frame " << i;
        EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing) << "frame " << i;
        EXPECT_FALSE(out.frame.death_prompt.has_value()) << "frame " << i;
        EXPECT_FALSE(out.labels.spawning_in_flight) << "frame " << i;
    }
    EXPECT_EQ(m_state.cameras.spectator_camera.target(), std::optional<std::uint64_t>{k_teammate});
}

// V, G, S through stepShell in play, with the default voice-menu key (V) and move-back key (S):
// one VoiceRequest in the S frame only, the menu shown while open, and S's gameplay action
// masked in the frame the menu took it, released after.
TEST_F(ShellSmokeTest, VoiceMenuVgsIssuesOneRequestAndMasksTheSelectingKey) {
    constexpr KeyCode k_g = 10;
    constexpr KeyCode k_s = 22;
    constexpr KeyCode k_v = 25;
    constexpr auto k_back = static_cast<std::size_t>(InputAction::k_move_back);
    m_bindings.voice_menu.keys[0] = k_v;
    for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
        m_bindings.voice_grid[i].keys[0] = k_key_a + (ui::k_voice_grid_letters[i] - 'A');
    }
    m_input_bindings.actions[k_back].keys[0] = k_s;
    m_state.screen.app_mode = AppMode::k_playing;
    ShellOutputs const settle = frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    ASSERT_FALSE(settle.labels.voice_menu.has_value());

    auto const tap = [](KeyCode key) {
        return std::vector<ShellEvent>{KeyEvent{key, true, false, 0},
                                       KeyEvent{key, false, false, 0}};
    };
    ShellOutputs const v = frame(view(true), tap(k_v));
    EXPECT_FALSE(v.requests.voice.has_value());
    ASSERT_TRUE(v.labels.voice_menu.has_value());

    ShellOutputs const g = frame(view(true), tap(k_g));
    EXPECT_FALSE(g.requests.voice.has_value());
    EXPECT_TRUE(g.labels.voice_menu.has_value());

    m_levels[k_back] = true;  // the sampled levels hold S in its frame
    ShellOutputs const s = frame(view(true), tap(k_s));
    ASSERT_TRUE(s.requests.voice.has_value());
    EXPECT_EQ(s.requests.voice->call,
              (VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_all, VoicePlacement::k_radio}));
    EXPECT_FALSE(s.labels.voice_menu.has_value());
    EXPECT_FALSE(s.controls.levels[k_back]) << "the key the menu took is masked in its frame";

    ShellOutputs const after = frame(view(true));
    EXPECT_FALSE(after.requests.voice.has_value());
    EXPECT_TRUE(after.controls.levels[k_back]) << "released keys reach gameplay again";
}

// --- the poll panel and the menu's poll entries -------------------------------------------------

class ShellPollTest : public ShellSmokeTest {
   protected:
    static constexpr KeyCode k_v = 25;
    static constexpr KeyCode k_y = k_key_a + ('Y' - 'A');
    static constexpr KeyCode k_n = k_key_a + ('N' - 'A');

    ShellPollTest() {
        m_bindings.voice_menu.keys[0] = k_v;
        m_state.screen.app_mode = AppMode::k_playing;
    }

    std::shared_ptr<SessionView> voteView() {
        auto v = view(true);
        v->poll.state.vote = VotePoll{"map drop (ctf)", 1, 0, 4, 3, PollBallot::k_none, 20'000};
        v->poll.received_at_ns = m_now_ns;
        return v;
    }

    static std::vector<ShellEvent> tap(KeyCode key) {
        return {KeyEvent{key, true, false, 0}, KeyEvent{key, false, false, 0}};
    }
};

TEST_F(ShellPollTest, ThePanelShowsWhileTheMenuIsClosedAndHidesWhileItIsOpen) {
    ShellOutputs const closed = frame(voteView());
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    ASSERT_TRUE(closed.labels.poll_panel.has_value());
    EXPECT_EQ(closed.labels.poll_panel->question, "map drop (ctf)");

    ShellOutputs const open = frame(voteView(), tap(k_v));
    ASSERT_TRUE(open.labels.voice_menu.has_value());
    EXPECT_FALSE(open.labels.poll_panel.has_value());
}

TEST_F(ShellPollTest, NoPollNoPanel) {
    ShellOutputs const out = frame(view(true));
    EXPECT_FALSE(out.labels.poll_panel.has_value());
}

TEST_F(ShellPollTest, TheOpenMenuListsTheBallotsWhileAVoteRuns) {
    (void)frame(voteView());
    ShellOutputs const open = frame(voteView(), tap(k_v));
    ASSERT_TRUE(open.labels.voice_menu.has_value());
    std::array<std::string, ui::k_voice_grid_size> grid_keys;
    for (std::size_t i = 0; i < grid_keys.size(); ++i) {
        grid_keys[i] = std::string(1, ui::k_voice_grid_letters[i]);
    }
    EXPECT_EQ(open.labels.voice_menu,
              ui::voiceMenuView(ui::k_voice_menu_root, {true, false, false}, grid_keys));
}

TEST_F(ShellPollTest, EachPollActionIsARequestWithAFreshId) {
    (void)frame(voteView());
    (void)frame(voteView(), tap(k_v));
    ShellOutputs const yes = frame(voteView(), tap(k_y));
    ASSERT_TRUE(yes.requests.poll.has_value());
    EXPECT_EQ(yes.requests.poll->action, PollAction::k_vote_yes);
    EXPECT_NE(yes.requests.poll->request_id, 0U);

    (void)frame(voteView(), tap(k_v));
    ShellOutputs const no = frame(voteView(), tap(k_n));
    ASSERT_TRUE(no.requests.poll.has_value());
    EXPECT_EQ(no.requests.poll->action, PollAction::k_vote_no);
    EXPECT_NE(no.requests.poll->request_id, 0U);
    EXPECT_NE(no.requests.poll->request_id, yes.requests.poll->request_id);
}

// The plan's smoke: a vote shows the panel, V Y casts one ballot, the vote ending hides the panel.
TEST_F(ShellPollTest, VoteYesFromTheMenuEndToEnd) {
    ShellOutputs const first = frame(voteView());
    EXPECT_TRUE(first.labels.poll_panel.has_value());
    EXPECT_FALSE(first.requests.poll.has_value());

    ShellOutputs const v = frame(voteView(), {KeyEvent{k_v, true, false, 0}});
    EXPECT_FALSE(v.requests.poll.has_value());
    ShellOutputs const y = frame(voteView(), {KeyEvent{k_y, true, false, 0}});
    ASSERT_TRUE(y.requests.poll.has_value());
    EXPECT_EQ(y.requests.poll->action, PollAction::k_vote_yes);
    EXPECT_FALSE(y.labels.voice_menu.has_value());

    ShellOutputs const held = frame(voteView());
    EXPECT_FALSE(held.requests.poll.has_value()) << "one request per action";
    EXPECT_TRUE(held.labels.poll_panel.has_value());

    ShellOutputs const over = frame(view(true));
    EXPECT_FALSE(over.labels.poll_panel.has_value());
}

// --- the voice menu's role page ------------------------------------------------------------------

class ShellVoiceRoleTest : public ShellSmokeTest {
   protected:
    static constexpr KeyCode k_v = 25;

    ShellVoiceRoleTest() {
        m_bindings.voice_menu.keys[0] = k_v;
        for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
            m_bindings.voice_grid[i].keys[0] = letterKey(ui::k_voice_grid_letters[i]);
            m_grid_keys[i] = std::string(1, ui::k_voice_grid_letters[i]);
        }
        m_state.screen.app_mode = AppMode::k_playing;
    }

    static KeyCode letterKey(char letter) { return k_key_a + static_cast<KeyCode>(letter - 'A'); }

    static std::vector<ShellEvent> tap(KeyCode key) {
        return {KeyEvent{key, true, false, 0}, KeyEvent{key, false, false, 0}};
    }

    // A live body on team 1 in `mode`, announced.
    std::shared_ptr<SessionView> modeView(ModeKind mode) {
        auto v = view(true);
        v->match.mode = mode;
        v->match.mode_announced = true;
        return v;
    }

    // Puts the funnel on team 1 with `role` picked.
    void pickTeamAndRole(std::optional<PlayerRole> role) {
        m_state.funnel.join_funnel.team = 1;
        m_state.funnel.join_funnel.role = role;
    }

    static bool hasRow(ui::VoiceMenuView const& view, char letter) {
        for (ui::VoiceMenuRow const& row : view.rows) {
            if (row.letter == letter) return true;
        }
        return false;
    }

    // A capper in CTF opens "VR", then the server forces it onto `forced_to` (a team, or
    // k_spectator_team without a body); returns that frame's outputs.
    ShellOutputs forceCapperWithRolePageOpen(std::uint8_t forced_to) {
        (void)frame(modeView(ModeKind::k_ctf));
        pickTeamAndRole(PlayerRole::k_capper);
        (void)frame(modeView(ModeKind::k_ctf), tap(k_v));
        (void)frame(modeView(ModeKind::k_ctf), tap(letterKey('R')));
        EXPECT_EQ(m_state.routing.voice_menu, std::optional<std::string>{"VR"});
        auto moved = modeView(ModeKind::k_ctf);
        moved->local.server_team = forced_to;
        moved->local.forced_team_moves = m_state.funnel.seen_forced_team_moves + 1;
        if (forced_to == k_spectator_team) moved->local.has_body = false;
        return frame(moved);
    }

    std::array<std::string, ui::k_voice_grid_size> m_grid_keys;
};

TEST_F(ShellVoiceRoleTest, AModeWithoutRolesOffersNoRolePage) {
    pickTeamAndRole(std::nullopt);
    (void)frame(modeView(ModeKind::k_tdm));
    ShellOutputs const open = frame(modeView(ModeKind::k_tdm), tap(k_v));
    ASSERT_TRUE(open.labels.voice_menu.has_value());
    ui::VoiceMenuAvailability none;
    EXPECT_EQ(open.labels.voice_menu, ui::voiceMenuView(ui::k_voice_menu_root, none, m_grid_keys));
    EXPECT_FALSE(hasRow(*open.labels.voice_menu, 'R'));
}

TEST_F(ShellVoiceRoleTest, AnUnpickedRoleInAModeWithRolesIsFlexWithoutARolePage) {
    (void)frame(modeView(ModeKind::k_ctf));
    pickTeamAndRole(std::nullopt);
    ShellOutputs const open = frame(modeView(ModeKind::k_ctf), tap(k_v));
    ASSERT_TRUE(open.labels.voice_menu.has_value());
    ui::VoiceMenuAvailability flex;
    flex.role = PlayerRole::k_flex;
    EXPECT_EQ(open.labels.voice_menu, ui::voiceMenuView(ui::k_voice_menu_root, flex, m_grid_keys));
    EXPECT_FALSE(hasRow(*open.labels.voice_menu, 'R'));
}

TEST_F(ShellVoiceRoleTest, APickedRoleOffersItsRolePage) {
    (void)frame(modeView(ModeKind::k_ctf));
    pickTeamAndRole(PlayerRole::k_defense);
    ShellOutputs const open = frame(modeView(ModeKind::k_ctf), tap(k_v));
    ASSERT_TRUE(open.labels.voice_menu.has_value());
    EXPECT_TRUE(hasRow(*open.labels.voice_menu, 'R'));
    ShellOutputs const role = frame(modeView(ModeKind::k_ctf), tap(letterKey('R')));
    ASSERT_TRUE(role.labels.voice_menu.has_value());
    EXPECT_EQ(m_state.routing.voice_menu, std::optional<std::string>{"VR"});
}

TEST_F(ShellVoiceRoleTest, AnOpenRolePageClosesWhenTheRoleBecomesFlex) {
    (void)frame(modeView(ModeKind::k_ctf));
    pickTeamAndRole(PlayerRole::k_capper);
    (void)frame(modeView(ModeKind::k_ctf), tap(k_v));
    (void)frame(modeView(ModeKind::k_ctf), tap(letterKey('R')));
    ASSERT_EQ(m_state.routing.voice_menu, std::optional<std::string>{"VR"});

    m_state.funnel.join_funnel.role = PlayerRole::k_flex;
    ShellOutputs const after = frame(modeView(ModeKind::k_ctf));
    EXPECT_FALSE(m_state.routing.voice_menu.has_value());
    EXPECT_FALSE(after.labels.voice_menu.has_value());
}

TEST_F(ShellVoiceRoleTest, AModeAnnouncedWithoutRolesClosesTheRolePageInThatFrame) {
    (void)frame(modeView(ModeKind::k_ctf));
    pickTeamAndRole(PlayerRole::k_capper);
    (void)frame(modeView(ModeKind::k_ctf), tap(k_v));
    (void)frame(modeView(ModeKind::k_ctf), tap(letterKey('R')));
    ASSERT_EQ(m_state.routing.voice_menu, std::optional<std::string>{"VR"});

    ShellOutputs const after = frame(modeView(ModeKind::k_tdm));
    EXPECT_FALSE(after.labels.voice_menu.has_value());
    EXPECT_FALSE(m_state.routing.voice_menu.has_value());
}

TEST_F(ShellVoiceRoleTest, AForcedMoveToAnotherTeamClosesTheRolePageInThatFrame) {
    ShellOutputs const after = forceCapperWithRolePageOpen(2);
    ASSERT_EQ(m_state.funnel.join_funnel.team, std::optional<std::uint8_t>{2});
    EXPECT_FALSE(m_state.funnel.join_funnel.role.has_value());
    EXPECT_FALSE(after.labels.voice_menu.has_value());
    EXPECT_FALSE(m_state.routing.voice_menu.has_value());
}

TEST_F(ShellVoiceRoleTest, AForcedMoveToSpectatorClosesTheRolePageInThatFrame) {
    ShellOutputs const after = forceCapperWithRolePageOpen(k_spectator_team);
    ASSERT_TRUE(m_state.funnel.join_funnel.watching);
    EXPECT_FALSE(m_state.funnel.join_funnel.role.has_value());
    EXPECT_FALSE(after.labels.voice_menu.has_value());
    EXPECT_FALSE(m_state.routing.voice_menu.has_value());
}

// The open Taunt page labels its A row with the short menu label, while the call it says chats
// the full line.
TEST_F(ShellVoiceRoleTest, TheTauntPageShowsTheShortLabelAndTheSaidCallChatsTheFullLine) {
    (void)frame(modeView(ModeKind::k_ctf));
    (void)frame(modeView(ModeKind::k_ctf), tap(k_v));
    ShellOutputs const taunt = frame(modeView(ModeKind::k_ctf), tap(letterKey('T')));
    ASSERT_TRUE(taunt.labels.voice_menu.has_value());
    VoiceCall const too_bad{VoiceLineId::k_too_bad, VoiceAudience::k_all, VoicePlacement::k_radio};
    bool found = false;
    for (ui::VoiceMenuRow const& row : taunt.labels.voice_menu->rows) {
        if (row.letter != 'A') continue;
        found = true;
        EXPECT_EQ(row.label, ui::voiceMenuLabel(too_bad));
    }
    EXPECT_TRUE(found);

    ShellOutputs const said = frame(modeView(ModeKind::k_ctf), tap(letterKey('A')));
    ASSERT_TRUE(said.requests.voice.has_value());
    EXPECT_EQ(said.requests.voice->call, too_bad);
    std::string const chat = ui::voiceChatText(said.requests.voice->call);
    EXPECT_NE(chat.find(voiceCallText(too_bad)), std::string::npos) << chat;
    EXPECT_NE(voiceCallText(too_bad), ui::voiceMenuLabel(too_bad));
}

// The plan's smoke: a capper in CTF presses V R W S 2 and issues one VoiceRequest of the timed
// route, back to front, to the team on the radio.
TEST_F(ShellVoiceRoleTest, ACapperSaysATimedRouteThroughTheMenu) {
    (void)frame(modeView(ModeKind::k_ctf));
    pickTeamAndRole(PlayerRole::k_capper);
    int requests = 0;
    for (char const letter : {'V', 'R', 'W', 'S'}) {
        ShellOutputs const out =
            frame(modeView(ModeKind::k_ctf), tap(letter == 'V' ? k_v : letterKey(letter)));
        requests += out.requests.voice.has_value() ? 1 : 0;
        EXPECT_TRUE(out.labels.voice_menu.has_value()) << letter;
    }
    EXPECT_EQ(m_state.routing.voice_menu, std::optional<std::string>{"VRWS"});
    ShellOutputs const two = frame(modeView(ModeKind::k_ctf), tap(KeyCode{k_key_1 + 1}));
    ASSERT_TRUE(two.requests.voice.has_value());
    EXPECT_EQ(requests, 0);
    EXPECT_EQ(two.requests.voice->call,
              (VoiceCall{VoiceLineId::k_grab_route, VoiceAudience::k_team, VoicePlacement::k_radio,
                         VoiceDirection::k_front, VoiceDirection::k_back, 2}));
    EXPECT_FALSE(two.labels.voice_menu.has_value());
    EXPECT_FALSE(frame(modeView(ModeKind::k_ctf)).requests.voice.has_value());
}

}  // namespace
}  // namespace unbound::shell
