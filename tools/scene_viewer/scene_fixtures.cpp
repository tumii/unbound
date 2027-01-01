/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_fixtures.hpp"

#include <algorithm>
#include <set>
#include <string>
#include <utility>

#include "src/unbound/shell/hud_weapon_keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/ui/shootout_line.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/state/match_counts.hpp"

namespace unbound::tools {

std::string sceneAgentName(SceneScript const& script, PlayerState const& agent) {
    std::uint64_t const id = agent.spawn.agent_id;
    if (id < script.agents.size() && script.agents[id].name.has_value()) {
        return *script.agents[id].name;
    }
    return std::string(botDisplayName(agent.spawn.suit_type));
}

MatchEventData sceneMatchEvent(SceneMatchBanner banner, std::uint8_t ego_team) {
    constexpr std::uint64_t k_ego = 0;
    constexpr std::uint64_t k_rival = 1;
    std::uint8_t const other = ego_team == 1 ? 2 : 1;
    MatchEventData event;
    event.round_index = k_scene_match_round_index;
    auto const set = [&event](MatchEventKind kind, std::uint64_t subject, std::uint64_t other_agent,
                              std::uint8_t winner) {
        event.kind = kind;
        event.subject_agent = subject;
        event.other_agent = other_agent;
        event.winner_team = winner;
    };
    switch (banner) {
        case SceneMatchBanner::k_round_start:
            set(MatchEventKind::k_round_start, k_ego, k_rival, 0);
            break;
        case SceneMatchBanner::k_round_won:
            set(MatchEventKind::k_round_end, k_ego, 0, ego_team);
            break;
        case SceneMatchBanner::k_round_lost:
            set(MatchEventKind::k_round_end, k_rival, 0, other);
            break;
        case SceneMatchBanner::k_round_draw:
            set(MatchEventKind::k_round_end, 0, 0, 0);
            break;
        case SceneMatchBanner::k_match_won:
            set(MatchEventKind::k_match_end, k_ego, 0, ego_team);
            break;
        case SceneMatchBanner::k_match_lost:
            set(MatchEventKind::k_match_end, k_rival, 0, other);
            break;
        case SceneMatchBanner::k_up_next:
            set(MatchEventKind::k_up_next, k_ego, 0, ego_team);
            break;
        case SceneMatchBanner::k_eliminated:
            set(MatchEventKind::k_elimination, k_ego, k_rival, 0);
            break;
        case SceneMatchBanner::k_opponent_down:
            set(MatchEventKind::k_elimination, k_rival, k_ego, 0);
            break;
        case SceneMatchBanner::k_overtime:
            set(MatchEventKind::k_overtime, 0, 0, 0);
            break;
        case SceneMatchBanner::k_go:
            set(MatchEventKind::k_countdown, 0, 0, 0);
            break;
    }
    return event;
}

MatchViewState sceneMatchView(SceneScript const& script, WorldState const& world) {
    MatchViewState match;
    ModeRules const rules = rulesFor(script.match_mode);
    match.mode = script.match_mode;
    match.phase = script.match_phase;
    match.round_based = rules.life == LifeKind::k_round_based;
    match.team_count = rules.team_count;
    match.phase_remaining_ns = k_scene_match_remaining_ns;
    match.round_index = k_scene_match_round_index;
    if (match.team_count >= 1) match.team_scores[1] = 1;
    match.local_agent_id = 0;
    match.local_team = static_cast<std::uint8_t>(script.agents[0].team);
    if (match.mode == ModeKind::k_shootout && match.phase != MatchPhase::k_warmup) {
        for (std::uint8_t team = 1; team <= 2; ++team) {
            std::vector<std::uint64_t>& line = match.shootout_lines[team];
            for (PlayerState const& agent : world.agents) {
                if (agent.spawn.team_id == team) line.push_back(agent.spawn.agent_id);
            }
            std::sort(line.begin(), line.end());
        }
    }
    if (script.match_banner.has_value()) {
        match.events.push_back(MatchEventTag{
            .event = sceneMatchEvent(*script.match_banner, match.local_team), .received_at_ns = 0});
    }
    return match;
}

namespace {

/// \brief Gives `row` the wide numbers of the large scoreboard's scenes, in `mode`.
void widenScoreRow(ScoreRow* row, ModeKind mode) {
    row->kills = 188;
    row->deaths = 176;
    row->damage_dealt = 288'888;
    row->damage_taken = 266'666;
    row->captures = 28;
    row->returns = 148;
    row->score += 1'288'000;
    row->counts = MatchCounts{.midairs = 128,
                              .assists = 166,
                              .capture_assists = 26,
                              .grabs = 138,
                              .carrier_kills = 108,
                              .carrier_assists = 118,
                              .spotted_carriers = 158};
    if (modeHasRoles(mode)) row->role = PlayerRole::k_on_flag;
}

}  // namespace

std::vector<ScoreRow> sceneScoreRows(
    SceneScript const& script, WorldState const& world,
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& shootout_lines) {
    std::vector<ScoreRow> rows;
    std::set<std::uint8_t> teams;
    for (PlayerState const& agent : world.agents) {
        ScoreRow row;
        row.name = sceneAgentName(script, agent);
        row.team_id = agent.spawn.team_id;
        row.score = static_cast<std::int64_t>(agent.spawn.agent_id);
        row.line_position =
            ui::shootoutLinePosition(shootout_lines, agent.spawn.team_id, agent.spawn.agent_id);
        rows.push_back(std::move(row));
        teams.insert(agent.spawn.team_id);
    }
    for (std::uint8_t const team : teams) {
        ScoreRow row;
        row.name = script.scoreboard_large ? "Departed_With_A_Long_Name_000001" : "left_the_match";
        row.team_id = team;
        row.present = false;
        rows.push_back(std::move(row));
    }
    if (script.scoreboard_large) {
        for (ScoreRow& row : rows) widenScoreRow(&row, script.match_mode);
    }
    return rows;
}

std::vector<ScoreRow> sceneScoreRows(WorldState const& world) {
    return sceneScoreRows(SceneScript{}, world, {});
}

SpectatorList sceneSpectatorList(SceneSpectators const& spectators) {
    SpectatorList list;
    list.total = static_cast<std::uint8_t>(spectators.count);
    int const named = std::min(spectators.count, k_scene_spectator_names_max);
    for (int i = 1; i <= named; ++i) {
        std::string const number = std::to_string(i);
        list.names.push_back("Spectator_With_A_Long_Name_" + std::string(3 - number.size(), '0') +
                             number);
    }
    return list;
}

DeathPromptView sceneDeathPrompt(SceneDeathPrompt const& prompt, bool blink,
                                 GameConfig const& config, int width, int height,
                                 std::int64_t now_ns) {
    app::ScreenRect const rect = app::spawnButtonRect(width, height);
    return DeathPromptView{
        .respawn_key = app::bindingKeyLabel(config.bind_respawn),
        .map_key = app::bindingKeyLabel(config.bind_map),
        .timer_text = app::deathPromptTimerText(prompt.hold_left_ms * 1'000'000 * ns, prompt.ready),
        .visible = app::deathPromptVisible(blink, now_ns),
        .x = rect.x,
        .y = rect.y,
        .width = rect.width,
        .height = rect.height};
}

std::shared_ptr<profile::LiveProfile const> sceneLiveProfile(std::string const& thread_name) {
    auto live = std::make_shared<profile::LiveProfile>();
    live->summary.thread_name = thread_name;
    live->summary.frames = 240;
    live->summary.budget_ns = 8'333'333;
    live->summary.over_budget = 3;
    live->summary.slow_frames = 1;
    live->summary.frame = profile::DurationStats{5'200.0, 5'000.0, 7'400.0, 8'900.0, 12'100.0};
    live->summary.scopes = {
        profile::ScopeSummary{.name = "frame",
                              .depth = 0,
                              .calls = 240,
                              .frames_with = 240,
                              .total_ns = 1'248'000'000,
                              .share = 1.0,
                              .per_frame = live->summary.frame},
        profile::ScopeSummary{
            .name = "draw",
            .depth = 1,
            .calls = 240,
            .frames_with = 240,
            .total_ns = 816'000'000,
            .share = 0.65,
            .per_frame = profile::DurationStats{3'400.0, 3'300.0, 4'800.0, 5'900.0, 8'200.0}},
        profile::ScopeSummary{
            .name = "hud",
            .depth = 1,
            .calls = 240,
            .frames_with = 240,
            .total_ns = 192'000'000,
            .share = 0.15,
            .per_frame = profile::DurationStats{800.0, 780.0, 1'100.0, 1'400.0, 2'000.0}}};
    live->recent_frame_ms = {5.0f, 5.2f,  4.9f, 6.1f, 5.3f, 8.9f, 5.0f, 4.8f,
                             5.4f, 12.1f, 5.1f, 5.0f, 5.2f, 4.9f, 5.5f, 5.0f};
    return live;
}

}  // namespace unbound::tools
