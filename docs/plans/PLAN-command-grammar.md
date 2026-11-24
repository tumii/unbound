# PLAN-command-grammar: verb-first chat commands with host, admin and vote rights, /list and player numbers

Status: ready
Pair: normal
Backlog source: docs/backlog/command-line-interface.md (plan 1 of 7, see "Out of scope / follow-ups")
Concept sources: guidance/unbound - menus.csv row "if you have a server set up, you can link it to your team and manage admin rights and server settings from here, too." (admin rights exist as a server concept; no row fixes the chat grammar, the draft does). No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The chat line becomes the server's command line: a command is a verb first (`/map kata_t2 ctf`, `/kick 7`), typed bare by the host (local play, listen host), put to a vote by anyone (`/vote map kata_t2`), or forced by an admin (`/force kick 7`).
Today every player may `/force` anything; after this plan only the host and admins can, which is what a public server needs.
`/list` names everything a command can take, and a player can be addressed by the number `/list players` shows.

## Scope

- In:
  - Verb-first grammar for every change command: `map <map> [<mode>]`, `mode <mode> [<map>]`, `restart`, `kick <player>`, `spec|merc|core|deep <player>`, `bot spawn <team> <count> [l|m|h]`, `dev_test_map <map>`; under `/force` also `admin <player>` (grant) and `ready` (force the warmup ready).
  - Rights: `CommandRights` k_host (local play's ego, the listen host's ego), k_admin (a joiner granted admin), k_player. The host types change commands bare; `/force <command>` needs k_admin or k_host; `/vote <command>` is anyone's.
  - Votable: map, mode, restart, kick, spec, merc, core, deep (developer decision; kickban joins in PLAN-kickban-mute, mute/unmute too, settings in PLAN-rule-settings-chat). Not votable: bot, dev_test_map, admin, ready under force.
  - `/list [<what> [<filter>]]` over the lists commands, maps, modes, players, preambles; `/map` and `/mode` no longer list.
  - Player numbers: the agent id, shown by `/list players` as `#<id> <name>`; a needle `<digits>` or `#<digits>` equal to a listed id picks that player.
  - `/admin <password>` login against `GameHost::setAdminPassword` (default empty = login off; PLAN-admin-password-config feeds the configured value); `/force admin <player>` grants admin; admin lasts until that joiner's next Hello or departure.
  - A shared grammar table `src/unbound/world/command_grammar.hpp` (verbs, who may use them, argument kinds, list names, mode names) read by the parser here and by the tab completer of PLAN-chat-history-completion.
  - `/help` rewritten for the new grammar.
