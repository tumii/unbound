# PLAN-ubd-suffix-maps: map files become `<stem>.map.ubd`; `map_path` takes a bare stem

Status: ready
Pair: normal (recommended: ~190 mechanical edits, plus one real behaviour change, `map_path` stems, and two std::filesystem traps a `low` pass would miss)
Backlog source: docs/backlog/ZZZ-housekeeping.md, "all custom formats shall be renamed to .<whatisit>.ubd (e.g., 2026-12-01-ubd_drop-001.replay.ubd, raindance_t2.map.ubd)"
Concept sources: none (no guidance row covers file names).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is part 1 of 2. Part 2 is `docs/plans/PLAN-ubd-suffix-replays-tracks.md` (replays `.replay.ubd`, camera tracks `.track.ubd`). It needs this plan's `unbound/common/file_kinds.hpp` and starts after this plan is merged.

## Goal

Every file format of the game is named by one family suffix, `.ubd`, with the kind in front of it (`raindance_t2.map.ubd`). This plan renames baked maps from `.ubdmap` to `.map.ubd`. It also puts the suffix and the stem/path conversion into one leaf header, so the next rename changes one line (closes issue 26-11-28-15). `map_path` in server configs accepts a bare catalogue stem, so configs stop spelling the file suffix at all.

## Developer decisions (recorded)

- Configs keep `.cfg` (hand-edited text; editors and the OS treat `.cfg` as text). Only maps, replays and camera tracks change.
- Replay names keep their scheme; only the suffix changes (part 2).
- `map_path` accepts either a value ending in `.map.ubd` (used as-is) or a bare stem (`ubd_drop` → `maps/ubd_drop.map.ubd`). There is no reader for the old `.ubdmap` form (GUIDELINES "Do not add ... backward-compat readers"). An old personal save fails with the existing "Failed to load map ... check `map_path` in the config" message.
- Bazel targets in `//maps` are named by the bare map stem; the package already says it is a map:
  - `//maps:ubd_drop_ubdmap_gen` (genrule) and `//maps:ubd_drop_ubdmap` (wrapper filegroup) become one target, `//maps:ubd_drop`;
  - `default_ubdmaps` becomes `default`, `playtest_ubdmaps` becomes `playtest`;
  - `all_ubdmaps` (an alias filegroup of the existing `:all`) is deleted, and its users name `//maps:all`.

  File labels change along with the files (`//maps:ubd_drop.ubdmap` → `//maps:ubd_drop.map.ubd`).

## OS check (why `.map.ubd` is safe)

- Linux, macOS and Windows (NTFS and FAT) all allow several dots in a file name. Windows forbids only a trailing dot or space, which these names do not have. The longest name is `maps/ta_dangerous_crossing.map.ubd` (34 bytes, one more than today), far below MAX_PATH.
- Windows Explorer and macOS Finder bind file-type icons and "open with" to the last suffix only (`.ubd`). The game registers no file association (`git grep -niE 'assoc|ftype|HKEY'` finds only `tools/windows/setup.ps1` reading the Git path). So nothing changes today. Recorded as a follow-up: a future double-click handler must read the inner kind itself.
- Suffix comparisons stay case-sensitive, as they are today.
- The real trap is in the code, not the OS. `std::filesystem::path::stem()` and `extension()` see only the last dot: `path("maps/x.map.ubd").stem()` is `"x.map"`. Two call sites use `stem()` on map paths (see Current state) and move to `mapStemOfPath`. `path::replace_extension(".map.ubd")` on `x.json` gives `x.map.ubd` ([fs.path.modifiers]: it removes `extension()` and appends the replacement, which starts with a dot), so `map_compile` keeps `replace_extension`, now with the constant.
- Wire: `ServerInfo::map_name` grows by one byte; its bound is `k_max_map_name_bytes = 64` (`src/unbound/net/messages.cpp:407`). STATUS: "Wire: no protocol version", so no version bump; peers of different builds are not supported.

## Scope

