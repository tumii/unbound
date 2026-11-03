# PLAN-commands-9-vote: `/vote`, `/y` and `/n`

Status: ready (starts after plans 1, 2 and 5 of the commands series merge)
Pair: normal (a new pure vote leaf, two parser forms, a vote held and timed by `GameHost`, one optional field on `ChangeMapCommand` with its two executors; no wire or sim change)
Backlog source: docs/backlog/commands-and-voting.md, verbatim:

> * new /vote <map> <mode> shall lead to a VOTE prompt (only one vote at once)
>    - during vote, everyone can do /y /n (or /yes /no) to vote
> * also /vote <playernamesubstring> <kick/spec/core/deep/merc> to kick a player or force him to go to spec/core/deep/merc team

Developer, in the planning session: "Vote stays open for 30s after the last vote came in." "Calling a vote counts as yes." Asked to clarify, the developer chose: a vote passes with yes from more than half of all eligible humans (not voting counts as no), "but if majority is met, vote closes instantly"; the prompt is server chat lines; `/force` stays open to everyone.

Concept sources: guidance/unbound - progression.csv row "pub","people/groups joining random server, starting level to get used to maps/weapons etc." (public servers are where votes matter). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 9 of the commands series (`PLAN-commands-1-force.md`).

Decisions taken with the developer:
- Eligible voters are the humans: the listen host's ego and every joiner, spectators included. Bots never vote.
- The caller's call is its yes ballot.
- needed = floor(eligible / 2) + 1. The vote passes at once when yes >= needed. Otherwise it fails 30 s after the last ballot (the call counts as a ballot).
- One vote at a time.
- The prompt is broadcast server chat lines: the call, each ballot with the tally, the result.
- `/force` stays open to everyone; votes are the polite path.

