#include "src/unbound/server/chat_commands.hpp"

#include <algorithm>
#include <cctype>
#include <type_traits>
#include <utility>

#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/game/offered_modes.hpp"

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

bool teamPlayableUnder(std::uint32_t team, std::uint8_t team_count) {
    if (team == k_spectator_team) return false;
    if (team_count == 0) return team == 0;
    return team >= 1 && team <= team_count;
}

std::string joinArgsFrom(std::vector<std::string> const& args, std::size_t first) {
    std::string joined;
    for (std::size_t i = first; i < args.size(); ++i) {
        if (!joined.empty()) joined += ' ';
        joined += args[i];
    }
    return joined;
}

CommandPlayer const* playerById(std::span<CommandPlayer const> players, std::uint64_t agent_id) {
    auto const found = std::ranges::find(players, agent_id, &CommandPlayer::agent_id);
    return found == players.end() ? nullptr : &*found;
}

std::optional<suit::SuitType> suitFromToken(std::string_view token) {
    std::string const lowered = toLowerAscii(token);
    if (lowered == "l") return suit::SuitType::k_light;
    if (lowered == "m") return suit::SuitType::k_medium;
    if (lowered == "h") return suit::SuitType::k_heavy;
    return std::nullopt;
}

std::string modeLabel(CommandContext const& context) {
    return std::string(modeName(context.rules.kind));
}

std::string noTeamLine(std::uint32_t team, CommandContext const& context) {
    return "no team " + std::to_string(team) + " in " + modeLabel(context);
}

CommandReply runMap(ChatCommand const& command, CommandContext const& context) {
    std::string const needle = command.args.empty() ? std::string{} : command.args.front();
    std::vector<std::string> const names(context.map_names.begin(), context.map_names.end());
    if (needle.empty()) return CommandReply{joinNamesIntoLines("maps: ", names), std::nullopt};
    std::vector<std::string> const matches = matchMapNames(context.map_names, needle);
    if (matches.empty()) return refusal("no map matches '" + needle + "'");
    return CommandReply{joinNamesIntoLines("maps: ", matches), std::nullopt};
}

CommandReply runDevTestMap(ChatCommand const& command, CommandContext const& context) {
    if (command.args.empty()) {
        std::vector<std::string> const names(context.all_map_names.begin(),
                                             context.all_map_names.end());
        return CommandReply{joinNamesIntoLines("maps: ", names), std::nullopt};
    }
    std::string const& needle = command.args.front();
    std::vector<std::string> const matches = matchMapNames(context.all_map_names, needle);
    if (matches.size() == 1) {
        return accepted("changing map to " + matches.front(), ChangeMapCommand{matches.front()});
    }
    if (matches.empty()) return refusal("no map matches '" + needle + "'");
    return CommandReply{joinNamesIntoLines("matches: ", matches), std::nullopt};
}

/**
 * \brief The modeName of every mode `isOfferedMode` accepts, in enum order.
 * \return The names `/mode` lists and `/force mode` and `/vote` match against; hidden modes are
 *         absent.
 */
std::vector<std::string> offeredModeNames() {
    std::vector<std::string> names;
    for (ModeKind const kind : k_all_mode_kinds) {
        if (isOfferedMode(kind)) names.emplace_back(modeName(kind));
    }
    return names;
}

CommandReply runMode(CommandContext const& context) {
    return CommandReply{
        joinNamesIntoLines("mode: " + modeLabel(context) + "; modes: ", offeredModeNames()),
        std::nullopt};
}

CommandReply runHelp() {
    CommandReply reply;
    for (std::string_view const line : k_chat_command_help) reply.lines.emplace_back(line);
    return reply;
}

CommandReply forceUsage() {
    return CommandReply{
        {"usage: /force map <map>", "usage: /force mode <mode>", "usage: /force restart",
         "usage: /force ready", "usage: /force bot spawn <team> <count> [l|m|h]",
         "usage: /force <player> kick|spec|core|deep|merc"},
        std::nullopt};
}

CommandReply runForceMap(std::vector<std::string> const& args, CommandContext const& context) {
    if (args.size() < 2) return refusal("usage: /force map <map>");
    std::string const& needle = args[1];
    std::vector<std::string> const matches = matchMapNames(context.map_names, needle);
    if (matches.size() == 1) {
        return accepted("changing map to " + matches.front(), ChangeMapCommand{matches.front()});
    }
    if (matches.empty()) return refusal("no map matches '" + needle + "'");
    return CommandReply{joinNamesIntoLines("matches: ", matches), std::nullopt};
}

