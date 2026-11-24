# PLAN-kickban-mute: kickban (uid banned 10 minutes) and server mute of a player's chat and voice

Status: ready
Pair: normal
Backlog source: docs/backlog/command-line-interface.md lines "kickban <player> (kicks and also bans the uuid for 10 minutes from connecting)" and "[un]mute <player> (no more chat messages or vgs routed from server to others / unmute undoes it)" (plan 4 of 7)
Concept sources: none beyond the draft.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: PLAN-command-grammar landed (grammar table, rights, verb-first parser, `CommandPlayer::is_admin`).

## Goal

The host, an admin or a passed vote can remove a disruptive player for ten minutes (`kickban`) or silence their chat and voice lines for everyone (`mute`, `unmute`), the two moderation tools a public server needs beyond `kick`.

## Scope

- In:
  - Command words `kickban <player>`, `mute <player>`, `unmute <player>`: host bare, `/force`, `/vote` (developer decision: kickban is votable; mute/unmute follow kick).
  - `GameHost`: a uid ban list (10 minutes of host time per ban), enforced when a joiner announces its uid (`k_player_info`); a mute set keyed by uid (agent id for a uid-less joiner); muted joiners' chat lines and voice calls are not routed.
  - Executors: KickBan and Mute in `session/host_commands`.
- Out:
  - A `k_banned` join refusal reason: the refused client sees today's "you were kicked" (reusing `JoinRefusalReason::k_kicked` keeps net/, shell/ and client_session untouched).
  - Banning by address; a ban list surviving a server restart; listing bans.
  - Personal (client-side) mute: ISSUE 26-08-03-06 asks for that and stays open; this plan is the server's mute.
  - Muting the host's ego or bots (refused).

## Current state