- In:
  - New leaf `unbound/common/file_kinds.hpp` (`//unbound/common:file_kinds`) holding the suffix constants of all three kinds (map, replay, track; part 2 uses the last two), `mapFilePath` and `mapStemOfPath`.
  - The baked map files are named `<stem>.map.ubd`. Every code path takes the suffix from `file_kinds.hpp`.
  - `//maps` targets are renamed to stems (`//maps:<stem>`, `:default`, `:playtest`, `:all`; see Design "Bazel labels"), together with every label user: BUILD files, `.bazelrc`, `dist/`, the map editor (`maps/tools/map_editor_server.py`, its test, `editor.js`) and READMEs.
  - `stemOfMapPath`, `mapStemOf`, `buildStampMapLine`, `mapPathForStem` and `discoverMapNames` delegate to the new functions.
  - `map_path` accepts a bare stem. `GameConfig::map_path` defaults to `"ubd_drop"`. The checked-in server configs and the web panel's map dropdown write stems.
  - Existing tests, BUILD data labels, scripts, Python tests and READMEs outside `docs/` follow the rename.
  - Closes `docs/issues/nit-26-11-28-15-map-extension-constant.md`.
- Out:
  - Replays and camera tracks (part 2). Configs (decided: stay `.cfg`).
  - Targets outside `//maps` whose names contain `ubdmap`: there are none (`git grep -nE '_ubdmaps?\b|_ubdmap_gen' -- ':!docs' ':!maps'` finds only `//maps:` labels, `dist` strings and one comment).
  - Any change to the map binary layout or to `loadMap`/`saveMap`.
  - `docs/**` text (orchestrator-owned; listed under Derived data).
  - The replay naming scheme.

## Current state

Read for this plan at `9bee04f`:

- Suffix literals in non-test code:
  - `src/unbound/world/map_catalog.cpp:17` (`discoverMapNames`)
  - `src/unbound/world/map_compile.cpp:66` (`replace_extension(".ubdmap")`)
  - `src/unbound/world/gen_rolling_hills.cpp:502`
  - `src/unbound/shell/map_load_notice.hpp:24` (`mapStemOf`)
  - `src/unbound/app/build_stamp_text.hpp:35` (`buildStampMapLine`)
  - `src/unbound/app/main.cpp:741,744` (tutorial map)
  - `src/unbound/session/session_feed.cpp:192` (`mapPathForStem`)
  - `src/unbound/server/game_host.cpp:848` (`m_server_info_base.map_name`)
  - `src/unbound/serve/config_server.cpp:902-903` (`replayMapPath`)
  - `src/unbound/testing/gen_skybox_probe.cpp:151`
  - `tests/stress/stress_harness.cpp:43`
  - `tools/bench/bench_main.cpp:140`
  - `tools/route_replay/route_replay_main.cpp:67`
  - `tools/route_search/route_search_main.cpp:140`
  - `tools/scene_replay/scene_replay_args.cpp:117`
  - `tools/scene_viewer/scene_map.cpp:18-19` (carries `// ISSUE 26-11-28-15`)
  - `src/unbound/config/game_config.hpp:280` (`std::string map_path = "maps/ubd_drop.ubdmap";`)
- `stem()` traps:
  - `src/unbound/session/session_world.cpp:68`: `stemOfMapPath` returns `std::filesystem::path(path).stem()`.
  - `src/unbound/world/map_export.cpp:26`: the default export name is `path(argv[1]).stem()`.
- `config.map_path` is read only in `src/unbound/app/main.cpp` and `src/unbound/app/server_main.cpp`:
  - in main.cpp, `config` is a mutable `GameConfig` (line 531) and the settings menu edits it through `frame.config = &config`; it is read at lines 743, 746, 835, 841, 1036, 1194 and 1210;
  - in server_main.cpp, lines 63, 88 and 104.
  - `tests/stress/stress_harness.cpp:244` resolves its own `args.map_path`.
- The web panel:
  - `GET /maps` lists stems (`mapListJson`);
  - `src/unbound/serve/config_page/config_page.html:1509` builds the dropdown values as `'maps/' + stem + '.ubdmap'`;
  - `config_server.hpp:213-215` documents this.
