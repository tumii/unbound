/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Local play's server commands: the executor over the in-process GameServer, and the local
// answers to commands local play does not run.

#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/chat_commands.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

/// \brief Everything of local play's thread that a server command may read or change. Every
///   reference member outlives the call; `active_map` points at `*owned_map` or at the map the
///   thread was started on.
struct LocalCommandTarget {
    GameServer& server;
    std::vector<BotEntry>& roster;         ///< the session's bot roster, requested teams
    std::optional<GameMap>& owned_map;     ///< the copy a `/map` loaded, if any
    GameMap const*& active_map;            ///< the map bodies are placed on
    std::string& loaded_map_name;          ///< the active map's catalogue path (SessionInfo)
    ModeRules& mode_rules;                 ///< the running rules
    ModeRules const& configured_rules;     ///< the rules the session was started with
    std::int32_t ctf_overtime_min;         ///< GameConfig::ctf_overtime_min
    RuleOverlay& rule_overlay;             ///< settings stored by command for the session's run
    std::string& running_preset;           ///< the running preset's name, empty for a plain mode
    MovementConstraint const& constraint;  ///< the session clamp bots are placed under
    std::mt19937& bot_rng;                 ///< the session's bot placement generator
    NanosecondI64 spawn_hold;              ///< every new bot's spawn hold
};

/// \brief What one local command did that the thread must react to, applied in field order.
struct LocalCommandOutcome {
    bool mode_changed = false;       ///< the mode rules changed and the ego was made a spectator
    bool world_rebuilt = false;      ///< `server.resetWorld` ran with a bots-only world
    bool ego_forced = false;         ///< `/spec` or `/team` moved k_ego_agent_id
    bool ego_watching = false;       ///< with ego_forced: the ego now watches by choice
    std::vector<std::string> lines;  ///< server lines for the chat overlay, in order
};

/// \brief Executes one command against local play's in-process server.
/// \pre target.active_map is non-null.
/// \detail "Rebuild" means `server.resetWorld(*active_map, botsOnlyWorld(*active_map,
///   constraint, bot_rng, resolvedRoster(roster, mode_rules.team_count), spawn_hold))` and
///   `world_rebuilt`. "Mode" means `mode_rules = rulesForModeChange(kind, preset.value_or(""),
///   configured_rules, ctf_overtime_min, rule_overlay)`, `running_preset = preset.value_or("")`,
///   `server.setModeRules(mode_rules)`, `server.assignSpectator(k_ego_agent_id)` and
///   `mode_changed`. "Add bots" means placing `entries` with
///   spawnBots(*active_map, Slice{}, constraint, bot_rng, entries, spawn_hold,
///   occupiedBy(server.state())), placing `resolvedRoster(entries, mode_rules.team_count)` (each
///   body on its entry's team resolved against the running mode, as a rebuild does), then for
///   each placed body `server.addAgent`, `server.assignTeam(id, team)` with the resolved team
///   when it is not 0 (its result ignored), and appending the entry, with its requested team and
///   new id, to `roster`.
///   - ChangeMapCommand{stem, mode, preset}: loads `resolveRuntimePath(mapPathForStem(stem))`.
///     - Flag-mode refusal: the candidate rules are computed first (with a mode, as the mode
///       steps would set them, with the preset `preset.value_or("")`; without, the `next` below
///       and the running preset). When `flagModeRefusal(candidate rules, name, loaded map's
///       flag_modes, stem)` has a value (name: the candidate preset when non-empty, else
///       modeName(candidate kind)), nothing changes (no map, rules, preset, rebuild or spectator
///       move), no outcome flag is set, and the refusal line is the only line.
///     - On success: `owned_map` holds it, `active_map` points at it, `loaded_map_name =
///       mapPathForStem(stem)`. With a mode (also one equal to the running mode), the mode
///       steps. Without a mode, `next = withRuleOverlay(mode_rules, rule_overlay)`; when `next !=
///       mode_rules`, `mode_rules = next` and `server.setModeRules(mode_rules)`, and when that
///       changed `team_count` also `server.assignSpectator(k_ego_agent_id)` and `mode_changed`;
///       `running_preset` is kept. Then rebuild, and "[session] map changed to <stem>" is printed
///       to stdout. No lines.
///     - On a load failure (any std::exception): only the line "failed to load <stem>: <what>";
///       nothing else changes (`rule_overlay` and `running_preset` included).
///   - RestartCommand: rebuild.
///   - SetModeCommand{kind, preset}: the mode steps, then rebuild. First, when
///     `flagModeRefusal(rules, name, active_map->flag_modes, stemOfMapPath(loaded_map_name))`
///     has a value for the rules and preset the mode steps would set (name: `preset` when
///     non-empty, else modeName(kind)), nothing changes, no outcome flag is set, and the refusal
///     line is the only line.
///   - SetRuleSettingCommand{key, value}: a key findRuleSetting does not know or a value outside
///     its row's [min, max]: nothing. Otherwise `rule_overlay[key] = value` and the line
///     `ruleSettingStoredLine(key, value)`; nothing is rebuilt and no flag is set.
///   - SpawnBotsCommand: add bots for `withinBotCap(newBotEntries(command), roster.size())`. When
///     any entry was cut, the line `botLimitLine(<roster size before>)`.
///   - KickCommand{agent_id}: for an id with a roster entry that is not k_ego_agent_id,
///     `server.removeAgent(agent_id)` and the entry is erased; otherwise (the ego, an id with no
///     roster entry) nothing changes and the line `k_kick_gone_line`.
///   - SpectateCommand{agent_id}: for k_ego_agent_id, `server.assignSpectator`, and `ego_forced`
///     with `ego_watching` true and the line "you were moved to spectators"; for any other id
///     nothing.
///   - MoveTeamCommand{agent_id, team}:
///     - for a roster bot, its entry is erased, `server.removeAgent(agent_id)` runs, and one bot
///       of the same suit is added on `team` (under a new id, at the roster's end);
///     - for k_ego_agent_id, when `server.assignTeam(k_ego_agent_id, team)` returns true,
///       `ego_forced` with `ego_watching` false and the line "you were moved to " +
///       teamDisplayName(team);
///     - otherwise (a refused assignTeam, an id that is neither) nothing changes and the line
///       `moveRefusedLine(team)`.
///   - ForfeitCommand{agent_id}: when `server.forfeit(agent_id)` returns false, the line
///     k_forfeit_refused_line; when it returns true, nothing more.
///   - Every other command (record, ready, force ready, call vote, cast vote, kickban, mute):
///     nothing (local play has no joiner to kickban or mute).
///     localCommandReply keeps them from being queued, except a RecordCommand of a recording
///     session, which runPhysicsThread runs with runRecordCommand instead of this function.
[[nodiscard]] LocalCommandOutcome executeLocalCommand(LocalCommandTarget& target,
                                                      ServerCommand const& command);

