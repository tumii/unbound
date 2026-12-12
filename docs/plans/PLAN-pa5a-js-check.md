# PLAN-pa5a-js-check: QuickJS syntax check of the served pages' scripts

Status: ready
Pair: low
Backlog source: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, piece PA-5 ("Logic: the editor and page scripts under QuickJS, hermetic"); ISSUE 26-10-28-03 ("Decided (plan-sized): QuickJS as a hermetic `cc_binary` tool parses each embedded script").
Developer, this session: QuickJS stays a standalone tool that scripts and tests call; no C++ unit test links it. A test that calls the tool makes a broken page fail `tools/run_tests.sh`.
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A syntax error in the `--configure` page, the info page or the map editor today shows up only when a person opens the page, and it disables the whole page.
This plan adds `//tools/js_check`, a QuickJS-based tool that compiles every inline and file script without running it, and two small tests that run it over the shipped pages. A stray `}` then fails the merge gate.
It is the first half of PA-5. The editor's logic tests (PA-5b) will run on the same engine.

## Scope

- In:
  - the `quickjs-ng` module dependency;
  - `tools/js_check/`: the pure `inlineScripts` extractor, the `js_check` binary, the `js_check_test` macro and its runner script;
  - `//src/unbound/serve:page_scripts_test`, which checks the configure page source and the generated info page;
  - `//maps/tools:editor_scripts_test`, which checks the editor's eight `.js` files and `index.html`;
  - closing ISSUE 26-10-28-03.
- Out:
  - running any script;
  - DOM or browser tests (the Playwright half of PA-5);
  - editor logic tests (PA-5b, ISSUE 26-09-13-12 stays open);
  - linting or style rules;
  - Windows: every new target is linux-only.

## Current state

- **No JavaScript engine is in the build:**
  - `MODULE.bazel` has no QuickJS, node or V8.
  - `src/unbound/serve/config_server_test.cc` only searches the served HTML for substrings (ISSUE 26-10-28-03).
- **Configure page.** Source: `src/unbound/serve/config_page/config_page.html`, 3618 lines, one inline `<script>` at line 496.
  - It is embedded verbatim by `embed_html.py` (genrule `:config_page`, `src/unbound/serve/BUILD.bazel:250`), which carries the code link `# ISSUE 26-10-28-03` at line 9.
  - Its only marker inside the script is `[/*__OVERVIEW_PROJECTILE_RGB__*/]` (line 2502), a comment, so the source parses as it is. `pageHtml()` fills it at serve time (`config_server.cpp:664-669`).
- **Info page.** Genrule `:info_page` (`src/unbound/serve/BUILD.bazel:151-177`) writes `info.html` with every marker filled.
  - It holds four inline scripts. The second is `<script type="application/json" id="weapon-graph-data">` (template `info_page.html:511`); the rest are classic.
- **Map editor.** `maps/tools/editor/` holds `png.js`, `zip.js`, `server.js`, `model.js`, `brushes.js`, `geometry.js`, `views.js`, `editor.js` and `index.html`. The HTML has eight `src=` scripts and one inline script at line 177.
  - The directory has no BUILD file and the editor is outside the Bazel graph (`maps/tools/BUILD.bazel:22-24`).
  - `editor.js:9` carries `// ISSUE 26-09-13-12`.
- **Test macro pattern:** `tools/scene_viewer/scene_test.bzl`, an `sh_test` from `@rules_shell` with `target_compatible_with = ["@platforms//os:linux"]`.
- **Dependency checks:**
  - `scripts/depgraph.py` covers only `cc_library` and `cc_binary` targets under `//src`, `//unbound` and `//tools`. External and test edges never appear (`depgraph.py:67-80`).
  - `//tools/js_check` has first-party edges only within its own package, so it needs no line in `scripts/dependency_rules.txt`.
- **Registry:** `quickjs-ng` 0.15.1.bcr.1 is on the Bazel Central Registry. Its overlay BUILD exports `cc_library` `@quickjs-ng//:quickjs`; its MODULE needs rules_cc 0.2.18, bazel_skylib 1.9.0 and platforms 1.1.0.

## Design

### Probe (`probes/pa5-js-1/`, BASE c52f846)

