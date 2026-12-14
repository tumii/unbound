/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/local_commands.hpp"

#include <cstddef>
#include <cstdio>
#include <exception>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/platform/paths.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/command_rules.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_world.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

namespace {

/// \brief Places `entries` (their teams resolved against the running mode's team_count) against
///   the server's current world and adds each placed body as a bot on its resolved team,
///   appending the entry, with its requested team and new id, to the roster.
void addLocalBots(LocalCommandTarget& target, std::vector<BotEntry> entries) {
    std::vector<BotEntry> const resolved = resolvedRoster(entries, target.mode_rules.team_count);
    std::vector<PlayerState> const bodies =
        spawnBots(*target.active_map, Slice{}, target.constraint, target.bot_rng, resolved,
                  target.spawn_hold, occupiedBy(target.server.state()));
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        entries[i].agent_id = target.server.addAgent(bodies[i]);
        if (resolved[i].team != 0) {
            (void)target.server.assignTeam(entries[i].agent_id, resolved[i].team);
        }
        target.roster.push_back(entries[i]);
    }
}

/// \brief Resets the server's world to a bots-only world of the roster on the active map.
void rebuildLocalWorld(LocalCommandTarget& target, LocalCommandOutcome& outcome) {
    target.server.resetWorld(
        *target.active_map,
        botsOnlyWorld(*target.active_map, target.constraint, target.bot_rng,
                      resolvedRoster(target.roster, target.mode_rules.team_count),
                      target.spawn_hold));
    outcome.world_rebuilt = true;
}

/// \brief The rules and preset a command would run.
struct CandidateRules {
    /// \brief The rules the command would set.
    ModeRules rules;
    /// \brief The preset the command would run (empty: none).
    std::string preset;
};

/// \brief The rules a mode change to `kind` with `preset` (empty: none) would set; without a
///   kind, the rules the stored settings would turn the running ones into, under the running
///   preset.
CandidateRules candidateLocalRules(LocalCommandTarget const& target, std::optional<ModeKind> kind,
                                   std::optional<std::string> const& preset) {
    if (kind) {
        return CandidateRules{
            .rules = rulesForModeChange(*kind, preset.value_or(""), target.configured_rules,
                                        target.ctf_overtime_min, target.rule_overlay),
            .preset = preset.value_or("")};
    }
    return CandidateRules{.rules = withRuleOverlay(target.mode_rules, target.rule_overlay),
                          .preset = target.running_preset};
}

/// \brief Switches the running rules and preset to `candidate`'s and makes the ego a spectator.
void changeLocalMode(LocalCommandTarget& target, CandidateRules const& candidate,
                     LocalCommandOutcome& outcome) {
    target.mode_rules = candidate.rules;
    target.running_preset = candidate.preset;
    target.server.setModeRules(target.mode_rules);
    target.server.assignSpectator(k_ego_agent_id);
    outcome.mode_changed = true;
}

/// \brief The flag-mode refusal for running `candidate` on a map offering `offered` named
///   `stem`, under the candidate preset's name, or the mode's name when it has none.
std::optional<std::string> localFlagModeRefusal(CandidateRules const& candidate,
                                                MapFlagModes offered, std::string_view stem) {
    std::string const name =
        candidate.preset.empty() ? std::string(modeName(candidate.rules.kind)) : candidate.preset;
    return flagModeRefusal(candidate.rules, name, offered, stem);
}

}  // namespace

