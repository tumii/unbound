# PLAN-player-names: one cleaning rule for every player name

Status: ready
Pair: low
Backlog source: none; the review of the spectator list on the wire (developer, 2026-12-22)
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A player name is always one line of whole, visible characters wherever the game shows it.
Today only its length is checked, so a modified client, a hostile server or a replay file can put line breaks, NUL, control bytes or half a character on every screen; chat text is already cleaned.
A watcher whose name has not arrived yet reads "connecting...", one whose name holds nothing usable reads "invalid name".

## Scope

- In: one pure function; the host uses it on the names it takes in, the client's session view on every name it gets, the replay's timeline markers on theirs; the two stand-in texts.
- Out: chat text from a server (cleaned by the sending host only); server and map names in the browser; limiting how often a name may change (ISSUE 26-12-22-36); two players with the same name; characters the UI font has no glyph for; `player_name` in the config file and its editors; `setBotIdentity` (its names come from our own code); the wire formats and decoders.

Decided by the developer, 2026-12-22: names are cleaned; a new player without a name yet reads "connecting...", an unusable name "invalid name".

## Current state

Read on `main` at afbb8b05e.

- `decodePlayerInfo`, `decodeRoster`, `decodeStats`, `decodeMatchSummary` (`src/unbound/net/messages.cpp`) and `decodeSpectators` (`net/spectator_message.cpp`) check a name's length only.
- The host takes names in at two places: the `k_player_info` case of `GameHost::handleDatagram` (`src/unbound/server/game_host.cpp:2199`) and `GameHost::setLocalIdentity` (`:251`). Everything else on the host (roster, stats, `commandPlayers`, chat lines about players) reads what these stored, through the identity or `GameServer::setAgentName`, which ignores an empty name.
- `GameHost::spectators()` (`:551`) uses the identity's name, else `nameOf`, else "unnamed", and cuts by bytes.
- On a client every shown name enters through `SessionViewBuilder` (`src/unbound/session/session_view.cpp`): `setRoster`, `setStats`, `setSpectators`, `setMatchSummary`. Live clients, listen hosts, local play and replays all use it. One path goes round it: `rosterNames` in `src/unbound/session/replay_thread.cpp:56` feeds the timeline markers from `decodeRoster` directly.
- An empty `PlayerScore::name` or `AgentIdentity::name` has a meaning: `ui::scoreRowsFrom` then derives "bot_<suit>" or "agent <id>". It must stay empty.
- `sanitizeChatText` (`src/unbound/world/chat.{hpp,cpp}`) drops control bytes and knows nothing of UTF-8. It stays as it is.

## Design

**The function** `cleanPlayerName` lives in the new leaf `src/unbound/world/player_name.{hpp,cpp}` beside `chat`. It walks the bytes once as UTF-8 and keeps a character only when it is well formed and shown. `world` may not depend on `net`, so the length limit is a parameter; every caller passes `k_max_player_name_bytes`.

**Host.** Both intake places store `cleanPlayerName(name, k_max_player_name_bytes)`. The `k_player_info` case cleans right after decoding, so an honest host never passes a bad name on, to old clients either.
`spectators()` picks each name by this order: the identity's name if not empty; else `nameOf` for one with an agent id if not empty; else `k_connecting_name` when no identity has arrived; else `k_invalid_player_name`. Its byte cut goes away, because every stored name already fits.

**Client.** `setRoster`, `setStats`, `setSpectators` and `setMatchSummary` (each `summary.rows` entry) clean every name before they publish. In `setSpectators` a name that is empty becomes `k_invalid_player_name`, since nothing else can stand for a watcher; in the other three an empty name stays empty. `rosterNames` cleans its names too.
A recording keeps the bytes it was sent; they are cleaned when it is played.

Threads, config, keys, map format: none. Cost: a pass over at most 32 bytes per name and publish.

### Public API sketch

`src/unbound/world/player_name.hpp` (new, with `.cpp`, target `//src/unbound/world:player_name`, no first-party deps):

```cpp
/// \brief What stands for a player whose name holds nothing that can be shown.
inline constexpr std::string_view k_invalid_player_name = "invalid name";
/// \brief What stands for a connected player whose name has not arrived yet.
inline constexpr std::string_view k_connecting_name = "connecting...";

/// \brief `raw` as one line of whole, visible UTF-8 characters, at most `max_bytes` long. Pure.
/// \detail Empty `raw` gives an empty result: no name was given, which callers tell apart.
///   Dropped, the rest keeping its order: every byte that is not part of a well-formed UTF-8
///   sequence (a stray or missing continuation byte, an overlong form, a surrogate, a value above
///   U+10FFFF; reading goes on at the next byte that is not part of the bad one); the control
///   characters U+0000..U+001F and U+007F..U+009F; the line and paragraph separators U+2028 and
///   U+2029; the invisible and direction characters U+00AD, U+061C, U+200B..U+200F,
///   U+202A..U+202E, U+2060..U+206F and U+FEFF.
///   The result ends before the first kept character that would take it past `max_bytes`; no
///   character is ever cut. When nothing is left, or only spaces (U+0020, U+00A0, U+3000), the
///   result is k_invalid_player_name. Cleaning a cleaned name with the same `max_bytes` returns it
///   unchanged.
/// \pre max_bytes >= k_invalid_player_name.size().
[[nodiscard]] std::string cleanPlayerName(std::string_view raw, std::size_t max_bytes);
```