**Build:**
- With `bazel_dep(name = "quickjs-ng", version = "0.15.1.bcr.1")`, the module resolved, fetched and built with the linux clang-21 config.
- It linked into the tool with no source fix. The first build (QuickJS, tool and info page) took 23 s wall.
- MVS raised `rules_cc` 0.2.17 to 0.2.18, `bazel_skylib` 1.8.2 to 1.9.2 and `platforms` 1.0.0 to 1.1.0; `MODULE.bazel.lock` did not change.

**Today's pages all pass:**

| Input | Scripts | Failed |
|---|---|---|
| configure page | 1 | 0 |
| `info.html` | 4 (one JSON) | 0 |
| editor's 8 `.js` files plus `index.html` | 9 | 0 |

Each run took under 10 ms.

**Broken copies all fail with exit 1, at the inserted line:**
- `}}` inserted as line 2504 of the configure page: `SyntaxError: unexpected token in expression: '}'`, stack `at <copy>:2504:10`.
- `let let = 1;` as line 11 of `geometry.js`: `at <copy>:11:3`.
- `,]` at the start of the weapon-graph JSON on line 511 of `info.html`: `at <copy>:511:1`.

**The line comes from the stack.** QuickJS errors carry no `lineNumber` property. The location is only in the error's `stack` (`    at <file>:<line>:<col>`), so the tool reads it from there.
- Engine line numbers equal file line numbers, because each script is compiled behind as many newlines as lie before its body.
- A body starts right after the tag's `>`, so its first line is the tag's own line (config page: 496).

### Files

- `MODULE.bazel`: after `bazel_dep(name = "fmt", ...)`:
  ```
  # QuickJS (quickjs-ng): the JavaScript engine of //tools/js_check, which compile-checks the
  # served pages' scripts.
  bazel_dep(name = "quickjs-ng", version = "0.15.1.bcr.1")
  ```
  Leave the other `bazel_dep` versions as they are. Commit `MODULE.bazel.lock` when Bazel rewrites it.
- `tools/js_check/html_scripts.{hpp,cpp}`: `cc_library` `:html_scripts`, std only. The implementation is in the probe patch (`probes/pa5-js-1/probe.patch`, `tools/js_check/html_scripts.cpp`); take it as is.
- `tools/js_check/js_check.cpp`: `cc_binary` `:js_check`.
  - deps `:html_scripts` and `@quickjs-ng//:quickjs`; `visibility = ["//visibility:public"]`; `target_compatible_with = ["@platforms//os:linux"]`.
  - The probe's `main` and `check` are the base. Drop every `PROBE` print, and print the error line in the format the API sketch documents, with line and column parsed from the stack.
- `tools/js_check/run_js_check.sh`: `#!/usr/bin/env bash`, `set -euo pipefail`, `exec "$@"`. Exported with `exports_files(["run_js_check.sh"], visibility = ["//visibility:public"])`.
- `tools/js_check/js_check_test.bzl`: the macro below.
- `src/unbound/serve/BUILD.bazel`: add a load of the macro and
  `js_check_test(name = "page_scripts_test", srcs = ["config_page/config_page.html", ":info.html"])`.
- `maps/tools/BUILD.bazel`: add a load of the macro and
  `js_check_test(name = "editor_scripts_test", srcs = glob(["editor/*.js"]) + ["editor/index.html"])`.
- Close ISSUE 26-10-28-03:
  - delete `docs/issues/low-26-10-28-03-page-script-unparsed.md` and the link line at `src/unbound/serve/config_page/embed_html.py:9`;
  - in `docs/issues/low-26-09-13-12-map-editor-js-unverified.md`, replace the line "Decided (plan-sized): the editor checks use the QuickJS hermetic tool of ISSUE 26-10-28-03." with "Decided (plan-sized): the editor checks run on QuickJS, the engine of `//tools/js_check`; its syntax is already checked by `//maps/tools:editor_scripts_test`."

### Public API sketch

