/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/chat_commands.hpp"

#include <algorithm>
#include <cctype>
#include <type_traits>
#include <utility>

#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/commanded_rules.hpp"
#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/world/command_grammar.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/team_playable.hpp"

namespace unbound {

namespace {
constexpr std::size_t k_max_help_line_bytes = 48;

constexpr bool helpLinesFitThePanel() {
    for (std::string_view const line : k_chat_command_help) {
        if (line.empty() || line.size() > k_max_help_line_bytes) return false;
    }
    return true;
}
static_assert(helpLinesFitThePanel(), "every /help line must fit the chat panel");

// Truncates to k_max_chat_text_bytes -- the last-resort clamp joinNamesIntoLines falls back to
// when a single name (plus, on the first line, `prefix`) is already longer than the whole bound
// on its own, so a name that long is the only case that is ever split.
std::string clampToChatBound(std::string s) {
    if (s.size() > k_max_chat_text_bytes) s.resize(k_max_chat_text_bytes);
    return s;
}

// Greedy word-wrap of `prefix` + `names` joined by ", ": the first line carries `prefix`, every
// later line is a bare continuation of the comma-separated list, and a name is never split
// across two lines UNLESS it (plus, for the first line, `prefix`) already exceeds
// k_max_chat_text_bytes by itself, in which case that one line is truncated to the bound.
std::vector<std::string> joinNamesIntoLines(std::string const& prefix,
                                            std::vector<std::string> const& names) {
    std::vector<std::string> lines;
    std::string current;
    for (std::string const& name : names) {
        std::string const candidate = current.empty() ? prefix + name : current + ", " + name;
        if (!current.empty() && candidate.size() > k_max_chat_text_bytes) {
            lines.push_back(clampToChatBound(current));
            current = name;
        } else {
            current = candidate;
        }
    }
    if (!current.empty()) lines.push_back(clampToChatBound(current));
    if (lines.empty()) lines.push_back(clampToChatBound(prefix));
    return lines;
}

std::string toLowerAscii(std::string_view text) {
    std::string lowered(text);
    std::ranges::transform(lowered, lowered.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lowered;
}

CommandReply refusal(std::string line) { return CommandReply{{std::move(line)}, std::nullopt}; }

CommandReply accepted(std::string line, ServerCommand command) {
    return CommandReply{{std::move(line)}, std::move(command)};
}

std::optional<std::uint32_t> parseDecimal(std::string_view token) {
    constexpr std::size_t k_max_digits = 9;
    if (token.empty() || token.size() > k_max_digits) return std::nullopt;
    std::uint32_t value = 0;
    for (char const c : token) {
        if (c < '0' || c > '9') return std::nullopt;
        value = value * 10 + static_cast<std::uint32_t>(c - '0');
    }
    return value;
}

std::string joinArgsFrom(std::vector<std::string> const& args, std::size_t first) {
    std::string joined;
    for (std::size_t i = first; i < args.size(); ++i) {
        if (!joined.empty()) joined += ' ';
        joined += args[i];
    }
    return joined;
}

/// \brief The entry of `players` with `agent_id`, or nullopt when none has it.
std::optional<CommandPlayer> playerById(std::span<CommandPlayer const> players,
                                        std::uint64_t agent_id) {
    auto const found = std::ranges::find(players, agent_id, &CommandPlayer::agent_id);
    if (found == players.end()) return std::nullopt;
    return *found;
}

std::optional<suit::SuitType> suitFromToken(std::string_view token) {
    std::string const lowered = toLowerAscii(token);
    if (lowered == "l") return suit::SuitType::k_light;
    if (lowered == "m") return suit::SuitType::k_medium;
    if (lowered == "h") return suit::SuitType::k_heavy;
    return std::nullopt;
}

std::string modeLabel(CommandContext const& context) {
    if (!context.running_preset.empty()) return context.running_preset;
    return std::string(modeName(context.rules.kind));
}

/// \brief A mode as a command names it: its kind, its preset (none for a plain mode), its name.
struct ChosenMode {
    ModeKind kind = ModeKind::k_roam;
    std::optional<std::string> preset;
    std::string name;
};

/// \brief The mode a matched name of commandModeNames() chooses: a preset name its preset's kind
///   with that preset, any other name its ModeKind with no preset.
ChosenMode chosenMode(std::string const& name) {
    if (ModePreset const* preset = findModePreset(name)) {
        return ChosenMode{preset->kind, name, name};
    }
    return ChosenMode{modeKindFromName(name).value_or(ModeKind::k_roam), std::nullopt, name};
}

/// \brief The running mode: rules.kind with running_preset (none when empty), named modeLabel.
ChosenMode runningMode(CommandContext const& context) {
    std::optional<std::string> preset;
    if (!context.running_preset.empty()) preset = context.running_preset;
    return ChosenMode{context.rules.kind, std::move(preset), modeLabel(context)};
}

std::string noTeamLine(std::uint32_t team, CommandContext const& context) {
    return "no team " + std::to_string(team) + " in " + modeLabel(context);
}

std::vector<std::string> spanToStrings(std::span<std::string const> names) {
    return std::vector<std::string>(names.begin(), names.end());
}

CommandReply listing(std::string const& prefix, std::vector<std::string> const& names) {
    return CommandReply{joinNamesIntoLines(prefix, names), std::nullopt};
}

CommandReply runHelp() {
    CommandReply reply;
    for (std::string_view const line : k_chat_command_help) reply.lines.emplace_back(line);
    return reply;
}

/// \brief How a command word was typed: bare, after `/force` or after `/vote`.
enum class Preamble : std::uint8_t { k_bare, k_force, k_vote };

/// \brief A change form's reply plus the question a vote on its command would ask.
struct ChangeResult {
    CommandReply reply;
    std::string question;
};

ChangeResult refusedChange(std::string line) { return ChangeResult{refusal(std::move(line)), {}}; }

ChangeResult listedChange(CommandReply reply) { return ChangeResult{std::move(reply), {}}; }

/**
 * \brief Matches `needle` against `names` with matchMapNames.
 * \return The unique match, or the refusal: several "matches: " wrapped, none "no <kind> matches
 *         '<needle>'".
 */
std::variant<std::string, CommandReply> uniqueMatch(std::vector<std::string> const& names,
                                                    std::string const& needle,
                                                    std::string const& kind) {
    std::vector<std::string> const matches = matchMapNames(names, needle);
    if (matches.empty()) return refusal("no " + kind + " matches '" + needle + "'");
    if (matches.size() > 1) return listing("matches: ", matches);
    return matches.front();
}

/**
 * \brief The parse-time flag-mode refusal of playing `chosen` on a map offering `offered` named
 *         `stem`: flagModeRefusal over the rules the change would start, named chosen.name.
 * \detail With `changes_mode` those rules are rulesForModeChange(chosen, configured_rules,
 *         ctf_overtime_min, rule_overlay), else withRuleOverlay(rules, rule_overlay). Nullopt
 *         (no check) when `offered` is unknown, or a mode change without configured_rules.
 */
std::optional<std::string> flagRefusalAtParse(ChosenMode const& chosen, bool changes_mode,
                                              std::optional<MapFlagModes> offered,
                                              std::string_view stem,
                                              CommandContext const& context) {
    if (!offered) return std::nullopt;
    if (!changes_mode) {
        return flagModeRefusal(withRuleOverlay(context.rules, context.rule_overlay), chosen.name,
                               *offered, stem);
    }
    if (!context.configured_rules) return std::nullopt;
    ModeRules const next =
        rulesForModeChange(chosen.kind, chosen.preset.value_or(""), *context.configured_rules,
                           context.ctf_overtime_min, context.rule_overlay);
    return flagModeRefusal(next, chosen.name, *offered, stem);
}

/// \brief The flag modes `stem`'s file offers per context.map_flag_modes; nullopt when unknown.
std::optional<MapFlagModes> catalogueFlagModes(std::string const& stem,
                                               CommandContext const& context) {
    if (context.map_flag_modes == nullptr) return std::nullopt;
    auto const found = context.map_flag_modes->find(stem);
    if (found == context.map_flag_modes->end()) return std::nullopt;
    return found->second;
}

/**
 * \brief The shared tail of the map and mode change forms: map `stem` in mode `chosen`.
 * \detail A slice_wars mode with a map is refused; the command's mode and preset are unset when
 *         `chosen` equals the running mode (equal kind and equal preset). Then flagRefusalAtParse
 *         with the map's catalogue flag modes refuses a mode the map has no flags for.
 */
ChangeResult mapChange(std::string const& stem, ChosenMode const& chosen,
                       CommandContext const& context) {
    if (chosen.kind == ModeKind::k_slice_wars) {
        return refusedChange("slice_wars needs /mode on a slice-wars map");
    }
    ChosenMode const running = runningMode(context);
    ChangeMapCommand command{stem, std::nullopt, std::nullopt};
    if (chosen.kind != running.kind || chosen.preset != running.preset) {
        command.mode = chosen.kind;
        command.preset = chosen.preset;
    }
    if (std::optional<std::string> refusal = flagRefusalAtParse(
            chosen, command.mode.has_value(), catalogueFlagModes(stem, context), stem, context)) {
        return refusedChange(std::move(*refusal));
    }
    std::string const label = stem + " (" + chosen.name + ")";
    return ChangeResult{accepted("changing map to " + label, std::move(command)), "map " + label};
}

ChangeResult changeMap(std::vector<std::string> const& args, CommandContext const& context) {
    if (args.empty() || args.size() > 2) return refusedChange("usage: /map <map> [<mode>]");
    auto const map = uniqueMatch(spanToStrings(context.map_names), args[0], "map");
    if (auto const* refused = std::get_if<CommandReply>(&map)) return listedChange(*refused);
    ChosenMode chosen = runningMode(context);
    if (args.size() == 2) {
        auto const mode = uniqueMatch(commandModeNames(), args[1], "mode");
        if (auto const* refused = std::get_if<CommandReply>(&mode)) return listedChange(*refused);
        chosen = chosenMode(std::get<std::string>(mode));
    }
    return mapChange(std::get<std::string>(map), chosen, context);
}

ChangeResult changeMode(std::vector<std::string> const& args, CommandContext const& context,
                        Preamble preamble) {
    if (args.empty() || args.size() > 2) return refusedChange("usage: /mode <mode> [<map>]");
    auto const mode = uniqueMatch(commandModeNames(), args[0], "mode");
    if (auto const* refused = std::get_if<CommandReply>(&mode)) return listedChange(*refused);
    ChosenMode const chosen = chosenMode(std::get<std::string>(mode));
    std::string const& name = chosen.name;
    if (args.size() == 2) {
        auto const map = uniqueMatch(spanToStrings(context.map_names), args[1], "map");
        if (auto const* refused = std::get_if<CommandReply>(&map)) return listedChange(*refused);
        return mapChange(std::get<std::string>(map), chosen, context);
    }
    if (chosen.kind == ModeKind::k_slice_wars) {
        if (preamble == Preamble::k_vote) return refusedChange("slice_wars cannot be voted");
        if (!context.map_hosts_slice_wars) {
            return refusedChange("slice_wars needs a slice-wars map");
        }
    }
    if (std::optional<std::string> refusal = flagRefusalAtParse(
            chosen, true, context.active_map_flag_modes, context.active_map_stem, context)) {
        return refusedChange(std::move(*refusal));
    }
    return ChangeResult{
        accepted("changing mode to " + name, SetModeCommand{chosen.kind, chosen.preset}),
        "mode " + name};
}

/// \brief The stored value of `setting` in rule_overlay, or nullopt.
std::optional<std::int64_t> storedSetting(RuleSetting const& setting,
                                          CommandContext const& context) {
    auto const found = context.rule_overlay.find(setting.key);
    if (found == context.rule_overlay.end()) return std::nullopt;
    return found->second;
}

/// \brief "<running text>", plus " (next map: <stored text>)" when the stored value differs.
std::string settingValueText(RuleSetting const& setting, CommandContext const& context) {
    std::int64_t const running = ruleSettingValue(context.rules, setting);
    std::string text = ruleSettingText(setting, running);
    std::optional<std::int64_t> const stored = storedSetting(setting, context);
    if (stored && *stored != running) {
        text += " (next map: " + ruleSettingText(setting, *stored) + ")";
    }
    return text;
}

/// \brief "usage: /<key> <min>..<max>" (k_integer) or "usage: /<key> true|false" (k_bool).
std::string settingUsage(RuleSetting const& setting) {
    std::string const key(setting.key);
    if (setting.kind == RuleSettingKind::k_bool) return "usage: /" + key + " true|false";
    return "usage: /" + key + " " + std::to_string(setting.min) + ".." +
           std::to_string(setting.max);
}

/**
 * \brief The setting word `setting` typed with `args` after it, bare or after a preamble.
 * \detail Bare without args: the value report, any rights. Without args after a preamble, or
 *         with more than one arg: the usage line. One arg bare from a non-host: the use-/vote
 *         line. Then the parsed value (else usage), "already" when it equals the stored (else
 *         running) value, else SetRuleSettingCommand with no lines.
 */
ChangeResult changeSetting(RuleSetting const& setting, std::vector<std::string> const& args,
                           CommandContext const& context, Preamble preamble) {
    std::string const key(setting.key);
    if (args.empty()) {
        if (preamble == Preamble::k_bare) {
            return refusedChange(key + " is " + settingValueText(setting, context));
        }
        return refusedChange(settingUsage(setting));
    }
    if (args.size() > 1) return refusedChange(settingUsage(setting));
    if (preamble == Preamble::k_bare && context.rights != CommandRights::k_host) {
        return refusedChange("use /vote " + key + " or, as admin, /force " + key);
    }
    std::optional<std::int64_t> const value = parseRuleSettingValue(setting, args.front());
    if (!value) return refusedChange(settingUsage(setting));
    std::int64_t const current =
        storedSetting(setting, context).value_or(ruleSettingValue(context.rules, setting));
    std::string const text = ruleSettingText(setting, *value);
    if (*value == current) return refusedChange(key + " is already " + text);
    return ChangeResult{CommandReply{{}, SetRuleSettingCommand{key, *value}},
                        "set " + key + " to " + text};
}

ChangeResult changeBot(std::vector<std::string> const& args, CommandContext const& context) {
    std::string const usage = "usage: /bot spawn <team> <count> [l|m|h]";
    if (args.size() < 3 || args.size() > 4 || toLowerAscii(args[0]) != "spawn") {
        return refusedChange(usage);
    }
    std::optional<std::uint32_t> const team = parseDecimal(args[1]);
    std::optional<std::uint32_t> const count = parseDecimal(args[2]);
    std::optional<suit::SuitType> suit;
    if (args.size() == 4) {
        suit = suitFromToken(args[3]);
        if (!suit) return refusedChange(usage);
    }
    if (!team || !count) return refusedChange(usage);
    if (!teamPlayable(*team, context.rules.team_count)) {
        return refusedChange(noTeamLine(*team, context));
    }
    if (*count < 1 || *count > static_cast<std::uint32_t>(k_max_bot_spawn_per_command)) {
        return refusedChange("count must be 1.." + std::to_string(k_max_bot_spawn_per_command));
    }
    if (context.bot_count + *count > k_max_bots) {
        return refusedChange("bot limit is " + std::to_string(k_max_bots) + " (" +
                             std::to_string(context.bot_count) + " present or queued)");
    }
    return ChangeResult{
        accepted(
            "spawning " + std::to_string(*count) + " bots on team " + std::to_string(*team),
            SpawnBotsCommand{static_cast<std::uint8_t>(*team), static_cast<int>(*count), suit}),
        {}};
}

/**
 * \brief Resolves the player needle (every arg joined by single spaces).
 * \return The chosen player, or resolvePlayer's lines as a reply with no command.
 */
std::variant<CommandPlayer, CommandReply> neededPlayer(std::vector<std::string> const& args,
                                                       CommandContext const& context) {
    PlayerResolution const resolution = resolvePlayer(context.players, joinArgsFrom(args, 0));
    if (resolution.agent_id) {
        if (std::optional<CommandPlayer> player =
                playerById(context.players, *resolution.agent_id)) {
            return *std::move(player);
        }
    }
    return CommandReply{resolution.lines, std::nullopt};
}

/**
 * \brief The kick, spec, merc, core and deep change forms.
 * \detail The team words check the team's playability before the needle is resolved.
 */
ChangeResult changePlayer(std::string const& word, std::vector<std::string> const& args,
                          CommandContext const& context) {
    if (args.empty()) return refusedChange("usage: /" + word + " <player>");
    std::optional<std::uint32_t> team;
    if (word == "merc") team = 0;
    if (word == "core") team = 1;
    if (word == "deep") team = 2;
    std::string team_label;
    if (team) {
        team_label = std::string(k_team_names[*team]);
        if (!teamPlayable(*team, context.rules.team_count)) {
            return refusedChange(team_label + " is not a team in " + modeLabel(context));
        }
    }
    auto const chosen = neededPlayer(args, context);
    if (auto const* refused = std::get_if<CommandReply>(&chosen)) return listedChange(*refused);
    CommandPlayer const& player = std::get<CommandPlayer>(chosen);
    if (team) {
        if (player.team == *team)
            return refusedChange(player.name + " is already on " + team_label);
        return ChangeResult{
            accepted("moving " + player.name + " to " + team_label,
                     MoveTeamCommand{player.agent_id, static_cast<std::uint8_t>(*team)}),
            "move " + player.name + " to " + team_label};
    }
    if (word == "kick") {
        if (player.is_host) return refusedChange("cannot kick the host");
        return ChangeResult{accepted("kicking " + player.name, KickCommand{player.agent_id}),
                            "kick " + player.name};
    }
    if (player.is_bot) return refusedChange("bots cannot spectate; kick them instead");
    if (player.team == k_spectator_team) {
        return refusedChange(player.name + " is already spectating");
    }
    return ChangeResult{
        accepted("moving " + player.name + " to spectators", SpectateCommand{player.agent_id}),
        "move " + player.name + " to spectators"};
}

/**
 * \brief The kickban, mute and unmute change forms.
 * \pre `word` is "kickban", "mute" or "unmute".
 */
ChangeResult changeModeration(std::string const& word, std::vector<std::string> const& args,
                              CommandContext const& context) {
    if (args.empty()) return refusedChange("usage: /" + word + " <player>");
    auto const chosen = neededPlayer(args, context);
    if (auto const* refused = std::get_if<CommandReply>(&chosen)) return listedChange(*refused);
    CommandPlayer const& player = std::get<CommandPlayer>(chosen);
    if (word == "kickban") {
        if (player.is_host) return refusedChange("cannot kick the host");
        if (player.is_bot) return refusedChange("bots cannot be banned; use kick");
        return ChangeResult{
            accepted("kickbanning " + player.name + " for 10 min", KickBanCommand{player.agent_id}),
            "kickban " + player.name};
    }
    if (word == "mute") {
        if (player.is_host) return refusedChange("cannot mute the host");
        if (player.is_bot) return refusedChange("bots cannot be muted");
        if (player.is_muted) return refusedChange(player.name + " is already muted");
        return ChangeResult{accepted("muting " + player.name, MuteCommand{player.agent_id, true}),
                            "mute " + player.name};
    }
    if (!player.is_muted) return refusedChange(player.name + " is not muted");
    return ChangeResult{accepted("unmuting " + player.name, MuteCommand{player.agent_id, false}),
                        "unmute " + player.name};
}

ChangeResult changeGrantAdmin(std::vector<std::string> const& args, CommandContext const& context) {
    if (args.empty()) return refusedChange("usage: /force admin <player>");
    auto const chosen = neededPlayer(args, context);
    if (auto const* refused = std::get_if<CommandReply>(&chosen)) return listedChange(*refused);
    CommandPlayer const& player = std::get<CommandPlayer>(chosen);
    if (player.is_bot) return refusedChange("bots cannot be admin");
    if (player.is_host) return refusedChange(player.name + " is the host");
    if (player.is_admin) return refusedChange(player.name + " is already admin");
    return ChangeResult{
        accepted("making " + player.name + " admin", GrantAdminCommand{player.agent_id}), {}};
}

CommandReply runReady(CommandContext const& context, ServerCommand command) {
    if (context.phase != MatchPhase::k_warmup) return refusal("ready is only in warmup");
    return CommandReply{{}, std::move(command)};
}

CommandReply runDevTestMap(std::vector<std::string> const& args, CommandContext const& context) {
    if (args.empty()) return listing("maps: ", spanToStrings(context.all_map_names));
    std::string const& needle = args.front();
    std::vector<std::string> const matches = matchMapNames(context.all_map_names, needle);
    if (matches.size() == 1) {
        return accepted("changing map to " + matches.front(), ChangeMapCommand{matches.front()});
    }
    if (matches.empty()) return refusal("no map matches '" + needle + "'");
    return listing("matches: ", matches);
}

/**
 * \brief The change form of `word` (a forcible row's name, lower case) with the args after it.
 * \pre `word` names a forcible row of k_command_words.
 */
ChangeResult changeForm(std::string const& word, std::vector<std::string> const& args,
                        CommandContext const& context, Preamble preamble) {
    if (word == "map") return changeMap(args, context);
    if (word == "mode") return changeMode(args, context, preamble);
    if (word == "restart") {
        return ChangeResult{accepted("restarting the match", RestartCommand{}),
                            "restart the match"};
    }
    if (word == "bot") return changeBot(args, context);
    if (word == "admin") return changeGrantAdmin(args, context);
    if (word == "kickban" || word == "mute" || word == "unmute") {
        return changeModeration(word, args, context);
    }
    if (word == "ready") {
        return ChangeResult{runReady(context, ForceReadyCommand{context.sender}), {}};
    }
    if (word == "dev_test_map") return ChangeResult{runDevTestMap(args, context), {}};
    return changePlayer(word, args, context);
}

std::optional<VoteProposal> asProposal(ServerCommand const& command) {
    return std::visit(
        [](auto const& resolved) -> std::optional<VoteProposal> {
            using Resolved = std::decay_t<decltype(resolved)>;
            if constexpr (std::is_constructible_v<VoteProposal, Resolved>) {
                return VoteProposal{resolved};
            } else {
                return std::nullopt;
            }
        },
        command);
}

std::vector<std::string> wordNames(bool (*keep)(CommandWord const&)) {
    std::vector<std::string> names;
    for (CommandWord const& word : k_command_words) {
        if (word.listed && keep(word)) names.emplace_back(word.name);
    }
    return names;
}

CommandReply runPreamble(ChatCommand const& command, CommandContext const& context,
                         Preamble preamble) {
    bool const force = preamble == Preamble::k_force;
    if (force && context.rights == CommandRights::k_player) {
        return refusal("/force needs admin: /admin <password>");
    }
    std::string const preamble_name = force ? "force" : "vote";
    std::vector<std::string> const& args = command.args;
    if (args.empty()) {
        CommandReply reply = listing(
            "commands: ", wordNames(force ? +[](CommandWord const& w) { return w.forcible; }
                                          : +[](CommandWord const& w) { return w.votable; }));
        reply.lines.insert(reply.lines.begin(), "usage: /" + preamble_name + " <command> [<args>]");
        return reply;
    }
    std::string const word = toLowerAscii(args.front());
    CommandWord const* row = findCommandWord(word);
    RuleSetting const* setting = row == nullptr ? findRuleSetting(word) : nullptr;
    if (row == nullptr && setting == nullptr) {
        return refusal("unknown command /" + preamble_name + " " + word + "; see /list commands");
    }
    if (row != nullptr && force && !row->forcible) return refusal(word + " takes no /force");
    if (row != nullptr && !force && !row->votable) return refusal(word + " cannot be voted");
    std::vector<std::string> const rest(args.begin() + 1, args.end());
    ChangeResult result = row != nullptr ? changeForm(word, rest, context, preamble)
                                         : changeSetting(*setting, rest, context, preamble);
    if (force || !result.reply.command) return std::move(result.reply);
    std::optional<VoteProposal> proposal = asProposal(*result.reply.command);
    if (!proposal) return std::move(result.reply);
    return CommandReply{
        {}, CallVoteCommand{context.sender, std::move(*proposal), std::move(result.question)}};
}

CommandReply runAdminLogin(ChatCommand const& command, CommandContext const& context) {
    if (!command.args.empty() && context.rights == CommandRights::k_host) {
        return refusal("you are the host");
    }
    AdminAnswer login =
        adminLogin(command.args, context.rights == CommandRights::k_admin, context.admin_password);
    if (!login.granted) return refusal(std::move(login.line));
    return CommandReply{{}, GrantAdminCommand{context.sender}};
}

CommandReply runHostWord(CommandWord const& row, ChatCommand const& command,
                         CommandContext const& context) {
    if (row.name == "dev_test_map" && command.args.empty()) {
        return listing("maps: ", spanToStrings(context.all_map_names));
    }
    if (context.rights != CommandRights::k_host) {
        std::string const word(row.name);
        if (row.votable) return refusal("use /vote " + word + " or, as admin, /force " + word);
        return refusal("use /force " + word + " as admin");
    }
    return changeForm(command.name, command.args, context, Preamble::k_bare).reply;
}

/**
 * \brief The /list items of `list` with their prefix: for players "#<agent_id> <name>" items and
 *        the names they are filtered by.
 */
struct ListItems {
    std::string prefix;
    std::vector<std::string> items;
    std::vector<std::string> names;
};

ListItems listItems(std::string const& list, CommandContext const& context) {
    ListItems out;
    if (list == "commands") {
        out.prefix = "commands: ";
        out.items = wordNames([](CommandWord const&) { return true; });
    } else if (list == "maps") {
        out.prefix = "maps: ";
        out.items = spanToStrings(context.map_names);
    } else if (list == "modes") {
        out.prefix = "mode: " + modeLabel(context) + "; modes: ";
        out.items = commandModeNames();
    } else if (list == "players") {
        out.prefix = "players: ";
        for (CommandPlayer const& player : context.players) {
            out.items.push_back("#" + std::to_string(player.agent_id) + " " + player.name);
            out.names.push_back(player.name);
        }
        return out;
    } else if (list == "settings") {
        out.prefix = "settings: ";
        for (RuleSetting const& setting : k_rule_settings) {
            out.items.push_back(std::string(setting.key) + " " +
                                settingValueText(setting, context));
            out.names.emplace_back(setting.key);
        }
        return out;
    } else {
        out.prefix = "preambles: ";
        for (std::string_view const preamble : k_command_preambles) {
            out.items.emplace_back(preamble);
        }
    }
    out.names = out.items;
    return out;
}

CommandReply runList(ChatCommand const& command, CommandContext const& context) {
    std::vector<std::string> const& args = command.args;
    if (args.empty()) return refusal("lists: commands, maps, modes, players, preambles, settings");
    if (args.size() > 2) return refusal("usage: /list [<what> [<filter>]]");
    std::vector<std::string> const lists(k_command_lists.begin(), k_command_lists.end());
    auto const list = uniqueMatch(lists, args[0], "list");
    if (auto const* refused = std::get_if<CommandReply>(&list)) return *refused;
    std::string const& name = std::get<std::string>(list);
    ListItems const all = listItems(name, context);
    if (args.size() == 1) return listing(all.prefix, all.items);
    std::vector<std::string> const kept_names = matchMapNames(all.names, args[1]);
    std::vector<std::string> kept;
    for (std::size_t i = 0; i < all.items.size(); ++i) {
        if (std::ranges::find(kept_names, all.names[i]) != kept_names.end()) {
            kept.push_back(all.items[i]);
        }
    }
    if (kept.empty()) return refusal("no " + name + " entry matches '" + args[1] + "'");
    return listing(all.prefix, kept);
}

CommandReply runRecord(ChatCommand const& command, CommandContext const& context) {
    std::string const usage = "usage: /record [start [low|high] | stop]";
    std::vector<std::string> const& args = command.args;
    auto const fidelity_text = [](replay::Fidelity fidelity) {
        return std::string(replay::fidelityName(fidelity));
    };
    if (args.empty()) {
        if (context.recording)
            return refusal("recording (" + fidelity_text(*context.recording) + ")");
        return refusal("not recording");
    }
    std::string const action = toLowerAscii(args[0]);
    if (action == "start") {
        if (args.size() > 2) return refusal(usage);
        std::optional<replay::Fidelity> fidelity;
        if (args.size() == 2) {
            fidelity = replay::parseFidelity(args[1]);
            if (!fidelity) return refusal(usage);
        }
        if (context.recording) {
            return refusal("already recording (" + fidelity_text(*context.recording) + ")");
        }
        return accepted("starting a " + fidelity_text(fidelity.value_or(context.replay_fidelity)) +
                            " recording",
                        RecordCommand{RecordCommand::Action::k_start, fidelity});
    }
    if (action == "stop") {
        if (args.size() > 1) return refusal(usage);
        if (!context.recording) return refusal("not recording");
        return accepted("stopping the recording", RecordCommand{RecordCommand::Action::k_stop, {}});
    }
    return refusal(usage);
}

CommandReply dispatchCommand(ChatCommand const& command, CommandContext const& context) {
    if (command.name == "force") return runPreamble(command, context, Preamble::k_force);
    if (command.name == "vote") return runPreamble(command, context, Preamble::k_vote);
    CommandWord const* row = findCommandWord(command.name);
    if (row == nullptr) {
        if (RuleSetting const* setting = findRuleSetting(command.name)) {
            return changeSetting(*setting, command.args, context, Preamble::k_bare).reply;
        }
        return refusal("unknown command /" + command.name + "; see /help");
    }
    if (row->bare == BareUse::k_host) return runHostWord(*row, command, context);
    if (command.name == "help") return runHelp();
    if (command.name == "list") return runList(command, context);
    if (command.name == "admin") return runAdminLogin(command, context);
    if (command.name == "record") return runRecord(command, context);
    if (command.name == "forfeit") return CommandReply{{}, ForfeitCommand{context.sender}};
    if (command.name == "ready") return runReady(context, ReadyCommand{context.sender});
    if (command.name == "y" || command.name == "yes") {
        return CommandReply{{}, CastVoteCommand{context.sender, true}};
    }
    return CommandReply{{}, CastVoteCommand{context.sender, false}};
}

}  // namespace

AdminAnswer adminLogin(std::vector<std::string> const& args, bool already_admin,
                       std::string_view password) {
    if (args.empty()) return AdminAnswer{false, "usage: /admin <password>"};
    if (already_admin) return AdminAnswer{false, "you are already admin"};
    if (password.empty()) return AdminAnswer{false, "admin login is off"};
    if (joinArgsFrom(args, 0) != password) return AdminAnswer{false, "wrong admin password"};
    return AdminAnswer{true, {}};
}

PlayerResolution resolvePlayer(std::span<CommandPlayer const> players, std::string_view needle) {
    if (needle.empty()) return PlayerResolution{std::nullopt, {"no player matches ''"}};
    std::string_view const digits = needle.starts_with('#') ? needle.substr(1) : needle;
    if (std::optional<std::uint32_t> const number = parseDecimal(digits)) {
        if (std::optional<CommandPlayer> const player = playerById(players, *number)) {
            return PlayerResolution{player->agent_id, {}};
        }
    }
    std::string const lowered_needle = toLowerAscii(needle);
    std::vector<CommandPlayer const*> exact;
    std::vector<CommandPlayer const*> containing;
    for (CommandPlayer const& player : players) {
        std::string const lowered_name = toLowerAscii(player.name);
        if (lowered_name == lowered_needle) exact.push_back(&player);
        if (lowered_name.find(lowered_needle) != std::string::npos) containing.push_back(&player);
    }
    std::vector<CommandPlayer const*> const& candidates = exact.empty() ? containing : exact;
    if (candidates.empty()) {
        return PlayerResolution{
            std::nullopt, {clampToChatBound("no player matches '" + std::string(needle) + "'")}};
    }
    if (candidates.size() == 1) return PlayerResolution{candidates.front()->agent_id, {}};
    bool const identical_bots = std::ranges::all_of(candidates, [&](CommandPlayer const* player) {
        return player->is_bot && player->name == candidates.front()->name;
    });
    if (identical_bots) {
        auto const newest = std::ranges::max_element(
            candidates, {}, [](CommandPlayer const* player) { return player->agent_id; });
        return PlayerResolution{(*newest)->agent_id, {}};
    }
    std::vector<std::string> names;
    for (CommandPlayer const* player : candidates) names.push_back(player->name);
    return PlayerResolution{std::nullopt, joinNamesIntoLines("matches: ", names)};
}

CommandReply runChatCommand(ChatCommand const& command, CommandContext const& context) {
    CommandReply reply = dispatchCommand(command, context);
    for (std::string& line : reply.lines) line = clampToChatBound(std::move(line));
    return reply;
}

std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    CommandContext const& context) {
    // Sanitized BEFORE either path: a command's own reply otherwise has no bound of its own (it
    // never goes through GameServer::postChat's own sanitizeChatText call), so a raw needle/name
    // could carry control bytes or exceed k_max_chat_text_bytes straight into a reply line.
    std::string const sanitized = sanitizeChatText(text);
    if (isChatCommand(sanitized)) {
        CommandContext with_sender = context;
        with_sender.sender = from_agent;
        return runChatCommand(parseChatCommand(sanitized), with_sender);
    }
    std::optional<ChatLine> line = server.postChat(from_agent, scope, sanitized);
    if (!line) return std::monostate{};
    return std::move(*line);
}

}  // namespace unbound
