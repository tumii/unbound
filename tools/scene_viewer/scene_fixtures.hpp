/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "tools/scene_viewer/scene_script.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/spectator_list.hpp"
#include "unbound/state/world.hpp"

// The UI fixtures scene_viewer draws on request: data a scene cannot reach by stepping the world,
// built pure so it is testable without SDL, ImGui or a GPU.
namespace unbound::tools {

/// \brief The round index the staged match and its event carry.
inline constexpr std::uint32_t k_scene_match_round_index = 2;
/// \brief The staged phase clock.
inline constexpr std::int64_t k_scene_match_remaining_ns = 260'000'000'000;

/// \brief The display name of `agent` in the scene: `script.agents[id].name` when
///   `id = agent.spawn.agent_id` indexes `script.agents` and that name is set, else
///   `botDisplayName(agent.spawn.suit_type)`. Pure.
[[nodiscard]] std::string sceneAgentName(SceneScript const& script, PlayerState const& agent);

/// \brief The match event `banner` stages for an ego with agent id 0 on team `ego_team`. Pure.
/// \detail With rival = agent id 1 and other = 2 when `ego_team` is 1, else 1; (kind, subject,
///   other agent, winner team):
///   k_round_start (k_round_start, 0, 1, 0); k_round_won (k_round_end, 0, 0, ego_team);
///   k_round_lost (k_round_end, 1, 0, other); k_round_draw (k_round_end, 0, 0, 0);
///   k_match_won (k_match_end, 0, 0, ego_team); k_match_lost (k_match_end, 1, 0, other);
///   k_up_next (k_up_next, 0, 0, ego_team); k_eliminated (k_elimination, 0, 1, 0);
///   k_opponent_down (k_elimination, 1, 0, 0); k_overtime (k_overtime, 0, 0, 0);
///   k_go (k_countdown, 0, 0, 0). `round_index` is k_scene_match_round_index, `detail` 0 and
///   `value` 0 in every one.
[[nodiscard]] MatchEventData sceneMatchEvent(SceneMatchBanner banner, std::uint8_t ego_team);

/// \brief The match state `--match` stages over `world`. Pure.
/// \pre `script.agents` is not empty (every parsed script has the ego).
/// \detail `mode` = `script.match_mode`; `phase` = `script.match_phase`; `round_based` and
///   `team_count` from `rulesFor(mode)` (round based: `life == LifeKind::k_round_based`);
///   `phase_remaining_ns` = k_scene_match_remaining_ns; `round_index` =
///   k_scene_match_round_index; `team_scores[1]` = 1 when `team_count >= 1`, every other score
///   0; `local_agent_id` = 0; `local_team` = `script.agents[0].team`.
///   `shootout_lines`: in k_shootout outside warmup, for teams 1 and 2 the agent ids of
///   `world.agents` on that team in ascending id; every line empty in warmup and in every other
///   mode. `events`: with `script.match_banner` exactly one tag, `sceneMatchEvent(banner,
///   local_team)` received at 0 ns; else empty. Every other field keeps `MatchViewState`'s
///   default.
[[nodiscard]] MatchViewState sceneMatchView(SceneScript const& script, WorldState const& world);

/// \brief The `--scoreboard` rows: one present row per agent of `world` in `world.agents` order
///   (name `sceneAgentName`, its team, the agent id as a distinct score so the rows order
///   deterministically, `line_position` = `ui::shootoutLinePosition(shootout_lines, team, agent
///   id)`), then one absent row per team that has agents (`present == false`, name
///   "left_the_match", line_position 0), lowest team first, so the grey row is on the board.
///   Empty `world`: empty. Pure.
/// \detail With `script.scoreboard_large` every row, the absent ones too, also carries wide
///   numbers: kills and deaths of three digits, damage dealt and taken of six, a score of seven
///   (a different one per agent), every other count of two or three, the role k_on_flag in a
///   mode with roles; and an absent row's name is k_scene_name_max_bytes long. Without it every
///   number but the score is 0 and no row has a role.
[[nodiscard]] std::vector<ScoreRow> sceneScoreRows(
    SceneScript const& script, WorldState const& world,
    std::array<std::vector<std::uint64_t>, k_max_teams + 1> const& shootout_lines);

/// \brief `sceneScoreRows(SceneScript{}, world, {})`: every name `botDisplayName`, every
///   `line_position` 0. Pure.
[[nodiscard]] std::vector<ScoreRow> sceneScoreRows(WorldState const& world);

/// \brief The names `sceneSpectatorList` gives at most: k_max_listed_spectators
///   (net/spectator_message.hpp), which the viewer cannot include.
inline constexpr int k_scene_spectator_names_max = 32;

/// \brief The `--scoreboard-spectators` list: `total` = `spectators.count`, and the names
///   "Spectator_With_A_Long_Name_001", "..._002" and on, one per person up to the first
///   k_scene_spectator_names_max. Pure.
/// \pre 0 <= spectators.count <= k_scene_spectators_max.
[[nodiscard]] SpectatorList sceneSpectatorList(SceneSpectators const& spectators);

/// \brief The K/M prompt on a `width` x `height` screen at `now_ns`.
/// \detail Keys from `config`'s `bind_respawn` and `bind_map` (`bindingKeyLabel`,
///   `shell/hud_weapon_keys.hpp`); timer from `app::deathPromptTimerText`; `visible =
///   app::deathPromptVisible(blink, now_ns)`; rect from `app::spawnButtonRect`. Pure.
/// \pre width > 0 && height > 0.
[[nodiscard]] DeathPromptView sceneDeathPrompt(SceneDeathPrompt const& prompt, bool blink,
                                               GameConfig const& config, int width, int height,
                                               std::int64_t now_ns);

/// \brief A canned live profile named `thread_name`: fixed frames, budget, scope rows and recent
///   frame times, independent of the clock, so two runs draw byte-identical shots. Never null.
///   Pure.
[[nodiscard]] std::shared_ptr<profile::LiveProfile const> sceneLiveProfile(
    std::string const& thread_name);

}  // namespace unbound::tools
