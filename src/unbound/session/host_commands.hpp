/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The server-command executor of the GameHost-backed sessions (dedicated server, listen host).

#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

/// \brief Everything a GameHost-backed session thread owns that a server command may read or
///   change. Every reference member outlives the call; `active_map` points at `*owned_map` or at
///   the map the thread was started on.
struct HostCommandTarget {
    GameHost& host;
    std::vector<BotEntry>& roster;         ///< the session's bot roster, requested teams
    std::optional<GameMap>& owned_map;     ///< the copy a `/map` loaded, if any
    GameMap const*& active_map;            ///< the map bodies are placed on
    std::string& map_stem;                 ///< the active map's catalogue stem
    ModeRules& mode_rules;                 ///< the running rules
    ModeRules const& configured_rules;     ///< the rules the session was started with
    std::int32_t ctf_overtime_min;         ///< GameConfig::ctf_overtime_min
    RuleOverlay& rule_overlay;             ///< settings stored by command for the session's run
    std::string& running_preset;           ///< the running preset's name, empty for a plain mode
    MovementConstraint const& constraint;  ///< the session clamp bots are placed under
    std::mt19937& bot_rng;                 ///< the rng every bot placement draws from
    NanosecondI64 spawn_hold;              ///< every new bot's spawn hold
    char const* log_tag;                   ///< console prefix, e.g. "serve" or "net"
    replay::RecordingSession& replay;      ///< the session's recording
    replay::Fidelity replay_fidelity;      ///< the configured fidelity, reported in the status
};

/// \brief What executing one command did that the calling thread must react to.
struct HostCommandOutcome {
    bool world_rebuilt = false;  ///< the world was replaced (map, restart, mode)
    bool mode_changed = false;   ///< the mode rules changed and teams were reset
    bool ego_forced = false;     ///< k_ego_agent_id was moved by a /spec or /team
    bool ego_spectated = false;  ///< that move was to spectators
};

