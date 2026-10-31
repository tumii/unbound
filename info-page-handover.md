# Info page — handover

Cold-start brief for the agent that continues the info page.
Branch: `feature/info-page` (based on `feature/logo`, which adds the logo to the configure panel).
Read `CLAUDE.md`, then this file, then the files listed under "Where everything is".

## What it is

A static, self-contained web page about the game (hash-routed, no external resources). The
stylized "Unbound" wordmark opens the landing (`#home`, not in the nav); the nav holds, left to
right, gameplay, equipment, engine, visuals, story, original design, and the blog at the far right.

| Tab | Content | Source |
|---|---|---|
| home (`#home`) | logo, pitch, key facts, links (to be reworked) | template |
| gameplay (`#gameplay/<part>`) | Jetting, Skiing, A Helping Hand; one card per part with a picture stub | template; ground-effect range and ski layer from the stats |
| equipment (`#equipment/<part>`) | stats explained, suit comparison table, suit cards, weapon cards per family, grenade chassis x payload matrix, deployables | template prose; every number from `info_stats.json` |
| engine (`#engine`) | portability, deterministic physics, netcode | template |
| visuals (`#visuals`) | configurability, watchability | template |
| story (`#story`) | setting, suits, CORE / DEEP / MERC cards with colour swatches | each `## Summary` and faction `## Colours` table of `docs/background/*.md`, verbatim; pictures still stubs |
| original design (`#design/<sheet>`, `#design/deviation/<note id>`) | every design CSV as written; a pinned row carries a `deviation` button that opens the note under it; the sidebar shows one orange dot per deviation that jumps to and opens it | the CSVs + `deviation-*.md` |
| blog (`#blog`) | the major milestones, newest first, grouped by month | `timeline.json` |

The equipment numbers come from `//tools/info_stats` (a cc_binary over `//unbound/common:suit`,
`:weapon`, `//unbound/game:shield` and `//unbound/kinematics`) run by the genrule
`//src/unbound/serve:info_stats_json`; changing a table in the game changes the page on the next
build. Sheets listed in `COLUMN_BANDS` (the generator) are split into side-by-side sections
(numbers - weapons: grenades / arm slot, melee, pack).

It is served two ways from one build product:
- `GET /info` on the config server (the `--configure` browser panel). The panel's logo carries an `about unbound ↗` link (`id="info-link"`, `target="_blank"`) to it.
- Standalone: `bazel build //src/unbound/serve:info_page` → `bazel-bin/src/unbound/serve/info.html`, to be opened as a file or hosted anywhere.

## Decisions taken with the developer

- Served by the config server **and** built standalone (same bytes).
- Factions are **CORE**, **DEEP** and **MERC** (text and colours from `docs/background/`, the single source; the template holds only headings, aliases and picture stubs); the sheets' "alliance (army)" / "miners (rebels)" / "mercs" are shown as aliases.
- Only the **accepted deviations** (the `deviation-*.md` notes) are marked. No per-row implemented/not-implemented audit.
- Dates live only in `timeline.json`. `scripts/check_docs_refs.py` (a merge gate) rejects dates, `PLAN-`, and the design-sheet directory's path in tracked `.html/.py/.js/.bazel` files; `.json` is not scanned. Keep it that way: no dates in the template or the generator (month headings are filled in by the page's JS from `data-month`), and the generator receives file paths as arguments instead of naming the directory.

## Where everything is

- `src/unbound/serve/info_page/make_info_page.py` — the generator. Reads the template, `timeline.json`, the logo (the raw SVG literal in `src/unbound/serve/logo_svg.hpp`), the sheets and deviation notes, the background docs (`--background`); writes `info.html` and `info_page_html.hpp` (`unbound::k_info_page_html`, raw string delimiter `INFO`). Module docstring documents the inputs and how a deviation note pins a row.
- `src/unbound/serve/info_page/info_page.html` — the template: all CSS, the landing, the story tab's skeleton, features prose, and the small router script. Markers `<!--__NAME__-->` are filled by the generator (`LOGO_SVG`, `TIMELINE`, `MILESTONE_COUNT`, `DESIGN_TOC`, `DESIGN_SHEETS`, `DEVIATION_LIST`, `DEVIATION_COUNT`, `SHEET_COUNT`, `STORY_<DOC>` and `STORY_<FACTION>_COLOURS`); an unknown or unfilled marker fails the build.
- `src/unbound/serve/info_page/timeline.json` — the blog: list of `{date, title, tags, body}`; `body` paragraphs split on a blank line. Hand-curated from the full git history (229 plan merges since the first commit); only major steps.
- `src/unbound/serve/BUILD.bazel` — genrule `:info_page` (runs the generator with `--strict`, system `python3`), and `:info_page_html.hpp` in `:serve`'s srcs.
- `guidance/BUILD.bazel` — new; only `filegroup(name = "design_docs")` over `*.csv` and `deviation-*.md`, visible to `//src/unbound/serve`. The CSVs and notes themselves are human-owned and were not touched.
- `src/unbound/serve/config_server.cpp` — `#include "src/unbound/serve/info_page_html.hpp"`, the `GET /info` route (`text/html; charset=utf-8`), the `#info-link` anchor and its CSS inside `k_page`.
- `src/unbound/serve/config_server.hpp` — endpoint docs for the link (under `GET /`) and `GET /info`.
- `src/unbound/serve/config_server_test.cc` — `PageLinksTheInfoPageInANewTab`, `GetInfoServesTheInfoPage`.
- `docs/MAP.md` (serve section) and `docs/STATUS.md` (browser panel bullet) — one sentence each.

