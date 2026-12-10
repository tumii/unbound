/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/host_commands.hpp"

#include <array>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <optional>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/platform/paths.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_replay.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

namespace {

/// \brief Places `entries` (their teams resolved against the running mode's team_count) against
///   the host's current world and adds each as a bot, writing the minted ids back and appending
///   the entries, with their requested teams, to the roster.
void addRosterBots(HostCommandTarget& target, std::vector<BotEntry> entries) {
    std::vector<SpawnPoint> const occupied = occupiedBy(target.host.state());
    std::vector<PlayerState> const bodies = spawnBots(
        *target.active_map, Slice{}, target.constraint, target.bot_rng,
        resolvedRoster(entries, target.mode_rules.team_count), target.spawn_hold, occupied);
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        entries[i].agent_id = target.host.addBot(bodies[i]);
        target.roster.push_back(entries[i]);
    }
}

/// \brief Rebuilds the bots-only world on the active map and restarts the match on it.
void rebuildOnActiveMap(HostCommandTarget& target) {
    target.host.changeMap(target.map_stem, *target.active_map,
                          botsOnlyWorld(*target.active_map, target.constraint, target.bot_rng,
                                        resolvedRoster(target.roster, target.mode_rules.team_count),
                                        target.spawn_hold));
}

/// \brief The name a flag-mode refusal quotes: `preset` when non-empty, else
///   modeName(rules.kind).
std::string refusalModeName(std::string const& preset, ModeRules const& rules) {
    return preset.empty() ? std::string(modeName(rules.kind)) : preset;
}

}  // namespace