/// \brief Executes one drained command against a GameHost session, then refreshes
///   `host.setCommandSessionFacts(roster.size(), mapHostsSliceWars(*active_map))`,
///   `host.setRecordingStatus(replay.status().recording, replay_fidelity)` and
///   `host.setCommandRuleState(rule_overlay, running_preset)`.
/// \pre target.active_map is non-null; target.log_tag is a non-null, NUL-terminated string.
/// \detail The refresh runs after every command, whichever branch ran or failed. "The sender" is
///   `pending.from_agent`; a private line goes to it through `host.deliverPrivateChat`. By
///   command; "rebuild" means `host.changeMap(map_stem, *active_map, botsOnlyWorld(*active_map,
///   constraint, bot_rng, resolvedRoster(roster, mode_rules.team_count), spawn_hold))`, and "add
///   bots" means placing the entries with spawnBots(*active_map, Slice{}, constraint, bot_rng,
///   entries, spawn_hold, occupiedBy(host.state())), placing `resolvedRoster(entries,
///   mode_rules.team_count)` (each body on its entry's team resolved against the running mode,
///   as a rebuild does), then `host.addBot` for each body, the minted id written to its entry,
///   and the entry, with its requested team, appended to `roster`; an empty entry list adds
///   nothing.
///   - ChangeMapCommand{stem, mode, preset}: loads `resolveRuntimePath(mapPathForStem(stem))`.
///     - Flag-mode refusal: the candidate rules are computed first (with a mode,
///       `rulesForModeChange(...)` as below and the preset `preset.value_or("")`; without, the
///       `next` below and the running preset). When `flagModeRefusal(candidate rules, name,
///       loaded map's flag_modes, stem)` has a value (name: the candidate preset when non-empty,
///       else modeName(candidate kind)), nothing changes: no map, rules, preset, rebuild, team
///       reset or replay restart, and no flag is set. "[<log_tag>] map '<stem>' refused: <line>"
///       is printed and the refusal line alone answers the sender (host.replyToRequester:
///       privately, or broadcast when the sender cannot read it).
///     - On success: `owned_map` holds it, `active_map` points at it, and `map_stem = stem`.
///       The change lasts for this session only; nothing is written to the configuration.
///       With a mode, `mode_rules = rulesForModeChange(*mode, preset.value_or(""),
///       configured_rules, ctf_overtime_min, rule_overlay)`, `running_preset =
///       preset.value_or("")` and `host.setModeRules(mode_rules)`, before the rebuild. Without
///       a mode, `next = withRuleOverlay(mode_rules, rule_overlay)`; when `next != mode_rules`,
///       `mode_rules = next` and `host.setModeRules(mode_rules)` before the rebuild;
///       `running_preset` is kept. Then rebuild. With a mode (also when it equals the running
///       one), or without one when the overlay changed `mode_rules.team_count`,
///       `host.resetTeamsForNewMode()` follows and `mode_changed` is set. `world_rebuilt` is set;
///       "[<log_tag>] map changed to <stem>" is printed; then `restartReplayMap(replay, stem,
///       log_tag)` (a new map recording even when the stem is the current one).
///     - When the load throws a std::exception (a stem with no map file, an unreadable or
///       malformed file): "[<log_tag>] map '<stem>' failed to load: <what>" is printed and the
///       line "failed to load <stem>" answers the sender (host.replyToRequester). Nothing in the
///       target changes
///       (`rule_overlay` and `running_preset` included), no flag is set. A std::exception thrown
///       later in the success path (by the rebuild) takes the same report, with `owned_map`,
///       `active_map`, `map_stem` (and `mode_rules` and `running_preset` where they were set
///       above) already changed and no flag set.
///   - RestartCommand: rebuild; then `restartReplayMap(replay, map_stem, log_tag)`;
///     `world_rebuilt`.
///   - SetModeCommand{kind, preset}: `mode_rules`, `running_preset` and `setModeRules` as for a
///     ChangeMapCommand with a mode (`kind` as the mode), rebuild,
///     `resetTeamsForNewMode()`, then `restartReplayMap(replay, map_stem, log_tag)`;
///     `world_rebuilt` and `mode_changed`. First, when `flagModeRefusal(rules, name,
///     active_map->flag_modes, map_stem)` has a value for the rules and preset the change would
///     set (name: `preset` when non-empty, else modeName(kind)), nothing changes (no rules,
///     preset, rebuild, team reset or replay restart, no flag set); "[<log_tag>] mode '<name>'
///     refused: <line>" is printed and the refusal line alone goes privately to the sender.
///   - SpawnBotsCommand: add bots for `withinBotCap(newBotEntries(command), roster.size())`.
///     When that cut any entry, the private line `botLimitLine(<roster size before>)` goes to
///     the sender (at the cap with a count of at least 1: nothing is added and the line is sent;
///     with a count <= 0 there are no entries, nothing is cut and no line is sent).
///   - KickCommand{agent_id}: `host.kickAgent(agent_id)`. When it returns true, the agent's
///     roster entry (if any) is erased; when it returns false (no such agent), nothing changes and
///     the private line `k_kick_gone_line` goes to the sender.
///   - KickBanCommand{agent_id}: `host.kickBan(agent_id)`; k_kicked: the private line "kicked,
///     not banned: no player uid" to the sender; k_banned, k_gone: no line. The roster is
///     untouched (only joiners are kickbanned).
///   - MuteCommand{agent_id, muted}: `host.setMuted(agent_id, muted)` (its broadcast is the
///     announcement; no private line).
///   - SpectateCommand{agent_id}: `ego_forced = ego_spectated = host.forceSpectate(agent_id) &&
///     agent_id == k_ego_agent_id`; the roster is untouched.
///   - MoveTeamCommand{agent_id, team}:
///     - for an id without a roster entry (the ego, a joined player, or no agent at all),
///       `ego_forced = host.forceTeam(agent_id, team) && agent_id == k_ego_agent_id`; the roster
///       is untouched; when forceTeam returns false, the private line `moveRefusedLine(team)`
///       goes to the sender;
///     - for a roster bot, its entry is erased, `host.kickAgent(agent_id)` runs (its result
///       ignored), and one bot of the same suit is added with requested team `team` under a
///       newly minted id; the roster size is unchanged and no flag is set.
///   - RecordCommand{action, fidelity}:
///     - k_start gives "recording to <name>" (`replay.start(fidelity, nowUnixSeconds())`), or
///       "recording failed: <what>" when that throws a std::exception;
///     - k_stop gives "saved <name>" when `replay.stop()` returned a name, else (nothing was
///       recording) no line.
///     A line is printed as "[<log_tag>] <line>" and sent privately (chat-sanitized) to the
///     sender.
///   - ForfeitCommand: `host.requestForfeit(agent_id)` (result ignored). ReadyCommand:
///     `host.toggleReady(agent_id)`. ForceReadyCommand: `host.forceReady(agent_id)`. No flag is
///     set.
///   - SetRuleSettingCommand{key, value}: a key findRuleSetting does not know or a value
///     outside its row's [min, max]: nothing. Otherwise `rule_overlay[key] = value` and
///     `host.broadcastServerLine(ruleSettingStoredLine(key, value))`; nothing is rebuilt and no
///     flag is set (the value takes effect at the next ChangeMapCommand or SetModeCommand).
///   - CallVoteCommand, CastVoteCommand: nothing (GameHost runs votes before queuing what they
///     decide); no flag is set.
HostCommandOutcome executeHostCommand(HostCommandTarget& target, PendingCommand const& pending);

}  // namespace unbound
