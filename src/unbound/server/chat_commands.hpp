/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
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
#include "src/unbound/world/map_flag_modes.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound {

/// \brief What the sender of a command may do.
enum class CommandRights : std::uint8_t {
    k_player,  ///< /vote and the personal commands
    k_admin,   ///< also /force
    k_host,    ///< also every change command typed bare (local play, the listen host's ego)
};

/// \brief Everything runChatCommand reads about the session, captured by the caller between ticks.
struct CommandContext {
    std::span<std::string const> map_names;      ///< the listed maps (MapCatalog::listed)
    std::span<std::string const> all_map_names;  ///< every map, internal ones too (MapCatalog::all)
    std::span<CommandPlayer const> players;
    ModeRules rules;
    MatchPhase phase = MatchPhase::k_live;  ///< the match phase when the line arrived
    /// bots in the roster plus bots queued by commands not yet executed
    std::size_t bot_count = 0;
    /// sliceWarsLayoutError(active map) has no value.
    bool map_hosts_slice_wars = false;
    std::optional<replay::Fidelity> recording;                   ///< unset when not recording
    replay::Fidelity replay_fidelity = replay::Fidelity::k_low;  ///< the configured one
    std::uint64_t sender = 0;  ///< the agent issuing the command (handleChatOrCommand sets it)
    CommandRights rights = CommandRights::k_player;  ///< the sender's (the caller sets it)
    std::string_view admin_password;                 ///< empty: /admin login is off
    RuleOverlay
        rule_overlay;  ///< settings stored by command, applied at the next map or mode change
    std::string running_preset;  ///< the running preset's name, empty for a plain mode
    /// The session's configured rules (GameConfig), which a mode change starts from
    /// (rulesForModeChange); unset: no parse-time flag-mode check of a mode change.
    std::optional<ModeRules> configured_rules;
    std::int32_t ctf_overtime_min = 0;  ///< GameConfig's, for rulesForModeChange
    /// The active map's flag modes; unset: unknown, so `/mode` is not checked at parse time.
    std::optional<MapFlagModes> active_map_flag_modes;
    std::string active_map_stem;  ///< the active map's catalogue stem, for the refusal line
    /// Each catalogue stem's flag modes (MapCatalog::flag_modes); null or a missing stem: unknown,
    /// so a `/map` to it is not checked at parse time.
    std::map<std::string, MapFlagModes, std::less<>> const* map_flag_modes = nullptr;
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

/// \brief Resolves `needle` against `players`.
/// \detail First by number: a needle of 1 to 9 decimal digits, optionally preceded by one '#',
///   whose value equals some player's agent_id chooses that player (an id is unique). Otherwise
///   (not that shape, or no player has that id) by name: candidates are the players whose name
///   equals `needle` ASCII case-insensitively when at least one does, else those whose name
///   contains it. One candidate: chosen. Several candidates that are all bots with the identical
///   name (byte-equal): the one with the highest agent_id is chosen (so "/kick bot_heavy"
///   repeatedly removes heavies, newest first). Otherwise several: no choice, `lines` is
///   "matches: " + their names joined by ", " in `players` order, wrapped like /list so every
///   line is at most k_max_chat_text_bytes. None: `lines == {"no player matches '<needle>'"}`
///   (clamped to k_max_chat_text_bytes). An empty needle matches nobody. Pure.
[[nodiscard]] PlayerResolution resolvePlayer(std::span<CommandPlayer const> players,
                                             std::string_view needle);

/// \brief The `/help` reply: the grammar and every user-facing command with its arguments, one
///   per line, each 1..48 bytes. The first line names the three prefixes. Never names a command
///   word that runChatCommand answers with "unknown command".
inline constexpr std::array<std::string_view, 23> k_chat_command_help = {
    "use / \\ or !; names match by any part",
    "/help  this list",
    "/list [<what>]  what can be listed",
    "the host types a command bare, e.g. /restart",
    "others: /vote <command> | /force <command>",
    "/force needs admin: /admin <password>",
    "/map <map> [<mode>]",
    "/mode <mode> [<map>]",
    "/restart",
    "/kick <player>",
    "/kickban <player>  kick, banned 10 min",
    "/mute|unmute <player>  chat and voice",
    "/spec|merc|core|deep <player>",
    "settings: /vote|/force <setting> <value>",
    "<player>: a name part or its /list number",
    "/bot spawn <team> <count> [l|m|h]",
    "/force admin <player>  make an admin",
    "/admin <password>  become admin",
    "/ready  toggle your ready in warmup",
    "/force ready  count the warmup as ready",
    "/forfeit  give up your duel slot in warmup",
    "/record [start [low|high] | stop]",
    "/y /yes or /n /no  vote",
};

static_assert(k_kickban_duration_s == 600, "the kickban help line says 10 min");

/// \brief What `/admin <args>` answers a sender who is not the host.
struct AdminAnswer {
    bool granted = false;
    std::string line;  ///< the private refusal; empty when granted
};

/// \brief The login rule of `/admin <args>` for a sender who is not the host. Pure.
/// \detail Checked in this order: no `args`: refused with "usage: /admin <password>";
///   `already_admin`: "you are already admin"; an empty `password`: "admin login is off"; `args`
///   joined by single spaces not byte for byte equal to `password`: "wrong admin password"; else
///   granted, with an empty line. `already_admin` is whether the sender is held as admin now.
[[nodiscard]] AdminAnswer adminLogin(std::vector<std::string> const& args, bool already_admin,
                                     std::string_view password);

/// \brief Executes `command` against `context`. Pure.
/// \detail Conventions: every reply line is at most k_max_chat_text_bytes (longer lines are
///   truncated). "Wrapped" means `prefix` + names joined by ", ", greedily split so each line
///   fits; only the first line carries the prefix, later lines hold the continued names without
///   it; an empty name list gives one line holding just the prefix. A name is never split across
///   two lines unless it alone (on the first line, with the prefix) exceeds the bound, in which
///   case that line is truncated. `<mode>` is the running mode's name: `context.running_preset`
///   when non-empty, else modeName(context.rules.kind). Integers are decimal digits only, at most
///   9 of them ("+1", "-1", "1.0", "0x1", "" and a 10-digit string are not integers). A team is
///   playable exactly when it is not k_spectator_team and is 0 under rules.team_count == 0, else in
///   [1, team_count]; `<TEAM>` is k_team_names[t] ("MERC", "CORE", "DEEP"); a `<team>` in a reply
///   is the parsed value in plain decimal. Sub-command words ("spawn", l/m/h, "start", "stop") and
///   the word after a preamble are matched ASCII case-insensitively; command.name is already
///   lower case. "The player needle" is every arg of the player position joined by single
///   spaces, resolved with resolvePlayer; an unresolved needle answers resolvePlayer's lines with
///   no command. Mode names are commandModeNames() (a hidden mode never matches); a matched preset
///   name P chooses kind findModePreset(P)->kind with preset P, any other name its ModeKind with
///   no preset. The running mode is (rules.kind, running_preset, or no preset when it is empty);
///   a chosen mode equals it when kind and preset are both equal. Map names are `map_names`
///   except for dev_test_map. A setting word is a name with no k_command_words row for which
///   findRuleSetting gives a row S; it behaves as a row with BareUse::k_host, forcible and
///   votable (see "Setting words" below). `<running>` of S is ruleSettingText(S,
///   ruleSettingValue(context.rules, S)); S's stored value is rule_overlay's value for S.key.
///   Dispatch on command.name:
///   - "help": k_chat_command_help, no command, args ignored.
///   - "list": see "/list" below.
///   - "force": rights k_player: {"/force needs admin: /admin <password>"}, no command, checked
///     first. No args: {"usage: /force <command> [<args>]", "commands: " + the names of every
///     listed forcible row in k_command_words order, wrapped}. args[0] lower-cased names the
///     word: no row: "unknown command /force <word>; see /list commands"; a row that is not
///     forcible: "<word> takes no /force"; else the word's change form (below) with the rest of
///     the args. A setting word takes the setting form instead (below).
///   - "vote": any rights. No args: {"usage: /vote <command> [<args>]", "commands: " + every
///     listed votable row's name, wrapped}. No row: "unknown command /vote <word>; see /list
///     commands"; a row that is not votable: "<word> cannot be voted". Else the change form;
///     when it yields a command C, the reply is CallVoteCommand{sender, C, question} and no
///     lines (questions below); refusals and listings pass through unchanged. A setting word
///     takes the setting form, voted the same way.
///   - a setting word bare: the setting form (below), for any rights.
///   - a word whose row has BareUse::k_host (map, mode, restart, kick, kickban, spec, merc, core,
///     deep, mute, unmute, bot, dev_test_map): rights k_host: the change form. Other rights: a
///     votable word answers "use /vote <word> or, as admin, /force <word>", a non-votable one "use
///     /force <word> as admin"; no command. Exception: "dev_test_map" without args lists for any
///     rights ("maps: "
///     + all_map_names, wrapped).
///   - "admin" (bare, any rights): with args and rights k_host: "you are the host". Else
///     adminLogin(args, rights == k_admin, admin_password): a refusal is its line; granted is
///     GrantAdminCommand{sender} and no lines.
///   - "record": no args: "recording (<low|high>)" while `recording` is set, else "not
///     recording". "start" with at most one more arg, which must parse with
///     replay::parseFidelity: while recording, "already recording (<f>)" (<f> the running
///     fidelity) and no command; else RecordCommand{k_start, parsed or unset} and "starting a <f>
///     recording", <f> being the parsed fidelity or `replay_fidelity`. "stop" with no further
///     args: not recording, "not recording" and no command; else RecordCommand{k_stop} and
///     "stopping the recording". Anything else (unknown first arg, a bad fidelity, extra args):
///     "usage: /record [start [low|high] | stop]", checked before the recording state.
///     Fidelities are written as replay::fidelityName.
///   - "forfeit": ForfeitCommand{context.sender}, no reply lines, args ignored (the executor
///     answers a refusal).
///   - "ready": args ignored. phase != k_warmup: "ready is only in warmup", no command. Else
///     ReadyCommand{context.sender} and no reply lines (the executor answers).
///   - "y", "yes": CastVoteCommand{context.sender, true}; "n", "no":
///     CastVoteCommand{context.sender, false}; args ignored; no lines.
///   - anything else, including "", "vote"/"force" excepted: "unknown command /<name>; see
///     /help".
///   Setting words (args are those after the key), in this order:
///   - no args, bare, any rights: "<key> is <running>", plus " (next map: <stored text>)" when a
///     stored value exists and differs from the running value; no command.
///   - no args after /force or /vote, or more than one arg in any form: the usage line, "usage:
///     /<key> <min>..<max>" (k_integer, S.min and S.max in decimal) or "usage: /<key>
///     true|false" (k_bool).
///   - one arg, bare, rights != k_host: "use /vote <key> or, as admin, /force <key>".
///   - one arg that parseRuleSettingValue(S, arg) rejects: the usage line.
///   - the parsed value equals the stored value when one exists, else the running value:
///     "<key> is already <text>", no command.
///   - else SetRuleSettingCommand{key, value} and no lines (the executor announces it); voted
///     question "set <key> to <text>". <text> is ruleSettingText(S, parsed value).
///   Change forms (args are those after the word):
///   - map: no args or more than 2: "usage: /map <map> [<mode>]". args[0] through matchMapNames
///     over map_names: several: "matches: " wrapped; none: "no map matches '<needle>'". args[1]
///     through matchMapNames over the mode names: several: "matches: " wrapped; none: "no mode
///     matches '<needle>'". A slice_wars mode: "slice_wars needs /mode on a slice-wars map".
///     Then the flag-mode check: when map_flag_modes knows <stem>, flagModeRefusal(<rules>,
///     <chosen or running mode name>, its flag modes, <stem>) is the refusal, no command, where
///     <rules> = rulesForModeChange(kind, preset or "", *configured_rules, ctf_overtime_min,
///     rule_overlay) when the command changes the mode (skipped without configured_rules), else
///     withRuleOverlay(rules, rule_overlay) -- the executor's own check, made before any
///     announcement or vote.
///     Accepted: ChangeMapCommand{stem, mode, preset} with mode and preset unset when args[1] is
///     absent or chooses the running mode, else mode the chosen kind and preset the chosen
///     preset (unset for a plain mode); the line "changing map to <stem> (<chosen or running
///     mode name>)". Voted question: "map <stem> (<mode name>)".
///   - mode: no args or more than 2: "usage: /mode <mode> [<map>]". args[0] over the mode names
///     (several, none as above). One arg: SetModeCommand{kind, preset} (preset unset for a plain
///     mode) and "changing mode to <name>"; choosing the current mode is allowed; voted question
///     "mode <name>". Before that (after the slice_wars rules below), with active_map_flag_modes
///     and configured_rules set: flagModeRefusal(rulesForModeChange(kind, preset or "",
///     *configured_rules, ctf_overtime_min, rule_overlay), <name>, *active_map_flag_modes,
///     active_map_stem) is the refusal, no command. Two args: args[1] over map_names as for map,
///     then exactly as `/map <stem> <name>` (same command, line and question). slice_wars
///     (unreachable while it is not offered): with a map arg "slice_wars needs /mode on a
///     slice-wars map"; voted "slice_wars cannot be voted"; else without map_hosts_slice_wars
///     "slice_wars needs a slice-wars map".
///   - restart: RestartCommand and "restarting the match"; args ignored. Voted question:
///     "restart the match".
///   - kick, spec, merc, core, deep: no args: "usage: /<word> <player>". merc, core, deep (team
///     t = 0, 1, 2): t not playable: "<TEAM> is not a team in <mode>", checked before the
///     needle. Then the needle. kick: chosen is_host: "cannot kick the host"; else
///     KickCommand and "kicking <name>". spec: is_bot: "bots cannot spectate; kick them
///     instead"; already k_spectator_team: "<name> is already spectating"; else SpectateCommand
///     and "moving <name> to spectators". Team: already on t: "<name> is already on <TEAM>";
///     else MoveTeamCommand{id, t} and "moving <name> to <TEAM>"; bots and spectators may be
///     moved. Voted questions: "kick <name>", "move <name> to spectators", "move <name> to
///     <TEAM>".
///   - kickban: no args: "usage: /kickban <player>". Then the needle. is_host: "cannot kick the
///     host"; is_bot: "bots cannot be banned; use kick"; else KickBanCommand{id} and
///     "kickbanning <name> for 10 min" (10 = k_kickban_duration_s / 60). Voted: "kickban <name>".
///   - mute: no args: "usage: /mute <player>". Then the needle. is_host: "cannot mute the host";
///     is_bot: "bots cannot be muted"; is_muted: "<name> is already muted"; else
///     MuteCommand{id, true} and "muting <name>". Voted: "mute <name>".
///   - unmute: no args: "usage: /unmute <player>". Then the needle. !is_muted: "<name> is not
///     muted"; else MuteCommand{id, false} and "unmuting <name>". Voted: "unmute <name>".
///   - bot: args must be "spawn", a team integer, a count integer and at most one of l, m, h;
///     otherwise "usage: /bot spawn <team> <count> [l|m|h]". Then, in this order: team not
///     playable: "no team <team> in <mode>"; count outside [1, k_max_bot_spawn_per_command]:
///     "count must be 1..<k_max_bot_spawn_per_command>"; bot_count + count > k_max_bots: "bot
///     limit is <k_max_bots> (<bot_count> present or queued)". Else SpawnBotsCommand{team, count,
///     suit} (suit unset without a token) and "spawning <count> bots on team <team>".
///   - admin (after /force only): no args: "usage: /force admin <player>"; then the needle;
///     is_bot: "bots cannot be admin"; is_host: "<name> is the host"; is_admin: "<name> is
///     already admin"; else GrantAdminCommand{id} and "making <name> admin".
///   - ready (after /force only): args ignored; phase != k_warmup: "ready is only in warmup";
///     else ForceReadyCommand{sender}, no lines.
///   - dev_test_map: no args: "maps: " + all_map_names, wrapped, no command. Else the needle
///     args[0] (later args ignored) through matchMapNames over all_map_names: unique:
///     ChangeMapCommand{name} and "changing map to <name>"; several: "matches: " wrapped; none:
///     "no map matches '<needle>'".
///   /list: no args: {"lists: commands, maps, modes, players, preambles, settings"}. More than 2
///   args: "usage: /list [<what> [<filter>]]". args[0] through matchMapNames over k_command_lists:
///   none: "no list matches '<needle>'"; several: "matches: " wrapped. The chosen list's items:
///   commands = every listed row's name in table order (prefix "commands: "); maps = map_names
///   ("maps: "); modes = the mode names (prefix "mode: <mode>; modes: ", <mode> named even when
///   it is not offered); players = "#<agent_id> <name>" per player in `players` order
///   ("players: "); preambles = k_command_preambles ("preambles: "); settings = "<key> <running>"
///   per k_rule_settings row in order, with " (next map: <stored text>)" appended when a stored
///   value exists and differs from the running one ("settings: "). args[1], when given,
///   filters: matchMapNames over the item names (for players over the names, for settings over
///   the keys, keeping the full item form); no item left: "no <list> entry matches '<filter>'"
///   (<list> the full list name). The reply is the prefix + items, wrapped, no command. Exactly one
///   of: lines and no command (refusal, usage, listing); lines and a command; or no lines and a
///   command (forfeit, ready, /force ready, every /vote that calls one, y, yes, n, no, the /admin
///   login, an accepted setting change bare or after /force).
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
///   the caller to broadcast, and a rejected (whitespace-only) line yields
///   std::monostate.
[[nodiscard]] std::variant<std::monostate, ChatLine, CommandReply> handleChatOrCommand(
    GameServer& server, std::uint64_t from_agent, ChatScope scope, std::string_view text,
    CommandContext const& context);

}  // namespace unbound