Doxygen that changes with the behaviour:

- `GameHost::spectators`: the name order above in place of "unnamed", the byte cut and "untrusted bytes".
- `GameHost::setLocalIdentity`: the name is stored cleaned.
- `SessionViewBuilder::setRoster`, `setStats`, `setSpectators`, `setMatchSummary`: names are published cleaned, with the rule for an empty one.
- `SpectatorList`: a decoded list holds untrusted bytes; the one in `SessionView` is cleaned.
- `encodeSpectators`: "pass through unchanged" stays true.

### Blast radius

| Header | Target | Change |
|---|---|---|
| `unbound/state/spectator_list.hpp` | `//unbound/state:spectator_list` | comment only; reaches the session, shell, server and app targets |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | comment only; 105 dependents before the spectator list landed |
| `session/session_view.hpp` | `//src/unbound/session:session_view` | comment only; 79 before the spectator list landed |

No declaration in a shared header changes. The comment edits land together in step 2.
Size: 2 new files, 6 changed ones plus BUILD files, in world, server and session (one comment in state). About 50 coder turns.

### Derived data

None. No wire layout, snapshot, replay layout or kernel hash changes; the text inside existing name fields does.
`server -> world` and `session -> world` edges exist; no dependency rule changes.

## Acceptance criteria

1. `cleanPlayerName` is the only name-cleaning code, and every place named under "Design" calls it.
2. No name reaches `SessionView::roster`, `stats`, `spectators`, `match_summary` or `map_summary` without it.
3. The text "unnamed" is gone from `GameHost::spectators` and its Doxygen.
4. An empty roster or stats name is still published empty, so bots keep their "bot_<suit>" names.
5. The decoders in `net/` are unchanged.

## Test contract

- `cleanPlayerName`, classes: empty; plain ASCII; valid two-, three- and four-byte characters kept; each dropped group from the Doxygen at its first and last character, and the characters just outside each range kept; NUL in the middle; a newline between two words; a lone continuation byte; a lead byte followed by ASCII (the ASCII stays); a sequence cut off at the end; an overlong form; a surrogate; a value above U+10FFFF; only dropped characters, only spaces, and a mix of both (`k_invalid_player_name`); inner and outer spaces beside visible characters kept.
- Length: exactly `max_bytes`; one byte more; a multi-byte character across the limit is left out whole; dropped bytes do not count towards the limit.
- For every input above, cleaning the result again returns it.
- `GameHost`: a joiner announcing a name with control bytes and a broken character appears clean in `roster()`, `scores()`, `commandPlayers()` and `spectators()`; the same for `setLocalIdentity`. In `spectators()`: no identity yet reads `k_connecting_name`, and the next list after the identity arrives has the real name; an identity with an empty or an unusable name reads `k_invalid_player_name`; one that has an agent id and an earlier good name, and then announces an empty one, keeps the good name.
- `SessionViewBuilder`: each of the four setters with a dirty name; an empty name stays empty in the roster, stats and summary, and becomes `k_invalid_player_name` among the spectators; `total` and the number and order of names do not change.
- Existing expectations that change by contract: "unnamed" in `server/game_host_spectators_test.cc` becomes `k_connecting_name` where the joiner has sent no identity.
- Smoke: a host stream carrying a roster, stats and a spectator list with dirty names goes through `applyViewMessage`; the published view holds only clean names.
- Do not test: the wording of the two constants (compare with the constants), or how the function walks its bytes.

## Playtest steps

None: the tests decide what is shown.

## Sequencing

Each step builds on its own.

1. `world/player_name.{hpp,cpp}` with its target.
2. The host's two intake places and `spectators()`, the four setters, `rosterNames`, their BUILD deps and the Doxygen listed above.

It can run beside `PLAN-scoreboard-spectators.md` (no file in common), not beside a plan that touches `game_host.*` or `session_view.*`.

## Out of scope / follow-ups

- A client could clean chat lines from a hostile server the same way; today only the host cleans them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric, manoeuvre or search premise; derived data is listed.
- [x] No playtest step is needed.
- [x] ISSUE 26-12-22-36 exists; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (the sim is not touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