- Checked-in configs with `map_path`: `configs/default.server.cfg` (`maps/ubd_drop.ubdmap`), `configs/rabbit.server.cfg` and `configs/ftdm.server.cfg` (`maps/ubd_rabbit_hole.ubdmap`).
- The runtime finds maps through `platform::resolveRuntimePath` (`src/unbound/platform/paths.hpp`), which does not depend on the suffix.
- `maps/BUILD.bazel` targets:
  - Per map: 39 genrules `<stem>_ubdmap_gen` (`outs = ["<stem>.ubdmap"]`, built by `//src/unbound/world:map_compile`) and 39 filegroups `<stem>_ubdmap` (`srcs = [":<stem>.ubdmap"]`, public). The two stem sets are identical (checked with `diff`).
  - Groups: `default_ubdmaps`, `playtest_ubdmaps`, `classic_t1`, `classic_t2`, `classic_ta`, `all` (default plus classic) and `all_ubdmaps` (`srcs = [":all"]`).
  - The package has no `default_visibility`.
  - `bazel query //maps:all` answers the one target `//maps:all`, not the package wildcard, so the name is usable. `tests/stress/BUILD.bazel:107` and the scene scripts already use it.
  - No stem collides with another target name in the package (the others are `*_source_files`, `*_manifests`, `*_gen_check_test`, `tutorial_gen*_test`, `classic_*`, `all`, `internal_maps`).
- Label users of those targets (`git grep -lE '_ubdmaps?\b|_ubdmap_gen' -- ':!docs'`, 36 files): BUILD files in `src/unbound` and `tools`, `dist/BUILD.bazel` (`_SHIPPED_MAPS` select, `$(rootpaths //maps:default_ubdmaps)`), `dist/*_test.py`, `.bazelrc:91` (comment) and the map editor. The editor builds `//maps:<stem>_ubdmap_gen` with string concatenation in `maps/tools/map_editor_server.py:174-175,298,331` and `maps/tools/editor/editor.js:1838,1858`, and pins it in `map_editor_server_test.py:320,487`.
- `.gitignore:106` has `/maps/*.ubdmap`. `dist/{layout,linux_layout,server_layout,classic_layout}_test.py` filter `name.endswith(".ubdmap")`.
- Dependency rules: `* -> common` is allowed (`scripts/dependency_rules.txt:14`). `//unbound/common` default visibility covers `//src`, `//tests`, `//tools` and `//unbound`.
- Issue `nit-26-11-28-15` asks for one constant; this plan closes it. Issue `low-26-09-06-00` has a code link at `src/unbound/world/map_data.hpp:263` whose title spells `.ubdmap`; the coder updates the link text, and the orchestrator retitles the issue file.

## Design

New leaf, header-only: `unbound/common/file_kinds.hpp`, target `//unbound/common:file_kinds` (`hdrs` only, no deps). It is data plus two pure string functions. No other module gains an edge (`* -> common` already allowed). Every consumer adds `//unbound/common:file_kinds` to its target's `deps`. Expected consumers:
- `//src/unbound/world:map_catalog`, the `map_compile` and `map_export` binaries, `gen_rolling_hills`;
- `//src/unbound/session:session_world`, `:session_feed`;
- `//src/unbound/shell:map_load_notice`;
- `//src/unbound/app:build_stamp_text`, `:main`, `:server_main`;
- `//src/unbound/server:game_host`;
- `//src/unbound/serve:serve`;
- the targets of `gen_skybox_probe`, `stress_harness`, `bench_main`, `route_replay_main`, `route_search_main`, `scene_replay_args` and `scene_map`.

Take each label from `bazel query 'attr(srcs, "<file>", //<pkg>:*)'`.