### How a deviation pins a row
The note's `CSV:` line names the sheet(s) in backticks, then after `—` either
- a `"quoted fragment"` of the row's text, optionally led by `key:` that must appear in the row's first cell (e.g. `mortar: "explodes on impact after min 2s"`); comparison is case-insensitive, whitespace-collapsed, square brackets dropped (`2[s]` == `2s`); or
- ``column `key` `` — the row whose first cell equals `key`.

`--strict` (used by the genrule) exits 1 naming any note that pins no row, so a reworded CSV row or a new note in an unexpected form breaks the build instead of silently losing its mark. Sheet badges, sidebar dots and the deviation list count only sheets where a row was actually pinned.

### CSV rendering rules
Rows 2–3 are the banner (`tumi's unbound`, the sheet's own title, shown as a subtitle under the sheet's short name). Then per row: empty → skipped; one non-empty cell ≤ 60 chars → `h4` heading; one longer cell → paragraph; otherwise a table row (first non-margin cell as `th`). Column 0 is a margin column (e.g. `emp?` in the weapons numbers) shown as a small orange note. Sheet order is `SHEET_ORDER` in the generator; unknown sheets follow alphabetically.

## Verification status

Done in the authoring session:
- `bazel build //src/unbound/serve:info_page` succeeded; output has all 16 sheets plus the story and deviation sections, 5 pinned deviations.
- The generated header compiles standalone (`clang++ -std=c++20 -Wall -Wextra`).
- `--strict` fails on a fabricated note that pins nothing.
- Screenshots of the standalone page at 1280 px and 390 px (no horizontal overflow) and of the configure panel's header with the link.
- `python3 scripts/check_docs_refs.py --check` passes.

**Not done** (the authoring container's network policy blocked Bazel's external fetches):
- `tools/run_tests.sh` / `bazel test //src/unbound/serve:config_server_test` — the two new tests have never run.
- `bazel build //...` — `config_server.cpp` with the new include and route has never compiled.
- `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`.
- The pre-commit hook (`tools/format_and_tidy.sh`) was not installed there, so clang-format/clang-tidy have not run on the C++ edits. Run the hook (via a commit) rather than the tools by hand.

First thing to do: run those, fix what they find.

## Open points for the developer's review

- Blog: milestone selection and wording are the author's judgement from commit subjects; early entries (June–August) are summarised from terse commit messages. The last entry ("A logo") is the `feature/logo` work.
- Features, Mobility: "the grapple, bouncy and kinetic grenades. Each is either not viable on the way out, or it blocks grabbing and returning the flag" — confirm this states the intended design. In code, `armCanHandleFlag` allows grenade, protector and marker; grapple and railgun cannot handle the flag.
- Features status marks: Windows and the browser client `in progress`; enemy/own colour overrides and the Raspberry Pi server `planned`. Everything else is described as in the game; claims were checked against `docs/STATUS.md`, not by playing.
- Story pictures are stubs; the concept drafts in `docs/art/<faction>/` are candidates once approved.
- `docs/STATUS.md` was already over its 45 KB budget before this branch (~46.1 KB); this branch adds 121 bytes.
- `info-page-handover.md` itself sits at the repo root; delete it once the work is merged (knowledge docs describe the present, not hand-overs).

## Gotchas

- The genrule passes the CSV paths (which contain spaces) through `$(locations //guidance:design_docs)`; that worked under Bazel 9.3. If it ever splits on spaces, pass a directory instead.
- The page must stay free of external resources: the config server is loopback-only and the panel works offline.
- The raw-string delimiter is `INFO`; the generator refuses a page containing `)INFO"`.
- Updating the logo (`tools/logo/make_logo.py` regenerates `logo_svg.hpp`) updates the info page automatically.
