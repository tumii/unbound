# PLAN-logo-animation-page: the animated unbound logo, part 2 (animated SVG on the configure page)

Status: ready (starts after PLAN-logo-animation.md has merged)
Pair: normal
Backlog source: docs/backlog/animate-the-logo.md (empty file; the draft is quoted in PLAN-logo-animation.md): "This will be used for videos and can also be used on the configure page."
Concept sources: none (no guidance row covers the logo); the timeline is part 1's `tools/logo/logo_anim.py`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Part 2 of 2. Part 1 (`PLAN-logo-animation.md`) delivers `logo_anim.py`, whose `scene(t)`, `glow_rgb(t)`, `beats()`, `view_box()`, `pose_transform()` and `frame_svg()` this plan uses unchanged.

## Goal

The configure page's home page shows the animated logo instead of the static shield mark: it plays each time the home page opens, a click jumps to the settled logo, and with reduced motion the settled logo shows at once. The page gets it as one self-contained animated SVG (SMIL) sampled from part 1's timeline, so the page and the video show the same animation without a second implementation; the same SVG is committed under `docs/art/logo/` and plays when opened in a browser.

## Scope

- In: `anim_svg()` and its tracks in `tools/logo/logo_anim.py`; `make_logo_anim.py` writing and `--check`ing `docs/art/logo/unbound_anim.svg` and `src/unbound/serve/logo_anim_svg.hpp`; the check `py_test`; the home page markup, CSS and script; `config_server.cpp` filling the new marker.
- Out: the info page's home mark (`info_page/`, still the static `k_logo_mark_svg`); any change to the timeline itself (part 1's beats and look are final for this plan); the wordmark and icons; the browser panel's other pages.

## Current state

