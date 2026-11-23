# PLAN-spot-target-on-chat-line: a spot callout carries the spotted agent's id to every recipient

Status: ready
Pair: normal
Backlog source: none (the draft was given in the planning session; see PLAN-minimap-heading-zoom-symbols's Goal for the full quote)
Concept sources: guidance/unbound - gunplay.csv row `idea`: "marking enemies helps your team in positioning, focus fire etc. (marked enemies are visible on minimap for like 2[s])" (no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of three plans from one draft. It is the data carrier for `PLAN-minimap-spot-ping`, which draws the ping. It is independent of `PLAN-minimap-heading-zoom-symbols` and may run in parallel with it.

## Goal

The draft asks for a minimap "ping" on an enemy when a teammate spots it ("circle centered on the spotted enemy … in spotting player's laser color"). Today a spot reaches clients only as team-chat text, so no client knows who was spotted. This plan puts the spotted agent's id on the spot callout's `ChatLine`. Every viewer that receives the line (the spotter's team, spectators, replays) then knows spotter, target and arrival time, with no new message and no second routing rule.

## Scope

- In:
  - `ChatLine::spotted_agent` (`std::optional<std::uint64_t>`), set by `GameServer::collectSpotLines` to the Spot's target and unset on every other line.
  - The `k_chat_line` wire layout carries it: a presence byte, then a u64 when the byte is 1.
  - `ChatLineTag::spotted_agent`, copied by `publishChatLine`, so every session path (joiner, listen host, local play, replay and watch feed) publishes it.
  - `k_replay_format_version` 8 → 9, because recorded `k_chat_line` datagrams change layout.
- Out:
  - Any drawing (`PLAN-minimap-spot-ping`).
  - Changing who receives a spot line (`chatVisibleTo` stays).
  - Spot cooldowns (`rules/spotting.hpp` stays).
  - The chat overlay's text (unchanged).
  - A protocol version (dev: none, STATUS "Wire: no protocol version").

## Current state

- `world/chat.hpp:40`: `struct ChatLine { std::uint64_t from_agent; ChatScope scope; std::string text; }`, no equality operator; target `//src/unbound/world:chat`.
- `server/game_server.cpp:1109` `collectSpotLines`: per `Spot{spotter, target}` from `foldSpots` whose target is still in the world, it pushes `ChatLine{.from_agent = spot.spotter, .scope = k_team, .text = spotLineText(facts)}` and the Spot itself (`spots()` and `spotLines()` match one for one, `game_server.hpp:822-834`).
- `server/game_host.cpp:343` `deliverChat`:
  - `feedRecord(encodeChatLine(line))`, so the replay records the datagram verbatim;
  - `m_local_chat` for the host ego when `chatVisibleTo`;
  - `joiner.reliable.send(encodeChatLine(line))` per recipient.
- Wire, `net/messages.cpp:1236`: `encodeChatLine` = `u64le from_agent | u8 scope | short string text`. `decodeChatLine` reads the same, throws "net message: bad chat scope" on a bad scope byte, and on truncation the getters throw (`getU64le` "net message: truncated stats"). `decodeChatLine` has no Doxygen (`net/messages.hpp:686`, ISSUE 26-11-03-13).
- Client side:
  - `session/session_feed.cpp:192` `publishChatLine` builds `ChatLineTag{line.from_agent, line.scope, line.text, now_ns}` positionally into a ring of `k_max_chat_backlog` = 16.
  - It is called from the joiner (`client_session.cpp:804`), the replay/watch feed (`session_feed.cpp:283`) and, through their own rings, the host and local sessions.
  - `ChatLineTag` (`render/session_types.hpp:61`, target `//src/unbound/render:api`) is `{from_agent, scope, text, received_at_ns}`.
- Replays: `replay/replay_format.hpp:56` `k_replay_format_version = 8`. A `k_message` record is "one complete wire datagram, verbatim", so a chat-line layout change invalidates old files. Local recordings in `replays/` are untracked (`.gitignore:89`).
- Tests that exist:
  - `server/game_server_spot_test.cc`
  - `server/game_host_spot_test.cc` (`ASpotLineReachesTheSpottersTeamAndNotTheTarget`)
  - `server/spot_line_smoke_test.cc`
  - `net/messages_test.cc`
  - `session/session_feed_test.cc`

## Design

- `ChatLine` gains a trailing `std::optional<std::uint64_t> spotted_agent;`. It is trailing, so every designated initializer still compiles. Agent id 0 is a valid id (`game_server.hpp`: "Agent 0 is a valid id"), so presence is an optional, never a 0 sentinel.
- Wire: `encodeChatLine` appends `u8 has_spot` (0 or 1) after the text, then `u64le spotted_agent` when 1. `decodeChatLine`:
  - reads the byte and throws `std::runtime_error("net message: bad chat spot flag")` for a value above 1;
  - reads the u64 when 1;
  - throws on truncation through the existing getters, so a payload ending after the text (the old layout) or right after a flag of 1 throws.
  - The byte is required: no back-compat reader (GUIDELINES "On-disk formats are unversioned in dev").
- `collectSpotLines` sets `.spotted_agent = spot.target`. No other producer sets it.
- `ChatLineTag` gains a trailing `std::optional<std::uint64_t> spotted_agent;`. `publishChatLine` copies it. Every session path already goes through `publishChatLine`, so nothing else changes on the client.
- `k_replay_format_version = 9`.
- No new dependency edge, no new message type, no snapshot or kernel change.

### Public API sketch

`world/chat.hpp`:

```cpp
/// \brief One line as the server publishes it: the author's stable agent id,
/// the scope it was validated in, and the sanitized text.
struct ChatLine {
    std::uint64_t from_agent = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
    /// \brief Set only on a spot callout (GameServer::spotLines): the enemy `from_agent` spotted.
    ///   Unset on every player-typed, command-reply and other server line.
    std::optional<std::uint64_t> spotted_agent;
};
```

`net/messages.hpp`, `encodeChatLine`/`decodeChatLine`:

```cpp
/// \brief Encodes a k_chat_line datagram: `u64le from_agent | u8 scope | short string text
///   (<= k_max_chat_text_bytes) | u8 has_spot (0 or 1) | u64le spotted_agent (only when
///   has_spot is 1)`. `has_spot` is 1 exactly when `line.spotted_agent` is set.
std::vector<std::byte> encodeChatLine(ChatLine const& line);
/// \brief Decodes a k_chat_line datagram; the inverse of encodeChatLine.
/// \detail Throws std::runtime_error on a wrong type tag, a scope byte that names no ChatScope
///   ("net message: bad chat scope"), text over k_max_chat_text_bytes, a has_spot byte above 1
///   ("net message: bad chat spot flag"), and a payload that ends before the has_spot byte or
///   before the 8 bytes a has_spot of 1 announces. decodeChatLine(encodeChatLine(l)) equals `l`
///   field by field for every `l` with text within the cap.
ChatLine decodeChatLine(std::vector<std::byte> const& datagram);
```

The `\todo ISSUE 26-11-03-13` line stays where it is, above `decodeChat`; this plan documents `decodeChatLine` only.

`render/session_types.hpp`:

```cpp
struct ChatLineTag {
    std::uint64_t from_agent = 0;
    ChatScope scope = ChatScope::k_all;
    std::string text;
    std::int64_t received_at_ns = 0;
    /// \brief The line's ChatLine::spotted_agent: set exactly on a spot callout.
    std::optional<std::uint64_t> spotted_agent;
};
```

`session/session_feed.hpp`, `publishChatLine` Doxygen: "Appends `ChatLineTag{line.from_agent, line.scope, line.text, now_ns, line.spotted_agent}` to `ring` …" (rest unchanged).

`server/game_server.hpp`, `spotLines()` Doxygen: "… gives ChatLine{spotter, ChatScope::k_team, spotLineText(facts), spotted_agent = target} …".

`replay/replay_format.hpp`: `inline constexpr std::uint8_t k_replay_format_version = 9;`.

### Blast radius

Of 1565 targets:

| Header | Target | rdeps |
|---|---|---|
| `world/chat.hpp` | `//src/unbound/world:chat` | 336 |
| `render/session_types.hpp` | `//src/unbound/render:api` | 200 |
| `replay/replay_format.hpp` | `//src/unbound/replay:format` | 154 |
| `net/messages.hpp` (Doxygen only) | `//src/unbound/net:messages` | 152 |
| `server/game_server.hpp` (Doxygen) | — | — |
| `session/session_feed.hpp` (Doxygen) | `//src/unbound/session:session_feed` | 33 |

- The two data fields go in step 1 alone: declarations only, API-stable, so the tree rebuilds once.
- The wire layout and the replay bump share step 2: a recording becomes unreadable exactly when the layout changes, so they must not be split.
- Size: 9 files in 6 modules (world, render, net, replay, server, session). That is over the three-module guide, because a wire field crosses every layer by nature. Each edit is under about 15 lines and none adds logic beyond one copy or one byte. About 40 coder turns.

### Derived data

- Replay format 8 → 9. Every existing `.ubreplay` (local, untracked `replays/`) stops opening ("version" refusal, as on any bump). STATUS "Current versions" names the new value; the orchestrator updates it.
- No snapshot version, no kernel hash (the replay version is not hashed: STATUS "Current versions"), no maps.
- Wire: old and new binaries cannot exchange chat lines, accepted in dev.

## Acceptance criteria

- `ChatLine` and `ChatLineTag` each have a trailing `std::optional<std::uint64_t> spotted_agent` (read the headers).
- `decodeChatLine(encodeChatLine(l))` reproduces `from_agent`, `scope`, `text` and `spotted_agent` for unset, 0 and `UINT64_MAX` (`net/messages_test.cc`).
- `decodeChatLine` rejects a has_spot byte of 2 and 255, a payload ending after the text, and a has_spot of 1 with fewer than 8 following bytes.
- For every i, `GameServer::spotLines()[i].spotted_agent == spots()[i].target`. A typed team or all chat line through `GameHost` arrives with `spotted_agent` unset.
- A joiner on the spotter's team receives a `k_chat_line` whose decoded `spotted_agent` is the target (`server/game_host_spot_test.cc`).
- `publishChatLine` stores the line's `spotted_agent` on the `ChatLineTag` it appends.
- `replay/replay_format.hpp` reads `k_replay_format_version = 9`.
- `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Do not test the value of `k_replay_format_version` or byte offsets beyond what the encode Doxygen states.

- `encodeChatLine`/`decodeChatLine` (`net/messages_test.cc`):
  - Classes: spotted_agent unset / set to 0 / set to `UINT64_MAX`; each `ChatScope`; text empty and at `k_max_chat_text_bytes`.
  - Round trip equality per field.
  - Violations that must throw: has_spot 2, has_spot 255, datagram cut right after the text (no has_spot byte), cut after has_spot 1 with 0 and with 7 trailing bytes, wrong type tag.
  - The encoded size grows by exactly 1 byte for unset and 9 for set, relative to the same line's size with the text alone plus the fixed header. Assert this as a difference between two encodes, not as an absolute length.
- `GameServer::spotLines`/`spots` (`server/game_server_spot_test.cc`): every line's `spotted_agent` equals its Spot's target; in a mode without teams `spotLines()` stays empty (unchanged).
- `GameHost` (`server/game_host_spot_test.cc`):
  - The recipient joiner's decoded line names the target.
  - The listen-host ego's local chat line, when it is on the spotter's team, names the target.
  - A typed `/team` or all line delivered in the same match has it unset.
- `publishChatLine` (`session/session_feed_test.cc`): set and unset both copy through; the ring cap behaviour is unchanged.
- Smoke (`server/spot_line_smoke_test.cc`, extended): in the existing CTF scenario where A lasers enemy B, the one spot line exists and its `spotted_agent` is B's id. Then the line goes through `encodeChatLine` → `decodeChatLine` → `publishChatLine` (a fresh ring and `SessionViewBuilder`), and the published `ChatLineTag` names B. These are the entry points the app uses.

## Playtest steps

None. Nothing is drawn yet; `PLAN-minimap-spot-ping` carries the playtest.

## Sequencing

1. Data fields: `world/chat.hpp` `ChatLine::spotted_agent` and `render/session_types.hpp` `ChatLineTag::spotted_agent`. Add `<optional>` where missing. One commit, builds and tests green: nothing reads the fields yet.
2. Wire and replay: `net/messages.hpp` Doxygen, `net/messages.cpp` encode/decode, `replay/replay_format.hpp` version 9. One commit. Retarget any test that builds a `k_chat_line` datagram by hand (find them with `grep -rn "k_chat_line" src --include=*_test.cc`) to the new layout; list them under "Tests I rewrote or deleted".
3. Producers and consumers: `server/game_server.cpp` sets `.spotted_agent` and `game_server.hpp` gets the Doxygen; `session/session_feed.cpp` copies it and `session_feed.hpp` gets the Doxygen. One commit.

May run in parallel with `PLAN-minimap-heading-zoom-symbols` (disjoint files). `PLAN-minimap-spot-ping` starts after this plan lands.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] No geometric or search premise; derived data listed (replay version).
- [x] No playtest; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; shared-header edits are their own step; the module count over the guide is stated with its reason.
- [x] Simulation invariants untouched (no sim, no snapshot).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