CommandReply runForceMode(std::vector<std::string> const& args, CommandContext const& context) {
    if (args.size() < 2) return refusal("usage: /force mode <mode>");
    std::vector<std::string> const names = offeredModeNames();
    std::string const& needle = args[1];
    std::vector<std::string> const matches = matchMapNames(names, needle);
    if (matches.empty()) return refusal("no mode matches '" + needle + "'");
    if (matches.size() > 1) return CommandReply{joinNamesIntoLines("matches: ", matches), {}};
    ModeKind const kind = modeKindFromName(matches.front()).value_or(ModeKind::k_roam);
    if (kind == ModeKind::k_slice_wars && !context.map_hosts_slice_wars) {
        return refusal("slice_wars needs a slice-wars map");
    }
    return accepted("changing mode to " + matches.front(), SetModeCommand{kind});
}

CommandReply runForceBot(std::vector<std::string> const& args, CommandContext const& context) {
    std::string const usage = "usage: /force bot spawn <team> <count> [l|m|h]";
    if (args.size() < 4 || args.size() > 5 || toLowerAscii(args[1]) != "spawn") {
        return refusal(usage);
    }
    std::optional<std::uint32_t> const team = parseDecimal(args[2]);
    std::optional<std::uint32_t> const count = parseDecimal(args[3]);
    std::optional<suit::SuitType> suit;
    if (args.size() == 5) {
        suit = suitFromToken(args[4]);
        if (!suit) return refusal(usage);
    }
    if (!team || !count) return refusal(usage);
    if (!teamPlayableUnder(*team, context.rules.team_count)) {
        return refusal(noTeamLine(*team, context));
    }
    if (*count < 1 || *count > static_cast<std::uint32_t>(k_max_bot_spawn_per_command)) {
        return refusal("count must be 1.." + std::to_string(k_max_bot_spawn_per_command));
    }
    // ISSUE 26-09-28-22 Chat command wording, silent failures and test gaps
    if (context.bot_count + *count > k_max_bots) {
        return refusal("bot limit is " + std::to_string(k_max_bots) + " (" +
                       std::to_string(context.bot_count) + " present)");
    }
    return accepted(
        "spawning " + std::to_string(*count) + " bots on team " + std::to_string(*team),
        SpawnBotsCommand{static_cast<std::uint8_t>(*team), static_cast<int>(*count), suit});
}

CommandReply runForceKick(CommandPlayer const& player) {
    if (player.is_host) return refusal("cannot kick the host");
    return accepted("kicking " + player.name, KickCommand{player.agent_id});
}

CommandReply runForceSpec(CommandPlayer const& player) {
    if (player.is_bot) return refusal("bots cannot spectate; use /force <player> kick");
    if (player.team == k_spectator_team) return refusal(player.name + " is already spectating");
    return accepted("moving " + player.name + " to spectators", SpectateCommand{player.agent_id});
}

CommandReply runForceTeam(std::uint32_t team, std::string const& needle,
                          CommandContext const& context) {
    std::string const team_label(k_team_names[team]);
    if (!teamPlayableUnder(team, context.rules.team_count)) {
        return refusal(team_label + " is not a team in " + modeLabel(context));
    }
    PlayerResolution const resolution = resolvePlayer(context.players, needle);
    if (!resolution.agent_id) return CommandReply{resolution.lines, std::nullopt};
    CommandPlayer const& player = *playerById(context.players, *resolution.agent_id);
    if (player.team == team) return refusal(player.name + " is already on " + team_label);
    return accepted("moving " + player.name + " to " + team_label,
                    MoveTeamCommand{player.agent_id, static_cast<std::uint8_t>(team)});
}

CommandReply runForcePlayer(std::vector<std::string> const& args, CommandContext const& context) {
    std::string const usage = "usage: /force <player> kick|spec|core|deep|merc";
    if (args.size() < 2) return refusal(usage);
    std::string const action = toLowerAscii(args.back());
    std::string needle;
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
        if (!needle.empty()) needle += ' ';
        needle += args[i];
    }
    if (action == "core") return runForceTeam(1, needle, context);
    if (action == "deep") return runForceTeam(2, needle, context);
    if (action == "merc") return runForceTeam(0, needle, context);
    if (action != "kick" && action != "spec") return refusal(usage);
    PlayerResolution const resolution = resolvePlayer(context.players, needle);
    if (!resolution.agent_id) return CommandReply{resolution.lines, std::nullopt};
    CommandPlayer const& player = *playerById(context.players, *resolution.agent_id);
    return action == "kick" ? runForceKick(player) : runForceSpec(player);
}

CommandReply voteUsage() {
    return CommandReply{
        {"usage: /vote <map> [<mode>]", "usage: /vote <player> kick|spec|core|deep|merc"},
        std::nullopt};
}

bool isActionWord(std::string_view word) {
    std::string const lowered = toLowerAscii(word);
    return lowered == "kick" || lowered == "spec" || lowered == "core" || lowered == "deep" ||
           lowered == "merc";
}

