# PLAN-game-version-yycwa: one game version YYCWA for replays, HUD and the kernel table

Status: ready
Pair: low
Backlog source: `docs/backlog/ZZZ-housekeeping.md`, RUNWAY "next":
> * replay hash and kernel versioning shall be revamped to the format: YYCWA, where
>   - YY last to digits of the year
>   - CW calendar week
>   - A letter counting up A-Z
>   - hashes shall only be updated at the end of a plan series/feature branch, not for every in-between merge

Concept sources: none (tooling; no `guidance/` row).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A player, a playtester and the developer see one build name, e.g. `2650A`. It appears on the HUD stamp and in every "this replay does not play here" message. In code, a table maps each released name to the kernel identity hashes and the snapshot version it shipped with.
Today the only visible identifiers are a commit hash and two internal counters (`replay format 9`, `snapshot 85`). They mean nothing outside the repo, and the playtest build was named by hand in a build note (`SNEAK PEEK 2649A`).

## Scope

- In:
  - New leaf `//unbound/common:game_version`: `GameVersion` (YY, CW, letter), validity, `"YYCWA"` text form, the released-version table `k_game_versions` (version → kernel hash, ski-lock hash, snapshot version) with a compile-time validity check, and `k_game_version` (the newest row).
  - The replay header carries the game version in place of `k_replay_format_version`, which is deleted. Decoding a file of another version throws with a message that names both versions.
  - HUD stamp line 1 becomes `<version>_<commit>_<os>` (client and scene viewer).
  - Initial table: `2649A` (last week's playtest build) and `2650A` (main at this plan's merge).
- Out (non-goals; do not add):
  - The wire. The `u8 k_snapshot_format_version` stays the internal per-layout counter on every packet, in the replay header (beside the version) and in the kernel hash. It is at 85, so 170 bumps are left before `u8` runs out (follow-up).
  - A version handshake on connect, a version in the dedicated server's log, the config page or the info page, or a version in replay file names.
  - Any change to `kernel_identity_test`'s hashes or their edit rule. A sim merge in mid-series still re-pins them, as today.
  - Reading old replays (no backward-compat reader; GUIDELINES "On-disk formats are unversioned in dev").

## Current state

- `src/unbound/replay/replay_format.hpp:58` `inline constexpr std::uint8_t k_replay_format_version = 9;`. The layout comment (lines 15–18) reads `u32 k_replay_magic | u8 k_replay_format_version | u8 k_snapshot_format_version | u8 role | u8 fidelity | i64 started_unix_s | u8 stem_length | stem bytes`.
- `src/unbound/replay/replay_codec.cpp`:
  - `k_fixed_header_bytes = 4 + 1 + 1 + 1 + 1 + 8 + 1` (17).
  - `encodeHeader` writes the format byte at offset 4 and the snapshot byte at 5.
  - `walkReplay` checks size, magic, then `bytes[4] != k_replay_format_version` → `"replay: replay format version <n>, this build reads <m>"`, then `bytes[5]` against `k_snapshot_format_version` → `"replay: snapshot format version <n>, this build reads <m>"`. After that it reads role at 6, fidelity at 7, `started_unix_s` at 8..15 and the stem length at 16.
  - `decodeReplay` and `scanReplay` both go through `walkReplay`.
- `src/unbound/replay/replay_codec.hpp:18-20,37-47` documents that header and the throw list.
- `k_replay_format_version` users: `replay_format.hpp`, `replay_codec.{hpp,cpp}`, `replay/codec_test.cc` (offset constants at lines 23–29, `AnotherFormatVersionThrows` at 146–154, the corruption list at 366). No Python/JS reads the replay header (`grep UBRP|0x50524255`), and no replay fixture is committed.
- The replays tab shows a failed scan's `what()` text verbatim (`serve/config_server.cpp:885-903` `cachedScan`). The client's `--replay` path goes through `decodeReplay` (`app/main.cpp:641`).
- HUD stamp:
  - `app/build_stamp_text.hpp` `buildStampLine(commit, os)` → `commit + "_" + os`. It is called from `app/main.cpp:2225` and `tools/scene_viewer/scene_viewer.cpp:914-915`. The test is `app/build_stamp_text_test.cc` (`BuildStampLineTest`, 2 cases).
  - Drawing: `render/hud.cpp` `drawBuildStamp`; origin from `render/build_stamp_layout.hpp`.
  - `docs/status/presentation.md` "Build stamp" says that at 1280x720 a long map line already runs into the event log (accepted).
