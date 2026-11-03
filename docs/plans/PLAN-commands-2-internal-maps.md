# PLAN-commands-2-internal-maps: internal-testing-only maps and `/dev_test_map`

Status: ready (starts after `PLAN-commands-1-force` merges: it edits the same `chat_commands` files and builds on `/force map`)
Pair: normal (one pure leaf plus a filesystem read in `world`, a context field in `server`, three call sites in `app/session.cpp`, and a data file shipped through two BUILD packages; no sim, wire or threading change)
Backlog source: docs/backlog/commands-and-voting.md, verbatim:

> * host tab should give dropdown for maps
>    * maps should get tagged as internal_testing_only -> these are not reachable via the dropdown or the /map command, only via server config or the secret /dev_test_map command that is not documented

This plan delivers the tag, the command filter and `/dev_test_map`. The dropdown is plan 3 of the series and reads the catalogue built here.

Concept sources: none (no `guidance/` row covers map catalogues or commands). No deviation file applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of the commands series (the list is in `PLAN-commands-1-force.md`). Plan 3 (host dropdown) and plan 9 (votes) read the catalogue built here.

Decisions taken with the developer:
- The tag lives in a manifest, `maps/internal_maps.txt`, one stem per line, shipped as data beside the `.fpsmap` files. Maps are discovered by file name only, and loading up to 32 MB per map to read a tag at startup is not acceptable. A field in the map JSON would need a format change.
- Internal maps: `cave_stress`, `testbed`, `tutorial`, `rolling_hills_1600x1600`.

Decisions taken by the planner (the developer may veto at review):
- "Not reachable via the /map command" covers `/map` (the listing) and `/force map` (the change): neither lists or matches an internal map. A needle that matches only internal maps answers "no map matches '<needle>'", so it does not reveal them.
- `/dev_test_map` is top level, not under `/force`. It works like the old `/map`: no needle lists every map, internal ones included; a needle changes the map. It is not in `k_chat_command_help`; its Doxygen documents it.
- The server config `map_path` is not checked against the manifest, so an internal map stays a valid startup map. The defaults move to `drop` in `PLAN-default-drop-duel` (a listed map), independent of this plan.
- A missing or unreadable manifest marks nothing internal. A listed stem with no `.fpsmap` is ignored at runtime. A test pins that every listed stem names a baked map, so a typo fails the build.

## Goal

Test-only maps stop showing up in the player-facing map list, while developers can still reach them by name. The vote plan then only offers playable maps, and the host dropdown (plan 3) reads the same catalogue.

## Scope

- In: `maps/internal_maps.txt`; `MapCatalog`, `parseInternalMapList`, `makeMapCatalog`, `discoverMapCatalog` in `world/map_catalog`; `CommandContext::all_map_names`; `/map` and `/force map` over listed maps only; `/dev_test_map`; `GameHost::setMapCatalog(MapCatalog)`; the three `discoverMapNames` call sites in `app/session.cpp`; shipping the manifest in both binaries' runfiles and the portable zip.
- Out: the host dropdown and any `serve` change (plan 3); a manifest check on `map_path`; changing the default map; tags other than internal; map-editor support for the tag.

## Current state

- `src/unbound/world/map_catalog.hpp` (`//src/unbound/world:map_catalog`, std::filesystem only): `discoverMapNames(dir)` returns the sorted, unique stems of the regular `*.fpsmap` files in `dir`, empty when the directory is missing.
- `src/unbound/server/game_host.hpp:257`: `setMapCatalog(std::vector<std::string>)` stores `m_map_names` (`:686`); `game_host.cpp:260` passes it as `CommandContext::map_names` (positional aggregate init).
- `src/unbound/app/session.cpp`: `host.setMapCatalog(discoverMapNames(platform::resolveRuntimePath("maps")))` at `:909` (listen host) and `:2089` (dedicated); local play keeps `map_names` (`:1289`) and builds `CommandContext{map_names, players, …}` at `:1727`. `//src/unbound/app:session` already depends on `//src/unbound/world:map_catalog` (`app/BUILD.bazel:153`).
- After plan 1: `CommandContext::map_names` feeds `/map` (listing) and `/force map` (change); `k_chat_command_help` is the user-facing list.
- Runtime data: `//src/unbound/app:main` (`app/BUILD.bazel` ~`:1260`) and `:server_main` (~`:1390`) carry `data = ["//maps:all_fpsmaps"]`; runfiles place source and generated files of package `maps` in one `maps/` directory, which `platform::resolveRuntimePath("maps")` finds. The portable zip's `dist/BUILD.bazel` `:data_maps` packs `//maps:all_fpsmaps` under `unbound/maps`; `dist/layout_test.py` expects exactly one `unbound/maps/<name>.fpsmap` per `.fpsmap` its data provides.
- Issues: 26-09-15-15 (b) (stale overview after `/map`) is unrelated and stays open.