Rules:
- A non-test `.cpp`/`.hpp` builds or tests a map file name only through `k_map_file_suffix`, `mapFilePath` or `mapStemOfPath`. Code comments may spell `.map.ubd` in examples.
- `main.cpp` and `server_main.cpp` read `config.map_path` only as `unbound::mapFilePath(config.map_path)`, at every one of the read sites listed above. Do not normalize the stored value: what the player typed stays in the config and is saved back unchanged. `stress_harness.cpp` does the same with `args.map_path`.
- The tutorial map is `unbound::mapFilePath("ubd_tutorial")`. `game_host.cpp:848` is `mapFilePath(map_name)`. `config_server.cpp:902-903` builds `mapFilePath(stem)`, or `panel.maps_dir + "/" + stem + std::string(k_map_file_suffix)`.
- `map_compile.cpp:66` uses `derived.replace_extension(std::filesystem::path(k_map_file_suffix))`. `map_export.cpp:26` uses `std::string(mapStemOfPath(argv[1]))`.
- `stemOfMapPath(p)` is `std::string(mapStemOfPath(p))`. `mapStemOf(n)` is `std::string(mapStemOfPath(n))`, which now also cuts at `\\`. `buildStampMapLine` takes its stem from `mapStemOfPath` before it strips the prefix. `mapPathForStem(s)` is `"maps/" + s + std::string(k_map_file_suffix)`. `discoverMapNames` uses `k_map_file_suffix`. Update each one's Doxygen examples to `.map.ubd`, and keep the rest of its contract.
- `tools/scene_replay/scene_replay_args.cpp:117` refuses a `script.map_name` ending in `k_map_file_suffix` (the message stays "--map must be a catalogue map stem"). `tools/scene_viewer/scene_map.cpp` loads a name ending in `k_map_file_suffix` as-is and otherwise uses `mapFilePath(map_name)` via `resolveRuntimePath`. Delete its `// ISSUE 26-11-28-15` line and the issue file.
- Config:
  - `GameConfig::map_path` defaults to `"ubd_drop"`.
  - `game_config_fields.cpp:357` describes the field as `"Map the server starts on: a catalogue stem (ubd_drop) or a map file path ending in .map.ubd."`.
  - `configs/default.server.cfg` holds `map_path = ubd_drop`; `rabbit.server.cfg` and `ftdm.server.cfg` hold `map_path = ubd_rabbit_hole`.
- Web panel: the dropdown entries take `value: stem`. The current value selects an entry when `value === stem || value === 'maps/' + stem + '.map.ubd'`. Only a value that matches neither is unshifted as an extra entry. Update the comment at `config_page.html:1494` and `config_server.hpp:213-215` to match.
- Mechanical part: `git grep -lE '\.ubdmap' -- ':!docs' ':!src/unbound/world/map_data.hpp' ':!unbound/structure/structure_primitive.hpp' | xargs sed -i 's/\.ubdmap/.map.ubd/g'`. Then fix by hand what sed cannot do:
  - the literals above become constants or functions;
  - comments that name the suffix as "extension" read "suffix";
  - `.gitignore` gets `/maps/*.map.ubd`.

  The two excluded headers are widely included (937 and 907 dependents) and change in a step of their own.