```cpp
// tools/js_check/html_scripts.hpp
namespace unbound::tools {

/// \brief How a page script is compiled.
enum class ScriptKind {
    k_classic,  ///< a classic script (no type, empty type, text/javascript, application/javascript)
    k_module,   ///< type="module"
    k_json,     ///< type="application/json" or "importmap": parsed as JSON
};

/// \brief One inline script of an HTML document.
struct PageScript {
    ScriptKind kind = ScriptKind::k_classic;
    /// The 1-based line on which the body starts: the line of the opening tag's closing `>`.
    std::size_t first_line = 1;
    /// The body: everything between the opening tag's `>` and the next `</script`, verbatim.
    std::string text;
};

/// \brief The inline scripts of `html`, in document order.
/// \detail An opening tag is `<script` (ASCII case-insensitive) followed by `>` or whitespace
///   (`<scripts` is not one); it ends at the next `>`. Its body runs to the next `</script`
///   (case-insensitive) or the end of the input. Attribute names and values are compared
///   lower-cased; a value may be double-quoted, single-quoted or bare. A tag with a `src`
///   attribute (a whole word, so `data-src` does not count) is skipped. Its `type` decides the
///   kind (see ScriptKind); any other type is skipped. HTML comments are not recognised: a
///   `<script` inside `<!-- -->` counts. Never throws for any input; an empty or script-free
///   input gives an empty vector.
[[nodiscard]] std::vector<PageScript> inlineScripts(std::string_view html);

}  // namespace unbound::tools
```

**`js_check` command-line contract** (the file comment at the top of `js_check.cpp` states it):

```
js_check FILE...
```

- **Input files.** A path ending in `.js` is one classic script starting at line 1. A path ending in `.html` or `.htm` contributes its `inlineScripts`. Each script is compiled and never run: `JS_Eval` with `JS_EVAL_FLAG_COMPILE_ONLY`, global or module type; `JS_ParseJSON` for JSON.
- **A failing script** prints one stdout line, `<path>:<line>:<col>: <message>`.
  - `<message>` is the error converted to a string, e.g. `SyntaxError: unexpected token in expression: '}'`.
  - `<line>:<col>` is the first `<path>:<line>:<col>` found in the error's `stack`; both are file positions.
  - When the stack holds none, the line is `<path>: <message>`.
- **Summary.** After all files, stdout ends with `js_check: <n> scripts, <f> failed`. Exit 0 when f is 0, else 1.
- **Exit 2**, with a line on stderr and no summary:
  - no arguments;
  - an unreadable file;
  - a path with another extension.

  Files before the offending one may already have printed their error lines.

**`js_check_test` macro:**

```python
# tools/js_check/js_check_test.bzl
def js_check_test(name, srcs, **kwargs):
    """A test that passes when //tools/js_check compiles every script of `srcs` (.js or .html files).

    Args:
      name: the test target's name.
      srcs: the files to check (labels or package-relative paths).
      **kwargs: passed on to sh_test.
    """
    sh_test(
        name = name,
        srcs = ["//tools/js_check:run_js_check.sh"],
        data = srcs + ["//tools/js_check"],
        args = ["$(rootpath //tools/js_check)"] + ["$(rootpath %s)" % s for s in srcs],
        size = "small",
        target_compatible_with = ["@platforms//os:linux"],
        **kwargs
    )
```

### Blast radius

- `MODULE.bazel`: the MVS raise of `rules_cc` and `bazel_skylib` re-runs the analysis of the whole tree once, and may rebuild it. No first-party header changes.
- New targets:
  - `//tools/js_check:html_scripts`
  - `//tools/js_check:js_check`
  - the tester's `//tools/js_check:html_scripts_test` and `//tools/js_check:js_check_cli_test`
  - `//src/unbound/serve:page_scripts_test`
  - `//maps/tools:editor_scripts_test`
- Size: about 10 files (`MODULE.bazel`, 5 new under `tools/js_check`, 2 BUILD edits, `embed_html.py`, 2 issue files) across three directories. No `src/` code or header changes. About 40 coder turns.

### Derived data

None. The tool reads the pages; nothing generated changes. No game version row.

## Acceptance criteria

- `MODULE.bazel` has the `quickjs-ng` 0.15.1.bcr.1 `bazel_dep` with its comment.
- `tools/js_check/html_scripts.hpp` declares the API above with that Doxygen; `js_check.cpp`'s file comment states the command-line contract.
- `bazel build //tools/js_check:js_check` succeeds.
- `bazel-bin/tools/js_check/js_check src/unbound/serve/config_page/config_page.html` prints `js_check: 1 scripts, 0 failed` and exits 0.
- `bazel test //src/unbound/serve:page_scripts_test //maps/tools:editor_scripts_test` passes.
- **Each test fails on a syntax error.** The reviewer checks this on a scratch copy:
  - a line `}}` inserted after line 2503 of `config_page.html` makes `page_scripts_test` fail, and its log holds `config_page.html:2504:`;
  - reverting the line makes it pass.
- `docs/issues/low-26-10-28-03-page-script-unparsed.md` and the `ISSUE 26-10-28-03` line in `embed_html.py` are gone. The 26-09-13-12 issue file carries the replaced "Decided" line.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

