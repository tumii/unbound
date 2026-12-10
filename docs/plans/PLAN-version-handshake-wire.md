# PLAN-version-handshake-wire: the Hello, the join refusal and the server-info reply carry the game version

Status: ready
Pair: normal
Backlog source: `docs/backlog/ZZZ-housekeeping.md`, RUNWAY "next" (versioning), via the follow-ups of the landed game-version plan:
> - Carry the game version in the connect handshake, so a mismatched client gets "server is 2650A, you are 2649A" instead of a decode error (the wire has no protocol version today).
> - Show the version in the config page, the info page and the dedicated server's start-up log.

Concept sources: none (tooling; no `guidance/` row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Series: part 1 of 3. This part is the wire and the server's refusal (modules `net`, `server`).
- Part 2, `PLAN-version-handshake-client.md`: the client shows the refusal ("server is X, you are Y") and both host paths log the version (`shell`, `session`).
- Part 3, `PLAN-version-pages.md`: the config page shows the version and checks the queried server's version, and the info page shows the version (`serve`, `tools/info_stats`).

Parts 2 and 3 both need this part merged first. They touch disjoint files and can run in parallel after it.

## Goal

A client of another version that connects is refused with a reason that names the server's version, so it no longer hangs on decode errors. A server-info query answer also carries the version.
The handshake layout is fixed from here on, so any two versions from now on can read each other's Hello and refusal.

## Scope

- In:
  - The Hello carries the sender's `GameVersion` (3 bytes after the type byte). `encodeHello()` keeps working at all 132 call sites through a default argument.
  - `decodeHelloVersion`.
  - New `JoinRefusalReason::k_version_mismatch`. Every `k_join_refused` carries the refusing server's version. `decodeJoinRefusedVersion`.
  - `GameHost` refuses a Hello whose version is missing or differs from `k_game_version`, before every other admission check.
  - `ServerInfoData::version` (appended to `k_server_info`).
- Out (non-goals; do not add):
  - Any client-side reaction: `connectRefusalFor` in `session/client_session.cpp` and the connecting box are part 2. Until part 2 merges, a mismatched client's box says "the server is full". This is accepted for the gap between merges, and no build is cut in between (see Derived data).
  - The config page and `serverInfoText` (part 3).
  - Any change to snapshot serialization, `k_snapshot_format_version` or the kernel hashes.
  - Backward compatibility with builds that came before this plan. Their bare Hello is refused. They cannot decode reason 3, so they keep Helloing and their checklist ("host running and on the same release") appears after 5 s.

## Current state

- `src/unbound/net/messages.hpp`:
  - `MessageType::k_hello = 1` (line 47), `k_server_info = 13`, `k_join_refused = 29`.
  - `enum class JoinRefusalReason : std::uint8_t { k_server_full = 1, k_kicked = 2 }` (105–111).
  - `struct ServerInfoData { server_name, map_name, player_count, max_players }` (207–215) and `serverFull` (217–221).
  - `encodeHello()` (316), `encodeJoinRefused(JoinRefusalReason)` (562–567), `decodeJoinRefused` (717–721: throws on a wrong type, a cut-short datagram and an unknown reason; bytes after the reason are ignored).
  - `messages.hpp` includes no game-version header.
- `src/unbound/net/messages.cpp`:
  - `encodeHello` returns the bare type byte (56).
  - `encodeJoinRefused` writes `type | reason`, and `decodeJoinRefused` checks reason ∈ {1, 2} (1067–1082).
  - `encodeServerInfo` writes `type | short string name | short string map | u8 player_count | u8 max_players`; `decodeServerInfo` throws on a cut before the two count bytes and ignores what follows them (734–752).
  - `requireType` throws `"net message: unexpected type"` (41–43).
- `src/unbound/server/game_host.cpp`:
  - `handleDatagram` sends every `k_hello` to `onHello(peer)` before any joiner lookup (1123–1128).
  - `onHello` refuses a new peer on `serverFull(serverInfo())` with `encodeJoinRefused(k_server_full)` and then `m_link->disconnect(peer)` (1068–1079).
  - `sendKickRefusal` and `releaseJoinerByPeer` (663–669, 1468–1482) are the existing release path for an admitted peer.
  - `serverInfo()` copies `m_server_info_base` (168–175).
- `src/unbound/server/game_host.hpp:103-108`: the class comment describes Hello admission ("refused with k_join_refused once the session is at max_players").
- `net/udp_channel`: the latch filter checks only the first byte (`udp_channel.cpp:365-367`), and the token is a trailer stripped before delivery. A longer Hello therefore passes unchanged. `udp_channel_test.cc` sends hand-made one-byte Hellos to the transport only (no `GameHost`), so it is unaffected.
- Callers of `encodeHello()`: 132 sites, all with no argument (tests, `client_session.cpp`, stress and testing tools). `decodeJoinRefused` is called in `client_session.cpp:346,909` and in tests. `encodeServerInfo` is called in `host_session.cpp:200` and `dedicated_server.cpp:125`, both with `host.serverInfo()`.
- `unbound/common/game_version.hpp`: `GameVersion {u8 year, u8 week, char letter}`, `isValidGameVersion`, `formatGameVersion`, `k_game_versions`, `k_game_version`. `scripts/dependency_rules.txt:14` `* -> common` allows the new edge.
- STATUS.md "Current versions": "Wire: no protocol version." `docs/status/network.md` does not describe the handshake bytes.
- No issue file covers the handshake (`grep -li 'handshake\|hello' docs/issues/*` gives nothing about it).

## Design

### Wire layouts (fixed from now on)

- Hello: `u8 type (1) | u8 year | u8 week | u8 letter (ASCII)`.
- Join refusal: `u8 type (29) | u8 reason | u8 year | u8 week | u8 letter`. The version is the refusing server's own, for every reason.
- Server info: the existing layout, then `u8 year | u8 week | u8 letter` when `version` is set. Nothing is appended when it is `nullopt`.

The Hello and join-refusal layouts are the version handshake: their type bytes, the version's offsets and reason 3 never change again. The Doxygen says so, so that a later plan does not reshuffle them.

### Server rule

In `GameHost::handleDatagram`, the `k_hello` branch first checks `decodeHelloVersion(datagram) != k_game_version` (a `nullopt` counts as different). On a mismatch it:
1. sends `encodeJoinRefused(JoinRefusalReason::k_version_mismatch)` once;
2. calls `releaseJoinerByPeer(peer)` if `joinerFor(peer)` is non-null, else `m_link->disconnect(peer)`;
3. returns without calling `onHello`.

The check runs before the full check, so a mismatched client on a full server hears "version". The rule lives in `game_host.cpp` only, and `game_host.hpp` changes only in its class comment.

`ServerInfoData::version` defaults to `k_game_version`. `GameHost::serverInfo()` therefore carries this build's version with no code change.

### Files

| File | Change |
|---|---|
| `src/unbound/net/messages.hpp` | include `unbound/common/game_version.hpp`; reason 3; `ServerInfoData::version`; `encodeHello`, `encodeJoinRefused` signatures and Doxygen; new `decodeHelloVersion`, `decodeJoinRefusedVersion` |
| `src/unbound/net/messages.cpp` | the layouts above; `decodeJoinRefused` accepts 3 |
| `src/unbound/net/BUILD.bazel` | `:messages` gains `//unbound/common:game_version` |
| `src/unbound/server/game_host.cpp` | the server rule above |
| `src/unbound/server/game_host.hpp` | class comment: the sentence below, after the max_players refusal |
| `src/unbound/server/BUILD.bazel` | `:game_host` gains `//unbound/common:game_version` (`game_host.cpp` includes `unbound/common/game_version.hpp` itself for `k_game_version`) |

`game_host.hpp` sentence: "A Hello whose game version is missing or is not k_game_version is refused first, with k_join_refused(k_version_mismatch), whatever else holds; an admitted peer sending one is released."

### Public API sketch

```cpp
// src/unbound/net/messages.hpp

enum class JoinRefusalReason : std::uint8_t {
    k_server_full = 1,       ///< max_players reached
    k_kicked = 2,            ///< a /kick removed this client
    k_version_mismatch = 3,  ///< the Hello named no game version or another one than the server's
};

struct ServerInfoData {
    std::string server_name;
    std::string map_name;
    std::uint8_t player_count = 0;
    std::uint8_t max_players = 0;
    /// \brief The answering server's game version; nullopt when its reply carried none (a build
    ///   before the version handshake) or an invalid one. Defaults to this build's.
    std::optional<GameVersion> version = k_game_version;
};

/// \brief The Hello: the type byte, then `version` as u8 year, u8 week, u8 letter (ASCII).
/// \detail Four bytes. This layout (type byte 1, the version at bytes 1..3) is part of the
///   version handshake and never changes, so a build of any version can read any other's.
///   Callers pass nothing; tests pass another version to play a mismatched client.
/// \pre `isValidGameVersion(version)`; otherwise undefined.
std::vector<std::byte> encodeHello(GameVersion version = k_game_version);

/// \brief The game version a Hello names, or nullopt when it names none.
/// \detail nullopt when fewer than 3 bytes follow the type byte (the bare one-byte Hello of a
///   build before the version handshake) or when bytes 1..3 do not form a valid GameVersion
///   (isValidGameVersion). Bytes after byte 3 are ignored.
/// \throws std::runtime_error ("net message: unexpected type") when the datagram is not a Hello.
std::optional<GameVersion> decodeHelloVersion(std::vector<std::byte> const& datagram);

/// \brief The server's answer to a join it will not serve: the type byte, the reason byte, then
///   `server_version` as u8 year, u8 week, u8 letter (ASCII), for every reason.
/// \detail Five bytes. Unreliable like the Hello it answers: the client keeps Helloing, so a lost
///   refusal is re-sent on the next attempt. The layout (type byte 29, reason at byte 1, the
///   version at bytes 2..4) is part of the version handshake and never changes.
/// \pre `isValidGameVersion(server_version)`; otherwise undefined.
std::vector<std::byte> encodeJoinRefused(JoinRefusalReason reason,
                                         GameVersion server_version = k_game_version);

/// \brief Decodes a k_join_refused datagram's reason; the inverse of encodeJoinRefused.
/// \detail Throws std::runtime_error on a wrong type tag, a datagram without a reason byte ("net
///   message: truncated join refusal"), or a reason byte that names no JoinRefusalReason, i.e.
///   not 1, 2 or 3 ("net message: unknown join refusal reason"). Bytes after the reason byte are
///   not read.
JoinRefusalReason decodeJoinRefused(std::vector<std::byte> const& datagram);

/// \brief The refusing server's game version in a k_join_refused datagram (bytes 2..4).
/// \detail Does not read or check the reason byte. Throws std::runtime_error on a wrong type tag,
///   on fewer than 5 bytes ("net message: truncated join refusal version"), or when bytes 2..4 do
///   not form a valid GameVersion ("net message: invalid join refusal version"). Bytes after
///   byte 4 are ignored.
GameVersion decodeJoinRefusedVersion(std::vector<std::byte> const& datagram);

// encodeServerInfo / decodeServerInfo, Doxygen added:
/// \brief k_server_info: the type byte, short-string server_name, short-string map_name,
///   u8 player_count, u8 max_players, then, only when `info.version` is set, u8 year, u8 week,
///   u8 letter (ASCII).
/// \pre `!info.version || isValidGameVersion(*info.version)`.
std::vector<std::byte> encodeServerInfo(ServerInfoData const& info);
/// \brief The inverse of encodeServerInfo.
/// \detail Throws as before on a wrong type or a cut before the two count bytes. `version` is
///   nullopt when fewer than 3 bytes follow max_players or when those 3 bytes are not a valid
///   GameVersion; bytes after them are ignored.
ServerInfoData decodeServerInfo(std::vector<std::byte> const& datagram);
```

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/net/messages.hpp` | `//src/unbound/net:messages` | 198 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 59 (comment only) |
| `unbound/common/game_version.hpp` | `//unbound/common:game_version` | 103 (unchanged, newly included by `:messages`) |

`messages.hpp` is the widely included header. Its edit is step 1 on its own: declarations, defaults and Doxygen, all API-compatible (default arguments, a new enum value, a new defaulted field). No caller changes.
Size: 6 files, 2 modules (`net`, `server`), about 25 coder turns.

### Derived data

- Kernel hashes and snapshot version: unchanged. Messages are not in the snapshot codec, and `kernel_identity_test.cc` does not hash any message.
- Replays: unaffected. Their header version check is unchanged, and the client role records received datagrams verbatim, so a recorded refusal is never decoded on playback.
- Game version cut (decided with the developer): the orchestrator adds "a net message layout changed (`net/messages.cpp`)" to the cut criteria in `docs/ORCHESTRATION.md` "Game version cut". This series is cut once, at the merge of its last part (whichever of parts 2 and 3 merges second), not at this part.
- STATUS.md "Current versions": "Wire: no protocol version." becomes "Wire: the Hello carries the game version; a mismatch is refused (k_version_mismatch)." The orchestrator writes it at this merge. `docs/status/network.md` gains one line on the handshake bytes (orchestrator).

## Acceptance criteria

- `encodeHello()` with no argument gives `{1, Y, W, L}` from `k_game_version`. No call site of `encodeHello` changed (`git diff` touches no caller).
- `encodeJoinRefused(r)` is 5 bytes for each of the three reasons, with bytes 2..4 holding `k_game_version`.
- `decodeJoinRefused` accepts reason 3. `decodeHelloVersion` and `decodeJoinRefusedVersion` behave as their Doxygen says, with these exact `what()` texts.
- In `game_host.cpp` the version check precedes `onHello` and the full check. A mismatched Hello never produces a Welcome and never adds a joiner.
- `ServerInfoData` has `version` defaulted to `k_game_version`. `encodeServerInfo(host.serverInfo())` ends in this build's version bytes.
- `//src/unbound/net:messages` depends on `//unbound/common:game_version`.
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` are green.

## Test contract

Below, "another version" is `k_game_versions.end()[-2].version`, the previous row (the table has at least two rows). Never pin the current version's text.

- `encodeHello` / `decodeHelloVersion`:
  - The default Hello decodes to `k_game_version`. A Hello encoded with another version decodes to it. Both are 4 bytes with type `k_hello`.
  - nullopt for: the bare type byte; the type byte plus 1 or 2 bytes; bytes 1..3 that are week 0, week 54, letter `'a'`, letter `'['`, or year 100.
  - Extra bytes after byte 3 do not change the result.
  - A non-Hello datagram throws.
- `encodeJoinRefused` / `decodeJoinRefused` / `decodeJoinRefusedVersion`:
  - Each reason round-trips through `decodeJoinRefused`, and the default version through `decodeJoinRefusedVersion`. A given other version round-trips too.
  - Reason byte 0 and 4 throw, and the datagram cut to its type byte throws (as today).
  - `decodeJoinRefusedVersion` throws on the datagram cut to 2, 3 and 4 bytes, on an invalid version (week 0, letter `'a'`) and on a wrong type. It does not throw on a reason byte of 0 with a valid version (it does not read the reason).
- `encodeServerInfo` / `decodeServerInfo`:
  - A round trip keeps all five fields; a default-constructed `ServerInfoData` round-trips with `version == k_game_version`.
  - `version = nullopt` encodes 3 bytes shorter and decodes nullopt.
  - The datagram cut by 1 or 2 bytes from the end decodes with nullopt (counts intact). It throws once the cut reaches `max_players` (as today).
  - Invalid version bytes decode as nullopt.
- `GameHost` through a `LoopbackLink` (as `game_host_test.cc`'s full-server test, line 2880 onwards):
  - A client sending `encodeHello(another version)` receives `k_join_refused` with reason `k_version_mismatch` and `decodeJoinRefusedVersion == k_game_version`. It is not welcomed, and `joinerCount()` is unchanged.
  - The same holds for the bare one-byte Hello `{std::byte{1}}`.
  - On a server at `max_players`, a mismatched Hello gets `k_version_mismatch`, not `k_server_full`.
  - A correct-version Hello on the same host after a refused one is welcomed (the refusal left no state).
  - An admitted joiner that then sends a mismatched Hello is refused and released (`joinerCount()` drops by one).
- Smoke: in `game_host_test.cc`, one host, two clients on a `LoopbackLink`. The first joins with `encodeHello()` and is welcomed. The second sends `encodeHello(another version)` for a few ticks and gets only `k_join_refused(k_version_mismatch)` naming `k_game_version`, never a Welcome or snapshot part. The first client's agent and snapshots are untouched.
- Do not test: the current version's value or text, the table's row count, byte counts beyond those the Doxygen states.

## Playtest steps

None in this part: the client cannot show the refusal until part 2. Part 2 carries P-NET-44.

## Sequencing

1. `messages.hpp` (include, reason 3, `ServerInfoData::version`, the four signatures and Doxygen) and the `:messages` BUILD dep, with `messages.cpp` implementing the layouts. This is one commit: it rebuilds about 198 targets once, and every caller compiles unchanged.
2. `game_host.cpp` server rule, the `game_host.hpp` comment and the `:game_host` dep. One commit.

Each step builds and tests green on its own. No other open plan edits `net/messages.*` or `game_host.cpp` at the time of writing. Check `docs/plans/` at start; if one does, run this part after it.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none (no geometry); derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