Decisions taken by the planner (the developer may veto at review):
- A vote also fails at once when it can no longer pass: yes + (eligible humans without a ballot) < needed.
- `/vote <map>` without a mode keeps the current mode. A mode equal to the current one also changes only the map. `slice_wars` cannot be voted, because its map check needs the target map: "slice_wars cannot be voted; use /force mode".
- A ballot may be changed; the last one counts. Only the ballots of humans still eligible count, so a leaver's ballot drops out and `needed` shrinks with the eligible count.
- A map change while a vote runs (`/force map`, `/force mode`, `/force restart`, or a passed vote's own change) cancels the vote: "vote cancelled: <question>".
- Local play has one human, so a call there passes at once: "vote passed: <question>", then the proposal runs.
- A passed vote runs its proposal as the `ServerCommand` the matching `/force` would have queued, so the session executors stay the only executors. A map vote with a mode needs one new optional field on `ChangeMapCommand`.

## Goal

On a public server, players change the map and mode, or remove a griefer, by asking the others instead of overriding them. This gives the polite path the `/force` namespace was split out for (plan 1).

## Scope

- In: `server/vote.hpp` (pure ballots, counts and verdict); `CallVoteCommand`, `CastVoteCommand`, `VoteProposal`, `ChangeMapCommand::mode`; `/vote <map> [<mode>]`, `/vote <player> <action>`, `/y` `/yes` `/n` `/no`; `GameHost`'s running vote (call, ballots, timer, lines, pass, fail, cancel); both executors' `ChangeMapCommand::mode`; local play's instant pass; `k_chat_command_help` as below.
- Out: a HUD vote prompt (a follow-up); vote cooldowns or per-player limits; votes on bots, restarts, `/force bot` or `/force ready`; any permission check.

## Current state

- After plan 1: `/force map|mode|restart|bot|<player> kick|spec|core|deep|merc` in `runChatCommand`; `resolvePlayer`; private helpers per form in `chat_commands.cpp`; `k_chat_command_help`. After plan 2: `CommandContext::map_names` are the listed maps. After plan 5: `ReadyCommand`, `ForceReadyCommand`, `CommandContext::phase`, 13 help lines, executor-answered commands with empty reply lines.
- `src/unbound/server/server_command.hpp`: `ChangeMapCommand{stem}`, `KickCommand`, `SpectateCommand`, `MoveTeamCommand`, `ServerCommand`, `PendingCommand{from_agent, command}`.
- `src/unbound/server/game_host.hpp/.cpp`: `routeChatOrCommand` (`.cpp:251`) queues `CommandReply::command` into `m_pending_commands`; `takePendingCommands`; `commandPlayers()` (humans: the ego on a listen host, joiners with an id; bots `is_bot`); `deliverChat` (broadcast, record feed) and `deliverPrivateChat`; `changeMap` (every map change, restart and mode change goes through it via `rebuildOnActiveMap` in `app/session.cpp`); `m_ticks_since_start` (`.hpp:637`) times the chat cooldown (`now_ns = ticks * k_physics_tick_ns`, `.cpp:807`); `tick()`.
- `src/unbound/app/session.cpp`: `executeHostCommand` (`:770`) `ChangeMapCommand` loads, rebuilds and begins the replay map; `SetModeCommand` (`:795`) sets `rulesForCommandedMode`, `host.setModeRules`, rebuilds, `host.resetTeamsForNewMode()`, `outcome.mode_changed`. The local executor (`:1490–1546`) has the same two branches for local play. The local chat loop (`:1723–1747`) special-cases replies.

## Design

Modules: `server` (new `vote` leaf; `server_command`, `chat_commands`, `game_host`), `app` (`session.cpp`). New target `//src/unbound/server:vote` (no deps beyond std). New edge `server:game_host -> server:vote` (same package).

Numbers: `k_vote_idle_close_ns` = 30 s (the developer). `needed` = floor(eligible / 2) + 1 (the developer: more than half of all eligible).

`k_chat_command_help` after this plan (14 lines, each at most 48 bytes; the four `/force map|mode|restart|ready` lines of plans 1 and 5 merge into two):

```
use / \ or !; names match by any part
/help  this list
/map [<map>]  list the maps
/mode  list the modes
/record [start [low|high] | stop]
/forfeit  give up your duel slot in warmup
/ready  toggle your ready in warmup
/vote <map> [<mode>]
/vote <player> kick|spec|core|deep|merc
/y /yes or /n /no  vote
/force map <map> | mode <mode>
/force restart | ready
/force bot spawn <team> <count> [l|m|h]
/force <player> kick|spec|core|deep|merc
```

Questions (`<question>`): map `map <stem> (<mode name>)` (mode name: the proposal's mode, or the current mode when unset); kick `kick <name>`; spec `move <name> to spectators`; team `move <name> to <TEAM>`. `<name>` is the resolved player's name and `<TEAM>` comes from `k_team_names`.

Lines `GameHost` broadcasts (`deliverChat`, `k_server_chat_agent_id`, `ChatScope::k_all`, clamped to `k_max_chat_text_bytes`):
- call: `<caller> called a vote: <question>; /y or /n (<yes>/<needed> yes)`
- ballot: `<name> votes yes: <yes>/<needed> yes, <no> no` (or `votes no`)
- pass: `vote passed: <question>`; fail: `vote failed: <question>`; cancel: `vote cancelled: <question>`

Private lines: `a vote is running: <question>` (a call while one runs); `no vote is running` (a ballot without one).

### Public API sketch

`src/unbound/server/vote.hpp` (new, `//src/unbound/server:vote`):

```cpp
/// \brief A vote closes as failed this long after its last ballot (the call counts as one).
inline constexpr std::int64_t k_vote_idle_close_ns = 30'000'000'000;

/// \brief The ballots of one running vote.
struct VoteBallots {
    std::map<std::uint64_t, bool> ballots;  ///< agent id -> yes
    std::int64_t last_ballot_ns = 0;        ///< when the latest ballot (or the call) came in
    [[nodiscard]] bool operator==(VoteBallots const&) const = default;
};

/// \brief A vote called by `caller` at `now_ns`: its only ballot is the caller's yes. Pure.
[[nodiscard]] VoteBallots openVote(std::uint64_t caller, std::int64_t now_ns);

/// \brief `ballots` with `voter`'s ballot set to `yes` (a second ballot replaces the first) and
///   last_ballot_ns = now_ns. Pure.
[[nodiscard]] VoteBallots withBallot(VoteBallots ballots, std::uint64_t voter, bool yes,
                                     std::int64_t now_ns);

/// \brief A vote's standing among `eligible`.
struct VoteCount {
    std::uint32_t yes = 0;       ///< yes ballots of eligible ids
    std::uint32_t no = 0;        ///< no ballots of eligible ids
    std::uint32_t eligible = 0;  ///< distinct ids in `eligible`
    std::uint32_t needed = 0;    ///< eligible / 2 + 1 (integer division)
    [[nodiscard]] bool operator==(VoteCount const&) const = default;
};

/// \brief Counts `ballots` over `eligible`; a ballot of an id not in `eligible` is ignored. Pure.
[[nodiscard]] VoteCount countVote(VoteBallots const& ballots,
                                  std::span<std::uint64_t const> eligible);

enum class VoteVerdict : std::uint8_t { k_open, k_passed, k_failed };

/// \brief The verdict at `now_ns`, with c = countVote(ballots, eligible).
/// \detail k_passed when c.yes >= c.needed (and c.eligible > 0). Else k_failed when c.eligible ==
///   0, when c.yes + (c.eligible - c.yes - c.no) < c.needed (it can no longer pass), or when
///   now_ns - last_ballot_ns >= k_vote_idle_close_ns. Else k_open. Pure.
[[nodiscard]] VoteVerdict voteVerdict(VoteBallots const& ballots,
                                      std::span<std::uint64_t const> eligible,
                                      std::int64_t now_ns);
```

`src/unbound/server/server_command.hpp`:

```cpp
/// \brief Load the map `stem` from the catalogue and restart the match on it (`/force map`, a map
///   vote); with `mode` set, switch to that mode on the new map as `/force mode` would.
struct ChangeMapCommand {
    std::string stem;
    std::optional<ModeKind> mode;
};

/// \brief What a vote may decide: the commands its `/force` twins queue.
using VoteProposal = std::variant<ChangeMapCommand, KickCommand, SpectateCommand, MoveTeamCommand>;

/// \brief Call a vote on `proposal` (`/vote`); `question` names it in every vote line.
struct CallVoteCommand {
    std::uint64_t caller = 0;
    VoteProposal proposal;
    std::string question;
};

/// \brief One ballot on the running vote (`/y`, `/yes`, `/n`, `/no`).
struct CastVoteCommand {
    std::uint64_t agent_id = 0;
    bool yes = true;
};
```

`ServerCommand` gains `CallVoteCommand, CastVoteCommand`.

`runChatCommand`'s `\detail` gains:

```cpp
///   - "vote": no args: lines "usage: /vote <map> [<mode>]", "usage: /vote <player>
///     kick|spec|core|deep|merc", no command. With at least 2 args and a last arg that is an
///     action word (kick, spec, core, deep, merc): the player form, checked exactly as /force's
///     player form (same refusal lines in the same order); accepted it yields CallVoteCommand
///     {context.sender, the KickCommand / SpectateCommand / MoveTeamCommand /force would yield,
///     question} and no lines. Otherwise the map form: more than 2 args: "usage: /vote <map>
///     [<mode>]". args[0] through matchMapNames over `map_names`: several: "matches: …" (as /force
///     map), none: "no map matches '<needle>'". args[1], when given, through matchMapNames over the
///     nine modeNames: several: "matches: …", none: "no mode matches '<needle>'"; slice_wars:
///     "slice_wars cannot be voted; use /force mode". Accepted: CallVoteCommand{context.sender,
///     ChangeMapCommand{stem, mode}, "map <stem> (<mode name>)"} and no lines, `mode` unset when
///     args[1] is absent or names the current mode (the question then names the current mode).
///   - "y", "yes": CastVoteCommand{context.sender, true}; "n", "no": CastVoteCommand{context.sender,
///     false}; args ignored; no lines.
```

The closing sentence lists `vote`, `y`, `yes`, `n`, `no` among the commands with empty accepted lines.

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief Whether a vote is running.
[[nodiscard]] bool voteRunning() const;
```

and `routeChatOrCommand`'s and `tick`'s contracts gain:

```cpp
///   A CallVoteCommand or CastVoteCommand is handled here and never queued for
///   takePendingCommands. The eligible voters are the ids of commandPlayers() without is_bot.
///   Time is m_ticks_since_start * k_physics_tick_ns.
///   - CallVoteCommand: while a vote runs, "a vote is running: <question>" goes privately to the
///     caller. Else the vote opens (openVote), the call line is broadcast and the verdict taken.
///   - CastVoteCommand: without a vote, "no vote is running" goes privately to the voter. Else
///     withBallot, the ballot line is broadcast and the verdict taken.
///   - Verdict k_passed: "vote passed: <question>" is broadcast, the vote ends, and the proposal
///     is appended to the pending commands as PendingCommand{caller, proposal}. k_failed: "vote
///     failed: <question>" is broadcast and the vote ends. k_open: nothing.
///   tick() takes the verdict of a running vote once per tick, before its snapshots.
///   changeMap() ends a running vote with "vote cancelled: <question>" broadcast.
```

`app/session.cpp`:
- `executeHostCommand` `ChangeMapCommand`: after a successful load, with `mode` set: `target.mode_rules = rulesForCommandedMode(*command.mode, …)`, `target.host.setModeRules`, then the rebuild, `target.host.resetTeamsForNewMode()`, `outcome.mode_changed = true`. Without `mode`: as today.
- Local executor `ChangeMapCommand`: the same order with its own mode branch's calls (the `SetModeCommand` body at `:1504`).
- Local chat loop: a `CallVoteCommand` reply publishes "vote passed: <question>" and pushes its proposal (converted to `ServerCommand`) onto `pending_commands`. A `CastVoteCommand` reply publishes "no vote is running".

### Blast radius

| Header | Target | rdeps (of 1105) |
|---|---|---|
| `server/vote.hpp` (new) | `//src/unbound/server:vote` | new, depended on by `game_host` only |
| `server/server_command.hpp` | `//src/unbound/server:server_command` | 45 |
| `server/chat_commands.hpp` | `//src/unbound/server:chat_commands` | 44 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 42 |

Server/app subtree only. Size: 9 files (`vote.hpp/.cpp` new, `server/BUILD.bazel`, `server_command.hpp`, `chat_commands.hpp/.cpp`, `game_host.hpp/.cpp`, `app/session.cpp`), modules server and app. About 90–120 coder turns.

### Derived data

None in the sim or on the wire (all lines are ordinary chat lines). The vote lines enter the record feed through `deliverChat` like every broadcast. KEYS.md's chat-command section mirrors the new help (orchestrator).

## Acceptance criteria

1. `voteVerdict` passes exactly when yes >= floor(eligible / 2) + 1, for eligible 1..5. It fails at once when passing is impossible, and fails at `k_vote_idle_close_ns` after the last ballot, not one tick earlier.
2. A lone eligible human's call passes at once (listen host alone, and local play).
3. With 3 humans: a call (1/2 yes) stays open; a second yes passes at once and queues the proposal, attributed to the caller; two no ballots fail it at once.
4. Each ballot restarts the 30 s; with no ballot for 30 s the vote fails.
5. A second call while a vote runs is refused privately and does not change the running vote.
6. A passed map vote with a mode changes map and mode in one rebuild (`outcome.mode_changed`, teams reset); without a mode, only the map changes.
7. `/force map` during a vote broadcasts "vote cancelled: <question>".
8. Bots never count as eligible; a leaver's ballot stops counting.
9. `k_chat_command_help` equals the 14 lines above, each at most 48 bytes.
10. The four merge-gate checks pass.

## Test contract

- `openVote`, `withBallot`: the caller's yes; replacing a ballot; `last_ballot_ns` moves.
- `countVote`: ballots of non-eligible ids ignored; duplicate ids in `eligible` counted once; `needed` for eligible 0..5.
- `voteVerdict` classes: passed (instant), open, failed by impossibility, failed by idle time (boundary: `last_ballot_ns + k_vote_idle_close_ns - 1` open, `+ 0` failed), eligible 0 failed.
- `runChatCommand` "vote": no args; the player form with each action word and every /force refusal (shared lines); the map form with no mode, the current mode, another mode, slice_wars, several/no map matches, several/no mode matches, 3+ args without an action word; questions as specified. "y", "yes", "n", "no": the ballot command with the sender.
- `GameHost` (through `routeChatOrCommand` via `postLocalChat` and joiners' `k_chat`): call, ballots, instant pass with the proposal in `takePendingCommands` from the caller; instant fail; idle fail by ticking past 30 s; a second call refused; a ballot without a vote; cancel by `changeMap`; a joiner leaving mid-vote changes `needed`; `voteRunning`.
- Executors: covered by the smoke (the `executeHostCommand` path through a host session is the app's entry point).
- Smoke (`GameHost`, host ego + two joiners, tdm, `map_names` with two maps): a joiner `/vote <other map> ctf`; the second joiner `/y`; "vote passed" reaches all three; `takePendingCommands` yields `ChangeMapCommand{stem, k_ctf}` from the first joiner.
- Do not test: the 30 s value beyond using `k_vote_idle_close_ns`, exact line wording beyond the formats above.

## Playtest steps

- P-MOD-48 Votes (host + two joiners, `game_mode = tdm`, 1280x720 and 1920x1080): joiner A `/vote drop duel`: everyone reads "A called a vote: map drop (duel); /y or /n (1/2 yes)". Joiner B `/y`: "vote passed", all three land on drop in duel. Then A `/vote <B> spec`, host `/n`, B `/n`: "vote failed" at once. A `/vote <B> deep`, nobody answers: after 30 s "vote failed". A `/vote cave`, then the host `/force map drop`: "vote cancelled". Local play: `/vote cave` passes at once. Wrong: a vote line missing on one client; a vote open past 30 s of silence; two votes at once. Over: a vote failing while yes is still reachable.

## Sequencing

1. `server/vote.hpp/.cpp` and its BUILD target. Nothing uses it yet.
2. `server_command.hpp` (`ChangeMapCommand::mode`, `VoteProposal`, `CallVoteCommand`, `CastVoteCommand`); both executors' `mode` branch in `app/session.cpp`. Existing `ChangeMapCommand{stem}` constructions compile unchanged.
3. `chat_commands.hpp/.cpp`: `/vote`, `/y` `/yes` `/n` `/no`, the 14 help lines; the `/force` helpers shared with `/vote`.
4. `game_host.hpp/.cpp`: the running vote, its lines, `tick()` verdict, the `changeMap` cancel, `voteRunning`; `server/BUILD.bazel` edge `game_host -> :vote`; the local-play rules in `app/session.cpp`.

Runs after plans 1, 2 and 5 (shared `chat_commands` files and help constant). Disjoint from plans 4, 6 and 7 except `game_host.*`: run after plan 5 and rebase onto 7 if they overlap in time.

## Out of scope / follow-ups

- A HUD vote prompt with a live tally and time left (the developer chose chat lines for now).
- Restricting `/force` once authentication exists: the developer keeps it open now. The orchestrator files it as a backlog item, not an issue.
- Vote cooldowns or per-player call limits; a vote on `/force bot` or `/force ready`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; `\detail` per verdict class.
- [x] Numbers: 30 s and the majority rule from the developer; help lines measured (all under 48 bytes; 14 lines, under the backlog of 16).
- [x] Current state cited (`game_host.cpp:251,807`, `.hpp:637`, `session.cpp:770,795,1490,1723`; plans 1, 2 and 5 as contracts).
- [x] No geometric premises; derived data: none.
- [x] Playtest ID P-MOD-48 free.
- [x] Edges inside `server`; nothing new across packages.
- [x] Blast radius filled in; 9 files, 2 modules.
- [x] Simulation invariants untouched.
- [x] Criteria and tests cover every "In" line.
- [x] Open questions empty.
