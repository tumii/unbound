# PLAN-commands-1-force: command prefixes, the `/force` namespace and `/help`

Status: ready
Pair: low (two leaf parsers in `world` and `server`, comment edits in three more files, existing tests moved to the new command shapes; no sim, wire, threading or execution change; every reply line is written down below)
Backlog source: docs/backlog/commands-and-voting.md. The bullets this plan delivers, verbatim:

> * all current hard flags shall be under /force (e.g., /force map, /force mode,...)
> * /force <platernamesubstring> <kick/spec/core/deep/merc> is the force variant
> * in general, allow / and \ slashes or ! for all commands as prefix

and, of the first bullet, the question "do we have a documentation for the user-facing server commands anyway? if not, let's add it." (we do not: KEYS.md names only `/record`).

Concept sources: none. No row in `guidance/` covers chat commands, votes or admin rights (grep of all CSVs for vote, command, kick, admin, warmup, ready). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 1 of the commands series. The draft is split by where each part lands:
1. **force** (this): `world:chat_command`, `server:chat_commands`.
2. `PLAN-commands-2-internal-maps`: the `internal_testing_only` manifest, `/dev_test_map`, `/map` and `/force map` limited to listed maps (`world:map_catalog`, `server`, `app:session`, map data). After 1.
3. Host-tab map dropdown (`serve` + config page), needs plan 2's catalogue. Not yet planned.
4. `PLAN-commands-4-ready-state`: who is ready, as match state (`state`, `rules`, `server:game_server`). Independent of 1–2.
5. `PLAN-commands-5-ready-commands`: `/ready`, `/force ready`, the broadcast tally (`server`, `app`). After 1 and 4.
6. `PLAN-commands-6-countdown-event`: `k_countdown` and its banner (the 247-rdep `game:match_event` header, alone). Independent.
7. `PLAN-commands-7-ready-gate`: warmup waits for ready, then 3-2-1 (`state`, `rules`, test moves). After 4, 5, 6.
8. READY button and tally on the M screen (wire + UI). Not yet planned.
9. `PLAN-commands-9-vote`: `/vote`, `/y` `/n`, chat-line prompt (`server`, `app`). After 1, 2, 5.

`PLAN-default-drop-duel` (drop in duel, no bots, as the shipped default) is independent of all of them.

Decisions taken with the developer:
- Everyone may run every `/force` command, as everyone may run `/map` today. Identity is unauthenticated and a dedicated server has no in-game host. The developer confirmed this for after the vote plan too: `/force` stays open; restricting it waits for authentication.