- Kernel identity: `src/unbound/physics/kernel_identity_test.cc:67` `k_kernel_identity_hash = 0xe873cc075fe586f1ULL` and `:585` `k_ski_lock_identity_hash = 0xfb37eaff72c91d7aULL`. `sync/serialization.hpp:44` `k_snapshot_format_version = 85` (at `45797fe`).
- The 2649A playtest build: worktree `.claude/worktrees/playtest-2649A`, HEAD `ca9b2bb`, holds `k_kernel_identity_hash = 0xee984015f120775c`, `k_ski_lock_identity_hash = 0xeab0b9a4ca1916aa` and `k_snapshot_format_version = 84`. These are the advent branch's working-kernel values in `PLAN-RUNWAY-advent-videos.md` "Branch state".
- `//unbound/common` is header-only and depends on nothing in `src/`. `scripts/dependency_rules.txt:14` `* -> common` allows every edge this plan adds.
- STATUS.md "Current versions" lists the snapshot version, both hashes and `k_replay_format_version = 9`.
- No issue file covers versioning (`grep -li version docs/issues/*` gives none about it).

## Design

### Version rule (decided with the developer)

- Format `YYCWA`:
  - `YY` is the last two digits of the ISO 8601 week-numbering year of the release day.
  - `CW` is the ISO 8601 week, 01–53.
  - The letter is `A` for the week's first release, then `B`, … up to `Z`.
  - Both parts come from `date +%g%V` (today, 2026-12-09, gives `2650`).
- A version is cut only at the end of a plan series or feature branch, never at an in-between merge. The orchestrator cuts it by appending a row to `k_game_versions`, and only if at least one of these differs from the newest row:
  - `kernel_identity_test`'s two hashes;
  - `k_snapshot_format_version`;
  - the replay header or record layout, i.e. `replay_codec.cpp` / `replay_format.hpp` changed since that row's commit.
  
  A series that changed none of these keeps the version.
- In mid-series, `main` keeps showing the newest row's name even when a sim merge has already re-pinned the hashes. A replay recorded then carries that name; the snapshot byte check still catches a layout change, and the commit on the HUD tells two such builds apart. This is accepted for dev.
- This plan's own merge is the end of its series, so it adds `2650A` with main's values.

### Files

| File | Change |
|---|---|
| `unbound/common/game_version.hpp` | new, header-only (API below) |
| `unbound/common/BUILD.bazel` | `cc_library(name = "game_version", hdrs = ["game_version.hpp"])`, no deps |
| `src/unbound/replay/replay_format.hpp` | delete `k_replay_format_version` and its `\brief`; layout comment becomes `u32 k_replay_magic \| u8 version year \| u8 version week \| u8 version letter \| u8 k_snapshot_format_version \| u8 role \| …` |
| `src/unbound/replay/replay_codec.hpp` | `encodeHeader` and `decodeReplay` Doxygen as below |
| `src/unbound/replay/replay_codec.cpp` | header layout and checks as below; `k_fixed_header_bytes = 4 + 3 + 1 + 1 + 1 + 8 + 1` (19) |
| `src/unbound/replay/BUILD.bazel` | `:codec` gains `//unbound/common:game_version` |
| `src/unbound/replay/codec_test.cc` | retarget offsets and the format-version tests (existing tests, API change) |
| `src/unbound/app/build_stamp_text.hpp` | `buildStampLine(version, commit, os)` |
| `src/unbound/app/build_stamp_text_test.cc` | retarget the two `BuildStampLineTest` cases to the three-argument form |
| `src/unbound/app/main.cpp`, `src/unbound/app/BUILD.bazel` (`:main`) | pass `formatGameVersion(k_game_version)`; dep `//unbound/common:game_version` |
| `tools/scene_viewer/scene_viewer.cpp`, `tools/scene_viewer/BUILD.bazel` (`:scene_viewer`) | same |
| `src/unbound/physics/kernel_identity_test.cc` | file comment gains one sentence (below); no constant changes |

`build_stamp_text` takes `std::string_view` and gains no dep. No new dependency rule is needed.

### Replay header

`u32 k_replay_magic | u8 version.year | u8 version.week | u8 version.letter (ASCII) | u8 k_snapshot_format_version | u8 role | u8 fidelity | i64 started_unix_s | u8 stem length | stem bytes`. That makes role offset 7, fidelity 8, started 9, stem length 18 (the 19th byte), stem from 19.
Check order in `walkReplay`: size → magic → version → snapshot → role → fidelity → rest (unchanged).
Version check:
- If `GameVersion{bytes[4], bytes[5], char(bytes[6])}` is not `isValidGameVersion`, it throws `"replay: recorded by a build without a game version, this build is <V>"`.
- Else, if it differs from `k_game_version`, it throws `"replay: recorded with <W>, this build is <V>"`.