- Part 1 (merged before this starts): `tools/logo/logo_anim.py` (`DURATION_S = 11.0`, `ACTOR_IDS`, `Beat`, `Pose`, `Actor`, `beats()`, `view_box()`, `scene(t)`, `glow_rgb(t)`, `pulse_peaks()`, `pose_transform()`, `frame_svg()` with its drawing rule and per-actor masks, filter `filterUnits="userSpaceOnUse"`), `tools/logo/make_logo_anim.py` (`--video`, `--stills`, `--frame`; exit codes 0/1/2), `//tools/logo:logo_anim_test`.
- `src/unbound/serve/config_page/config_page.html`: line 33 `#home-mark { width:260px; margin:3em auto 0 auto; }`, line 34 `#home-mark svg { display:block; width:100%; height:auto; }`, line 182 `<div class="page" id="page-home"><div id="home-mark"><!--__LOGO_MARK_SVG__--></div></div>`; `showPage(section, page)` (line 2698) switches pages; the wordmark's click (line 2730) calls `showPage('home', 'home')`; the page opens on `showPage('play', 'connect')` (line 3097), so home is only reached through the wordmark. Body background `#14141e`.
- `src/unbound/serve/config_server.cpp` `pageHtml()` (line 624): replaces markers through `svg_markers`, an `std::array<SvgMarker, 7>` whose first entry is `{"<!--__LOGO_MARK_SVG__-->", k_logo_mark_svg}`; includes `src/unbound/serve/logo_svg.hpp` (line 42); the comment above it (lines 621-622) names the logo marker.
- `src/unbound/serve/BUILD.bazel`: `:serve` lists the generated `logo_svg.hpp` in `srcs`; `exports_files(["logo_svg.hpp"], visibility = ["//tools/logo:__pkg__"])`. `docs/art/logo/BUILD.bazel` exports `unbound_logo.svg`, `unbound_mark.svg` to `//tools/logo:__pkg__`.
- `tools/logo/make_logo.py` `constant(brief, name, text)` writes one documented `inline constexpr char const* NAME = R"SVG(...)SVG";`, the shape `logo_svg.hpp` already passes the format hook with; `make_logo_check_test` is the pattern for a `--check` test.
- `src/unbound/serve/config_server_test.cc` `PageHasExactlyOneLogoMarkInsideTheHomePage` (line 542): exactly one `<svg` with `aria-label="unbound"` in the page, inside `page-home`.
- Embedded page scripts are never parsed by a test (ISSUE 26-10-28-03), so the script's behaviour is a playtest item.
- Probes (`generated/probe/logo-anim-1/`, `generated/probe/logo-anim-2/`, BASE 040d190878453cf46fd7df74894b2c56e6508c8f): in Chromium and Firefox an inline `<svg>` in an HTML page, after `svg.pauseAnimations(); svg.setCurrentTime(T)`, shows the state at T for `<animate>` of `stroke-dashoffset` on a path inside a `<mask>`, of `fill` (linear in sRGB: #00ff00→#0000ff at half time reads (0,128,128)), of `opacity` (255/128/0 at 0/2/4 s), of feGaussianBlur `stdDeviation` in a `userSpaceOnUse` filter, and nested `<animateTransform>` of `translate`, `rotate`, `scale` (two values) and `skewX`; both browsers agree on every pixel checked.

## Design

### Files

- `tools/logo/logo_anim.py`: add `SMIL_RATE_HZ`, `smil_sample_times()`, `smil_tracks()`, `anim_svg()`.
- `tools/logo/make_logo_anim.py`: with no mode flag it writes the two outputs; `--check` exits 1 when one differs (prints `stale: <path> (run tools/logo/make_logo_anim.py)` like `make_logo.py`), 0 otherwise.
- Generated, committed: `docs/art/logo/unbound_anim.svg` (`anim_svg()` plus a trailing newline) and `src/unbound/serve/logo_anim_svg.hpp`: the line `// Generated by tools/logo/make_logo_anim.py -- do not edit by hand.`, `#pragma once`, namespace `unbound`, and `make_logo.constant("The animated unbound shield mark (SMIL) as an inline SVG document.", "k_logo_anim_svg", anim_svg())`.
- `tools/logo/BUILD.bazel`: `py_test` `make_logo_anim_check_test` (srcs `make_logo.py`, `logo_anim.py`, `make_logo_anim.py`; main `make_logo_anim.py`; args `["--check"]`; data `//docs/art/logo:unbound_anim.svg`, `//src/unbound/serve:logo_anim_svg.hpp`, `//src/unbound/world:team_palette.hpp`; `legacy_create_init = False`; Linux only like its neighbours).
- `docs/art/logo/BUILD.bazel`: add `unbound_anim.svg` to the exports. `src/unbound/serve/BUILD.bazel`: add `logo_anim_svg.hpp` to `:serve` `srcs` (with the "Generated by tools/logo/make_logo_anim.py" comment) and to the `exports_files` list.
- `src/unbound/serve/config_server.cpp`: `#include "src/unbound/serve/logo_anim_svg.hpp"`; the first `svg_markers` entry becomes `{"<!--__LOGO_ANIM_SVG__-->", k_logo_anim_svg}` (array size stays 7); the comment above `pageHtml()` names the animated mark (`logo_anim_svg.hpp`) and the wordmark and icons (`logo_svg.hpp`).
- `src/unbound/serve/config_page/config_page.html`: markup, CSS, script below.
- No new C++ dependency edge (a private generated header of `:serve`, like `logo_svg.hpp`).

### The animated SVG

Sampling (engineering choices): sample times are `k / SMIL_RATE_HZ` for every k with `k / SMIL_RATE_HZ <= DURATION_S`, plus every beat start and end and every `pulse_peaks()` time, sorted, duplicates within 1e-9 s removed. `SMIL_RATE_HZ = 30`.

Tracks: for every actor in `ACTOR_IDS`, the attributes `opacity`, `translate` (x, y), `rotate` (deg), `skewX` (skew), `scale` (sx, sy), and one `dash<i>` per piece of its draw order (the dashoffset of part 1's drawing rule); the shield also has `fill` (its fill opacity, which is the shield actor's `opacity`; the shield's `opacity` track is 1 throughout) and its edge as `dash0`; one global `glow` track (the RGB of `glow_rgb`). Each track's keys are reduced greedily: from the last kept sample, extend as far as linear interpolation from it reproduces every skipped sample within the attribute's tolerance (positions 0.05, angles 0.1°, scale 0.005, opacity 0.004, dashoffset 0.05, glow 1 per channel), keep the last sample that still did, repeat; the first and last samples are always kept.

Structure (ids prefixed `anim-`): root `<svg xmlns="http://www.w3.org/2000/svg" viewBox="<view_box()>" role="img" aria-label="unbound" data-duration-s="<f(DURATION_S)>">`; `<defs>` holds the glow filter `anim-glow` (part 1's filter, `filterUnits="userSpaceOnUse"`, view-box region), the U's clip path, and per actor a mask `anim-<actor>-m` (`maskUnits="userSpaceOnUse"`, view-box region) holding four nested groups, outermost first, with `transform` `translate(...)`, `rotate(...)`, `skewX(...)`, `scale(...)` around the actor's strokes as in `frame_svg` (outer white, inner black, each piece's path with its static `stroke-dasharray`). The body holds, per actor in `ACTOR_IDS` order, `<g id="anim-<actor>" opacity="...">` containing `<g filter="url(#anim-glow)">` with the view-box rect in the glow colour masked by `anim-<actor>-m`; the shield's group also holds its black fill path (with the `fill` track as its `opacity`) behind the edge.

Animation elements: a track with more than one distinct key value becomes an element with `id="anim-<actor>-<attribute>"` (glow: `anim-<actor>-glow` on each actor's rect; dashes: `anim-<actor>-dash<i>o` on the outer and `anim-<actor>-dash<i>i` on the inner path; shield fill: `anim-shield-fill`): `<animateTransform attributeName="transform" type="translate|rotate|skewX|scale">` on its group, or `<animate attributeName="opacity|stroke-dashoffset|fill">`, each with `begin="0s"`, `dur="<f(DURATION_S)>s"`, `fill="freeze"`, `calcMode="linear"`, `keyTimes` (key time / `DURATION_S`, four decimals, first `0`, last `1`, strictly increasing) and `values` (numbers with `make_logo.f()`, pairs space-separated, colours `#rrggbb`, separated by `;`). A track with one distinct value gets no element. Every static attribute holds the value at `DURATION_S`, so a viewer without SMIL (rsvg, image previews) shows the settled logo.

Size budget: `anim_svg()` at most 300 000 bytes UTF-8. If it is exceeded at the tolerances above, lower `SMIL_RATE_HZ` to 20; no other knob.

### The home page

- Markup line 182 becomes `<div class="page" id="page-home"><div id="home-mark" title="click to skip"><!--__LOGO_ANIM_SVG__--></div></div>`.
- CSS: `#home-mark { width:min(92%, 820px); margin:2em auto 0 auto; cursor:pointer; }`; `#home-mark svg` unchanged. At 820 px the 16:9 view is 461 px high and the shield takes 0.8 of it, 369 px, about the static mark's 368 px today (260 px × 296.77 / 210); with the top bar, the box ends near 560 px, inside a 720 px window.
- Script (next to `showPage`, each function with a leading `//` comment as the page does):
  - `homeLogo()`: `document.querySelector('#home-mark svg')`.
  - `settleHomeLogo()`: `pauseAnimations()`, `setCurrentTime(parseFloat(svg.dataset.durationS))`.
  - `playHomeLogo()`: with `matchMedia('(prefers-reduced-motion: reduce)').matches` → `settleHomeLogo()`; otherwise `setCurrentTime(0)`, `unpauseAnimations()`.
  - `pauseHomeLogo()`: `pauseAnimations()`.
  - `showPage` ends with `if (page === 'home') playHomeLogo(); else pauseHomeLogo();`; `#home-mark`'s `onclick` is `settleHomeLogo`. Each function returns at once when `homeLogo()` is null.

### Public API sketch

`tools/logo/logo_anim.py` (additions):

```python
SMIL_RATE_HZ = 30

def smil_sample_times() -> tuple[float, ...]:
    r"""\brief The times the animated SVG samples scene(): k / SMIL_RATE_HZ up to DURATION_S, every
    beat start and end and every pulse_peaks() time, sorted, duplicates within 1e-9 removed.
    \detail Starts at 0 and ends at DURATION_S."""

def smil_tracks() -> dict[tuple[str, str], tuple[tuple[float, object], ...]]:
    r"""\brief The animated SVG's keyframes: (actor id or "*", attribute) to (time, value) keys.
    \detail Attributes per actor: "opacity", "translate" (x, y), "rotate", "skewX", "scale" (sx, sy),
    "dash<i>" per piece of its draw order, and for "shield" also "fill"; ("*", "glow") holds (r, g, b).
    Keys are a subset of smil_sample_times() containing its first and last time; for every sample
    time, linear interpolation of the keys equals scene() (or glow_rgb()) within the attribute's
    tolerance: positions 0.05, angles 0.1, scale 0.005, opacity 0.004, dashoffset 0.05, glow 1 per
    channel."""

def anim_svg() -> str:
    r"""\brief The animated shield mark as one SVG document (SMIL), DURATION_S long, frozen at its end.
    \detail Root: viewBox = view_box(), role="img", aria-label="unbound", data-duration-s =
    f(DURATION_S); every id starts with "anim-"; every <filter> has filterUnits="userSpaceOnUse".
    A track of smil_tracks() with more than one distinct value is one element with id
    "anim-<actor>-<attribute>" ("anim-<actor>-glow" per actor for ("*", "glow"); "anim-<actor>-dash<i>o"
    and "...i" for the outer and inner stroke), begin="0s", dur="<f(DURATION_S)>s", fill="freeze",
    calcMode="linear", keyTimes = key time / DURATION_S with four decimals (first "0", last "1",
    strictly increasing) and values written with make_logo.f() (pairs "a b", colours "#rrggbb"),
    as many values as keyTimes; a single-valued track has no element. Static attributes hold the
    values at DURATION_S. At most 300000 bytes."""
```

`tools/logo/make_logo_anim.py` (additions):

```python
def outputs() -> dict[pathlib.Path, str]:
    r"""\brief The two generated files and their contents: docs/art/logo/unbound_anim.svg (anim_svg()
    and a newline) and src/unbound/serve/logo_anim_svg.hpp (the generated-file line, #pragma once,
    namespace unbound, k_logo_anim_svg through make_logo.constant)."""
```

`main` gains: no mode flag writes `outputs()` and returns 0; `--check` returns 1 and prints `stale: <path> (run tools/logo/make_logo_anim.py)` per stale or missing file, else 0.

### Blast radius

- `src/unbound/serve/logo_anim_svg.hpp` (new, private src of `//src/unbound/serve:serve`): `rdeps(//..., //src/unbound/serve:serve)` = 11 targets (the client, launcher, dist bundles and their tests); the header itself adds `:config_server_test` and the check test.
- `config_page.html` → `:config_page` genrule → `:serve` (same 11).
- `config_server.cpp`: `:serve` only. No header the tree includes changes.
- Size: 9 files (2 Python edits, 2 generated, 3 BUILD, 1 C++, 1 HTML), 3 packages (`tools/logo`, `serve`, `docs/art/logo`), about 40-60 coder turns. The check test computes about 340 scenes; expected under 10 s.

### Derived data

- `docs/art/logo/unbound_anim.svg` and `src/unbound/serve/logo_anim_svg.hpp` are generated from `logo_anim.py`, `make_logo.py` and `team_palette.hpp`; any later change to the timeline, the logo rules or the faction effect colours must rerun `python3 tools/logo/make_logo_anim.py`, which `make_logo_anim_check_test` enforces. In scope.
- The static `k_logo_mark_svg` stays in `logo_svg.hpp` (the info page reads it); `make_logo.py` outputs unchanged.
- No snapshot, kernel or map data.

## Acceptance criteria

- `python3 tools/logo/make_logo_anim.py` writes both outputs; `python3 tools/logo/make_logo_anim.py --check` exits 0 on the committed tree; `//tools/logo:make_logo_anim_check_test` passes.
- `docs/art/logo/unbound_anim.svg` is at most 300 000 bytes, opens in Chromium and Firefox as an 11 s animation ending on the settled mark.
- The served page contains no `<!--__LOGO_MARK_SVG__-->` or `<!--__LOGO_ANIM_SVG__-->` marker; `page-home` holds exactly one `<svg` with `aria-label="unbound"` (the existing test unchanged and passing), and that SVG carries `data-duration-s` and `<animate`.
- `config_page.html` holds `playHomeLogo`, `settleHomeLogo`, `pauseHomeLogo`, the `prefers-reduced-motion` query and the `showPage` hook as described.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

The tester extends `tools/logo/logo_anim_test.py` (data gains nothing new) and `src/unbound/serve/config_server_test.cc`.

- `smil_sample_times()`: sorted strictly increasing; first 0, last `DURATION_S`; contains every beat start and end and every `pulse_peaks()` time; contains `k / SMIL_RATE_HZ` for k = 0 and the largest k within `DURATION_S`.
- `smil_tracks()`: keys exist for every actor in `ACTOR_IDS` with `opacity`, `translate`, `rotate`, `skewX`, `scale`, plus `("shield", "fill")` and `("*", "glow")`; every track's times are a subset of `smil_sample_times()` with its first and last; for every sample time and track, linear interpolation of the keys matches `scene(t)` / `glow_rgb(t)` within the documented tolerance; the values at `DURATION_S` equal `scene(DURATION_S)` (each letter's `translate`/`rotate` = `final_pose`).
- `anim_svg()`: well-formed XML; root `viewBox` equals `view_box()` written with `f()`, `role="img"`, `aria-label="unbound"`, `data-duration-s` = `f(DURATION_S)`; every id starts with `anim-`; every `<filter>` has `filterUnits="userSpaceOnUse"`; every `<animate>`/`<animateTransform>` has `begin="0s"`, `dur` = `f(DURATION_S)` + `s`, `fill="freeze"`, `calcMode="linear"`, `keyTimes` first `0`, last `1`, strictly increasing, and as many `values` as `keyTimes`; for a sample of tracks (`letter-u` `dash0`, `capsule` `translate`, `letter-U` `translate`, `shield` `fill`, `letter-o` `glow`), the element with the documented id carries the track's keys (times to 4 decimals, values to `f()` precision); a single-valued track (e.g. `letter-o` `skewX`) has no element; `len(anim_svg().encode()) <= 300000`.
- `outputs()`: two paths, ending in `docs/art/logo/unbound_anim.svg` and `src/unbound/serve/logo_anim_svg.hpp`; the header text contains `k_logo_anim_svg`, `#pragma once` and the generated-file line, and its raw string equals `anim_svg()` (stripped of the trailing newline).
- `main`: `--check` on the committed tree returns 0; with an output path patched to a temp file holding other text it returns 1 and prints `stale:`.
- `config_server_test.cc`: the served page contains neither marker; the `aria-label="unbound"` SVG inside `page-home` has `data-duration-s=` and contains `<animate`; the existing `PageHasExactlyOneLogoMarkInsideTheHomePage` stays as it is.
- Smoke scenario: the check test itself (`make_logo_anim.py --check` through Bazel, the path the merge gate runs) plus the config server test fetching `/` from a running server.
- Do not test: `SMIL_RATE_HZ`'s value, key counts, the exact bytes of the SVG beyond the documented shape, CSS sizes, or the page script's behaviour (not parsed by any test; ISSUE 26-10-28-03).

## Playtest steps

`P-CFG-48` Animated logo on the configure page: `./play --configure`, in Chromium and in Firefox, at window sizes 1280x720 and 1920x1080.
- Click the wordmark (top left): the home page plays the logo animation from the start (disc, ski, grapple, flag punt, bounce and reach, wallrun, U on thrusters, shield, crimson-teal-yellow pulse) and ends on the settled green shield, the same as the video (`P-VIS-11`).
- Click into another section and back to the wordmark: it plays again from the start.
- Click on the animation mid-way: it jumps to the settled shield at once.
- Reduced motion (Chromium DevTools → Rendering → "Emulate CSS media feature prefers-reduced-motion: reduce"; Firefox `about:config` `ui.prefersReducedMotion` = 1): clicking the wordmark shows the settled shield without motion.
- Correct: the 16:9 box is centred, the settled shield about as tall as the old mark, no scroll bar at 1280x720, props enter from beyond the box's edge (clipped at it), animation smooth at 60 Hz.
- Wrong: the old static mark; a frozen first frame (empty box) on opening home; the animation restarting on its own while home stays open; stutter or layout jumps.
- Over-corrected: the box so large that the home page scrolls at 1280x720.

## Sequencing

1. `logo_anim.py`: `SMIL_RATE_HZ`, `smil_sample_times`, `smil_tracks`, `anim_svg`.
2. `make_logo_anim.py`: `outputs()`, default write mode and `--check`; run it to create `docs/art/logo/unbound_anim.svg` and `src/unbound/serve/logo_anim_svg.hpp`; `docs/art/logo/BUILD.bazel` export; `src/unbound/serve/BUILD.bazel` `exports_files` entry (not yet in `:serve` srcs); `tools/logo/BUILD.bazel` `make_logo_anim_check_test`. Tree green.
3. `src/unbound/serve/BUILD.bazel` `:serve` srcs, `config_server.cpp` include, marker entry and comment, and `config_page.html` markup in one commit (the marker and its filler change together, so the page never shows a raw marker).
4. `config_page.html` CSS and script.

Runs in parallel with plans that touch neither `tools/logo/` nor `src/unbound/serve/`; conflicts with any plan editing `config_page.html` or `config_server.cpp` (merge order, not design).

## Out of scope / follow-ups

- The info page's home mark (`info_page/make_info_page.py` reads `k_logo_mark_svg`): animate it the same way.
- A replay button on the home page.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (none here beyond part 1's).
- [x] Every number has a source: 30 Hz and the tolerances are engineering choices; 820 px → 461 px → 369 px recomputed from 16:9 and `MARK_SHARE` 0.8; the old mark's 368 px from 260 × 296.77 / 210; 11 targets from `bazel query 'rdeps(//..., //src/unbound/serve:serve)'`.
- [x] Every "Current state" claim cited from the code read (line numbers above) or probes logo-anim-1/2.
- [x] Browser SMIL behaviour carries probe results (logo-anim-1, logo-anim-2, BASE 040d190; sanity lines passed: the round-2 sanity reproduced round 1's (0,128,128)); derived data listed.
- [x] P-CFG-48 free; ISSUE 26-10-28-03 exists; no scene shots; no "with tests" in coder steps.
- [x] No new C++ dependency edge; no include cycle.
- [x] Blast radius filled in; no shared header edited; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