LocalCommandOutcome executeLocalCommand(LocalCommandTarget& target, ServerCommand const& command) {
    LocalCommandOutcome outcome;
    std::visit(
        [&](auto const& cmd) {
            using Command = std::decay_t<decltype(cmd)>;
            if constexpr (std::is_same_v<Command, ChangeMapCommand>) {
                try {
                    GameMap new_map =
                        loadMap(platform::resolveRuntimePath(mapPathForStem(cmd.stem)));
                    CandidateRules const candidate =
                        candidateLocalRules(target, cmd.mode, cmd.preset);
                    if (std::optional<std::string> refusal =
                            localFlagModeRefusal(candidate, new_map.flag_modes, cmd.stem)) {
                        outcome.lines.push_back(std::move(*refusal));
                        return;
                    }
                    target.owned_map = std::move(new_map);
                    target.active_map = &*target.owned_map;
                    target.loaded_map_name = mapPathForStem(cmd.stem);
                    if (cmd.mode) {
                        changeLocalMode(target, candidate, outcome);
                    } else {
                        ModeRules const& next = candidate.rules;
                        if (next != target.mode_rules) {
                            bool const teams_changed =
                                next.team_count != target.mode_rules.team_count;
                            target.mode_rules = next;
                            target.server.setModeRules(target.mode_rules);
                            if (teams_changed) {
                                target.server.assignSpectator(k_ego_agent_id);
                                outcome.mode_changed = true;
                            }
                        }
                    }
                    rebuildLocalWorld(target, outcome);
                    std::printf("[session] map changed to %s\n", cmd.stem.c_str());
                } catch (std::exception const& e) {
                    outcome.lines.push_back("failed to load " + cmd.stem + ": " + e.what());
                }
            } else if constexpr (std::is_same_v<Command, RestartCommand>) {
                rebuildLocalWorld(target, outcome);
            } else if constexpr (std::is_same_v<Command, SetModeCommand>) {
                CandidateRules const candidate = candidateLocalRules(target, cmd.kind, cmd.preset);
                if (std::optional<std::string> refusal =
                        localFlagModeRefusal(candidate, target.active_map->flag_modes,
                                             stemOfMapPath(target.loaded_map_name))) {
                    outcome.lines.push_back(std::move(*refusal));
                    return;
                }
                changeLocalMode(target, candidate, outcome);
                rebuildLocalWorld(target, outcome);
            } else if constexpr (std::is_same_v<Command, SpawnBotsCommand>) {
                bool truncated = false;
                std::size_t const present = target.roster.size();
                addLocalBots(target, withinBotCap(newBotEntries(cmd), present, &truncated));
                if (truncated) outcome.lines.push_back(botLimitLine(present));
            } else if constexpr (std::is_same_v<Command, KickCommand>) {
                auto const entry = rosterEntry(&target.roster, cmd.agent_id);
                if (cmd.agent_id != k_ego_agent_id && entry != target.roster.end()) {
                    target.server.removeAgent(cmd.agent_id);
                    target.roster.erase(entry);
                } else {
                    outcome.lines.emplace_back(k_kick_gone_line);
                }
            } else if constexpr (std::is_same_v<Command, SpectateCommand>) {
                if (cmd.agent_id == k_ego_agent_id) {
                    target.server.assignSpectator(k_ego_agent_id);
                    outcome.ego_forced = true;
                    outcome.ego_watching = true;
                    outcome.lines.emplace_back("you were moved to spectators");
                }
            } else if constexpr (std::is_same_v<Command, MoveTeamCommand>) {
                auto const entry = rosterEntry(&target.roster, cmd.agent_id);
                if (entry != target.roster.end()) {
                    suit::SuitType const suit = entry->suit;
                    target.roster.erase(entry);
                    target.server.removeAgent(cmd.agent_id);
                    addLocalBots(target, {BotEntry{0, cmd.team, suit}});
                } else if (cmd.agent_id == k_ego_agent_id &&
                           target.server.assignTeam(k_ego_agent_id, cmd.team)) {
                    outcome.ego_forced = true;
                    outcome.ego_watching = false;
                    outcome.lines.push_back("you were moved to " + teamDisplayName(cmd.team));
                } else {
                    outcome.lines.push_back(moveRefusedLine(cmd.team));
                }
            } else if constexpr (std::is_same_v<Command, ForfeitCommand>) {
                if (!target.server.forfeit(cmd.agent_id)) {
                    outcome.lines.emplace_back(k_forfeit_refused_line);
                }
            } else if constexpr (std::is_same_v<Command, SetRuleSettingCommand>) {
                RuleSetting const* const setting = findRuleSetting(cmd.key);
                if (setting && cmd.value >= setting->min && cmd.value <= setting->max) {
                    target.rule_overlay[cmd.key] = cmd.value;
                    outcome.lines.push_back(ruleSettingStoredLine(cmd.key, cmd.value));
                }
            }
        },
        command);
    return outcome;
}

namespace {

/// \brief The mode `command` starts: a SetModeCommand's kind, a ChangeMapCommand's set `mode`;
///   nullopt for every other command.
std::optional<ModeKind> startedMode(ServerCommand const& command) {
    if (auto const* set_mode = std::get_if<SetModeCommand>(&command)) return set_mode->kind;
    if (auto const* change_map = std::get_if<ChangeMapCommand>(&command)) return change_map->mode;
    return std::nullopt;
}

}  // namespace

CommandReply localCommandReply(CommandReply reply, bool records) {
    if (!reply.command) return reply;
    ServerCommand const& command = *reply.command;
    if (std::holds_alternative<RecordCommand>(command)) {
        if (records) return reply;
        reply.lines = {"local play does not record"};
        reply.command.reset();
    } else if (std::holds_alternative<ReadyCommand>(command) ||
               std::holds_alternative<ForceReadyCommand>(command)) {
        reply.lines = {"local play starts without ready"};
        reply.command.reset();
    } else if (auto const* call = std::get_if<CallVoteCommand>(&command)) {
        reply.lines = {"vote passed: " + call->question};
        ServerCommand proposal = std::visit(
            [](auto const& proposed) -> ServerCommand { return proposed; }, call->proposal);
        reply.command = std::move(proposal);
    } else if (std::holds_alternative<CastVoteCommand>(command)) {
        reply.lines = {"no vote is running"};
        reply.command.reset();
    }
    std::optional<ModeKind> const started =
        reply.command ? startedMode(*reply.command) : std::nullopt;
    if (started && !localPlayRunsMode(*started)) {
        reply.lines = {std::string(k_local_shootout_refused_line)};
        reply.command.reset();
    }
    return reply;
}

CommandReply tutorialCommandReply(CommandReply reply) {
    if (!reply.command) return reply;
    reply.lines = {std::string(k_tutorial_command_refused_line)};
    reply.command.reset();
    return reply;
}

}  // namespace unbound
