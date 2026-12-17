# PLAN-gender-wire: every client knows each agent's gender

Status: ready
Pair: normal (a wire-format change)
Backlog source: none; the developer's request of 26-12-17, quoted in `docs/plans/PLAN-RUNWAY-female.md` (piece FB-1a)
Concept sources: none (`guidance/` has no gender row); decisions in the runway's "Decisions that bind"
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Female suit bodies and voices (the runway's later pieces) need every client to know each agent's gender, the same way it knows each agent's name and colours.
This plan adds the `Gender` type, a `gender` field on `AgentIdentity`, carries it in the three identity messages, and fixes the rule for agents without an identity (bots).
Nothing is drawn or voiced differently yet; the player's own setting is `PLAN-gender-setting` (FB-1b).

## Scope

- In: `unbound/common/gender.hpp` (`Gender`, `k_gender_count`, `genderName`, `genderFromName`, `botGender`); `AgentIdentity::gender` and `agentGender`; one gender byte in `k_player_info`, `k_roster` and `k_roster_batch`; snapshot format version 87 and both kernel hashes re-pinned.
- Out: the config key, `PlayerIdentity` and `main.cpp` (FB-1b); any render, animation or audio reader of the gender (FB-2 onward); the tutorial's scripted identities (`tutorial/director.cpp`, they keep the default `k_male`); a server-side bot identity (bots keep having no roster entry and get `botGender`).

## Current state

- `unbound/state/agent_identity.hpp`: `struct AgentIdentity { std::uint64_t agent_id = 0; std::string name; Color body_color{0, 0, 0, 255}; Color effect_color{0, 0, 0, 255}; std::uint64_t uid = 0; };`, target `//unbound/state:agent_identity`, deps `//unbound/common:color`. Its doc: "An agent without an identity in the roster is a bot".
- Initialisers: `session/session_agent.cpp:53` builds it positionally with five values; `tutorial/director.cpp:861-870` and the net tests (`net/messages_test.cc`, `net/net_session_test.cc`) use designated initialisers ending at `.uid`. A new member placed last keeps every one of them valid.
- `net/messages.cpp:453` `putPlayerInfo` writes body r, g, b, effect r, g, b, u8 name length, the name truncated to `k_max_player_name_bytes`, u64 uid little-endian; `:470` `getPlayerInfo` reads it back and throws `std::runtime_error("net message: truncated player info")` past the end. Both `encodePlayerInfo`/`decodePlayerInfo` (`k_player_info`) and `encodeRoster`/`decodeRoster` (`k_roster`: u8 count, per entry u64 agent id then the player-info body) go through these two helpers, so one edit there covers both messages.
- `net/row_batches.cpp:196` `encodeRosterBatches` writes per row: varint agent id, six colour bytes, u8 name length, the name; `:220` `decodeRosterBatch` reads it back. `net/row_batches.hpp:177` `k_roster_row_max_bytes = k_max_varint_bytes + 7 + k_max_player_name_bytes`.
- Readers of the decoded identities: `GameHost` (joiner's `k_player_info`, `game_host.cpp:1765`), `session/session_feed.cpp:262` (`k_roster` in a recording or the record feed), `session/replay_thread.cpp:61`, and the client's roster-batch assembly. They copy whole `AgentIdentity` values, so the new field flows through without edits.
- `GameHost::roster()` (`server/game_host.hpp:1133`): the host ego first, then joiners with id and identity, then `setBotIdentity` bots; the roster is re-sent when its whole `k_roster` encoding differs from the last one sent (`:1125`), so a gender change re-sends it with no host edit.
- `sync/serialization.hpp:44` `k_snapshot_format_version = 86`; the replay header stores it and a replay with another value fails to load (STATUS "Current versions"). `physics/kernel_identity_test.cc:69` `k_kernel_identity_hash = 0x07367da82f17d70a`, `:587` `k_ski_lock_identity_hash = 0xee43f59fd28bb8c6`; the version byte is in the hashed header, so a bump changes both. On a mismatch the test prints `computed kernel identity hash: 0x...`.
- Agent ids are minted sequentially from 1 (`server/game_server.hpp:1112` `m_next_agent_id = 1`); the host ego is `k_ego_agent_id = 0` (`unbound/state/world.hpp:25`).
- `scripts/dependency_rules.txt`: `* -> common` is allowed, so the new `//unbound/common:gender` adds no rule.

## Design

- New leaf `//unbound/common:gender` (`unbound/common/gender.hpp`, header only, deps none beyond the standard library): the enum, its names and the bot rule. Common is the right home: config, shell, render and audio will read it, and all of them may depend on common.
- `AgentIdentity` gains `Gender gender = Gender::k_male;` as its **last** member (after `uid`), so every existing positional and designated initialiser compiles unchanged and means "male". `//unbound/state:agent_identity` gains the dep `//unbound/common:gender`.
- `agentGender(roster, agent_id)` lives in `agent_identity.hpp` beside the struct (inline, not constexpr: the struct holds a `std::string`). It is the one rule every later reader (renderer, voice feed, scene viewer) uses; none of them re-implements the bot fallback.
- Wire: the gender is one byte, `toUnderlying(gender)`, appended **after** the existing fields of each identity record:
  - `k_player_info` body and each `k_roster` entry: after the u64 uid (one edit in `putPlayerInfo`/`getPlayerInfo`);
  - `k_roster_batch` row: after the name bytes; `k_roster_row_max_bytes` becomes `k_max_varint_bytes + 8 + k_max_player_name_bytes`.
  - A decoded gender byte `>= k_gender_count` throws `std::runtime_error`; a record that ends before it throws as any other truncation. No back-compat reader.
- `k_snapshot_format_version` 86 → 87 so recordings with the old roster layout fail at load with the version message instead of misreading; both kernel hashes are re-pinned to the values `kernel_identity_test` prints.
- No thread, sim, map or config change.

### Public API sketch

```cpp
// unbound/common/gender.hpp  (//unbound/common:gender)
namespace unbound {
inline namespace common {

/// \brief Which body and voice an agent is drawn and voiced with. Presentation only: no sim rule,
///   snapshot field, hitbox, hold table or tuning value reads it. The enumerator's value is the
///   byte the identity messages carry (`k_player_info`, `k_roster`, `k_roster_batch`).
enum class Gender : std::uint8_t { k_male = 0, k_female = 1 };

/// \brief How many `Gender` values there are; a wire byte at or above it is invalid.
inline constexpr std::size_t k_gender_count = 2;

/// \brief `gender`'s config token: "male" for `k_male`, "female" for `k_female`. Pure.
/// \pre `gender` is a declared enumerator.
[[nodiscard]] constexpr std::string_view genderName(Gender gender);

/// \brief The `Gender` whose `genderName` equals `name` exactly (case-sensitive, no trimming);
///   `std::nullopt` for every other text, "" , "Male", "FEMALE", "f" and "female " included. Pure.
[[nodiscard]] constexpr std::optional<Gender> genderFromName(std::string_view name);

/// \brief The gender of an agent no identity announces (a bot): `k_female` for an odd
///   `agent_id`, `k_male` for an even one (0 included). Total, pure.
/// \detail Agent ids are minted sequentially, so bots spawned together alternate.
[[nodiscard]] constexpr Gender botGender(std::uint64_t agent_id);

}  // namespace common
}  // namespace unbound
```

```cpp
// unbound/state/agent_identity.hpp  (//unbound/state:agent_identity, + dep //unbound/common:gender)

/// \brief Who an agent is to the players: its display name, body and effect colours, an advisory
///   uid and its gender. Sent on join and on change (k_player_info, k_roster, k_roster_batch),
///   never per snapshot.
/// \detail (existing text, plus:) `gender` (last member, default `k_male`) chooses the body and
///   voice the agent is drawn and voiced with; it travels as one byte `toUnderlying(gender)`, and
///   a decoder rejects a byte `>= k_gender_count`. An agent without an identity in the roster is a
///   bot: its gender is `botGender(agent_id)` (see `agentGender`).
struct AgentIdentity {
    std::uint64_t agent_id = 0;
    std::string name;
    Color body_color{0, 0, 0, 255};
    Color effect_color{0, 0, 0, 255};
    std::uint64_t uid = 0;
    Gender gender = Gender::k_male;
};

/// \brief The gender agent `agent_id` is drawn and voiced with: the `gender` of the first entry
///   of `roster` whose `agent_id` equals it; `botGender(agent_id)` when no entry has it (an empty
///   roster included). An entry wins over the parity rule in both directions. Pure.
[[nodiscard]] inline Gender agentGender(std::span<AgentIdentity const> roster,
                                        std::uint64_t agent_id);
```

```cpp
// src/unbound/net/messages.hpp  (doc changes only; signatures unchanged)

/// \brief A k_player_info datagram: `identity` without its `agent_id` (the server knows the
///   sender) -- r, g, b of `body_color`, r, g, b of `effect_color`, u8 name length, the name
///   truncated to `k_max_player_name_bytes`, u64 `uid` little-endian, u8 `gender`
///   (`toUnderlying`). Alpha is not sent.
std::vector<std::byte> encodePlayerInfo(AgentIdentity const& identity);
/// \brief A k_roster datagram: u8 count (at most 255; later entries are dropped), then per
///   entry u64 `agent_id` little-endian followed by the k_player_info body of that identity
///   (its gender byte last). Recordings and the record feed keep it; peers get k_roster_batch.
std::vector<std::byte> encodeRoster(std::vector<AgentIdentity> const& entries);
/// \brief The identity a k_player_info datagram carries: `agent_id` 0, both colours with alpha
///   255, the gender as sent. Throws std::runtime_error on a wrong type byte, a truncated body
///   (one that ends before the gender byte included), a name longer than
///   `k_max_player_name_bytes`, or a gender byte `>= k_gender_count`.
AgentIdentity decodePlayerInfo(std::vector<std::byte> const& datagram);
/// \brief The identities a k_roster datagram carries, in order, each with its `agent_id`, both
///   colours with alpha 255 and its gender. Throws std::runtime_error like `decodePlayerInfo`,
///   for any entry.
std::vector<AgentIdentity> decodeRoster(std::vector<std::byte> const& datagram);
```

```cpp
// src/unbound/net/row_batches.hpp  (doc and one constant)

/// \brief The most bytes one roster row takes: a 10-byte agent id varint, six colour bytes,
///   the name length, k_max_player_name_bytes and the gender byte.
inline constexpr std::size_t k_roster_row_max_bytes =
    k_max_varint_bytes + 8 + k_max_player_name_bytes;

/// \brief ... A row: `varint agent_id`, body r, g, b, effect r, g, b (u8 each), `u8 name length`,
///   the name truncated to k_max_player_name_bytes, `u8 gender` (`toUnderlying`). uid and alpha
///   are not carried. Pure.
/// \pre max_datagram_bytes >= k_row_batch_header_max_bytes + k_roster_row_max_bytes.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRosterBatches(...);  // unchanged signature

/// \brief The batch encodeRosterBatches wrote: agent ids, colours, names (truncated) and genders
///   as encoded, alpha 255, uid 0.
/// \throws std::runtime_error as readRowBatchHeader, and on truncation inside a row (a row that
///   ends before its gender byte included), a malformed varint, a name length above
///   k_max_player_name_bytes, or a gender byte `>= k_gender_count`. Bytes after the last row are
///   ignored.
[[nodiscard]] RowBatch<AgentIdentity> decodeRosterBatch(std::vector<std::byte> const& datagram);
```

```cpp
// src/unbound/sync/serialization.hpp
inline constexpr std::uint8_t k_snapshot_format_version = 87;
```

### Blast radius

| Changed header | Target | Dependents |
|---|---|---|
| `unbound/common/gender.hpp` (new) | `//unbound/common:gender` | 0 today |
| `unbound/state/agent_identity.hpp` | `//unbound/state:agent_identity` | 453 |
| `src/unbound/net/messages.hpp` (doc only) | `//src/unbound/net:messages` | 247 |
| `src/unbound/net/row_batches.hpp` | `//src/unbound/net:row_batches` | 91 |
| `src/unbound/sync/serialization.hpp` | `//src/unbound/sync:serialization` | 284 |

`agent_identity.hpp` is included by most of the tree's session, server and UI code: its edit is sequencing step 2 alone (a member and an inline function, no other change), so a step-2 build is the one wide rebuild.
Size: 9 files (2 new BUILD entries included), packages common, state, net, sync and the physics test pin; each edit is under 20 lines. About 40 coder turns. The package count is over the usual three because one field crosses the layers it travels through; no package gets more than one small concern.

### Derived data

- Snapshot format version 86 → 87: every recording made before fails to load with the version message (intended; no back-compat reader). No replay is checked in (`git ls-files` holds none).
- Kernel hashes `k_kernel_identity_hash` and `k_ski_lock_identity_hash`: re-pinned in `physics/kernel_identity_test.cc` to the printed values.
- STATUS "Current versions" (snapshot 87, both hashes): the orchestrator updates it at merge.
- Hold tables, maps, layouts, `k_game_version`: unchanged.

## Acceptance criteria

- `unbound/common/gender.hpp` declares `Gender` (`k_male = 0`, `k_female = 1`), `k_gender_count = 2`, `genderName`, `genderFromName` and `botGender` as sketched; target `//unbound/common:gender`.
- `AgentIdentity`'s last member is `Gender gender = Gender::k_male`; no existing initialiser in the tree is edited for it.
- `agentGender` is declared in `agent_identity.hpp` and its fallback calls `botGender`; `botGender` is the only parity rule tied to `Gender` in the diff.
- `encodePlayerInfo`, `encodeRoster` and `encodeRosterBatches` write the gender byte where their Doxygen says; the three decoders return it and throw on a byte `>= k_gender_count` and on a record ending before it.
- `k_roster_row_max_bytes == k_max_varint_bytes + 8 + k_max_player_name_bytes`.
- `k_snapshot_format_version == 87`; `kernel_identity_test` passes with both hashes re-pinned.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `genderName`: each enumerator maps to its token ("male", "female"). Out-of-range values are a precondition violation (undefined; not tested).
- `genderFromName`: both tokens round-trip with `genderName`; `nullopt` for "", "Male", "FEMALE", "f", " female", "female ", "other".
- `botGender`: 0 → male, 1 → female, 2 → male, `UINT64_MAX` (odd) → female, `UINT64_MAX - 1` → male.
- `agentGender`:
  - empty roster: equals `botGender(id)` for an odd and an even id;
  - an entry female at an even id → female; an entry male at an odd id → male (the entry wins both ways);
  - an id absent from a non-empty roster → `botGender(id)`;
  - two entries with the same id and different genders → the first one's.
- `encodePlayerInfo`/`decodePlayerInfo`: both genders round-trip with name, colours and uid unchanged and `agent_id` 0; the datagram's last byte is `toUnderlying(gender)`; the default-constructed identity decodes as `k_male`; the datagram with its last byte removed throws; the last byte set to 2 or 255 throws; a max-length name (k_max_player_name_bytes) with female round-trips.
- `encodeRoster`/`decodeRoster`: three entries with genders female, male, female keep order, ids and genders; a gender byte of 2 in the second entry throws; a datagram cut before the last entry's gender byte throws.
- `encodeRosterBatches`/`decodeRosterBatch`: rows with both genders round-trip (ids, colours, names, genders); a row whose gender byte is 2 or 255 throws; a batch cut before the last row's gender byte throws; with `max_datagram_bytes = k_row_batch_header_max_bytes + k_roster_row_max_bytes` (the precondition's boundary) rows with a k_max_player_name_bytes name and either gender still encode one per datagram and decode equal.
- Smoke: a `GameHost` with `setLocalIdentity` (gender female) and one joiner that announces `k_player_info` with gender male over a `LoopbackLink`; after the next broadcast the joiner's assembled roster (`k_roster_batch` rows) gives `agentGender` female for `k_ego_agent_id`, male for the joiner's id, and `botGender`'s value for an id in neither entry (one odd, one even).
- Do not test: the value of `k_snapshot_format_version`, the kernel hash values, `k_roster_row_max_bytes`' number (only its use as the boundary above).

## Playtest steps

None: nothing is drawn or voiced differently. The runway's FB-2 and FB-3 carry the first steps.

## Sequencing

1. Add `unbound/common/gender.hpp` and the `//unbound/common:gender` `cc_library` (header only). `bazel build //unbound/common:gender`.
2. `agent_identity.hpp`: the `gender` member last, `agentGender`, the doc text; add `//unbound/common:gender` to `//unbound/state:agent_identity`'s deps. `bazel build //...` (the one wide rebuild). No other file in this step.
3. `net/messages.cpp` `putPlayerInfo`/`getPlayerInfo` (gender byte after the uid, range check), `net/row_batches.cpp` (gender byte after the name, range check), `row_batches.hpp` (`k_roster_row_max_bytes`, docs), `messages.hpp` docs; add `//unbound/common:gender` (and `//unbound/common:enum` if `toUnderlying` is not yet reachable) to the net targets that use it. Follow existing tests in `net/messages_test.cc`, `net/row_batches_test.cc` and `net/net_session_test.cc` only where they pin a byte count or layout this step changes. `bazel test //src/unbound/net/...`.
4. `sync/serialization.hpp` version 87; run `bazel test //src/unbound/physics:kernel_identity_test --test_output=errors`, copy both printed hashes into `kernel_identity_test.cc`; then `tools/run_tests.sh` and the four gate scripts.

May run in parallel with plans that touch none of these files; not with `PLAN-gender-setting` (it builds on step 2) or any plan that bumps the snapshot version.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here (no geometry); derived data is listed.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede (none).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle (`* -> common`).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit (package count explained).
- [x] Simulation invariants in GUIDELINES.md hold (no sim reader of the gender).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
