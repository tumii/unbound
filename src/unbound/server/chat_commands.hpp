#pragma once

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

namespace unbound {

/// \brief Everything runChatCommand reads about the session, captured by the caller between ticks.
struct CommandContext {
    std::span<std::string const> map_names;
    std::span<CommandPlayer const> players;
    ModeRules rules;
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
///   chosen (so "/kick bot_heavy" repeatedly removes heavies, newest first). Otherwise several: no
///   choice, `lines` is "matches: " + their names joined by ", " in `players` order, wrapped like
///   /map's list so every line is at most k_max_chat_text_bytes. None: `lines == {"no player
///   matches '<needle>'"}` (clamped to k_max_chat_text_bytes). An empty needle matches nobody.
///   Pure.
[[nodiscard]] PlayerResolution resolvePlayer(std::span<CommandPlayer const> players,
                                             std::string_view needle);

/// \brief Executes `command` against `context`. Pure. Every reply line is at most
///   k_max_chat_text_bytes (a longer line is truncated to it). `<mode>` below is
///   modeName(context.rules.kind); `<player>` is the player needle: every arg from its position
///   on, joined with single spaces. Integers are decimal digits only, at most 9 of them ("+1",
///   "-1", "1.0", "0x1", "" and a 10-digit string are not integers), in the range stated; a
///   `<team>` in a reply is the parsed value in plain decimal. A team is playable exactly when it
///   is not k_spectator_team and is 0 under rules.team_count == 0, else in [1, team_count].
/// \detail By `command.name`:
///   - "map": `/map` with no args lists every name in `map_names` after "maps: ", joined by ", "
///     and greedily split across lines so each is at most k_max_chat_text_bytes; a name is never
///     split across two lines unless a single name (or, on the first line, "maps: " + that name)
///     is already longer than the bound, in which case that line is truncated. `/map <needle>`
///     (args after the first ignored) resolves through matchMapNames: a unique match yields
///     ChangeMapCommand{name} and "changing map to <name>"; several reply "matches: a, b, c" (same
///     split, no command); none replies "no map matches '<needle>'".
///   - "mode": no args: "mode: <mode>; modes: " + every modeName in enum order joined by ", "
///     (same split). With a needle (first arg, later args ignored): matchMapNames over the nine
///     names; unique: SetModeCommand and "changing mode to <name>", except slice_wars when
///     !map_hosts_slice_wars, which replies "slice_wars needs a slice-wars map" and no command;
///     several: "matches: a, b" (same split); none: "no mode matches '<needle>'". Choosing the
///     current mode is allowed (reapplies it).
///   - "restart": RestartCommand and "restarting the match"; args ignored.
///   - "bot": args must be "spawn" (case-insensitive), a team integer, a count integer and at
///     most one suit token "l", "m" or "h" (case-insensitive). A missing or malformed part (fewer
///     than 3 args, first arg not "spawn", non-integer team or count, a 4th arg that is not a
///     suit token, a 5th arg): "usage: /bot spawn <team> <count> [l|m|h]". Checked in this order
///     after that: team not playable: "no team <team> in <mode>"; count outside
///     [1, k_max_bot_spawn_per_command]: "count must be 1..16"; bot_count + count > k_max_bots:
///     "bot limit is 32 (<bot_count> present)". Else SpawnBotsCommand{team, count, suit} (suit
///     unset without a token) and "spawning <count> bots on team <team>".
///   - "kick": no args: "usage: /kick <player>". resolvePlayer's lines when it chooses nobody.
///     Chosen is_host: "cannot kick the host". Else KickCommand and "kicking <name>".
///   - "spec": no args: "usage: /spec <player>". Unresolved: resolvePlayer's lines. Chosen
///     is_bot: "bots cannot spectate; use /kick". Chosen team == k_spectator_team:
///     "<name> is already spectating". Else SpectateCommand and "moving <name> to spectators".
///   - "team": fewer than 2 args or non-integer first arg: "usage: /team <team> <player>". Team
///     not playable: "no team <team> in <mode>". Unresolved player: resolvePlayer's lines. Chosen
///     player already on that team: "<name> is already on team <team>". Else MoveTeamCommand and
///     "moving <name> to team <team>".
///   - "record": no args: "recording (<low|high>)" while `recording` is set, else "not recording".
///     "start" (case-insensitive) with at most one more arg, which must parse with
///     replay::parseFidelity: while recording, "already recording (<f>)" (<f> the running
///     fidelity) and no command; else RecordCommand{k_start, parsed or unset} and "starting a <f>
///     recording", <f> being the parsed fidelity or `replay_fidelity`. "stop" (case-insensitive)
///     with no further args: not recording, "not recording" and no command; else
///     RecordCommand{k_stop} and "stopping the recording". Anything else (unknown first arg, a
///     bad fidelity, extra args): "usage: /record [start [low|high] | stop]", checked before the
///     recording state. Fidelities are written as replay::fidelityName.
///   - "forfeit": any args ignored; yields ForfeitCommand{context.sender} and no reply lines
///     (the executor answers a refusal).
///   - anything else, including "": "unknown command /<name>".
///   Exactly one of: a non-empty `lines` with no command (a refusal), a non-empty `lines`
///   with a command, or ("forfeit" only) an empty `lines` with a command.
/// \todo ISSUE 26-09-15-15 Chat /map admin rights and stale overview after /map
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command,
                                          CommandContext const& context);

/// \brief The one chat entry point: routes `text` from `from_agent` either into a `/`-command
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