- `GameHost::kickAgent` (`server/game_host.hpp:465-471`, `.cpp:570-584`): a joiner gets `encodeJoinRefused(JoinRefusalReason::k_kicked)` three times and is released (`releaseJoinerByPeer`); a bot is removed; the ego or an unknown id: false.
- A joiner's uid arrives with `k_player_info` (`game_host.cpp:1105-1118`: `joiner->identity = decodePlayerInfo(datagram)`, `staleUidTwin`, `setAgentUid`); `onHello` has no uid. Inside `handleDatagram`'s switch a joiner may not be erased (the comment at `game_host.cpp:977-980`; the stale twin is released after the switch).
- Chat: `routeChatOrCommand` (`game_host.cpp:353`) runs `handleChatOrCommand`; an ordinary line goes to `deliverChat` (private), a command reply to `deliverPrivateChat` (public). Voice: `routeVoiceCall` (`game_host.cpp:495`) asks `GameServer::admitVoiceCall` (rate limit) then delivers.
- Host time is `m_ticks_since_start * k_physics_tick_ns` (monotonic over the GameHost's life, map changes included).
- `AgentIdentity::uid` (`unbound/state/agent_identity.hpp`), 0 = absent; uids are unauthenticated (`GameServer::setAgentUid` doc).
- After PLAN-command-grammar: `k_command_words` (20 rows), `VoteProposal` (ChangeMap, SetMode, Restart, Kick, Spectate, MoveTeam), `CommandPlayer{…, is_host, is_admin}`, `k_chat_command_help` (20 lines).
- ISSUE 26-08-03-06 (client-side chat mute) is related, not closed.

## Design

- `world/command_grammar.hpp`: rows `kickban`, `mute`, `unmute` (BareUse::k_host, forcible, votable, listed, args {k_player, k_none} both forms). Order: …, kick, kickban, spec, merc, core, deep, mute, unmute, bot, … (23 rows).
- `server/server_command.hpp`: `k_kickban_duration_s`, `KickBanCommand{agent_id}`, `MuteCommand{agent_id, muted}`; both appended to `ServerCommand` and `VoteProposal`; `CommandPlayer::is_muted`.
- `server/chat_commands.hpp/.cpp`: the three change forms; two help lines.
- `server/game_host.hpp/.cpp`: `kickBan`, `isBanned`, `setMuted`, `isMuted`; the ban check in `k_player_info`; the mute gates in `routeChatOrCommand` and `routeVoiceCall`; `commandPlayers()` sets `is_muted`.
- `session/host_commands.hpp/.cpp`: execute KickBan and Mute. Local play never produces them (its targets are bots and the host, both refused at parse); `executeLocalCommand` ignores them as it ignores record (doc line only).
- Mute key: the joiner's uid when it has an identity with uid != 0, else its agent id, held in two sets (`m_muted_uids`, `m_muted_agents`) so the two id spaces never collide. A uid key survives a reconnect and map changes; an agent-id key lasts as long as that id.
- Ban: a pure leaf `src/unbound/server/ban_list.hpp/.cpp` (new target `//src/unbound/server:ban_list`, deps `:server_command`) holds uid -> host time the ban ends; `GameHost::m_bans` is one `BanList`. An entry whose end is not after now is expired (may be erased lazily). The time boundary is tested on the pure functions, so no test has to tick a GameHost for ten minutes. Checked when a joiner's `k_player_info` names a banned uid: the joiner gets `k_join_refused(k_kicked)` three times and is released after the switch (like the stale twin), with no further handling of that datagram (no `setAgentUid`, no rename).
- Numbers: `k_kickban_duration_s = 600` (draft: "10 minutes"), in `server_command.hpp`.
- No wire, snapshot or sim change.

### Public API sketch

`src/unbound/server/server_command.hpp`:

```cpp
/// \brief Kick the joiner `agent_id` and ban its uid for k_kickban_duration_s (`/kickban`).
struct KickBanCommand {
    std::uint64_t agent_id = 0;
};

/// \brief Stop (`muted`) or resume routing the joiner `agent_id`'s chat lines and voice calls to
///   anyone (`/mute`, `/unmute`).
struct MuteCommand {
    std::uint64_t agent_id = 0;
    bool muted = true;
};

// ServerCommand and VoteProposal gain KickBanCommand and MuteCommand as their last alternatives.
// CommandPlayer gains: bool is_muted = false;  ///< GameHost::isMuted
```

`src/unbound/server/chat_commands.hpp` (`runChatCommand` detail, change forms; rights, preambles and the "exactly one of" rule as before):

```cpp
///   - kickban: no args: "usage: /kickban <player>". Then the needle. is_host: "cannot kick the
///     host"; is_bot: "bots cannot be banned; use kick"; else KickBanCommand{id} and
///     "kickbanning <name> for 10 min". Voted: "kickban <name>".
///   - mute: no args: "usage: /mute <player>". is_host: "cannot mute the host"; is_bot: "bots
///     cannot be muted"; is_muted: "<name> is already muted"; else MuteCommand{id, true} and
///     "muting <name>". Voted: "mute <name>".
///   - unmute: no args: "usage: /unmute <player>". !is_muted: "<name> is not muted"; else
///     MuteCommand{id, false} and "unmuting <name>". Voted: "unmute <name>".
```

`k_chat_command_help` gains, directly after "/kick <player>":

```cpp
    "/kickban <player>  kick, banned 10 min",
    "/mute|unmute <player>  chat and voice",
```

(22 lines; both within 48 bytes.) The "10 min" in the texts is `k_kickban_duration_s / 60`; a `static_assert(k_kickban_duration_s == 600)` in chat_commands.cpp next to the two literals keeps them from drifting.

`src/unbound/server/server_command.hpp` also holds the duration (chat_commands and game_host both include it; chat_commands must not include game_host, which depends on it):

```cpp
/// \brief How long a kickban keeps a uid out, in seconds of host time.
inline constexpr std::int64_t k_kickban_duration_s = 600;
```

`src/unbound/server/ban_list.hpp`:

```cpp
/// \brief The uids a server keeps out, with the host time (ns) each ban ends.
struct BanList {
    std::map<std::uint64_t, std::int64_t> ends_ns;
};

/// \brief Bans `uid` from `now_ns` for k_kickban_duration_s: its end becomes now_ns +
///   k_kickban_duration_s * 1'000'000'000 (a later ban of the same uid replaces the end). uid 0
///   is ignored. Pure apart from `bans`.
void banUid(BanList& bans, std::uint64_t uid, std::int64_t now_ns);

/// \brief Whether `uid` is banned at `now_ns`: it has an end and now_ns < end. uid 0: false.
///   Pure.
[[nodiscard]] bool uidBanned(BanList const& bans, std::uint64_t uid, std::int64_t now_ns);
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief What kickBan did.
enum class KickBanResult : std::uint8_t {
    k_banned,  ///< the joiner's uid is banned and the joiner kicked
    k_kicked,  ///< the joiner had no uid (no identity yet, or uid 0): kicked, nothing banned
    k_gone,    ///< no joiner owns `agent_id` (left, a bot, the ego): nothing changed
};

/// \brief Kicks the joiner owning `agent_id` as kickAgent does and bans its uid until host time
///   now + k_kickban_duration_s (a second ban of the same uid restarts the period).
/// \pre Between ticks.
[[nodiscard]] KickBanResult kickBan(std::uint64_t agent_id);

/// \brief uidBanned(the host's ban list, uid, current host time). uid 0 is never banned.
/// \detail A joiner whose k_player_info names a banned uid is refused (k_join_refused(k_kicked)
///   three times) and released after the datagram's handling; its uid is not attached to any
///   agent and its name is not applied.
[[nodiscard]] bool isBanned(std::uint64_t uid) const;

/// \brief Mutes or unmutes the joiner owning `agent_id`; returns whether its state changed.
/// \detail Keyed by the joiner's uid when it has one (uid != 0), else by `agent_id`; unmuting
///   clears both keys. No joiner owns `agent_id` (the ego, a bot, unknown): false, nothing
///   changes. On a change every client gets the server line "<name> is muted" or "<name> is
///   unmuted" (name as commandPlayers() lists it, clamped).
bool setMuted(std::uint64_t agent_id, bool muted);

/// \brief Whether `agent_id`'s chat and voice are held back: its joiner's uid is muted, or the
///   id itself is. False for the ego, bots and unknown ids.
[[nodiscard]] bool isMuted(std::uint64_t agent_id) const;
```

GameHost class detail, chat bullet: "A line from a muted sender that is not a command (`isChatCommand` on the sanitized text) is neither stored nor routed; the sender alone gets the private line \"you are muted\". Commands from a muted sender run as usual." Voice bullet (`routeVoiceCall`): "A muted speaker's call is dropped before `admitVoiceCall` (it uses no rate budget); the speaker alone gets \"you are muted\"."

`src/unbound/session/host_commands.hpp` (`executeHostCommand` detail):

```cpp
///   - KickBanCommand{agent_id}: `host.kickBan(agent_id)`; k_kicked: the private line "kicked,
///     not banned: no player uid" to the sender; k_banned, k_gone: no line.
///   - MuteCommand{agent_id, muted}: `host.setMuted(agent_id, muted)` (its broadcast is the
///     announcement; no private line).
```

`src/unbound/session/local_commands.hpp`: the "Every other command" line of `executeLocalCommand` names KickBan and Mute among the ignored ones (local play has no joiner to target).

### Blast radius

| changed header | target | rdeps (of 1570) |
|---|---|---|
| world/command_grammar.hpp | //src/unbound/world:command_grammar | its users after plans 1 and 3 (chat_commands' 50 and the ui completer) |
| server/server_command.hpp | //src/unbound/server:server_command | 53 |
| server/chat_commands.hpp | //src/unbound/server:chat_commands | 50 |
| server/game_host.hpp | //src/unbound/server:game_host | 48 |
| session/host_commands.hpp | //src/unbound/session:host_commands | 19 |

Changed files: 12 (`command_grammar.hpp`, `server_command.hpp`, new `ban_list.hpp/.cpp`, `server/BUILD.bazel`, `chat_commands.hpp/.cpp`, `game_host.hpp/.cpp`, `host_commands.hpp/.cpp`, `local_commands.hpp` doc); modules world (3 rows), server, session. About 80-100 coder turns.

### Derived data

None (no wire, snapshot, replay or map change; the record feed sees the same chat lines as any server line).

## Acceptance criteria

1. `k_command_words` has 23 rows with kickban, mute, unmute as in Design; `/list commands` and the `/force`/`/vote` usage lists include them (derived from the table).
2. `runChatCommand` answers the three forms exactly as the sketch, for host bare, `/force` (admin or host) and `/vote` (anyone); a k_player's bare `/mute x` gets "use /vote mute or, as admin, /force mute".
3. `uidBanned` is true for `now_ns` in [ban time, ban time + k_kickban_duration_s s) and false from the end on. `kickBan` on a joiner with uid U: the joiner is refused and released and `isBanned(U)` is true; a new peer whose `k_player_info` carries U is then refused and released.
4. `kickBan` on a joiner without a uid returns k_kicked and bans nothing; on a bot, the ego or an unknown id returns k_gone and changes nothing.
5. After `setMuted(J, true)`: J's chat line reaches nobody (no `takeLocalChat` line on the host, no `k_chat_line` to other joiners, not in the recent-chat backlog), J alone gets "you are muted"; J's `/list players` still answers; J's voice call reaches nobody and J gets "you are muted"; `isMuted(J)`; every client saw "<name> is muted". `setMuted(J, false)` restores routing and broadcasts "<name> is unmuted".
6. A muted joiner that reconnects with the same uid is still muted (same uid, new peer).
7. A passed `/vote kickban <name>` and `/vote mute <name>` execute through `takePendingCommands` and `executeHostCommand`.
8. `bazel test //...` and `//:smoke` pass.

## Test contract

- Parser: per word, no args; unresolved; host; bot; already muted / not muted; success line and command; voted question; rights refusal for a bare non-host. Assert the duration in the text via `k_kickban_duration_s / 60`, not a literal.
- `kickBan`: joiner with uid, without identity, with uid 0, a bot, the ego, an unknown id; a second kickban of the same uid extends from the second call.
- `banUid` / `uidBanned`: uid 0 (never banned); unknown uid; `now_ns` at the ban, one ns before the end, at the end (false); a re-ban moving the end; two uids independent. Use `k_kickban_duration_s`, not 600.
- `isBanned` on GameHost: false before, true right after a kickBan; the refusal of a new peer announcing that uid (refusal datagram seen on the link, joiner gone from `commandPlayers()`). Do not tick a GameHost through the whole period.
- `setMuted` / `isMuted`: joiner with uid (survives a new peer with the same uid), joiner without uid (keyed by agent id), ego/bot/unknown (false, nothing broadcast), double mute (false the second time, no second broadcast), unmute of a not-muted joiner (false).
- Routing: a muted joiner's plain line, its command line, its voice call; the host's own ego is never muted.
- Executor: KickBan k_kicked sends the private line, k_banned and k_gone do not; Mute calls setMuted.
- Smoke (GameHost, two joiners A and B): the host types `/mute A`; A's line does not reach B and A gets "you are muted"; the host types `/kickban B` and the session executor runs it; B is refused; a fresh peer announcing B's uid is refused.
- Do not test: the 600 s literal (use the constant), the exact refusal repeat count beyond what kickAgent's existing tests pin.

## Playtest steps

`P-MOD-78` Listen host plus two joining clients A and B:
1. Host: `/mute A`. Everyone sees "A is muted". A types "hi": nobody else sees it, A sees "you are muted". A's V G S voice line: nobody hears it.
2. Host: `/unmute A`; A's next line and voice line arrive.
3. B: `/vote kickban A`, host `/y`: A is kicked ("you were kicked") and cannot rejoin (it is refused again) for 10 minutes; after 10 minutes it rejoins.
Wrong: A's line still shows on B; A can rejoin at once; the host or a bot can be muted.

## Sequencing

1. `server_command.hpp`: the two commands, `k_kickban_duration_s`, `CommandPlayer::is_muted`, the variant alternatives (executors ignore them; nothing produces them yet). Builds alone.
2. `ban_list.hpp/.cpp` + BUILD target; `game_host.hpp/.cpp` (BUILD dep `:ban_list`): ban list, mute sets, the `k_player_info` ban check, the chat and voice gates, `commandPlayers()` sets `is_muted`; `host_commands.hpp/.cpp` executes both; `local_commands.hpp` doc line. Builds alone (no chat line produces the commands yet).
3. `command_grammar.hpp` rows (23), `chat_commands.hpp/.cpp`: the three forms, two help lines, the `static_assert`. Builds alone; from here the feature is reachable.

Not parallel with PLAN-command-grammar, PLAN-rule-settings-apply or PLAN-rule-settings-chat (same files). Can run beside PLAN-chat-history-completion and PLAN-rule-settings-core.

## Out of scope / follow-ups

- A `k_banned` refusal reason with the remaining time shown on the client (net/messages, shell/connect_progress, session/client_session).
- Ban list persistence and `/list bans`; unban.
- ISSUE 26-08-03-06 (personal client-side mute) remains open.
- The other plans of the draft: see PLAN-command-grammar "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real (`kickBan` between ticks).
- [x] Numbers: 600 s (draft's 10 minutes), help lines counted (38 and 37 bytes).
- [x] Current state cited from code read at 082fd9f (kickAgent, k_player_info, routeChatOrCommand, routeVoiceCall, host time).
- [x] No probe needed; derived data: none.
- [x] P-MOD-78 free; ISSUE 26-08-03-06 exists; no "with tests" in coder steps.
- [x] New target server:ban_list is inside server; `k_kickban_duration_s` sits in server_command.hpp so chat_commands never includes game_host (which depends on chat_commands).
- [x] Blast radius filled; 12 files, 3 modules.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every In line.
- [x] Open questions empty.