`<V>` and `<W>` are `formatGameVersion` of this build's and the file's version. Every pre-plan file (byte 4 = 9, byte 5 = 84 or 85, so week 84/85) takes the first message.
`Header` gains no field: a decoded file always has `k_game_version`.

### `kernel_identity_test.cc` comment

Append to the paragraph that starts "Both constants follow one edit rule." the sentence: "A released game version records both values in `k_game_versions` (`unbound/common/game_version.hpp`); edits between releases leave that table alone."

### Public API sketch

```cpp
// unbound/common/game_version.hpp
namespace unbound {

/// \brief A release name `YYCWA`: the ISO 8601 week-numbering year's last two digits, the ISO
///   week and a letter counting the week's releases from 'A'.
/// \detail Ordering is lexicographic over (year, week, letter), which is release order within a
///   century.
struct GameVersion {
    std::uint8_t year = 0;  ///< 0..99
    std::uint8_t week = 1;  ///< 1..53
    char letter = 'A';      ///< 'A'..'Z'
    friend constexpr auto operator<=>(GameVersion const&, GameVersion const&) = default;
};

/// \brief Whether `v` names a release: `year <= 99`, `1 <= week <= 53`, `'A' <= letter <= 'Z'`.
/// \detail No calendar check: week 53 is valid for every year. Lowercase letters are invalid. Pure.
[[nodiscard]] constexpr bool isValidGameVersion(GameVersion v);

/// \brief The five-character text form: year and week as two zero-padded decimal digits each,
///   then the letter. Examples: {26, 50, 'A'} -> "2650A"; {27, 1, 'C'} -> "2701C";
///   {0, 53, 'Z'} -> "0053Z".
/// \pre `isValidGameVersion(v)`; otherwise undefined.
[[nodiscard]] inline std::string formatGameVersion(GameVersion v);

/// \brief One released version and the kernel it shipped: kernel_identity_test's two hashes and
///   the snapshot format version at the commit that cut it.
struct GameVersionRecord {
    GameVersion version;
    std::uint64_t kernel_identity_hash = 0;
    std::uint64_t ski_lock_identity_hash = 0;
    std::uint8_t snapshot_format_version = 0;
};

/// \brief Whether `table` is a well-formed release history.
/// \detail True when `table` is non-empty and, for every row i:
///   - `isValidGameVersion(table[i].version)`;
///   - for i > 0, `table[i-1].version < table[i].version`;
///   - `table[i].version.letter == 'A'` when i == 0 or row i-1 has another (year, week), and
///     otherwise row i-1's letter + 1.
///   The hashes and snapshot versions are not checked. Pure.
[[nodiscard]] constexpr bool isGameVersionTableValid(std::span<GameVersionRecord const> table);

/// \brief Every released version, oldest first. A row is appended only at the end of a plan
///   series whose kernel hashes, snapshot version or replay layout differ from the last row.
///   Rows are never edited or removed.
inline constexpr std::array k_game_versions = {
    GameVersionRecord{{26, 49, 'A'}, 0xee984015f120775cULL, 0xeab0b9a4ca1916aaULL, 84},
    GameVersionRecord{{26, 50, 'A'}, 0xe873cc075fe586f1ULL, 0xfb37eaff72c91d7aULL, 85},
};
static_assert(isGameVersionTableValid(k_game_versions));

/// \brief This build's version: the newest row of `k_game_versions`.
inline constexpr GameVersion k_game_version = k_game_versions.back().version;

}  // namespace unbound
```

The `2650A` row holds the values `kernel_identity_test.cc` and `serialization.hpp` pin at the coder's base. If they differ from the three values above when the coder starts, the coder uses the base's values.

```cpp
// src/unbound/replay/replay_codec.hpp (changed Doxygen)
/// \brief The header bytes: `u32 k_replay_magic | u8 k_game_version.year |
///   u8 k_game_version.week | u8 k_game_version.letter (ASCII) | u8 k_snapshot_format_version |
///   u8 role | u8 fidelity | i64 started_unix_s | u8 stem length | stem bytes`, little-endian.
/// \pre `header.map_stem.size() <= 255`.
[[nodiscard]] std::vector<std::byte> encodeHeader(Header const& header);