/// \brief The line local play answers to a command that would start shootout.
inline constexpr std::string_view k_local_shootout_refused_line =
    "local play does not run shootout";

/// \brief Whether local play runs mode `kind`: false exactly for k_shootout (its fighters are
///   spawned only by a hosted game, and bots never join a shootout line), true for every other
///   ModeKind. Pure.
[[nodiscard]] constexpr bool localPlayRunsMode(ModeKind kind) {
    return kind != ModeKind::k_shootout;
}

/// \brief `reply` as local play answers it. Local play has no ready check and no other voter, and
///   records only when `records`:
///   - RecordCommand: with `records`, `reply` unchanged; without it, lines
///     {"local play does not record"}, no command.
///   - ReadyCommand or ForceReadyCommand: lines {"local play starts without ready"}, no
///     command.
///   - CallVoteCommand: lines {"vote passed: " + question}, and the command becomes the vote's
///     proposal (any `VoteProposal` alternative: ChangeMap, SetMode, Restart, Kick, KickBan, Mute,
///     Spectate, MoveTeam or SetRuleSetting).
///   - CastVoteCommand: lines {"no vote is running"}, no command.
///   - Any other command, or none: `reply` unchanged.
///   Then a command (a vote's proposal included) that starts a mode local play does not run
///   (`localPlayRunsMode` false: a SetModeCommand of that kind, or a ChangeMapCommand whose
///   `mode` is set to it): lines {std::string(k_local_shootout_refused_line)}, no command.
///   In every rewritten case the reply's previous lines are replaced, not kept. `records` affects
///   only a RecordCommand. Pure.
[[nodiscard]] CommandReply localCommandReply(CommandReply reply, bool records = false);

/// \brief The line a tutorial session answers to any command that would change the session.
inline constexpr std::string_view k_tutorial_command_refused_line = "not in the tutorial";

/// \brief `reply` as a tutorial session answers it: the tutorial's team, mode, map and roster are
///   the director's, so no command runs.
/// \detail Applied after localCommandReply. With a command (any ServerCommand alternative): lines
///   {std::string(k_tutorial_command_refused_line)} and no command; the previous lines are
///   replaced, not kept (so a vote's "vote passed: ..." line is gone too). Without a command
///   (listings, /help, usage and refusal lines, and the lines localCommandReply already answered
///   for /record, /ready and /n): `reply` unchanged. Pure.
[[nodiscard]] CommandReply tutorialCommandReply(CommandReply reply);

}  // namespace unbound