## Design

Modules: `world` (`map_catalog`), `server` (`chat_commands`, `game_host`), `app` (`session.cpp` call sites, `BUILD.bazel` data), data packages `maps` and `dist`. New edge: `//src/unbound/server:game_host -> //src/unbound/world:map_catalog` (package edge `server -> world` allowed). `chat_commands` keeps taking spans and does not depend on `map_catalog`.

Manifest `maps/internal_maps.txt` (new; the coder writes it):

```
# Maps for internal testing only: not listed by /map, not reachable by /force map or a vote,
# not offered by the host tab. Reachable through the server config (map_path) and /dev_test_map.
# One map stem per line (the .fpsmap file name without extension).
cave_stress
rolling_hills_1600x1600
testbed
tutorial
```

`maps/BUILD.bazel`: `filegroup(name = "internal_maps", srcs = ["internal_maps.txt"], visibility = ["//visibility:public"])`, with a comment that names the file's role. `:all_fpsmaps` stays `.fpsmap`-only.

### Public API sketch

`src/unbound/world/map_catalog.hpp`:

```cpp
/// \brief The file in a maps directory that lists the internal-testing-only map stems.
inline constexpr std::string_view k_internal_maps_file_name = "internal_maps.txt";

/// \brief The maps a session may offer: `all` discovered, `listed` the ones players see.
struct MapCatalog {
    std::vector<std::string> listed;  ///< `all` minus the internal stems, sorted ascending
    std::vector<std::string> all;     ///< every discovered stem, sorted ascending, unique
};

/// \brief The stems an internal-maps manifest names, in first-occurrence order, duplicates
///   dropped. Pure.
/// \detail Lines end at '\n'. On each line, '#' and everything after it is a comment; the rest is
///   trimmed of ASCII whitespace (so a trailing '\r' goes too); an empty remainder is skipped,
///   any other remainder is one stem, kept byte for byte (inner spaces included). Empty text
///   gives no stems.
[[nodiscard]] std::vector<std::string> parseInternalMapList(std::string_view text);

/// \brief The catalogue of `all_names` with `internal` taken out of the listed maps. Pure.
/// \detail `all` is `all_names` sorted ascending with duplicates removed; `listed` is `all`
///   without every name equal (byte for byte) to an entry of `internal`, order kept. An internal
///   entry that names no map has no effect.
[[nodiscard]] MapCatalog makeMapCatalog(std::vector<std::string> all_names,
                                        std::span<std::string const> internal);

/// \brief makeMapCatalog(discoverMapNames(dir), parseInternalMapList(<dir>/<k_internal_maps_file_name>)).
/// \detail Not pure (reads the filesystem). A manifest that is missing, not a regular file or
///   unreadable counts as empty, so `listed == all`. Callers discover once at session startup, as
///   for discoverMapNames.
[[nodiscard]] MapCatalog discoverMapCatalog(std::string const& dir);
```

`discoverMapNames` is unchanged.

`src/unbound/server/chat_commands.hpp`:

```cpp
struct CommandContext {
    std::span<std::string const> map_names;      ///< the listed maps (MapCatalog::listed)
    std::span<std::string const> all_map_names;  ///< every map, internal ones too (MapCatalog::all)
    // … the remaining fields unchanged, in their current order
};
```

`runChatCommand`'s `\detail`: the "map" and "force map" bullets keep reading `map_names` (now said to be the listed maps). One bullet is added:

```cpp
///   - "dev_test_map": a developer command, deliberately absent from k_chat_command_help. No args:
///     "maps: " + every name in `all_map_names`, same split as "map". A needle (first arg, later
///     args ignored) through matchMapNames over `all_map_names`: unique: ChangeMapCommand{name}
///     and "changing map to <name>"; several: "matches: a, b, c" (same split, no command); none:
///     "no map matches '<needle>'".
```

`src/unbound/server/game_host.hpp`:

```cpp
/// \brief The maps commands may list and switch to (world/map_catalog.hpp's discoverMapCatalog),
///   captured once like setRespawnDelay: `/map` and `/force map` see `catalog.listed`,
///   `/dev_test_map` sees `catalog.all`.
void setMapCatalog(MapCatalog catalog);
```

`m_map_names` becomes `MapCatalog m_map_catalog`; `routeChatOrCommand` passes `m_map_catalog.listed` and `m_map_catalog.all`.

`app/session.cpp`: `:909` and `:2089` call `host.setMapCatalog(discoverMapCatalog(platform::resolveRuntimePath("maps")))`; local play keeps a `MapCatalog const map_catalog` instead of `map_names` and passes `.listed` and `.all` into its `CommandContext`.

Data wiring:
- `app/BUILD.bazel`: `:main` and `:server_main` `data` gain `"//maps:internal_maps"`.
- `dist/BUILD.bazel`: `:data_maps` `srcs` gain `"//maps:internal_maps"`; `:layout_test` `data` gains it.
- `dist/layout_test.py`: `expected_maps` also holds `unbound/maps/internal_maps.txt` (from `os.listdir("maps")`, name equal to `internal_maps.txt`); update the module docstring's layout sentence.

### Blast radius

| Header | Target | rdeps (of 1105 targets) |
|---|---|---|
| `world/map_catalog.hpp` | `//src/unbound/world:map_catalog` | 35 |
| `server/chat_commands.hpp` | `//src/unbound/server:chat_commands` | 44 |
| `server/game_host.hpp` | `//src/unbound/server:game_host` | 42 |

None is tree-wide; all three sit in the server/app/tools subtree. Size: 13 files, five of them one-line data or BUILD edits (`maps/internal_maps.txt` new, `maps/BUILD.bazel`, `world/map_catalog.hpp/.cpp`, `server/chat_commands.hpp/.cpp`, `server/game_host.hpp/.cpp`, `server/BUILD.bazel`, `app/session.cpp`, `app/BUILD.bazel`, `dist/BUILD.bazel`, `dist/layout_test.py`). Code modules: world, server, app. That is at the size limit; it stays one plan because the app edits are three call sites and the rest is data wiring. About 60–90 coder turns.

### Derived data

None in the sim. The portable zip gains one file; `dist/layout_test.py` is updated with it. PLAYTEST steps that reach an internal map by command go out of date (see Playtest steps).

## Acceptance criteria

1. `discoverMapCatalog` on the runtime `maps/` directory of `//src/unbound/app:main` lists none of `cave_stress`, `rolling_hills_1600x1600`, `testbed`, `tutorial` in `listed`, and has all four in `all`.
2. Every stem in `maps/internal_maps.txt` names a baked map in `//maps:all_fpsmaps` (test target with both as data).
3. `/map` and `/force map <needle>` never list, match or change to a name outside `map_names`; a needle matching only internal maps answers "no map matches '<needle>'".
4. `/dev_test_map` lists `all_map_names`, and `/dev_test_map <internal stem>` yields `ChangeMapCommand` for it.
5. No line of `k_chat_command_help` contains "dev_test_map".
6. `./play --host`, `./play --serve` and local play read the same manifest; `bazel build //dist:data_zip` (Linux) holds `unbound/maps/internal_maps.txt`, and `//dist:layout_test` passes.
7. `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

- `parseInternalMapList`: empty text; a single stem without a trailing newline; comment-only lines; a stem followed by `# comment`; leading and trailing spaces and tabs; CRLF line ends; blank lines; duplicates keep the first position; a stem with an inner space kept whole. Assert the returned vector.
- `makeMapCatalog`: unsorted input with duplicates gives a sorted, unique `all`; `listed` is `all` minus the internal names; an internal name that is not in `all` changes nothing; an empty internal list gives `listed == all`; every name internal gives an empty `listed`. Relation: `listed` is a sub-sequence of `all`.
- `discoverMapCatalog` (temp directory, as `map_catalog_test.cc` does): fpsmaps plus a manifest; no manifest (`listed == all`); a directory named `internal_maps.txt` (counts as missing); a missing maps directory (both empty).
- Repo data test (new `cc_test` or `py_test` with `data = ["//maps:all_fpsmaps", "//maps:internal_maps"]`): every stem `parseInternalMapList` reads from the manifest is a stem of a baked map. Do not pin which maps are internal, and do not pin the manifest's count.
- `runChatCommand`: with `map_names` a strict subset of `all_map_names`: `/map` lists only `map_names`; `/map <needle>` and `/force map <needle>` with a needle matching only an `all_map_names`-only name answer "no map matches"; with a needle matching one listed and one internal name, `/force map` changes to the listed one (unique among listed). `/dev_test_map` with no needle lists `all_map_names`; unique, several and none over `all_map_names`. `k_chat_command_help` holds no "dev_test_map".
- Smoke (through `GameHost`): `setMapCatalog({listed = {"cave"}, all = {"cave", "testbed"}})`; a joiner's `/force map testbed` answers "no map matches 'testbed'" and queues no command; `/dev_test_map testbed` queues `ChangeMapCommand{"testbed"}`.
- Do not test: the manifest's actual entries beyond "each names a baked map", the list wrap width (covered by plan 1's bound tests).