Decisions taken by the planner (the draft does not say; the developer may veto at review):
- "Hard" commands are the ones that change the match or another player: map change, mode change, restart, bot spawn, kick, spectate, team move. They move under `/force`. `/record` stays top level: it changes no one's game, and a vote on it makes no sense. `/forfeit` stays top level: it acts on the sender only.
- `/map` and `/mode` stay as read-only listings. `/map <map>` and `/mode <mode>` no longer change anything. The old top-level `/restart`, `/bot`, `/kick`, `/spec` and `/team` are removed, with no aliases (nothing is released, GUIDELINES "On-disk formats are unversioned in dev" applies in spirit).
- A line is a command only when the prefix character (`/`, `\` or `!`) is followed directly by an ASCII letter. So `!!!`, `/ hi`, `/1` and a lone `/` stay ordinary chat. Otherwise `!` would eat excited chat lines. A lone `/` is no longer an empty command.
- `core`, `deep` and `merc` name teams 1, 2 and 0 (`k_team_names` in `world/team_palette.hpp`: MERC, CORE, DEEP). Teams 3 and 4 have no word. No mode uses them today; `/force bot spawn` still takes a team number.
- The user-facing command documentation is the `/help` reply, held as one constant `k_chat_command_help`. KEYS.md gets a "Chat commands" section that quotes it (orchestrator).

## Goal

The command line gets the shape the vote plan needs. Commands that override other players live under `/force`, so `/vote` (plan 9) can offer the same actions politely. Players get an in-game `/help`. `\` and `!` work as prefixes, as in other games' consoles. No command does anything new yet: every accepted `/force` form yields exactly the `ServerCommand` its old top-level form did.

## Scope

- In: the prefix rule (`isChatCommand`, `parseChatCommand`); `/help`; `/force map|mode|restart|bot`; `/force <player> kick|spec|core|deep|merc`; `/map [<map>]` and `/mode` as listings only; removal of the old top-level change commands; an "unknown command" reply that points at `/help`; comment wording in `game_host` and `session` that says "a leading '/'"; existing tests moved to the new forms.
- Out: the internal-map manifest and `/dev_test_map` (plan 2); the host dropdown (plan 3); `/ready` and `/force ready` (plan 5); `/vote` and `/y` `/n` (plan 9); any permission check; team words for teams 3 and 4; team words in `/force bot spawn`; any change to `ServerCommand`, its executors (`app/session.cpp` `executeHostCommand`, the local executor) or the wire.

## Current state

- `src/unbound/world/chat_command.hpp` (`//src/unbound/world:chat_command`, no deps): `ChatCommand{name, args}`; `isChatCommand` (after leading whitespace, starts with `/`); `parseChatCommand` (lower-cased name, args in original case; `/` alone gives an empty name); `matchMapNames` (exact case-insensitive match wins, else substring matches in input order).
- `src/unbound/server/chat_commands.hpp/.cpp` (`//src/unbound/server:chat_commands`): `CommandContext`, `CommandReply`, `resolvePlayer`, `runChatCommand`, `handleChatOrCommand`. `dispatchCommand` (private, `.cpp`) routes the names `map mode restart bot kick spec team record forfeit`, each to a private `runX`. Every reply line is clamped to `k_max_chat_text_bytes` (128, `world/chat.hpp`). `joinNamesIntoLines` wraps lists. `teamPlayableUnder` is a private copy of the playable-team rule (ISSUE 26-09-28-22 (a)).
- `src/unbound/server/server_command.hpp`: the `ServerCommand` variant. Unchanged by this plan.
- Callers of `handleChatOrCommand`: `GameHost::routeChatOrCommand` (`game_host.cpp`, for joiners' `k_chat` and `postLocalChat`) and the local-play loop in `app/session.cpp` (~line 1717). Both deliver `CommandReply::lines` privately and queue `CommandReply::command`. Comments saying "a leading '/'": `game_host.hpp` (`postLocalChat`'s `\brief`, ~line 226), `game_host.cpp` (`k_chat` case, ~line 801), `app/session.cpp` (~line 1718).
- STATUS "Server, admission, commands": "Chat commands (`server/chat_commands.hpp`) run between ticks, one per line".
- Issues: 26-09-15-15 (a) records that every player may run `/map`; this plan keeps that for `/force` and does not close the issue (its score/time-limit part stays open). 26-09-28-22 is untouched. Its `// ISSUE` link stays on the bot cap check, which moves with `runBot`.
- Tests that type old forms: `server/chat_commands_test.cc` (builds `ChatCommand{"kick", …}` etc.), `server/game_host_commands_test.cc` (lines 172–544), `server/game_host_test.cc:2949`, `server/game_host_record_feed_test.cc:343–348`, `net/net_session_test.cc:2609` (`"/map cave"`), `world/chat_command_test.cc:14,29` (lone `/`).

## Design

Two modules change: `world` (the `chat_command` leaf) and `server` (`chat_commands`, plus comments in `game_host`). `app/session.cpp` gets a comment edit only. New edge: `//src/unbound/server:chat_commands -> //src/unbound/world:team_palette` (package edge `server -> world` is already allowed, `scripts/dependency_rules.txt:423`). No new files.

Execution is unchanged. The private `runMap`/`runMode`/`runBot`/`runKick`/`runSpec`/`runTeam` logic becomes the `/force` sub-forms. The reply texts are below; only the usage lines and the team wording change.

Grammar after this plan (`<map>`, `<mode>` and `<player>` are needles, matched by `matchMapNames`/`resolvePlayer` as today):

| Line | Effect |
|---|---|
| `/help` | `k_chat_command_help`, no command |
| `/map [<map>]` | list maps (all, or those matching), no command |
| `/mode [anything]` | current mode and every mode, no command |
| `/record [start [low\|high] \| stop]` | unchanged |
| `/forfeit` | unchanged |
| `/force map <map>` | `ChangeMapCommand` (old `/map <map>`) |
| `/force mode <mode>` | `SetModeCommand` (old `/mode <mode>`) |
| `/force restart` | `RestartCommand` |
| `/force bot spawn <team> <count> [l\|m\|h]` | `SpawnBotsCommand` (old `/bot spawn …`) |
| `/force <player> kick` | `KickCommand` |
| `/force <player> spec` | `SpectateCommand` |
| `/force <player> core\|deep\|merc` | `MoveTeamCommand` to team 1, 2 or 0 |

Name collisions: `map`, `mode`, `restart` and `bot` as the first `/force` argument always select the sub-command. A player whose name starts with one of those words is targeted by another part of the name.

`k_chat_command_help` (the constant, the `/help` reply and the KEYS.md section; every line at most 48 bytes so it fits the chat panel's 344 px width at 720p):

```
use / \ or !; names match by any part
/help  this list
/map [<map>]  list the maps
/mode  list the modes
/record [start [low|high] | stop]
/forfeit  give up your duel slot in warmup
/force map <map>
/force mode <mode>
/force restart
/force bot spawn <team> <count> [l|m|h]
/force <player> kick|spec|core|deep|merc
```

That is 11 lines, under `k_max_chat_backlog` (16, `world/chat.hpp`). The longest is 42 bytes (`/forfeit …`); the first is 37 (one backslash byte; in C++ source it is written `\\`). 48 bytes is an engineering bound: about 7 px per glyph across the 344 px panel. A `static_assert` in `chat_commands.cpp` checks it (see Acceptance criteria).

### Public API sketch

`src/unbound/world/chat_command.hpp`:

```cpp
/// \brief True iff `text`, after leading ASCII whitespace, starts with a command prefix ('/', '\\'
///   or '!') immediately followed by an ASCII letter (a-z, A-Z). Pure.
/// \detail Everything else is ordinary chat: an empty or whitespace-only text, a prefix followed
///   by whitespace, a digit, punctuation or another prefix ("/ hi", "/1", "!!!", "\\/"), a lone
///   prefix, and a letter-first line ("hi /map").
[[nodiscard]] bool isChatCommand(std::string_view text);

/// \brief Splits "<prefix>name arg1 arg2" into a lower-cased `name` and its args (original case,
///   split on ASCII whitespace, empty args never produced).
/// \detail Leading whitespace and the one prefix character are skipped; `name` is the run of
///   non-whitespace characters after the prefix, lower-cased ASCII, never empty. The three
///   prefixes parse identically: "/Map x", "\\map x" and "!MAP x" give name "map", args {"x"}.
/// \pre `isChatCommand(text)`.
[[nodiscard]] ChatCommand parseChatCommand(std::string_view text);
```

`matchMapNames` and `ChatCommand` are unchanged.

`src/unbound/server/chat_commands.hpp`:

```cpp
/// \brief The `/help` reply: every user-facing command with its arguments, one per line, each at
///   most 48 bytes. The first line names the three prefixes. Never lists a command that
///   runChatCommand answers with "unknown command".
inline constexpr std::array<std::string_view, 11> k_chat_command_help = { /* the 11 lines above */ };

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
///   - "map": no command, ever. No args: "maps: " + every name in `map_names`, joined by ", " and
///     greedily split across lines so each is at most k_max_chat_text_bytes; a name is never split
///     across two lines unless a single name (or, on the first line, "maps: " + that name) is
///     already longer than the bound, in which case that line is truncated. With a needle (first
///     arg, later args ignored): matchMapNames over `map_names`; one or more matches: "maps: " +
///     the matches, same split; none: "no map matches '<needle>'".
///   - "mode": no command, ever; args ignored: "mode: <mode>; modes: " + every modeName in enum
///     order joined by ", " (same split).
///   - "record": unchanged (see the current contract: status, start [low|high], stop, usage
///     "usage: /record [start [low|high] | stop]").
///   - "forfeit": unchanged: ForfeitCommand{context.sender}, no reply lines, args ignored.
///   - "force", by its first arg (args[0], case-insensitive):
///     - no args: lines "usage: /force map <map>", "usage: /force mode <mode>",
///       "usage: /force restart", "usage: /force bot spawn <team> <count> [l|m|h]",
///       "usage: /force <player> kick|spec|core|deep|merc", in that order, no command.
///     - "map": no needle (args.size() == 1): "usage: /force map <map>". Else the needle args[1]
///       (later args ignored) through matchMapNames over `map_names`: unique: ChangeMapCommand{name}
///       and "changing map to <name>"; several: "matches: a, b, c" (same split, no command); none:
///       "no map matches '<needle>'".
///     - "mode": no needle: "usage: /force mode <mode>". Else the needle args[1] (later args
///       ignored) through matchMapNames over the nine modeNames: unique: SetModeCommand and
///       "changing mode to <name>", except slice_wars when !map_hosts_slice_wars, which replies
///       "slice_wars needs a slice-wars map" and no command; several: "matches: a, b" (same
///       split); none: "no mode matches '<needle>'". Choosing the current mode is allowed.
///     - "restart": RestartCommand and "restarting the match"; later args ignored.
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
///   - anything else: "unknown command /<name>; see /help" (the name as parsed, lower case).
///   Exactly one of: a non-empty `lines` with no command (a refusal or a listing), a non-empty
///   `lines` with a command, or ("forfeit" only) an empty `lines` with a command.
/// \todo ISSUE 26-09-15-15 Chat /map admin rights and stale overview after /map
[[nodiscard]] CommandReply runChatCommand(ChatCommand const& command,
                                          CommandContext const& context);
```

`handleChatOrCommand`'s `\detail` changes one phrase: "`isChatCommand` on the sanitized text" stays, so its prefix set follows `isChatCommand`. No other declaration in `chat_commands.hpp`, `server_command.hpp` or `game_host.hpp` changes. `GameHost::postLocalChat`'s `\brief` replaces "A leading '/' is a server command" with "A line `isChatCommand` accepts is a server command".

### Blast radius

| Header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`, of 1105 targets) |
|---|---|---|
| `world/chat_command.hpp` | `//src/unbound/world:chat_command` | 46 |
| `server/chat_commands.hpp` | `//src/unbound/server:chat_commands` | 44 |
| `server/game_host.hpp` (comment) | `//src/unbound/server:game_host` | 42 |

All three sit in the server/app subtree; none is tree-wide. No step of its own is needed. Size: 8 non-test files (`chat_command.hpp/.cpp`, `chat_commands.hpp/.cpp`, `server/BUILD.bazel`, `game_host.hpp/.cpp`, `app/session.cpp`) plus 6 existing test files moved to the new forms. Modules: world, server, and app for one comment. About 80–110 coder turns, most of them in `chat_commands_test.cc`.

### Derived data

None. No sim, kernel hash, snapshot version, wire format, map, layout or hold table changes. PLAYTEST steps that type old commands go out of date; the orchestrator rewrites them (see Playtest steps).

## Acceptance criteria

1. `isChatCommand` is true for `/x`, `\x` and `!x` (any ASCII letter x, after optional leading whitespace) and false for `/`, `/ x`, `/1`, `!!!`, `\/`, `""` and `"hi /map"`.
2. `parseChatCommand` gives the same `ChatCommand` for `/Map a B`, `\map a B` and `!MAP a B` (name "map", args {"a","B"}).
3. `/help` replies with exactly `k_chat_command_help`, in order, and no command. Every line is at most 48 bytes (a `static_assert` over the array in `chat_commands.cpp`). No line contains "unknown command".
4. Every `/force` sub-form yields the same `ServerCommand` its old top-level form did for the same arguments (map, mode, restart, bot spawn, kick, spec), and `/force <p> core|deep|merc` yields `MoveTeamCommand` with team 1, 2, 0.
5. `/map`, `/map <x>` and `/mode <x>` never yield a command, for any args.
6. `restart`, `bot`, `kick`, `spec` and `team` as top-level names reply "unknown command /<name>; see /help" and no command.
7. Under a teamless mode (`team_count == 0`) `merc` is the only playable team word; under `team_count == 2` `core` and `deep` are playable and `merc` is refused with "MERC is not a team in <mode>".
8. Every reply line of every command is at most `k_max_chat_text_bytes` and non-empty (the existing `EveryReplyHasBoundedNonEmptyLines` test, extended to the new forms).
9. A joiner's `!force restart` and `\force restart` over `GameHost` restart the match as `/force restart` does (the game_host commands test moved to the new form, plus one prefix variant).
10. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests come from the headers and this plan only.

- `isChatCommand`: classes are a prefix plus a letter (each of the three prefixes, with and without leading spaces or tabs, upper- and lower-case letter), and a prefix plus anything else: whitespace, digit, punctuation, another prefix, end of text. Also a letter first with a prefix later, empty text, whitespace only. Boundary: a two-character line `/a`.
- `parseChatCommand`: the three prefixes parse equal; name lower-cased, args keep case; runs of whitespace between args give no empty args; trailing whitespace gives no empty arg; a name that holds `_` and digits (`/dev_test_map`, `/a1`) keeps them. Violating the precondition is undefined: do not test it.
- `runChatCommand`, per name:
  - `help`: lines equal `k_chat_command_help`; args ignored; no command. Relation tests: every line is at most 48 bytes, and for every line of the help that starts with "/x" (x the command word up to the first space), `runChatCommand` of that name does not reply "unknown command". Do not pin the help wording beyond equality with the constant.
  - `map`: no args lists `map_names` (existing list tests, with the shape kept); a needle with one match, several matches and none. In every case no command.
  - `mode`: with and without args, the list reply, no command.
  - `force`: no args gives the five usage lines. For `map` and `mode`: no needle gives usage; then unique, several and none; slice_wars refused without a slice-wars map. `restart` with extra args. `bot`: every malformed shape and the cap, count and team order (move the existing `BotCommandTest` cases). Player form: fewer than 2 args; an unknown action word; action words in mixed case; a multi-word needle joined with single spaces; `kick` of the host refused; `spec` of a bot and of a spectator refused; team words under `team_count` 0 and 2 (playable and refused, the refusal checked before resolution: an unknown needle with an unplayable team gives the team refusal); already on that team; a bot moved; a spectator moved onto a team. Reserved first words: `/force map kick` is the map sub-command with needle "kick", not a player kick.
  - Removed names (`restart`, `bot`, `kick`, `spec`, `team`) and an unknown name: the unknown reply, no command.
  - `record`, `forfeit`: the existing tests unchanged.
- `handleChatOrCommand`: `!` and `\` lines route to the command path and never reach `postChat`; `!!!` and a lone `/` route to `postChat` as ordinary chat.
- Smoke (through `GameHost`, the app's entry point): a joiner sends `\force restart` and the match restarts as for `/force restart`; the host's `postLocalChat("!force <joiner> spec")` moves the joiner to spectators; a joiner's `!!!` is broadcast as chat.
- Do not test: the exact help wording beyond the constant, `k_max_bots` or `k_max_bot_spawn_per_command` values (build expected lines from the constants), the wrapping width beyond the existing bound checks.

## Playtest steps

The orchestrator copies these to PLAYTEST.md.

- P-MOD-42 Command prefixes and `/help` (`./play --host`, `game_mode = roam`, `bots = 2`, 1280x720 and 1920x1080): chat Y, `/help`. Correct: 11 private lines, each on one line inside the chat panel, readable at both sizes. `\help` and `!help` give the same lines. `!!!` goes out as chat to everyone. `/map` lists the maps and changes nothing. Wrong: a help line wraps or is cut at 720p; `!!!` answered as "unknown command".
- P-MOD-43 `/force` (host + joiner, `game_mode = roam`, `bots = 2`): `/force mode tdm`: both screens go back to CHOOSE YOUR TEAM, HUD reads tdm. `/force <joiner> core`: the joiner is told "you were moved to CORE". `/force <joiner> merc`: refused "MERC is not a team in tdm". `/force bot spawn 2 1 h`: one heavy bot on DEEP. `/force <bot name> deep`: the bot is replaced on DEEP. `/force <joiner> spec`, then `/force <joiner> kick`: the joiner spectates, then is kicked (as P-NET-15). `/force map cave`: both land on cave's spawn screen. `/mode tdm`, `/kick x`: no effect (a listing, "unknown command /kick; see /help").

The orchestrator also rewrites every PLAYTEST step that types an old form: `/map X` to `/force map X`, `/mode X` to `/force mode X`, `/bot spawn …` to `/force bot spawn …`, `/kick X` to `/force X kick`, `/spec X` to `/force X spec`, `/team 1 X` / `/team 2 X` to `/force X core` / `/force X deep`, `/restart` to `/force restart` (P-WPN-12, P-WPN-50, P-WPN-51, P-REN-34, P-NET-04, P-NET-15, P-MOD-08 and every other hit of `grep -n '`/\(map\|mode\|bot\|kick\|spec\|team\|restart\)' docs/PLAYTEST.md`). KEYS.md: replace the `/record` sentence in the chat paragraph with a "Chat commands" section quoting `k_chat_command_help`. STATUS "Server, admission, commands": one bullet for the grammar (prefixes, `/force`, `/help`).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `world/chat_command.hpp/.cpp`: the prefix rule and both `\brief`s. Move `world/chat_command_test.cc`'s lone-`/` cases to the new contract: a lone `/` is not a command. `server/chat_commands_test.cc`'s `EmptyCommandNameIsUnknownWithAnEmptyName` builds a `ChatCommand` with an empty name directly and still holds (unknown reply), so it is kept and only its expected text changes in step 2.
2. `server/chat_commands.hpp/.cpp` and `server/BUILD.bazel` (`chat_commands` gains `//src/unbound/world:team_palette`): `k_chat_command_help` with its `static_assert`; `dispatchCommand` routes `help`, `map`, `mode`, `record`, `forfeit` and `force`; the `/force` sub-dispatch reuses the existing private `runX` bodies with the usage and team texts above; `teamPlayableUnder` stays private. In the same step, move the existing tests that type old forms to the new ones, keeping their assertions: `chat_commands_test.cc` (build `ChatCommand{"force", {"map", …}}` etc. through a helper), `game_host_commands_test.cc`, `game_host_test.cc:2949`, `game_host_record_feed_test.cc:343–348`, `net/net_session_test.cc:2609` (`"/force map cave"`). `game_server_test.cc:4334,4349` only name the commands in failure messages: update the text.
3. Comments: `game_host.hpp` `postLocalChat` `\brief`, `game_host.cpp` `k_chat` case, `app/session.cpp` local chat block: "a leading '/'" becomes "a line `isChatCommand` accepts".

Disjoint from `PLAN-speed-lance-6-hold` and `PLAN-wrist-laser-reload`; may run in parallel with them. Plan 2 starts after this plan merges (it edits the same `chat_commands` files).

## Out of scope / follow-ups

- Plans 2–9 of the series (above).
- `/force bot spawn` with team words, and words for teams 3 and 4: once a mode uses them.
- ISSUE 26-09-28-22 (bot-cap wording, silent execution failures): unchanged.
- The duplicated playable-team rule (`teamPlayableUnder` here, the rule in `rules/match.cpp`): a `game`-level home would unify them (ISSUE 26-09-28-22 (a)).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (128 and 16 from `world/chat.hpp`; 48 bytes from the chat panel width, `configs/default.hud.cfg` `hud_element_11` size 344; the team ids from `k_team_names`), and every criterion was recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan (`chat_command.*`, `chat_commands.*`, `server_command.hpp`, `game_host.*`, `session.cpp`).
- [x] Geometric, manoeuvre or search premises: none; derived data listed (none).
- [x] Playtest IDs P-MOD-42, P-MOD-43 are free (last is P-MOD-41); no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (`server -> world` allowed); no include cycle.
- [x] Blast radius filled in; no tree-wide header; 8 files, 2 modules plus one comment in app.
- [x] Simulation invariants untouched (no sim code).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