- Bazel labels (same commit as the file rename):
  1. In `maps/BUILD.bazel`, by hand:
     - delete the 39 wrapper filegroups `<stem>_ubdmap`;
     - rename each genrule `<stem>_ubdmap_gen` to `<stem>` and give it `visibility = ["//visibility:public"]` (the wrapper's visibility);
     - rename `default_ubdmaps` to `default` and `playtest_ubdmaps` to `playtest`;
     - delete `all_ubdmaps`.
  2. Every other label user: `git grep -lE ':[a-z0-9_]+_ubdmap(s|_gen)?\b' -- ':!docs' ':!maps/BUILD.bazel' | xargs sed -i -E 's/:([a-z0-9_]+)_ubdmap_gen\b/:\1/g; s/:all_ubdmaps\b/:all/g; s/:default_ubdmaps\b/:default/g; s/:playtest_ubdmaps\b/:playtest/g; s/:([a-z0-9_]+)_ubdmap\b/:\1/g'`. The pattern only matches after a ':', so it does not touch identifiers such as `ubdmap_path`.
  3. By hand, where the label is assembled or written in prose:
     - `map_editor_server.py` builds `f"//maps:{name}"` (lines 174-175, 298, 331, docstring included);
     - `editor.js:1838,1858` uses `"//maps:" + stem`;
     - `maps/tools/README.md:28-29,727,774` reads "one genrule per map, named by its stem; `bazel build //maps:<name>` bakes one";
     - the `dist/classic_layout_test.py:54` message says `//maps:default`;
     - `dist/BUILD.bazel`, `.bazelrc:91` and `maps/BUILD.bazel` comments name the new labels;
     - `src/unbound/world/classic_maps_test.cc:8` reads `//maps:<stem>`.
  4. Leave the `ISSUE 26-09-15-13` comment text in `maps/BUILD.bazel` as it is; only its position moves with `all_ubdmaps` deleted. Put it above `:all`.
- Threads, sim, wire layout, snapshot, kernel: untouched.

### Public API sketch

```cpp
// unbound/common/file_kinds.hpp
namespace unbound {

/// \brief The family suffix every game file format ends in.
inline constexpr std::string_view k_ubd_suffix = ".ubd";
/// \brief A baked map file's suffix: "<stem>.map.ubd".
inline constexpr std::string_view k_map_file_suffix = ".map.ubd";
/// \brief A replay file's suffix: "<name>.replay.ubd".
inline constexpr std::string_view k_replay_file_suffix = ".replay.ubd";
/// \brief A camera track file's suffix: "<name>.track.ubd".
inline constexpr std::string_view k_track_file_suffix = ".track.ubd";

/// \brief The map file path a `map_path`-style value names.
/// \detail
///   - "" gives "".
///   - A value ending in k_map_file_suffix is returned unchanged, with or without a
///     directory, absolute or relative ("maps/ubd_drop.map.ubd", "/x/y.map.ubd", ".map.ubd").
///   - Any other value is a catalogue stem: "maps/" + value + k_map_file_suffix
///     ("ubd_drop" -> "maps/ubd_drop.map.ubd").
///   There is no special case for any other suffix: "maps/x.ubdmap" gives
///   "maps/maps/x.ubdmap.map.ubd", which names no file. Idempotent:
///   mapFilePath(mapFilePath(v)) == mapFilePath(v) for every v. Pure.
[[nodiscard]] std::string mapFilePath(std::string_view value);

/// \brief The catalogue stem of a map file path: the text after the last '/' or '\\' (all of
///   `path` without either), without a trailing k_map_file_suffix.
/// \detail "maps/ubd_cave.map.ubd" -> "ubd_cave"; "maps\\ubd_drop.map.ubd" -> "ubd_drop";
///   "/abs/dir/x.map.ubd" -> "x"; "ubd_drop" -> "ubd_drop"; "" -> ""; ".map.ubd" -> "";
///   "a.map.ubdx" -> "a.map.ubdx"; "maps/x.ubdmap" -> "x.ubdmap". Only the one trailing suffix is
///   removed ("x.map.ubd.map.ubd" -> "x.map.ubd"). For every stem s that contains no '/' or '\\'
///   and does not end in k_map_file_suffix: mapStemOfPath(mapFilePath(s)) == s. The result views
///   into `path`, so it is valid as long as `path`'s storage is. Pure.
[[nodiscard]] std::string_view mapStemOfPath(std::string_view path);

}  // namespace unbound
```

Changed contracts (only the Doxygen examples and the delegation change; signatures stay the same):
- `stemOfMapPath` (`session_world.hpp:74`): "`mapStemOfPath(path)` as a string". Unlike the old `filesystem::stem`, "maps/a.b" now gives "a.b".
- `mapStemOf` (`map_load_notice.hpp`): `mapStemOfPath`; it now also cuts at '\\'.
- `buildStampMapLine`: its examples use `.map.ubd`, `("a.map.ubdx", "") -> "a.map.ubdx"`.
- `mapPathForStem` (`session_feed.hpp:44`): "ubd_cave" -> "maps/ubd_cave.map.ubd", the shape `mapFilePath` gives for a stem.
- `discoverMapNames` (`map_catalog.hpp:12`): the stems of regular `*.map.ubd` files; a `*.ubdmap` file is not listed.
- `GameConfig::map_path` (`game_config.hpp:280`): `/// a catalogue stem or a map file path ending in .map.ubd; read through mapFilePath`.

### Blast radius

`rdeps(//..., <target>)` counts at `9bee04f` (`bazel query ... | wc -l`; the whole tree is 1828 targets):

| Header | Target | Dependents | Edit |
|---|---|---|---|
| `unbound/common/file_kinds.hpp` | `//unbound/common:file_kinds` | new (0) | step 1 |
| `unbound/structure/structure_primitive.hpp` | `//unbound/structure:structure_primitive` | 937 | comment only, step 4 alone |
| `src/unbound/world/map_data.hpp` | `//src/unbound/world:map_data` | 907 | comments + ISSUE link text only, step 4 alone |
| `src/unbound/config/game_config.hpp`, `game_config_fields.hpp` | `//src/unbound/config:config` | 118 | step 3 |
| `src/unbound/shell/map_load_notice.hpp` | `//src/unbound/shell:map_load_notice` | 114 | step 2 |
| `src/unbound/world/map_catalog.hpp` | `//src/unbound/world:map_catalog` | 66 | step 2 |
| `src/unbound/platform/paths.hpp` | `//src/unbound/platform:paths` | 61 | comment, step 2 |
| `src/unbound/server/game_host.hpp` | `//src/unbound/server:game_host` | 59 | comment, step 2 |
| `src/unbound/session/session_feed.hpp` | `//src/unbound/session:session_feed` | 41 | step 2 |
| `src/unbound/route/route.hpp` | `//src/unbound/route:route` | 38 | comment, step 2 |
| `src/unbound/session/session_world.hpp` | `//src/unbound/session:session_world` | 26 | step 2 |
| `tools/scene_viewer/scene_map.hpp` | `//tools/scene_viewer:scene_map` | 13 | step 2 |
| `src/unbound/serve/config_server.hpp` | `//src/unbound/serve:serve` | 11 | step 2/3 |
| `src/unbound/app/build_stamp_text.hpp` | `//src/unbound/app:build_stamp_text` | 10 | step 2 |
| `tools/scene_replay/scene_replay_args.hpp` | `//tools/scene_replay:scene_replay_args` | 8 | step 2 |

Size: about 195 changed files across 17 `src` packages and 9 tool and data trees. That is `git grep -l '\.ubdmap' -- ':!docs' | wc -l` = 187 for file names, plus the label users (36 files, mostly the same ones; new are `maps/tools/map_editor_server{,_test}.py`, `editor.js`, `.bazelrc`). This exceeds the dozen-file limit by nature: a file rename has to land in one green commit together with every literal that names the file. It cannot be split further without a back-compat reader, which GUIDELINES forbids. More than 170 of those files are one `sed` line: test literals, BUILD data labels, scripts and READMEs. The hand-written part is about 25 files. Estimated 50-70 coder turns.

The plan runs alone: it touches test files across the tree, so a parallel branch conflicts on literals. The orchestrator starts it when no other coder branch is open.

### Derived data

- Baked maps: rebaked under new names by `bazel build //...` (genrule outs). Map bytes, `loadMap` and `saveMap` are unchanged.
- Kernel hash, snapshot version, replay format version: unchanged. Replay headers store `map_stem` without a suffix (`replay_format.hpp`).
- Wire: `ServerInfo::map_name` text changes shape, its layout does not (no protocol version exists).
- Personal saved server configs on players' machines that hold `.ubdmap`: they fail to load the map with the existing message. Players re-pick the map in the panel.
- In the main checkout, the 38 hand-baked `maps/*.ubdmap` files become untracked noise after the `.gitignore` change. The orchestrator tells the developer to run `rm maps/*.ubdmap` after the merge.
- `docs/` (orchestrator, after the merge): `STATUS.md` line 28 (`.ubdmap: unversioned dev format` → `.map.ubd`), `MAP.md` (new `common:file_kinds` entry; `.ubdmap` mentions; `//maps:*_ubdmap`, `*_ubdmap_gen`, `default_ubdmaps`, `playtest_ubdmaps` and `all_ubdmaps` labels become `//maps:<stem>`, `:default`, `:playtest` and `:all`, here and in every docs file that names them), `docs/status/{maps,presentation,simulation}.md`, `PLAYTEST.md` mentions, and the issue files that spell `.ubdmap` (`low-26-09-06-00`, `low-26-11-14-18`, `low-26-11-24-12`, `low-26-11-30-15`). `docs/reports/` and `docs/audits/` are history and stay unchanged.

## Acceptance criteria

- `bazel build //...` puts every baked map at `bazel-bin/maps/<stem>.map.ubd`; `maps/BUILD.bazel` has no `outs` ending in `.ubdmap`.
- `git grep -nE '\.ubdmap' -- ':!docs' ':!*_test.cc'` prints only the "old suffix" examples in `unbound/common/file_kinds.hpp`'s Doxygen. Tests may use `.ubdmap` as an old-suffix input (Test contract).
- `git grep -nE '_ubdmaps?\b|_ubdmap_gen' -- ':!docs'` prints nothing.
- `bazel query 'kind(genrule, //maps:*)'` lists one target per map, named by its stem (`//maps:ubd_drop`, `//maps:raindance_t2`, ...). `//maps:default`, `//maps:playtest` and `//maps:all` exist. No filegroup in `//maps` wraps a single map file.
- The map editor's bake (`bazel build //maps:<stem>`) works: `maps/tools/map_editor_server_test.py` pins `bake_command("ubdev_testbed") == ["bazel", "build", "//maps:ubdev_testbed"]` and `bakeTarget` the same, and passes.
- `git grep -nE '\.map\.ubd' -- '*.cpp' '*.hpp' ':!*_test.cc' | grep -vE ':[0-9]+:\s*//'` prints only `unbound/common/file_kinds.hpp` lines. Every other non-test mention is in a comment.
- No non-test `.cpp` calls `.stem()` or `.extension()` on a map path: the reviewer reads `git grep -n '\.stem()' -- 'src/**.cpp' 'tools/**.cpp'`. Neither `session_world.cpp` nor `map_export.cpp` appears.
- `GameConfig{}.map_path == "ubd_drop"`. `configs/default.server.cfg`, `rabbit.server.cfg` and `ftdm.server.cfg` hold bare stems.
- Every read of `config.map_path` in `main.cpp` and `server_main.cpp` is wrapped in `mapFilePath` (`git grep -n 'config.map_path' -- src/unbound/app/main.cpp src/unbound/app/server_main.cpp`, each hit inside `mapFilePath(`).
- `config_page.html` dropdown values are stems, and a stored `maps/<stem>.map.ubd` selects the matching stem entry.
- `docs/issues/nit-26-11-28-15-map-extension-constant.md` is deleted, and `git grep -n 'ISSUE 26-11-28-15'` prints nothing.
- The gates pass: `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`.

## Test contract

`mapFilePath` (new; `//unbound/common:file_kinds_test`):
- Classes:
  - empty → "";
  - bare stem → "maps/" + stem + suffix (build the expectation from `k_map_file_suffix`, not a literal);
  - relative path with suffix → unchanged;
  - absolute path with suffix → unchanged;
  - suffix alone → unchanged;
  - old-suffix value "maps/x.ubdmap" → no special case (equals "maps/" + value + suffix);
  - a value whose suffix appears in the middle ("a.map.ubdx") → treated as a stem.
- Property: idempotent over all the inputs above.

`mapStemOfPath` (new):
- Classes: '/' directory, '\\' directory, absolute path, bare stem, "", suffix alone, a suffix in the middle ("a.map.ubdx" unchanged), old suffix ("x.ubdmap" unchanged), a doubled suffix (only one removed).
- Round trip: `mapStemOfPath(mapFilePath(s)) == s` for several stems with '_' and digits.

`stemOfMapPath`, `mapStemOf`, `buildStampMapLine`, `mapPathForStem`: their existing tests are retargeted to `.map.ubd` by the coder. The tester adds:
- `mapStemOf` cuts at '\\';
- `stemOfMapPath("maps/a.b") == "a.b"`;
- for each of the three, agreement with `mapStemOfPath` on the class list above (relation, not literals).

`discoverMapNames`: in a temporary directory with `a.map.ubd`, `b.ubdmap`, `.map.ubd`, a directory `c.map.ubd/` and `d.map.ubd.bak`, the result is exactly `{"a"}`.

Smoke (`//src/unbound/app`, a new `map_path_resolution_smoke_test`; data deps `//configs:default_cfgs` and `//maps:ubd_drop`):
- For the saved set "default" loaded from the checked-in configs dir, `loadMap(platform::resolveRuntimePath(mapFilePath(config.map_path)))` succeeds.
- So does `mapFilePath(GameConfig{}.map_path)` resolved the same way.

Do not test:
- the literal suffix strings;
- the default stem's value;
- which stems the checked-in configs name (only that they resolve);
- the config page's JS (no JS harness exists; it is a playtest step).

## Playtest steps

- P-CFG-51 (map_path stem): `./play --configure`, Host tab:
  - The map dropdown shows `ubd_drop` selected for the default set. Pick `ubd_cave` and save as a new set `stemtest`. `configs/stemtest.server.cfg` holds `map_path = ubd_cave` (wrong: `maps/ubd_cave.map.ubd`).
  - `./play --host` with that set loads the cave.
  - Hand-edit the file to `map_path = maps/ubd_cave.ubdmap`. `./play --host` prints `Failed to load map 'maps/maps/ubd_cave.ubdmap.map.ubd' ... check map_path` and does not crash.
  - Hand-edit it to `map_path = maps/ubd_cave.map.ubd`. It loads, and the panel shows `ubd_cave` selected.
- P-WIN-17 (Windows run tree): build the portable zip (`tools/windows/build.ps1 -Package`) and unzip it.
  - `unbound/maps/` holds `*.map.ubd` files.
  - The game starts, the map list in the host panel lists every shipped map, and hosting `ubd_drop` loads it.
  - Explorer shows the full names (`ubd_drop.map.ubd`) with no "open with" association.

## Sequencing

1. `unbound/common/file_kinds.hpp` plus the `file_kinds` `cc_library` in `unbound/common/BUILD.bazel`. Nothing uses it yet. Green.
2. The rename, in one commit:
   - run the suffix sed from Design;
   - then the Bazel label renames from Design "Bazel labels", in its order (hand edits in `maps/BUILD.bazel` first, then the label sed, then the assembled labels in the map editor);
   - every non-test literal from Current state routed through `file_kinds.hpp` (with the `deps` lines);
   - the two `stem()` traps;
   - the delegations in `stemOfMapPath`, `mapStemOf`, `buildStampMapLine`, `mapPathForStem` and `discoverMapNames`;
   - `scene_map.cpp` (issue 26-11-28-15 closed, file deleted);
   - `.gitignore`;
   - the `dist/*_test.py` filters;
   - READMEs outside `docs/` (covered by the sed);
   - existing tests retargeted.

   Green: `bazel build //... //:smoke` and `bazel test //...`.
3. `map_path` stems: the `GameConfig` default and doc, the field description, `mapFilePath` at every `config.map_path` read in `main.cpp` and `server_main.cpp` and at `stress_harness` `args.map_path`, the three checked-in configs, and the `config_page.html` dropdown together with `config_server.hpp`'s route comment. Green.
4. Comment-only edits to `src/unbound/world/map_data.hpp` and `unbound/structure/structure_primitive.hpp` (the sed line restricted to these two files; it also updates the `ISSUE 26-09-06-00` link text). This is the one whole-tree rebuild. Green.

The plan does not run in parallel with any other coder branch (see Blast radius). Part 2 starts after the merge.

## Out of scope / follow-ups

- Part 2: `docs/plans/PLAN-ubd-suffix-replays-tracks.md` (replays and camera tracks; uses `k_replay_file_suffix` and `k_track_file_suffix` declared here).
- A future double-click / "open with" handler must branch on the inner kind (`.map`, `.replay`, `.track`), because Windows and macOS associate by the last suffix `.ubd` only.
- Architecture note: `unbound/structure/structure_primitive.hpp` and `src/unbound/world/map_data.hpp` are included by half the tree (937 and 907 dependents), so even a comment in them costs a whole rebuild. A header split (data vs. algorithms, file I/O out of `map_data.hpp`) would contain that; it is a separate refactor for the developer to schedule.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none: both are total).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (34-byte name vs 64-byte wire bound; rdeps counts from `bazel query` at `9bee04f`).
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (`replace_extension`/`stem` from [fs.path.modifiers]/[fs.path.decompose]).
- [x] No geometric, manoeuvre or search premise; no probe needed. Derived data listed.
- [x] Playtest IDs P-CFG-51 and P-WIN-17 are the next free ones; issue 26-11-28-15 and 26-09-06-00 exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (`* -> common`); no include cycle (file_kinds has no deps).
- [x] Blast radius filled in; the two half-tree headers are a step of their own; the size exception is stated with its reason.
- [x] Simulation invariants untouched (no sim, no state, no time change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