/// \brief Decodes `encodeHeader` followed by any number of `encodeRecord`s.
/// \detail Throws std::runtime_error on, checked in this order: fewer bytes than the fixed header
///   part (19 bytes: everything up to and including the stem length byte); a wrong magic; version
///   bytes (offsets 4, 5, 6) that are not a valid GameVersion, with what() ==
///   "replay: recorded by a build without a game version, this build is " +
///   formatGameVersion(k_game_version); a valid version other than k_game_version, with what() ==
///   "replay: recorded with " + formatGameVersion(file's) + ", this build is " +
///   formatGameVersion(k_game_version); a snapshot version (offset 7) other than
///   k_snapshot_format_version; then, as before, a role byte >= k_role_count, a fidelity byte >=
///   k_fidelity_count, a stem cut short, a record kind byte >= k_record_kind_count, or a record
///   time smaller than the previous record's. (Truncation rule unchanged.)
[[nodiscard]] DecodedReplay decodeReplay(std::span<std::byte const> bytes);
// scanReplay: unchanged text ("the same errors ... as decodeReplay").
```

```cpp
// src/unbound/app/build_stamp_text.hpp
/// \brief The HUD stamp's first line, `<version>_<commit>_<os>`.
/// \detail `version + "_" + commit + "_" + os`, all copied unchanged (empty ones included:
///   ("", "", "") -> "__"). Examples: ("2650A", "4e086536", "lnx") -> "2650A_4e086536_lnx";
///   ("2650A", "unknown", "win") -> "2650A_unknown_win". Pure.
[[nodiscard]] inline std::string buildStampLine(std::string_view version, std::string_view commit,
                                                std::string_view os);
```

Callers: `buildStampLine(formatGameVersion(k_game_version), buildCommit(), buildOsTag())`.

### Blast radius

| Header | Target | rdeps (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|---|
| `unbound/common/game_version.hpp` | `//unbound/common:game_version` | new (0 before) |
| `src/unbound/replay/replay_format.hpp` | `//src/unbound/replay:format` | 204 (one constant and a comment removed; one step) |
| `src/unbound/replay/replay_codec.hpp` | `//src/unbound/replay:codec` | 99 |
| `src/unbound/app/build_stamp_text.hpp` | `//src/unbound/app:build_stamp_text` | 10 |

14 files (5 of them BUILD/test retargets), modules `common`, `replay`, `app`, `tools/scene_viewer` (plus one comment in `physics`), about 40 coder turns. It is above the dozen-file mark only by BUILD lines, and every edit is mechanical, so it stays one plan.

### Derived data

- Kernel hashes and snapshot version: unchanged (no sim, no wire).
- Replays: every existing file stops decoding (new header). The 12-01/12-02 playtest files are snapshot 84 and already fail on `main`. The advent branch (`feature/advent-videos`) takes no merges from `main` and is unaffected.
- STATUS.md "Current versions": the orchestrator replaces the `k_replay_format_version` line with the game version line (`k_game_version`, `unbound/common/game_version.hpp`) at merge.
- `docs/status/presentation.md` "Build stamp": line 1 becomes `<version>_<8 hex commit>_<lnx|win>` (orchestrator).
- `docs/ORCHESTRATION.md`: the orchestrator records the series-end cut rule from "Version rule" above at merge (it owns that file).
- If ISO week 51 has begun (Monday 2026-12-14) by the time this plan merges, the orchestrator renames the second row `{26, 51, 'A'}` in the merge. If `main`'s pinned hashes or snapshot version moved before the merge, it updates that row to them; the plan's merge is the cut.

## Acceptance criteria

- `unbound/common/game_version.hpp` exists with the declarations above. `//unbound/common:game_version` has no deps.
- `k_game_versions.back()`'s two hashes equal `kernel_identity_test.cc`'s `k_kernel_identity_hash` and `k_ski_lock_identity_hash`, and its snapshot version equals `k_snapshot_format_version`, at the branch head. Its first row is `{26, 49, 'A'}, 0xee984015f120775c, 0xeab0b9a4ca1916aa, 84`.
- `static_assert(isGameVersionTableValid(k_game_versions))` is in the header.
- `grep -rn k_replay_format_version src tools` prints nothing.
- `encodeHeader` writes `k_game_version`'s year, week and letter at offsets 4, 5 and 6, and the snapshot byte at 7. `codec_test` passes with retargeted offsets.
- Both throw texts in `decodeReplay`'s Doxygen are produced verbatim (`codec_test` or the tester's test).
- `buildStampLine` takes three arguments; `main.cpp` and `scene_viewer.cpp` pass `formatGameVersion(k_game_version)` first.
- `kernel_identity_test.cc`'s constants are byte-identical to the base; only the comment sentence is added.
- `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` are green.

## Test contract

- `isValidGameVersion`:
  - Year: 0 and 99 are valid, 100 is invalid.
  - Week: 0 is invalid, 1 and 53 are valid, 54 is invalid.
  - Letter: `'@'` (one below `'A'`) is invalid, `'A'` and `'Z'` are valid, `'['` (one above `'Z'`) is invalid, `'a'` is invalid.
  - A default-constructed `GameVersion` is valid.