std::string playerQuestion(ServerCommand const& command, CommandContext const& context) {
    return std::visit(
        [&](auto const& resolved) -> std::string {
            using Resolved = std::decay_t<decltype(resolved)>;
            if constexpr (std::is_same_v<Resolved, KickCommand>) {
                return "kick " + playerById(context.players, resolved.agent_id)->name;
            } else if constexpr (std::is_same_v<Resolved, SpectateCommand>) {
                return "move " + playerById(context.players, resolved.agent_id)->name +
                       " to spectators";
            } else if constexpr (std::is_same_v<Resolved, MoveTeamCommand>) {
                return "move " + playerById(context.players, resolved.agent_id)->name + " to " +
                       std::string(k_team_names[resolved.team]);
            } else {
                return {};
            }
        },
        command);
}

VoteProposal playerProposal(ServerCommand const& command) {
    if (auto const* kick = std::get_if<KickCommand>(&command)) return *kick;
    if (auto const* spec = std::get_if<SpectateCommand>(&command)) return *spec;
    return std::get<MoveTeamCommand>(command);
}

CommandReply runVotePlayer(std::vector<std::string> const& args, CommandContext const& context) {
    CommandReply forced = runForcePlayer(args, context);
    if (!forced.command) return forced;
    return CommandReply{{},
                        CallVoteCommand{context.sender, playerProposal(*forced.command),
                                        playerQuestion(*forced.command, context)}};
}

CommandReply runVoteMap(std::vector<std::string> const& args, CommandContext const& context) {
    if (args.size() > 2) return refusal("usage: /vote <map> [<mode>]");
    std::vector<std::string> const maps = matchMapNames(context.map_names, args[0]);
    if (maps.empty()) return refusal("no map matches '" + args[0] + "'");
    if (maps.size() > 1) return CommandReply{joinNamesIntoLines("matches: ", maps), {}};
    std::optional<ModeKind> mode;
    if (args.size() == 2) {
        std::vector<std::string> const modes = matchMapNames(offeredModeNames(), args[1]);
        if (modes.empty()) return refusal("no mode matches '" + args[1] + "'");
        if (modes.size() > 1) return CommandReply{joinNamesIntoLines("matches: ", modes), {}};
        ModeKind const kind = modeKindFromName(modes.front()).value_or(ModeKind::k_roam);
        if (kind == ModeKind::k_slice_wars) {
            return refusal("slice_wars cannot be voted; use /force mode");
        }
        if (kind != context.rules.kind) mode = kind;
    }
    std::string const question = "map " + maps.front() + " (" +
                                 std::string(modeName(mode.value_or(context.rules.kind))) + ")";
    return CommandReply{
        {}, CallVoteCommand{context.sender, ChangeMapCommand{maps.front(), mode}, question}};
}

CommandReply runVote(ChatCommand const& command, CommandContext const& context) {
    std::vector<std::string> const& args = command.args;
    if (args.empty()) return voteUsage();
    if (args.size() >= 2 && isActionWord(args.back())) return runVotePlayer(args, context);
    return runVoteMap(args, context);
}

CommandReply runReady(CommandContext const& context, ServerCommand command) {
    if (context.phase != MatchPhase::k_warmup) return refusal("ready is only in warmup");
    return CommandReply{{}, std::move(command)};
}

CommandReply runForce(ChatCommand const& command, CommandContext const& context) {
    std::vector<std::string> const& args = command.args;
    if (args.empty()) return forceUsage();
    std::string const sub = toLowerAscii(args.front());
    if (sub == "map") return runForceMap(args, context);
    if (sub == "mode") return runForceMode(args, context);
    if (sub == "restart") return accepted("restarting the match", RestartCommand{});
    if (sub == "ready") return runReady(context, ForceReadyCommand{context.sender});
    if (sub == "bot") return runForceBot(args, context);
    return runForcePlayer(args, context);
}

// ISSUE 26-09-30-43 Local-play recording, /record reply tests and file start order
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
    if (command.name == "help") return runHelp();
    if (command.name == "map") return runMap(command, context);
    if (command.name == "dev_test_map") return runDevTestMap(command, context);
    if (command.name == "mode") return runMode(context);
    if (command.name == "record") return runRecord(command, context);
    if (command.name == "forfeit") return CommandReply{{}, ForfeitCommand{context.sender}};
    if (command.name == "ready") return runReady(context, ReadyCommand{context.sender});
    if (command.name == "force") return runForce(command, context);
    if (command.name == "vote") return runVote(command, context);
    if (command.name == "y" || command.name == "yes") {
        return CommandReply{{}, CastVoteCommand{context.sender, true}};
    }
    if (command.name == "n" || command.name == "no") {
        return CommandReply{{}, CastVoteCommand{context.sender, false}};
    }
    return refusal("unknown command /" + command.name + "; see /help");
}
}  // namespace

PlayerResolution resolvePlayer(std::span<CommandPlayer const> players, std::string_view needle) {
    if (needle.empty()) return PlayerResolution{std::nullopt, {"no player matches ''"}};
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