HostCommandOutcome executeHostCommand(HostCommandTarget& target, PendingCommand const& pending) {
    HostCommandOutcome outcome;
    std::visit(
        [&](auto const& command) {
            using Command = std::decay_t<decltype(command)>;
            if constexpr (std::is_same_v<Command, ChangeMapCommand>) {
                try {
                    GameMap candidate =
                        loadMap(platform::resolveRuntimePath(mapPathForStem(command.stem)));
                    bool reset_teams = command.mode.has_value();
                    ModeRules next = target.mode_rules;
                    std::string next_preset = target.running_preset;
                    if (command.mode) {
                        next = rulesForModeChange(*command.mode, command.preset.value_or(""),
                                                  target.configured_rules, target.ctf_overtime_min,
                                                  target.rule_overlay);
                        next_preset = command.preset.value_or("");
                    } else {
                        next = withRuleOverlay(target.mode_rules, target.rule_overlay);
                    }
                    if (std::optional<std::string> refusal =
                            flagModeRefusal(next, refusalModeName(next_preset, next),
                                            candidate.flag_modes, command.stem)) {
                        std::printf("[%s] map '%s' refused: %s\n", target.log_tag,
                                    command.stem.c_str(), refusal->c_str());
                        std::array<std::string, 1> const line{std::move(*refusal)};
                        target.host.replyToRequester(pending.from_agent, line);
                        return;
                    }
                    dropSkyboxPixels(candidate);
                    target.owned_map = std::move(candidate);
                    target.active_map = &*target.owned_map;
                    target.map_stem = command.stem;
                    if (command.mode) {
                        target.mode_rules = next;
                        target.running_preset = next_preset;
                        target.host.setModeRules(target.mode_rules);
                    } else if (next != target.mode_rules) {
                        reset_teams = next.team_count != target.mode_rules.team_count;
                        target.mode_rules = next;
                        target.host.setModeRules(target.mode_rules);
                    }
                    rebuildOnActiveMap(target);
                    if (reset_teams) {
                        target.host.resetTeamsForNewMode();
                        outcome.mode_changed = true;
                    }
                    outcome.world_rebuilt = true;
                    std::printf("[%s] map changed to %s\n", target.log_tag, command.stem.c_str());
                    restartReplayMap(target.replay, command.stem, target.log_tag);
                } catch (std::exception const& e) {
                    std::printf("[%s] map '%s' failed to load: %s\n", target.log_tag,
                                command.stem.c_str(), e.what());
                    std::array<std::string, 1> const line{"failed to load " + command.stem};
                    target.host.replyToRequester(pending.from_agent, line);
                }
            } else if constexpr (std::is_same_v<Command, RestartCommand>) {
                rebuildOnActiveMap(target);
                restartReplayMap(target.replay, target.map_stem, target.log_tag);
                outcome.world_rebuilt = true;
            } else if constexpr (std::is_same_v<Command, SetModeCommand>) {
                ModeRules const next = rulesForModeChange(
                    command.kind, command.preset.value_or(""), target.configured_rules,
                    target.ctf_overtime_min, target.rule_overlay);
                std::string const next_preset = command.preset.value_or("");
                std::string const name = refusalModeName(next_preset, next);
                if (std::optional<std::string> refusal = flagModeRefusal(
                        next, name, target.active_map->flag_modes, target.map_stem)) {
                    std::printf("[%s] mode '%s' refused: %s\n", target.log_tag, name.c_str(),
                                refusal->c_str());
                    std::array<std::string, 1> const line{std::move(*refusal)};
                    target.host.deliverPrivateChat(pending.from_agent, line);
                    return;
                }
                target.mode_rules = next;
                target.running_preset = next_preset;
                target.host.setModeRules(target.mode_rules);
                rebuildOnActiveMap(target);
                target.host.resetTeamsForNewMode();
                restartReplayMap(target.replay, target.map_stem, target.log_tag);
                outcome.world_rebuilt = true;
                outcome.mode_changed = true;
            } else if constexpr (std::is_same_v<Command, SpawnBotsCommand>) {
                bool truncated = false;
                std::size_t const present = target.roster.size();
                addRosterBots(target, withinBotCap(newBotEntries(command), present, &truncated));
                if (truncated) {
                    std::array<std::string, 1> const line{botLimitLine(present)};
                    target.host.deliverPrivateChat(pending.from_agent, line);
                }
            } else if constexpr (std::is_same_v<Command, KickCommand>) {
                if (target.host.kickAgent(command.agent_id)) {
                    auto const entry = rosterEntry(&target.roster, command.agent_id);
                    if (entry != target.roster.end()) target.roster.erase(entry);
                } else {
                    std::array<std::string, 1> const line{std::string(k_kick_gone_line)};
                    target.host.deliverPrivateChat(pending.from_agent, line);
                }
            } else if constexpr (std::is_same_v<Command, KickBanCommand>) {
                if (target.host.kickBan(command.agent_id) == GameHost::KickBanResult::k_kicked) {
                    std::array<std::string, 1> const line{"kicked, not banned: no player uid"};
                    target.host.deliverPrivateChat(pending.from_agent, line);
                }
            } else if constexpr (std::is_same_v<Command, MuteCommand>) {
                std::ignore = target.host.setMuted(command.agent_id, command.muted);
            } else if constexpr (std::is_same_v<Command, SpectateCommand>) {
                outcome.ego_forced = target.host.forceSpectate(command.agent_id) &&
                                     command.agent_id == k_ego_agent_id;
                outcome.ego_spectated = outcome.ego_forced;
            } else if constexpr (std::is_same_v<Command, MoveTeamCommand>) {
                auto const entry = rosterEntry(&target.roster, command.agent_id);
                if (entry == target.roster.end()) {
                    bool const moved = target.host.forceTeam(command.agent_id, command.team);
                    outcome.ego_forced = moved && command.agent_id == k_ego_agent_id;
                    if (!moved) {
                        std::array<std::string, 1> const line{moveRefusedLine(command.team)};
                        target.host.deliverPrivateChat(pending.from_agent, line);
                    }
                } else {
                    suit::SuitType const suit = entry->suit;
                    target.roster.erase(entry);
                    (void)target.host.kickAgent(command.agent_id);
                    addRosterBots(target, {BotEntry{0, command.team, suit}});
                }
            } else if constexpr (std::is_same_v<Command, RecordCommand>) {
                std::string line;
                if (command.action == RecordCommand::Action::k_start) {
                    try {
                        line = "recording to " +
                               target.replay.start(command.fidelity, nowUnixSeconds());
                    } catch (std::exception const& e) {
                        line = std::string("recording failed: ") + e.what();
                    }
                } else if (std::optional<std::string> const saved = target.replay.stop()) {
                    line = "saved " + *saved;
                }
                if (!line.empty()) {
                    std::printf("[%s] %s\n", target.log_tag, line.c_str());
                    std::array<std::string, 1> const lines{sanitizeChatText(line)};
                    target.host.deliverPrivateChat(pending.from_agent, lines);
                }
            } else if constexpr (std::is_same_v<Command, ForfeitCommand>) {
                std::ignore = target.host.requestForfeit(command.agent_id);
            } else if constexpr (std::is_same_v<Command, ReadyCommand>) {
                target.host.toggleReady(command.agent_id);
            } else if constexpr (std::is_same_v<Command, ForceReadyCommand>) {
                target.host.forceReady(command.agent_id);
            } else if constexpr (std::is_same_v<Command, SetRuleSettingCommand>) {
                RuleSetting const* const setting = findRuleSetting(command.key);
                if (setting && command.value >= setting->min && command.value <= setting->max) {
                    target.rule_overlay[command.key] = command.value;
                    target.host.broadcastServerLine(
                        ruleSettingStoredLine(command.key, command.value));
                }
            }
        },
        pending.command);
    target.host.setCommandSessionFacts(target.roster.size(), mapHostsSliceWars(*target.active_map));
    target.host.setRecordingStatus(target.replay.status().recording, target.replay_fidelity);
    target.host.setCommandRuleState(target.rule_overlay, target.running_preset);
    return outcome;
}

}  // namespace unbound