### `inlineScripts` (`//tools/js_check:html_scripts_test`, cc_test, small)

**Input classes:**
- An empty string gives an empty vector, and so does HTML without scripts.
- `<script>a()</script>` gives one classic script with text `a()` and first_line 1.
- A tag on line 3 whose body starts after a newline gives first_line 3; the text starts with `\n`.
- `<SCRIPT>` and `</Script>` are found.
- `<scripts>` is not a script, and neither is `<scriptx>`.
- `src`:
  - `<script src="x.js"></script>` is skipped;
  - `<script data-src="x">b()</script>` is kept.
- Types:
  - `type="module"` gives k_module;
  - `type='application/json'` and `type=importmap` give k_json;
  - `type="text/template"` is skipped;
  - `TYPE="Module"` gives k_module (lower-cased).
- Several scripts come out in document order with their own first lines.
- Missing `</script>`: the body runs to the end of the input.
- An opening tag with no `>` before the end of the input gives no script for it.

**Boundaries:** a `<script` at the very end of the input; a body that is empty (`<script></script>`, text empty).

**Not handled, and documented:** a `<script` inside an HTML comment counts. Assert it, so the documented limit is pinned.

### `js_check` (`//tools/js_check:js_check_cli_test`, sh_test, linux-only)

Fixtures under `tools/js_check/testdata/`:
- `good.js`;
- `bad.js`, with a syntax error on a known line;
- `good.html`, with a classic, a JSON and a `src` script;
- `bad.html`, with an error in its second inline script on a known file line;
- `bad_json.html`;
- `notes.txt`.

Cases:
- `good.js good.html` exits 0, and the last line is `js_check: <n> scripts, 0 failed` with n equal to the fixtures' inline-plus-file scripts.
- `bad.js` exits 1, and one line starts `<path>:<line>:` with the fixture's known line.
- `bad.html` exits 1 with the known file line, not the line within the script. This pins the line offset.
- `bad_json.html` exits 1.
- A missing file exits 2, `notes.txt` exits 2, and no arguments exits 2.
- `good.js bad.js` exits 1 with `2 scripts, 1 failed`. This pins that a failure does not stop the run.

**Do not test:**
- QuickJS's message wording beyond the `<path>:<line>:` prefix;
- column numbers;
- timing.

**Smoke:** `//src/unbound/serve:page_scripts_test` and `//maps/tools:editor_scripts_test` on the shipped pages.

## Playtest steps

None, new or superseded. The CFG and MAP steps check behaviour, which a syntax check does not cover.

## Sequencing

1. `MODULE.bazel` dep, `tools/js_check/html_scripts.{hpp,cpp}`, `js_check.cpp` and `BUILD.bazel`. Check: `bazel build //tools/js_check:js_check`.
2. `run_js_check.sh`, `js_check_test.bzl`, and the two `js_check_test` targets in `src/unbound/serve/BUILD.bazel` and `maps/tools/BUILD.bazel`. Check: `bazel test` of both.
3. Issue closure (the 26-10-28-03 file and link, the 26-09-13-12 "Decided" line).

This plan edits `MODULE.bazel` and two shared BUILD files. It must not run beside another plan that edits `MODULE.bazel`.

## Out of scope / follow-ups

- **PA-5b:** editor logic tests on QuickJS. The `ground_relative` round trip, the zone kind and span fields, and the `step()` push-out relation (ISSUE 26-09-13-12 (a) to (d)) need a runner that evaluates the editor's model files with stubs. That is a second mode of `js_check` or a sibling tool.
- **PA-5c:** the headless-browser half (Playwright), which needs a browser download outside the sandbox. That is the developer's session.
- **Windows:** QuickJS on clang-cl is unverified; the new targets are linux-only.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; preconditions: none real (every input is valid; exit codes documented).
- [x] Every number has a source (probe pa5-js-1, file lines read for this plan).
- [x] Current-state claims cited from code and the registry read for this plan.
- [x] Probe with passed sanity lines (the line numbers via the stack; the planner's own first-line expectation was off by one and the code's rule is the documented one): `probes/pa5-js-1/`, BASE c52f846.
- [x] No playtest change; issue IDs exist.
- [x] No new first-party dependency edge for `depgraph.py`; no include cycle.
- [x] Blast radius filled in; fits the size limit.
- [x] No sim change.
- [x] Open questions empty.