- Out:
  - kickban, mute, unmute (PLAN-kickban-mute); settings and the rabbit/ftdm mode names (PLAN-rule-settings-*); the config field (PLAN-admin-password-config); history and tab completion (PLAN-chat-history-completion).
  - Revoking admin, a password retry limit, gating `/record` by rights (it stays anyone's, as today): follow-ups.
  - The chat cooldown on commands (ISSUE 26-11-03-17) is untouched; it keeps applying to command lines.
  - No back-compat for the old verb-last forms (`/force <player> kick`, `/vote <map>`, `/vote <player> kick`, listing `/map`, `/mode`): they now get the new usage or "unknown command" answers.

## Current state

- `src/unbound/world/chat_command.hpp`: `isChatCommand`, `parseChatCommand` (prefix `/`, `\`, `!` + letter; lower-cased name, args in original case), `matchMapNames` (exact case-insensitive match wins, else every name containing the needle). Unchanged by this plan.
- `src/unbound/server/chat_commands.hpp/.cpp`: `CommandContext` (map names, all map names, players, rules, phase, bot_count, map_hosts_slice_wars, recording, replay_fidelity, sender), `CommandReply`, `resolvePlayer`, `k_chat_command_help` (14 lines, each at most 48 bytes, `static_assert` in the .cpp), `runChatCommand`, `handleChatOrCommand`. Grammar today: `/map [<needle>]` and `/mode` only list; every change is `/force map|mode|restart|ready|bot spawn …` or verb-last `/force <player> kick|spec|core|deep|merc`; `/vote <map> [<mode>]` and `/vote <player> <action>`; no rights check anywhere (STATUS network: "every change sits under /force"; KEYS.md: "Every player may run `/force`"). `offeredModeNames()` is a private helper in the .cpp.
- `src/unbound/server/server_command.hpp`: the `ServerCommand` variant (ChangeMap, SetMode, Restart, SpawnBots, Kick, Spectate, MoveTeam, Record, Forfeit, Ready, ForceReady, CallVote, CastVote), `VoteProposal = variant<ChangeMap, Kick, Spectate, MoveTeam>`, `CommandPlayer{agent_id, name, team, is_bot, is_host}`.
- `src/unbound/server/game_host.cpp` `routeChatOrCommand` builds `CommandContext` positionally from `m_map_catalog`, `commandPlayers()`, rules, phase, bot count, slice-wars fact, recording; CallVote/CastVote go to `handleVoteCommand` at once, every other command to `queueCommand`. `settleVote` queues the passed proposal with `std::visit` (generic over the variant). `commandPlayers()` order: ego (when `m_local_player_is_playing`), joiners with ids in join order, then bots. Joiner chat reaches `routeChatOrCommand` only with an agent id (`k_chat` case). `onHello` re-opens a slot and resets per-joiner state; `releaseJoiner`/`releaseJoinerByPeer` drop it. `k_ego_agent_id == 0` (`unbound/state/world.hpp`); `addAgent` mints from 1.
- `src/unbound/session/local_session.cpp` (around line 477) builds its own `CommandContext` and runs `handleChatOrCommand`, then `localCommandReply` (CallVote passes at once as its proposal, generic over the proposal) and `tutorialCommandReply` (blocks every reply that carries a command).
- Executors `session/host_commands.cpp` and `session/local_commands.cpp` dispatch with an `if constexpr` chain and silently ignore alternatives they do not name; SetMode and Restart are already executed there.
- Issues: ISSUE 26-09-15-15 item (a) ("Every player may run /map (no admin rights / passwords)") is resolved by this plan; the orchestrator ticks (a) at landing. The `\todo ISSUE 26-09-15-15` link on `runChatCommand` stays (item (b) is open). ISSUE 26-09-28-22 (bot cap wording) stays open and its code link stays.

## Design

### Modules and files

- `src/unbound/world/command_grammar.hpp` + `.cpp` (new target `//src/unbound/world:command_grammar`, deps `//unbound/game:game_mode`, `//unbound/game:offered_modes`): data plus two lookups. world -> game is an allowed edge.
- `src/unbound/server/server_command.hpp`: `GrantAdminCommand`, `CommandPlayer::is_admin`, `VoteProposal` gains SetMode and Restart.
- `src/unbound/server/chat_commands.hpp/.cpp`: `CommandRights`, two `CommandContext` fields, the new dispatcher, `resolvePlayer` numbers, new `k_chat_command_help`; `offeredModeNames()` is deleted in favour of `commandModeNames()`. New dep `//src/unbound/world:command_grammar`.
- `src/unbound/server/game_host.hpp/.cpp`: `setAdminPassword`, `isAdmin`, `Joiner::is_admin`, rights in the context, GrantAdmin handled at once.
- `src/unbound/session/local_session.cpp`: `context.rights = CommandRights::k_host`.
- No new dependency edge between packages; no wire, snapshot or sim change.

### Grammar (the decisions the parser implements)

A command line is `<prefix><word> <args…>` (`parseChatCommand`); `word` is matched exactly (already lower-cased), never by substring.

| word | bare | `/force` | `/vote` | listed | args (bare / after a preamble) |
|---|---|---|---|---|---|
| help | anyone | – | – | yes | – |
| list | anyone | – | – | yes | list name, list filter |
| map | host | yes | yes | yes | map, mode |
| mode | host | yes | yes | yes | mode, map |
| restart | host | yes | yes | yes | – |
| kick | host | yes | yes | yes | player |
| spec | host | yes | yes | yes | player |
| merc | host | yes | yes | yes | player |
| core | host | yes | yes | yes | player |
| deep | host | yes | yes | yes | player |
| bot | host | yes | – | yes | – |
| admin | anyone (login) | yes (grant) | – | yes | – / player |
| ready | anyone (own toggle) | yes (force ready) | – | yes | – |
| forfeit | anyone | – | – | yes | – |
| record | anyone | – | – | yes | – |
| y, yes, n, no | anyone | – | – | yes | – |
| dev_test_map | host | yes | – | no | map |

Preambles: `vote`, `force` (in that order). Lists: `commands`, `maps`, `modes`, `players`, `preambles` (in that order). "host" in the bare column means `rights == k_host`.

Rights resolution (GameHost): `from_agent == k_ego_agent_id` -> k_host (only the host's own `postLocalChat` uses id 0); a joiner whose `Joiner::is_admin` is set -> k_admin; else k_player. Local play: always k_host. Dedicated server: no k_host sender exists.

Reply texts are fixed in the API sketch below (they are the contract the tester pins).

### Admin state

`Joiner::is_admin` (bool, false on creation and reset in `onHello`, so a reconnect logs in again; gone with the joiner on release). Keyed per connection, not per uid, because uids are unauthenticated (`GameServer::setAgentUid` doc) and a uid key would let anyone claiming a uid inherit admin.
`GrantAdminCommand{agent}` is applied in `routeChatOrCommand` right after `runChatCommand` returns it (like the vote commands, never queued): set `is_admin` on the joiner owning `agent` (no such joiner: nothing), then broadcast the server line `"<name> is admin"` (name from `commandPlayers()`, clamped). Login and grant both yield it.
The password lives in `GameHost::m_admin_password` (empty until `setAdminPassword`), handed to `runChatCommand` as `CommandContext::admin_password`. Compared byte-exact (case-sensitive) with the args joined by single spaces.

### Numbers

- `k_chat_command_help` line bound stays 48 bytes (existing `k_max_help_line_bytes`, chat panel width); every reply line stays clamped to `k_max_chat_text_bytes` (128, `world/chat.hpp`).
- Player numbers are at most 9 decimal digits (the existing `parseDecimal` bound).

### Public API sketch

`src/unbound/world/command_grammar.hpp`:

```cpp
/// \brief Who may type a command word without a preamble.
enum class BareUse : std::uint8_t {
    k_anyone,  ///< every sender
    k_host,    ///< only a sender with CommandRights::k_host (local play, the listen host)
};

/// \brief What one argument position of a command takes; drives /list and tab completion.
enum class CommandArg : std::uint8_t { k_none, k_map, k_mode, k_player, k_list_name, k_list_filter };

/// \brief One command word of the chat command line.
/// \detail `bare_args` are the arguments of the bare form, `preamble_args` those after `/vote` or
///   `/force` (they differ only for `admin`: a password bare, a player after `/force`). A
///   `k_player` argument takes every remaining word.
struct CommandWord {
    std::string_view name;
    BareUse bare = BareUse::k_anyone;
    bool forcible = false;  ///< valid after /force
    bool votable = false;   ///< valid after /vote
    bool listed = true;     ///< shown by /list commands and offered by tab completion
    std::array<CommandArg, 2> bare_args{CommandArg::k_none, CommandArg::k_none};
    std::array<CommandArg, 2> preamble_args{CommandArg::k_none, CommandArg::k_none};
};

/// \brief Every command word, in the order /list commands shows them: help, list, map, mode,
///   restart, kick, spec, merc, core, deep, bot, admin, ready, forfeit, record, y, yes, n, no,
///   dev_test_map (unlisted).
inline constexpr std::array<CommandWord, 20> k_command_words{/* rows as the Design table */};

/// \brief The preamble words, in /list preambles order: "vote", "force".
inline constexpr std::array<std::string_view, 2> k_command_preambles{"vote", "force"};

/// \brief The list names /list takes, in order: "commands", "maps", "modes", "players",
///   "preambles".
inline constexpr std::array<std::string_view, 5> k_command_lists{"commands", "maps", "modes",
                                                                "players", "preambles"};

/// \brief The row of k_command_words whose name equals `name` byte for byte, or nullptr.
[[nodiscard]] CommandWord const* findCommandWord(std::string_view name);

/// \brief The mode names a command matches and lists: modeName(kind) for every kind in
///   k_all_mode_kinds order for which isOfferedMode(kind) holds. A hidden mode is absent.
[[nodiscard]] std::vector<std::string> commandModeNames();
```

`src/unbound/server/server_command.hpp`:

```cpp
/// \brief Make the joiner `agent_id` an admin (`/admin <password>` for the sender itself,
///   `/force admin <player>`); GameHost applies it at once, it is never queued.
struct GrantAdminCommand {
    std::uint64_t agent_id = 0;
};

/// \brief What a vote may decide: the commands their `/force` twins yield.
using VoteProposal = std::variant<ChangeMapCommand, SetModeCommand, RestartCommand, KickCommand,
                                  SpectateCommand, MoveTeamCommand>;

// ServerCommand gains GrantAdminCommand as its last alternative.

struct CommandPlayer {
    // ... existing fields ...
    bool is_admin = false;  ///< a joiner GameHost holds as admin
};
```

`src/unbound/server/chat_commands.hpp`:

```cpp
/// \brief What the sender of a command may do.
enum class CommandRights : std::uint8_t {
    k_player,  ///< /vote and the personal commands
    k_admin,   ///< also /force
    k_host,    ///< also every change command typed bare (local play, the listen host's ego)
};

struct CommandContext {
    // ... existing fields, unchanged order ...
    CommandRights rights = CommandRights::k_player;  ///< the sender's (the caller sets it)
    std::string_view admin_password;                 ///< empty: /admin login is off
};

/// \brief Resolves `needle` against `players`.
/// \detail First by number: a needle of 1 to 9 decimal digits, optionally preceded by one '#',
///   whose value equals some player's agent_id chooses that player (an id is unique). Otherwise
///   (not that shape, or no player has that id) by name exactly as before: candidates are the
///   players whose name equals `needle` ASCII case-insensitively when at least one does, else
///   those whose name contains it; one candidate: chosen; several that are all bots with the
///   byte-equal name: the highest agent_id; otherwise several: `lines` is "matches: " + their
///   names joined by ", " in `players` order, wrapped like /list; none: {"no player matches
///   '<needle>'"} (clamped). An empty needle matches nobody. Pure.
[[nodiscard]] PlayerResolution resolvePlayer(std::span<CommandPlayer const> players,
                                             std::string_view needle);

/// \brief The /help reply, one line each, every line 1..48 bytes, in this order:
inline constexpr std::array<std::string_view, 20> k_chat_command_help = {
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
    "/spec|merc|core|deep <player>",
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

/// \brief Executes `command` against `context`. Pure.
/// \detail Conventions: every reply line is at most k_max_chat_text_bytes (longer lines are
///   truncated). "Wrapped" means joined by ", " after a prefix and greedily split so each line
///   fits, a name never split unless it alone exceeds the bound (today's joinNamesIntoLines).
///   `<mode>` is modeName(context.rules.kind). Integers, playable teams, `<TEAM>` and
///   case-insensitive sub-words are as before (decimal digits only, at most 9; a team is
///   playable when it is not k_spectator_team and is 0 under team_count 0, else in
///   [1, team_count]; k_team_names). "The player needle" is every arg of the player position
///   joined by single spaces, resolved with resolvePlayer; an unresolved needle answers
///   resolvePlayer's lines with no command.
///   Dispatch on command.name:
///   - "help": k_chat_command_help, no command, args ignored.
///   - "list": see "/list" below.
///   - "force": rights k_player: {"/force needs admin: /admin <password>"}, no command, checked
///     first. No args: {"usage: /force <command> [<args>]", "commands: " + the names of every
///     listed forcible word, in k_command_words order, wrapped}. args[0] lower-cased names the
///     word: no row: "unknown command /force <word>; see /list commands"; a row that is not
///     forcible: "<word> takes no /force" ; else the word's change form (below) with the rest of
///     the args.
///   - "vote": any rights. No args: {"usage: /vote <command> [<args>]", "commands: " + every
///     listed votable word's name, wrapped}. No row: "unknown command /vote <word>; see /list
///     commands"; a row that is not votable: "<word> cannot be voted". Else the change form;
///     when it yields a command C, the reply is CallVoteCommand{sender, C, question} and no
///     lines; refusals pass through unchanged.
///   - a word whose row has BareUse::k_host (map, mode, restart, kick, spec, merc, core, deep,
///     bot, dev_test_map): rights k_host: the change form. Other rights: a votable word answers
///     "use /vote <word> or, as admin, /force <word>", a non-votable one "use /force <word> as
///     admin"; no command. Exception: "dev_test_map" without args lists for anyone ("maps: " +
///     all_map_names, wrapped).
///   - "admin" (bare, any rights): no args: "usage: /admin <password>"; rights k_host: "you are
///     the host"; rights k_admin: "you are already admin"; admin_password empty: "admin login is
///     off"; the args joined by single spaces equal admin_password: GrantAdminCommand{sender}
///     and no lines; else "wrong admin password".
///   - "ready", "forfeit", "record", "y", "yes", "n", "no": exactly as before.
///   - anything else: "unknown command /<name>; see /help".
///   Change forms (args are those after the word):
///   - map: no args or more than 2: "usage: /map <map> [<mode>]". args[0] through matchMapNames
///     over map_names: several: "matches: " wrapped; none: "no map matches '<needle>'". args[1]
///     through matchMapNames over commandModeNames(): several: "matches: " wrapped; none: "no
///     mode matches '<needle>'". Accepted: ChangeMapCommand{stem, mode} with mode unset when
///     args[1] is absent or names context.rules.kind, and the line "changing map to <stem>
///     (<new or current mode name>)". Voted: question "map <stem> (<mode name>)".
///   - mode: no args or more than 2: "usage: /mode <mode> [<map>]". args[0] over
///     commandModeNames() (several, none as above). One arg: SetModeCommand{kind} and "changing
///     mode to <name>" (slice_wars without map_hosts_slice_wars: "slice_wars needs a slice-wars
///     map"); choosing the current mode is allowed. Two args: args[1] over map_names as for map;
///     ChangeMapCommand{stem, kind, unset when kind == context.rules.kind} and "changing map to
///     <stem> (<mode name>)". Voted: one arg "mode <name>", two args "map <stem> (<mode
///     name>)". A slice_wars mode together with a map arg: "slice_wars needs /mode on a
///     slice-wars map"; a voted slice_wars: "slice_wars cannot be voted" (both unreachable while
///     slice_wars is not offered).
///   - restart: RestartCommand and "restarting the match"; args ignored. Voted: "restart the
///     match".
///   - kick, spec, merc, core, deep: no args: "usage: /<word> <player>". merc, core, deep (team
///     t = 0, 1, 2): t not playable: "<TEAM> is not a team in <mode>", checked before the
///     needle. Then the needle. kick: chosen is_host: "cannot kick the host"; else
///     KickCommand and "kicking <name>". spec: is_bot: "bots cannot spectate; kick them
///     instead"; already k_spectator_team: "<name> is already spectating"; else SpectateCommand
///     and "moving <name> to spectators". Team: already on t: "<name> is already on <TEAM>";
///     else MoveTeamCommand{id, t} and "moving <name> to <TEAM>". Voted questions: "kick
///     <name>", "move <name> to spectators", "move <name> to <TEAM>".
///   - bot: args must be "spawn", a team integer, a count integer and at most one of l, m, h;
///     otherwise "usage: /bot spawn <team> <count> [l|m|h]"; then today's team, count and cap
///     refusals and SpawnBotsCommand with "spawning <count> bots on team <team>".
///   - admin (after /force only): no args: "usage: /force admin <player>"; then the needle;
///     is_bot: "bots cannot be admin"; is_host: "<name> is the host"; is_admin: "<name> is
///     already admin"; else GrantAdminCommand{id} and "making <name> admin".
///   - ready (after /force only): phase != k_warmup: "ready is only in warmup"; else
///     ForceReadyCommand{sender}, no lines.
///   - dev_test_map: no args: "maps: " + all_map_names, wrapped, no command; else as before (a
///     unique match over all_map_names: ChangeMapCommand{name} and "changing map to <name>";
///     several: "matches: "; none: "no map matches '<needle>'").
///   /list: no args: {"lists: commands, maps, modes, players, preambles"}. More than 2 args:
///   "usage: /list [<what> [<filter>]]". args[0] through matchMapNames over k_command_lists:
///   none: "no list matches '<needle>'"; several: "matches: " wrapped. The chosen list's items:
///   commands = every listed row's name in table order (prefix "commands: "); maps = map_names
///   ("maps: "); modes = commandModeNames() (prefix "mode: <mode>; modes: "); players =
///   "#<agent_id> <name>" per player in `players` order ("players: "); preambles =
///   k_command_preambles ("preambles: "). args[1], when given, filters: matchMapNames over the
///   item names (for players over the names, keeping the "#<id> <name>" form); no item left:
///   "no <list> entry matches '<filter>'". The reply is the prefix + items, wrapped, no command.
///   Exactly one of: lines and no command (refusal, usage, listing); lines and a command; or
///   no lines and a command (forfeit, ready, /force ready, every /vote that calls one, y, yes,
///   n, no, the /admin login).
/// \todo ISSUE 26-09-15-15 Chat /map admin rights and stale overview after /map
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command,
                                          CommandContext const& context);
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief The password `/admin <password>` is checked against; empty (the default) turns the
///   login off. Byte-exact, case-sensitive.
void setAdminPassword(std::string password);

/// \brief Whether `agent_id` is a joiner currently held as admin. False for the host's ego (it
///   has host rights, not admin), bots, unknown ids and a joiner after its next Hello.
[[nodiscard]] bool isAdmin(std::uint64_t agent_id) const;
```

Doxygen additions on GameHost's class detail (chat bullet): a command line is run with rights k_host for `k_ego_agent_id`, k_admin for a joiner held as admin, else k_player, and `admin_password` as set. A returned GrantAdminCommand{agent} is applied at once: the joiner owning `agent` is held as admin until its next Hello or its release, and every client gets the server line "<name> is admin" (deliverChat, k_server_chat_agent_id, k_all, clamped); an agent no joiner owns changes nothing and gets no line. `commandPlayers()` sets `is_admin` from the same state.

### Blast radius

| changed header | target | rdeps (of 1570) |
|---|---|---|
| world/command_grammar.hpp (new) | //src/unbound/world:command_grammar | 0 today |
| server/server_command.hpp | //src/unbound/server:server_command | 53 |
| server/chat_commands.hpp | //src/unbound/server:chat_commands | 50 |
| server/game_host.hpp | //src/unbound/server:game_host | 48 |

No header the whole tree includes. Changed files: 9 (2 new) plus the existing tests whose command strings move to the new grammar; modules: world, server, session (one line). Rough size: 100–130 coder turns, most of it the dispatcher rewrite in chat_commands.cpp.

### Derived data

None: no wire message, snapshot, kernel hash, replay or map changes. `docs/KEYS.md` (the /help block and the command prose) and `docs/status/network.md` are the orchestrator's to update at landing.

## Acceptance criteria

1. `k_chat_command_help` equals the 20 lines of the sketch, each 1..48 bytes (the `static_assert` in chat_commands.cpp still guards the bound).
2. `k_command_words` has the 20 rows of the Design table in that order with those flags and arguments; `findCommandWord` returns nullptr for "vote", "force" and any name not in it.
3. A k_player sender's `/force <anything>` gets "/force needs admin: /admin <password>" and no command; a k_admin or k_host sender's `/force kick <bot name>` yields KickCommand.
4. A bare `/map <stem>` yields ChangeMapCommand for k_host and the "use /vote map …" refusal for k_admin and k_player; `/bot …` bare by a non-host answers "use /force bot as admin".
5. `/vote <word>` yields CallVoteCommand for map, mode, restart, kick, spec, merc, core, deep and "<word> cannot be voted" for bot, admin, ready (from any rights).
6. `/list` with each list name answers the documented prefix and items; `/map` without args answers "usage: /map <map> [<mode>]".
7. `resolvePlayer(players, "#<id>")` and `"<id>"` pick the player with that agent_id; a digit needle that is no id falls back to name matching.
8. On a GameHost with `setAdminPassword("pw")`: a joiner's `/admin pw` makes `isAdmin(its id)` true and broadcasts "<name> is admin"; `/admin nope` answers "wrong admin password" privately and changes nothing; after that joiner's next Hello `isAdmin` is false; without `setAdminPassword` the login answers "admin login is off".
9. A host's `/force admin <joiner>` makes that joiner admin; the joiner's `/force restart` then yields a queued RestartCommand.
10. A passed `/vote mode <m>` queues SetModeCommand and a passed `/vote restart` queues RestartCommand (`takePendingCommands`).
11. Local play's ego runs bare change commands (rights k_host); `tutorialCommandReply` still refuses every command-carrying reply.
12. `bazel test //...` and `//:smoke` pass; the existing tests that sent the old grammar send the new one with the same intent.

## Test contract

- `findCommandWord`: every table name (found, flags as the table), "vote", "force", "", "MAP" (case: nullptr, matching is byte-exact), "ma" (nullptr: no substring lookup).
- `commandModeNames`: equals the offered modes' names in enum order; contains no hidden mode (control, roughball, slice_wars while not offered). Do not hard-code the list: derive it from `isOfferedMode` over `k_all_mode_kinds`.
- `resolvePlayer`: number classes `"<id>"`, `"#<id>"`, `"##1"` (not a number: name match), `"#"` alone, a 10-digit string (not a number), a number no player has (falls to names, so "no player matches"), id 0 (the host ego when listed); the existing name classes stay (exact beats substring, identical bots pick highest id, several, none, empty).
- `runChatCommand`, per rights (k_player, k_admin, k_host) × form (bare, /force, /vote):
  - every bare host word under each rights; each votable and non-votable word under /vote; each forcible and non-forcible word under /force; `/force` and `/vote` alone (usage + derived command list: assert the names are exactly the forcible/votable listed rows, not a literal list).
  - map/mode: 0, 1, 2, 3 args; unique, several, no match for map and mode needles; mode equal to the running mode (mode unset, line names the current mode); `/mode <m> <map>` and `/map <map> <m>` yield equal commands.
  - kick/spec/team: no args; unresolved; host; bot; already spectating / already on the team; team not playable under team_count 0 and 2.
  - admin bare: no args; k_host; k_admin; empty password; equal; wrong case; a password with an inner space (args joined by one space); `/force admin`: no args, bot, host, already admin, grant.
  - `/list`: no args, each list, a substring list name ("pla"), an ambiguous needle that matches two lists (e.g. "s" matches several), unknown, a filter that keeps some and one that keeps none, 3 args.
  - The "exactly one of" rule over all of the above.
  - `/help` lines: count equals the array, each 1..48 bytes, and no `/`-word in them (help, list, map, mode, restart, kick, spec, merc, core, deep, bot, force, admin, ready, forfeit, record, vote, y, yes, n, no) answers "unknown command".
- `GameHost` (with a LoopbackLink joiner, as the existing game_host tests do): login right, wrong, off; `isAdmin` false after a second Hello on the same peer and after release; grant by the host ego; a joiner's `/force` before and after the grant; vote proposals SetMode and Restart queued when passed; `commandPlayers()[i].is_admin` mirrors `isAdmin`.
- Smoke scenario (GameHost, one joiner): the joiner's `/force restart` is refused; the host's `/force admin <joiner>` broadcasts "<joiner> is admin"; the joiner's `/force restart` then reaches `takePendingCommands`; the joiner's `/list players` answers a line containing "#<its id> <its name>".
- Do not test: exact wrapping positions beyond "each line fits", the order of internal checks not stated above, the reply text of unchanged commands (record, ready, forfeit) beyond what their existing tests pin.

## Playtest steps

`P-MOD-77` Listen host with one joining client (second machine or `./play --connect 127.0.0.1`):
1. On the joiner type `/force restart`: the joiner sees "/force needs admin: /admin <password>"; nothing restarts.
2. On the host type `/force admin <joiner name>` (or its number from `/list players`): everyone sees "<name> is admin".
3. On the joiner type `/force map <another map>`: the countdown starts for everyone.
4. On the joiner type `/vote restart`, answer `/y` on the host: the match restarts.
5. On the host type `/kick 1` style with the joiner's number: the joiner is kicked.
Wrong: step 1 restarts; step 3 refused; numbers pick the wrong player.

## Sequencing

1. `world/command_grammar.hpp/.cpp` and its BUILD target (no users yet). Builds alone.
2. `server_command.hpp`: `GrantAdminCommand` (last ServerCommand alternative), `CommandPlayer::is_admin`, `VoteProposal` with SetMode and Restart. Builds (executors ignore the new alternative; `settleVote` and `localCommandReply` visit generically).
3. One commit (the parser's rights and the callers that set them cannot land apart: with the default k_player every host-sent `/force` in the existing tests would fail):
   - `chat_commands.hpp/.cpp`: `CommandRights`, the two context fields, `resolvePlayer` numbers, the dispatcher, `/help`; BUILD dep on `//src/unbound/world:command_grammar`.
   - `game_host.hpp/.cpp`: `setAdminPassword`, `isAdmin`, `Joiner::is_admin` (reset in `onHello`), rights and password in `routeChatOrCommand`'s context, GrantAdmin handled there, `commandPlayers()` sets `is_admin`.
   - `local_session.cpp`: `context.rights = CommandRights::k_host`.
   - Migrate the command strings in the existing tests that use the old grammar (server: game_host_test, game_host_map_switch_test, game_host_commands_test, game_server_test, chat_commands_test, game_host_poll_test, game_host_record_feed_test; net/net_session_test; session: host_commands_test, client_session_test, poll_session_smoke_test; `grep -rlE '"(/|!)(force|vote|map|mode)\b' src --include=*_test.cc` finds them) to the same intent: `/force <player> kick` -> `/force kick <player>`, `/vote <map> [<mode>]` -> `/vote map <map> [<mode>]`, `/vote <player> <action>` -> `/vote <action> <player>`, a listing `/map` -> `/list maps`, `/mode` -> `/list modes`. A test that sends `/force` from a joiner and expects it to run makes that joiner admin first (`postLocalChat("/force admin <name>")` on the host, or `setAdminPassword` + the joiner's `/admin`). Assertions on old reply texts that this plan changes are the tester's; the coder only keeps the intent of each existing test.

Not parallel with PLAN-kickban-mute or PLAN-rule-settings-apply/-chat (same files). PLAN-rule-settings-core (game leaf only) can run beside it.

## Out of scope / follow-ups

This is plan 1 of 7 for docs/backlog/command-line-interface.md:
1. **PLAN-command-grammar** (this): grammar, rights, /list, numbers, admin login and grant.
2. PLAN-admin-password-config: `admin_password` server config key (default "admiNunbound") fed to `GameHost::setAdminPassword`. After 1.
3. PLAN-chat-history-completion: Up/Down history (32 lines) and Tab completion over the grammar table. After 1.
4. PLAN-kickban-mute: kickban (uid banned 10 min), mute/unmute (server stops routing the player's chat and voice). After 1.
5. PLAN-rule-settings-core: the match-rule settings table and the rabbit/ftdm presets in `//unbound/game`. Independent.
6. PLAN-rule-settings-apply: session-owned settings applied at the next map or mode change; presets through SetMode/ChangeMap. After 4 and 5.
7. PLAN-rule-settings-chat: settings as command words, `/list settings`, rabbit/ftdm as mode names, completion of setting names. After 2, 3 and 6.

Noted, not planned: revoking admin; a retry limit on `/admin` (today the chat cooldown throttles it, ISSUE 26-11-03-17 will remove that for commands); `/record` by rights; a `k_banned` join refusal reason (PLAN-kickban-mute reuses k_kicked).