- `formatGameVersion`: the three Doxygen examples. Every valid input gives a string of length 5 whose first four characters are digits. Invalid input is undefined: do not test it.
- `operator<=>`: year dominates week, which dominates letter (for example {26, 53, 'Z'} < {27, 1, 'A'} and {26, 50, 'B'} < {26, 51, 'A'}).
- `isGameVersionTableValid` on synthetic tables:
  - Rejected: an empty table; a first row with letter 'B'; equal or descending neighbours; a skipped letter in one week ('A' then 'C'); a new week starting at 'B'; a row with an invalid version.
  - Accepted: one row 'A'; 'A','B','C' in one week; 'A' then a later week's 'A'.
  - Different hash values never change the result.
- Table relations (not values): `isGameVersionTableValid(k_game_versions)` holds and `k_game_version == k_game_versions.back().version`. Do not pin the current version, the row count or any hash in a test, because they change at every release.
- `encodeHeader` / `decodeReplay` / `scanReplay`:
  - Round trip as today.
  - Offsets 4–6 hold `k_game_version`'s fields and 7 holds the snapshot version.
  - Every cut shorter than 19 bytes throws.
  - Bytes 4–6 rewritten to any valid version other than `k_game_version` (one earlier, one later) throw with the "recorded with" text naming both versions.
  - Bytes 4–6 rewritten to an invalid version (week 0, letter 'a', and the pre-plan layout 9/85) throw with the "without a game version" text.
  - A changed snapshot byte at 7 still throws.
  - `scanReplay` throws on exactly the same files.
- `buildStampLine`: the two Doxygen examples and the all-empty case `"__"`.
- Smoke: in `//src/unbound/server:replay_recording_smoke_test` (it already records through a server `RecordingSession` and calls `decodeReplay`), check that the recorded file's bytes 4–6 equal `k_game_version`. Then rewrite bytes 4–6 to the previous row of `k_game_versions` (`k_game_versions.end()[-2]`; the table has at least two rows) and check that both `decodeReplay` and `scanReplay` throw with the text naming both `formatGameVersion` values. Extend that test; do not add a new `manual` one.

## Playtest steps

- P-HUD-62 Version on the build stamp (`./play --host`, 3D, any map; default HUD; 1280x720 and 1920x1080).
  - Correct: the stamp's first line reads `2650A_<8 hex>_lnx` (or the then-current version), white with a black outline, right of the score.
  - Wrong: the old `<commit>_lnx`, a missing version, or a line clipped at the viewport.
  - At 1280x720 its overlap with the event log is no worse than line 2's today (accepted there).
- P-REP-59 Replay version message (`./play --configure`, replays tab).
  - A replay from before this change (e.g. a 12-02 playtest file) lists "replay: recorded by a build without a game version, this build is 2650A".
  - A replay recorded now with this build lists normally and plays.

## Sequencing

1. Add `unbound/common/game_version.hpp` and its BUILD target (leaf, nothing uses it yet). Build green.
2. Replay: `replay_format.hpp` (delete the constant, layout comment), `replay_codec.{hpp,cpp}`, the `:codec` dep, retarget `codec_test.cc` (offsets 4/5/6 version, 7 snapshot, 8 role, 9 fidelity, fixed header 19; replace `AnotherFormatVersionThrows` and the corruption-list entry by version-byte cases). One commit; rebuilds about 204 targets once.
3. HUD stamp: `build_stamp_text.hpp`, its test, `main.cpp` and `scene_viewer.cpp` with their BUILD deps. One commit.
4. The `kernel_identity_test.cc` comment sentence. One commit.

Each step builds and tests green on its own. The plan shares no files with other open plans except `app/main.cpp` (one call site). The other plans that touch replays and HUD (`PLAN-ubd-suffix-replays-tracks.md`) do not edit `replay_codec.cpp` or `build_stamp_text.hpp`, so it can run alongside them.

## Out of scope / follow-ups

- Snapshot version counter headroom: `u8` at 85, wraps after 170 more bumps. If ever needed, widen it in its own plan (it touches `sync/serialization.hpp`, which most of the tree includes, and re-pins both hashes).
- Carry the game version in the connect handshake, so a mismatched client gets "server is 2650A, you are 2649A" instead of a decode error (the wire has no protocol version today).
- Show the version in the config page, the info page and the dedicated server's start-up log.
- A script that does the series-end cut (compares the pinned hashes and snapshot version with the last row and prints the next `YYCWA` from `date +%g%V`).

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