## Playtest steps

- P-MOD-44 Internal maps (`./play --host`, server config `map_path = maps/rolling_hills_1600x1600.fpsmap`, `game_mode = tdm`): the session starts on rolling hills, an internal map reached through the config. `/map` lists the maps without cave_stress, rolling_hills_1600x1600, testbed and tutorial. `/force map testbed` answers "no map matches 'testbed'". `/dev_test_map` lists all of them. `/dev_test_map testbed` changes to the testbed. `/help` does not mention dev_test_map. Wrong: an internal map in `/map`'s list or reachable through `/force map`; the session refusing to start on rolling hills.

The orchestrator rewrites the PLAYTEST steps that reach an internal map by command to `/dev_test_map`: P-WPN-50, P-WPN-51 (`rolling_hills`), the tutorial developer step (~line 664) and P-MAP-25, -26, -27, -30, -31 (`tutorial`). After plan 1 these read `/force map …`; check with `grep -n 'map \(rolling\|testbed\|cave_stress\|tutorial\)' docs/PLAYTEST.md`. STATUS "Server, admission, commands" gains the manifest, and MAP.md's `world` dependency-free leaves line names `MapCatalog`/`discoverMapCatalog`.

## Sequencing

Each step builds and passes on its own.

1. `world/map_catalog.hpp/.cpp`: `k_internal_maps_file_name`, `MapCatalog`, `parseInternalMapList`, `makeMapCatalog`, `discoverMapCatalog`. Nothing uses them yet.
2. Data: `maps/internal_maps.txt`, the `//maps:internal_maps` filegroup, `app/BUILD.bazel` data on `:main` and `:server_main`, `dist/BUILD.bazel` (`:data_maps`, `:layout_test` data), `dist/layout_test.py`.
3. `server/chat_commands.hpp/.cpp`: `all_map_names`, `/dev_test_map`, the `map_names` wording. `GameHost::setMapCatalog(MapCatalog)`, `m_map_catalog`, `routeChatOrCommand`, `server/BUILD.bazel` (`game_host` gains `//src/unbound/world:map_catalog`). `app/session.cpp`'s three call sites. Move existing tests that call `setMapCatalog(std::vector…)` or build `CommandContext` positionally to the new shapes in this step (`grep -rn 'setMapCatalog\|CommandContext{' src`).

Must run after `PLAN-commands-1-force`. Disjoint from the speed-lance and wrist-laser plans.

## Out of scope / follow-ups

- Plan 3, host-tab map dropdown (`serve` + `config_page.html`): `GET /maps` from `discoverMapCatalog` (listed stems), `map_path` shown as a select. When the configured `map_path` is an internal map, that entry is shown as the selection and marked internal. Needs its own planning pass for the page's form code.
- Map-editor support for the tag (a checkbox that edits the manifest).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none here).
- [x] Every number has a source (rdeps counts from `bazel query`; the map set and manifest location from the developer).
- [x] Every "Current state" claim is cited from code read for this plan (`map_catalog.*`, `game_host.*:257,260,686`, `session.cpp:909,1289,1727,2089`, `app/BUILD.bazel`, `dist/BUILD.bazel`, `dist/layout_test.py`).
- [x] No geometric premises; derived data listed (zip layout).
- [x] Playtest ID P-MOD-44 is free (plan 1 takes P-MOD-42, -43); no scene shots.
- [x] No new dependency edge violates MAP.md (`server -> world` allowed); no include cycle.
- [x] Blast radius filled in; no tree-wide header; at the size limit, justified above.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
