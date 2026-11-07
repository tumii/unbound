#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_server.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/chat_command.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"

namespace unbound {

/// \brief Everything runChatCommand reads about the session, captured by the caller between ticks.
struct CommandContext {
    std::span<std::string const> map_names;      ///< the listed maps (MapCatalog::listed)
    std::span<std::string const> all_map_names;  ///< every map, internal ones too (MapCatalog::all)
    std::span<CommandPlayer const> players;
    ModeRules rules;
    MatchPhase phase = MatchPhase::k_live;  ///< the match phase when the line arrived
    std::size_t bot_count = 0;
    /// sliceWarsLayoutError(active map) has no value.
    bool map_hosts_slice_wars = false;
    std::optional<replay::Fidelity> recording;                   ///< unset when not recording
    replay::Fidelity replay_fidelity = replay::Fidelity::k_low;  ///< the configured one
    std::uint64_t sender = 0;  ///< the agent issuing the command (handleChatOrCommand sets it)
};

/// \brief The private answer to one command: the lines for its sender and the command to execute.
struct CommandReply {
    std::vector<std::string> lines;
    std::optional<ServerCommand> command;
};

/// \brief The outcome of resolving a player needle.
/// \detail `agent_id` is set exactly when one player was chosen; otherwise `lines` holds the reply.
///   When one was chosen `lines` is empty.
struct PlayerResolution {
    std::optional<std::uint64_t> agent_id;
    std::vector<std::string> lines;
};

/// \brief Resolves `needle` against `players` by name, ASCII case-insensitive.
/// \detail Candidates are the players whose name equals `needle` (case-insensitive) when at least
///   one does, else those whose name contains it. One candidate: chosen. Several candidates that
///   are all bots with the identical name (byte-equal): the one with the highest agent_id is
///   chosen (so "/force bot_heavy kick" repeatedly removes heavies, newest first). Otherwise
///   several: no choice, `lines` is "matches: " + their names joined by ", " in `players` order,
///   wrapped like /map's list so every line is at most k_max_chat_text_bytes. None: `lines == {"no
///   player matches '<needle>'"}` (clamped to k_max_chat_text_bytes). An empty needle matches
///   nobody. Pure.
[[nodiscard]] PlayerResolution resolvePlayer(std::span<CommandPlayer const> players,
                                             std::string_view needle);

/// \brief The `/help` reply: every user-facing command with its arguments, one per line, each at
///   most 48 bytes. The first line names the three prefixes. Never lists a command that
///   runChatCommand answers with "unknown command".
inline constexpr std::array<std::string_view, 14> k_chat_command_help = {
    "use / \\ or !; names match by any part",
    "/help  this list",
    "/map [<map>]  list the maps",
    "/mode  list the modes",
    "/record [start [low|high] | stop]",
    "/forfeit  give up your duel slot in warmup",
    "/ready  toggle your ready in warmup",
    "/vote <map> [<mode>]",
    "/vote <player> kick|spec|core|deep|merc",
    "/y /yes or /n /no  vote",
    "/force map <map> | mode <mode>",
    "/force restart | ready",
    "/force bot spawn <team> <count> [l|m|h]",
    "/force <player> kick|spec|core|deep|merc",
};

/// \brief Executes `command` against `context`. Pure. Every reply line is at most
///   k_max_chat_text_bytes (a longer line is truncated to it). `<mode>` below is
///   modeName(context.rules.kind); `<player>` is the player needle: every arg from its position
///   on (up to the last arg exclusive where stated), joined with single spaces. Integers are
///   decimal digits only, at most 9 of them ("+1", "-1", "1.0", "0x1", "" and a 10-digit string
///   are not integers), in the range stated; a `<team>` in a reply is the parsed value in plain
///   decimal. A team is playable exactly when it is not k_spectator_team and is 0 under
///   rules.team_count == 0, else in [1, team_count]. `<TEAM>` is k_team_names[t] ("MERC",
///   "CORE", "DEEP"). Sub-command words and action words are matched ASCII case-insensitively.
/// \detail By `command.name`:
///   - "help": lines == k_chat_command_help in order, no command; args ignored.
///   - "map": no command, ever; internal maps are never listed or matched. No args: "maps: " +
///     every name in `map_names` (the listed maps), joined by ", " and
///     greedily split across lines so each is at most k_max_chat_text_bytes; a name is never split
///     across two lines unless a single name (or, on the first line, "maps: " + that name) is
///     already longer than the bound, in which case that line is truncated. With a needle (first
///     arg, later args ignored): matchMapNames over `map_names`; one or more matches: "maps: " +
///     the matches, same split; none: "no map matches '<needle>'".
///   - "dev_test_map": a developer command, deliberately absent from k_chat_command_help. No args:
///     "maps: " + every name in `all_map_names`, same split as "map". A needle (first arg, later
///     args ignored) through matchMapNames over `all_map_names`: unique: ChangeMapCommand{name}
///     and "changing map to <name>"; several: "matches: a, b, c" (same split, no command); none:
///     "no map matches '<needle>'".
///   - "mode": no command, ever; args ignored: "mode: <mode>; modes: " + every offered mode's
///     modeName (`isOfferedMode`, unbound/game/offered_modes.hpp) in enum order joined by ", "
///     (same split). <mode> is the running mode's name even when it is not offered.
///   - "record": no args: "recording (<low|high>)" while `recording` is set, else "not
///     recording". "start" (case-insensitive) with at most one more arg, which must parse with
///     replay::parseFidelity: while recording, "already recording (<f>)" (<f> the running
///     fidelity) and no command; else RecordCommand{k_start, parsed or unset} and "starting a <f>
///     recording", <f> being the parsed fidelity or `replay_fidelity`. "stop" (case-insensitive)
///     with no further args: not recording, "not recording" and no command; else
///     RecordCommand{k_stop} and "stopping the recording". Anything else (unknown first arg, a
///     bad fidelity, extra args): "usage: /record [start [low|high] | stop]", checked before the
///     recording state. Fidelities are written as replay::fidelityName.
///   - "forfeit": ForfeitCommand{context.sender}, no reply lines, args ignored (the executor
///     answers a refusal).
///   - "ready": args ignored. phase != k_warmup: "ready is only in warmup", no command. Else
///     ReadyCommand{context.sender} and no reply lines (the executor answers).
///   - "force", by its first arg (args[0], case-insensitive):
///     - no args: lines "usage: /force map <map>", "usage: /force mode <mode>",
///       "usage: /force restart", "usage: /force ready", "usage: /force bot spawn <team> <count>
///       [l|m|h]", "usage: /force <player> kick|spec|core|deep|merc", in that order, no command.
///     - "map": no needle (args.size() == 1): "usage: /force map <map>". Else the needle args[1]
///       (later args ignored) through matchMapNames over `map_names`: unique:
///       ChangeMapCommand{name} and "changing map to <name>"; several: "matches: a, b, c" (same
///       split, no command); none: "no map matches '<needle>'".
///     - "mode": no needle: "usage: /force mode <mode>". Else the needle args[1] (later args
///       ignored) through matchMapNames over the offered modes' names: unique: SetModeCommand and
///       "changing mode to <name>" (slice_wars, only once it is offered: refused with
///       "slice_wars needs a slice-wars map" when !map_hosts_slice_wars); several: "matches: a, b"
///       (same split); none (a hidden mode's name included): "no mode matches '<needle>'". Choosing
///       the current mode is allowed.
///     - "restart": RestartCommand and "restarting the match"; later args ignored.
///     - "ready" (a reserved first word like map/mode/restart/bot; later args ignored): phase !=
///       k_warmup: "ready is only in warmup", no command. Else ForceReadyCommand{context.sender}
///       and no reply lines.
///     - "bot": args[1..] must be "spawn", a team integer, a count integer and at most one suit
///       token "l", "m" or "h". A missing or malformed part (fewer than 3 args after "bot", the
///       first not "spawn", non-integer team or count, a 4th that is not a suit token, a 5th):
///       "usage: /force bot spawn <team> <count> [l|m|h]". Checked in this order after that: team
///       not playable: "no team <team> in <mode>"; count outside [1, k_max_bot_spawn_per_command]:
///       "count must be 1..<k_max_bot_spawn_per_command>"; bot_count + count > k_max_bots:
///       "bot limit is <k_max_bots> (<bot_count> present)". Else SpawnBotsCommand{team, count,
///       suit} (suit unset without a token) and "spawning <count> bots on team <team>".
///     - anything else is the player form: the last arg is the action, the args before it are the
///       player needle. Fewer than 2 args, or a last arg that is not one of kick, spec, core,
///       deep, merc: "usage: /force <player> kick|spec|core|deep|merc", no command. Then by
///       action:
///       - kick: resolvePlayer's lines when it chooses nobody; chosen is_host: "cannot kick the
///         host"; else KickCommand and "kicking <name>".
///       - spec: unresolved: resolvePlayer's lines; chosen is_bot: "bots cannot spectate; use
///         /force <player> kick" (the literal text "<player>"); chosen team == k_spectator_team:
///         "<name> is already spectating"; else SpectateCommand and "moving <name> to
///         spectators".
///       - core, deep, merc (team t = 1, 2, 0): t not playable: "<TEAM> is not a team in <mode>"
///         (checked before the needle is resolved); unresolved: resolvePlayer's lines; chosen
///         player's team == t: "<name> is already on <TEAM>"; else MoveTeamCommand{id, t} and
///         "moving <name> to <TEAM>". Bots and spectators may be moved.
///   - "vote": no args: lines "usage: /vote <map> [<mode>]", "usage: /vote <player>
///     kick|spec|core|deep|merc", no command. With at least 2 args and a last arg that is an
///     action word (kick, spec, core, deep, merc): the player form, checked exactly as /force's
///     player form (same refusal lines in the same order); accepted it yields CallVoteCommand
///     {context.sender, the KickCommand / SpectateCommand / MoveTeamCommand /force would yield,
///     question} and no lines, the question being "kick <name>", "move <name> to spectators" or
///     "move <name> to <TEAM>" (<name> the chosen player's name). Otherwise the map form: more
///     than 2 args: "usage: /vote <map> [<mode>]". args[0] through matchMapNames over
///     `map_names`: several: "matches: …" (as /force map), none: "no map matches '<needle>'".
///     args[1], when given, through matchMapNames over the offered modes' names: several:
///     "matches: …", none (a hidden mode's name included): "no mode matches '<needle>'";
///     slice_wars, only once it is offered: "slice_wars cannot be voted; use /force mode".
///     Accepted: CallVoteCommand{context.sender, ChangeMapCommand{stem, mode}, "map <stem> (<mode
///     name>)"} and no lines, `mode` unset when args[1] is absent or names the current mode (the
///     question then names the current mode).
///   - "y", "yes": CastVoteCommand{context.sender, true}; "n", "no":
///     CastVoteCommand{context.sender, false}; args ignored; no lines.
///   - anything else, including "": "unknown command /<name>; see /help" (the name as parsed,
///     lower case).
///   Exactly one of: a non-empty `lines` with no command (a refusal or a listing), a non-empty
///   `lines` with a command, or ("forfeit", "ready", "force ready", "vote", "y", "yes", "n", "no"
///   only) an empty `lines` with a command.
/// \todo ISSUE 26-09-15-15 Chat /map admin rights and stale overview after /map
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command,
                                          CommandContext const& context);

/// \brief The one chat entry point: routes `text` from `from_agent` either into a chat command
///   (never stored, never broadcast) or into `server`'s ordinary chat.
/// \detail `text` is run through `sanitizeChatText` first (control bytes dropped, truncated to
///   k_max_chat_text_bytes). `isChatCommand` on the sanitized text then selects
///   `parseChatCommand` + `runChatCommand(…, context)` (with context.sender = `from_agent`),
///   whose CommandReply is returned for the
///   caller to deliver privately to `from_agent` alone. Otherwise this calls
///   `server.postChat(from_agent, scope, <sanitized text>)`: a routed ChatLine is returned for
///   the caller to broadcast as before, and a rejected (whitespace-only) line yields
///   std::monostate.
[[nodiscard]] std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    CommandContext const& context);

}  // namespace unbound
