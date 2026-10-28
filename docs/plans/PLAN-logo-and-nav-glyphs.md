# PLAN-logo-and-nav-glyphs: logo spacing, fitted glowing shield, glyph wordmark and nav icons

Status: in-progress
Pair: normal
Backlog source: none; the developer's request in the planning session, quoted:
> * the symbols in the navigation shall be made from self-drawn svg graphics in the style of the logo's text
> * the logo text on the left should be the letters from the logo svg
> * the logo's text in u-form (on the shield) shall be scrutinized to yield the same distance between letters (the capital U and the last d seem differently high in their lowest. In general, the first priority should be the circle centers being aligned (together with the same thickness, this should yield the main result. then, it is clear that the tilted u may look closer to the central o than the b, this might be mitigated in parts by making the overall shape of the u thinner. The distance does not need to be perfect, but it should be a bit better than now. Finally, for the logo: the shield should mirror the U shape better (currently it is thinner, [...] now the u gets thinner again, and the shield may need adaptation (or not, if we arive at the same width to height ratio as initially). In any case, also give its outline the glow of the letters. Once the shape of the U is finalized, re-visit the stylized capitual U letter such that the angles and positions of the spikes match the overal logos.

Concept sources: none (no `guidance/` row covers the logo or the panel's navigation; `unbound - menus.csv` mentions clan logos only, which this plan does not touch). No deviation applies.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Developer decisions (planning session): shield keeps its heater form and is fitted to the lettering; capital U spikes follow the b–d line in angle and position; nav icons take the button's text colour (record stays red); on the info page only the wordmark changes, its text tabs stay.

## Goal

The logo is the project's face on the browser panel and the info page. Today its lettering is uneven: the capital U's bowl is wider and sits lower than d's, and u crowds o. The shield is narrower than the lettering it frames, and its edge has no glow. The panel's top bar mixes a CSS-italic "Unbound" with Unicode symbols that render differently per platform. This plan fixes the lettering geometry, fits the shield to it, and draws the top bar's wordmark and the five section icons from the logo's own glyph style. TARGET.md's front end then carries one visual identity.

## Scope

- In:
  1. Capital U bowl the same diameter as the lowercase bowls (`CAP_W = W`), so U's and d's bowl centres and lowest bowl points are level.
  2. Narrower letter path, three arc-length steps, u turned as b's mirror image; neighbour gaps more even than today (bounds below).
  3. Shield fitted to the lettering, with one margin at the sides and along the bottom curves, sides ending where the letter path's arms turn into its half circle, and a fixed gap above the capital U. Its edge glows like a letter outline.
  4. Capital U spikes re-derived from the b–d line (angle, positions, apex gap).
  5. Generator emits a word-only SVG and five icon SVGs; every generated SVG prefixes its ids.
  6. Panel top bar: wordmark and five section buttons show the generated SVGs; info page wordmark shows the generated word.
  7. `tools/logo` Bazel package: `--check` test and a contract test of the generator.
- Out (non-goals, follow-ups):
  - Info page tab icons (decided: tabs stay text).
  - A favicon, an in-game (ImGui) logo, a logo in the game window title.
  - Parsing the embedded page scripts (issue 26-10-28-03 stays open).
  - Any change to colours of the panel other than the icon rules below.

## Current state

- `tools/logo/make_logo.py` (not in Bazel, no tests; run by hand) writes `docs/art/logo/unbound_logo.svg` (shield + word), `docs/art/logo/unbound_mark.svg` (shield), `src/unbound/serve/logo_svg.hpp` (`k_logo_svg`, `k_logo_mark_svg`). `--check` exits 1 when an output is stale. `ROOT` uses `Path(__file__).resolve()`.
  - Constants: `W = 30`, `STROKE = 8`, `OUTLINE = 1.7`, `ASCENDER = 1.75 W`, `CAP_W = 1.15 W`, `CAP_LEFT = 1.85 W`, `CAP_RIGHT_DROP = 0.38 W`, shield `200 x 300` (`SHIELD_SLANT 34`, `SHIELD_SAG 14`, `SHIELD_SIDE 170`), path `PATH_LEFT_X 38`, `PATH_RIGHT_X 162`, `PATH_BOTTOM_Y 232`, `PATH_STEP_CURVE 50`, `PATH_STEP_ARM 48`.
  - `shield_layout()` places U at arc length −(50+2·48), n1 −(50+48), b −50, o 0, u +50 (turned to the path tangent), n2, d. b is turned so its stem points at d, and d is turned the opposite way.
  - Every SVG uses the fixed ids `logo-glow`, `logo-s-u0`, `logo-s-m`, `logo-w-*`.
  - Measured today: neighbour gaps (clear distance between stroke outlines, units) o–b 10.7, o–u 7.0, b–n1 6.3, u–n2 5.5, n1–U 7.8, n2–d 10.0 → (max−min)/mean 0.66, o–u/o–b 0.66. U's bowl bottom is 2.25 units below d's. Shield margin to the lettering is 16.8–19.0 at the sides and 17.8 along the bottom curves. The straight sides end at y 170 = the path circle's centre. The capital U's top is about 70 units below the top edge.
- `src/unbound/serve/config_server.cpp` `pageHtml()` replaces `<!--__LOGO_MARK_SVG__-->` in `config_page/config_page.html` with `k_logo_mark_svg` (the home page mark).
- `src/unbound/serve/info_page/make_info_page.py` `logo_svg()` extracts `k_logo_svg` by name from `logo_svg.hpp` for `<!--__LOGO_SVG__-->` (landing). `fill()` fails on an unknown or leftover marker.
- `config_page.html` lines 11–15 and 23–25 (`.wordmark` gradient text, `.rec-dot`, `.info-i`), lines 90–98 (top bar: `nav-home` text "Unbound", buttons with `&#9654;`, `&#9679;`, `&#9881;`, `&#9876;`, circled `i`). `info_page.html` lines 28–32 (`.wordmark`), 195 (`html.embedded .wordmark { display:none; }`), 201 (wordmark link).
- Contract: `src/unbound/serve/config_server.hpp` GET / "Navigation" paragraph (lines ~98–110) and GET /info paragraph (lines ~119–130). Tests in `config_server_test.cc` (top bar order, section button attributes, the single `aria-label="unbound"` svg inside `page-home`, `html.embedded .wordmark`).
- STATUS.md "Browser panel" line; PLAYTEST P-CFG-21 (configure navigation, mentions the "Unbound" wordmark and colour-emoji symbols). Issue 26-10-28-03 (page scripts unparsed) is related but not touched.
- Neither page template repeats an `id` value today.

## Design

All geometry stays in `tools/logo/make_logo.py`, a stdlib-only script; outputs stay committed and generated. No C++ module boundary changes; `serve` gains only new markers. `scripts/depgraph.py` sees only cc rules, so the new py_tests add no dependency edge. No sim, threads, config keys, bindings or wire format involved.

### 1. Letter geometry (`make_logo.py`)

| Constant | New | Source |
|---|---|---|
| `CAP_W` | `W` | developer: same thickness and circle centres as d → same lowest bowl point |
| `CAP_RIGHT_DROP` | removed (derived, section 3) | developer: spikes follow the b–d line |
| `PATH_LEFT_X`, `PATH_RIGHT_X` | 42, 158 (half width 58) | developer: thinner U; planning sweep |
| `PATH_BOTTOM_Y` | 232 (unchanged) | |
| `PATH_STEP_CURVE` | 51 (o → b, o → u) | planning sweep |
| `PATH_STEP_ARM` | 56 (b → n1, u → n2) | planning sweep |
| `PATH_STEP_TOP` | 50, new (n1 → U, n2 → d) | planning sweep |

- Arc lengths: o 0; b −S_c, u +S_c; n1 −(S_c+S_a), n2 +(S_c+S_a); U −(S_c+S_a+S_t), d +(S_c+S_a+S_t).
- Turns: U 0 (upright, bowl centre on its path point, as now); o 0; n1, n2 path tangent (as now); b `ang = atan2(dx−bx, −(dy−by))` (as now); d `ang + 180` (as now); **u `−ang`** (mirror image of b about the shield's vertical axis; was the path tangent).
- The sweep's expected result, for the coder's self-check only (not to be tested): gaps o–b 11.4, o–u 8.5, b–n1 8.8, u–n2 11.3, n1–U 12.0, n2–d 12.0 → spread 0.33, o–u/o–b 0.75; b–d angle ≈ 44.9°.
- Spacing contract (goes into the module docstring; the tester pins these bounds): with gaps measured as the minimum distance between two glyphs' centre-line samples minus `STROKE`, over the pairs (o,b), (o,u), (b,n1), (u,n2), (n1,U), (n2,d): every gap ≥ 5.5, (max − min)/mean ≤ 0.40, gap(o,u)/gap(o,b) ≥ 0.72. Today's values are 0.66 and 0.66; the developer asked for "a bit better than now".

### 2. Shield fitted to the lettering

New constants: `SHIELD_MARGIN = 18.0` (today's shield keeps 16.8–19.0 units at the sides and 17.8 along the bottom curves; the rule keeps that margin for the narrower lettering). `SHIELD_TOP_GAP = 45.0` (engineering choice from the planning render: w/h 0.70, near today's 0.67; today's gap of about 70 leaves a tall empty field over the narrower lettering). `SHIELD_SLOPE = 34/200` (today's slant per width, also the cut of the capital U's left leg). `SHIELD_SAG_PER_WIDTH = 14/200`. Bottom-curve control fractions 0.62, 0.48, 0.28 of the half width (today's 62/48/28 at half width 100). `SHIELD_W`, `SHIELD_SLANT`, `SHIELD_SAG`, `SHIELD_SIDE`, `SHIELD_H` go.

`shield_geometry()` computes, with `cx = (PATH_LEFT_X + PATH_RIGHT_X)/2` and the lettering samples `P` (all `glyph_points` of `shield_layout()`):
- half width `hs = max(|x − cx| for x in P) + STROKE/2 + SHIELD_MARGIN`; `left = cx − hs`, `right = cx + hs`; `width = 2 hs`.
- `side_end = PATH_BOTTOM_Y − (PATH_RIGHT_X − PATH_LEFT_X)/2` (the path circle's centre y).
- Top edge: quadratic from `(left, top_left)` via `(cx, top_left + slant/2 + 2 sag)` to `(right, top_left + slant)`, `slant = SHIELD_SLOPE·width`, `sag = SHIELD_SAG_PER_WIDTH·width`. Its x is linear in t. `top_left` is solved so that at `x_U` (the capital U's left-leg centre line) the edge lies `SHIELD_TOP_GAP` above that leg's top centre `y_U_top` (U baseline − `CAP_LEFT`). With `t = (x_U − left)/width`: `top_left = y_U_top − SHIELD_TOP_GAP − (2t(1−t)(slant/2 + 2 sag) + t² slant)`.
- Sides: straight from the top edge's ends down to `side_end`.
- Bottom: right curve cubic `(right, side_end)`, `(right, side_end + 0.62 hs)`, `(cx + 0.48 hs, tip − 0.28 hs)`, `(cx, tip)`; left curve its mirror. `tip` = the smallest y, by bisection between `side_end + hs` and `side_end + 4 hs` to 0.05 units, for which every bottom-curve sample is at least `SHIELD_MARGIN + STROKE/2` from every lettering sample. Samples are no more than 0.5 units apart.
- `shield_path()` builds the outline from these numbers (same command structure as today: M, Q, L, C, C, Z).
- Edge glow: after the black fill and before the lettering, the shield path is stroked in `GLOW`, width `2·OUTLINE`, clipped to the shield path (clipPath `<prefix>-shield-clip`), inside the glow filter group. The visible band is one letter-outline wide.
- `svg()` derives the viewBox from `left, top_left, right, tip` plus today's 10-unit margin. With the word, the word is centred on `cx` at baseline `tip + 24 + CAP_LEFT` and widens the viewBox as today.

### 3. Capital U spikes (`cap_u_spikes()`, used by `cap_u_outline()`)

Letter space: baseline y = 0, left leg centre line x = 0, `h = STROKE/2`, `cr = CAP_W/2`.
- Axis `a` = unit vector from d's centre to b's centre (`letter_centres()`), pointing down-left.
- Left spike: base on the left leg's inner side `x = h`, `half_base = 0.6·STROKE` (unchanged). Lower base corner `base_l_low = (h, −cr)`, where the leg meets the inner bowl arc. Upper corner `base_l_high = (h, −cr − 2 half_base)`. Base centre `bc = (h, −cr − half_base)`, which lies on the axis.
- `corner` (the right leg's outer top corner) = `bc − a·(CAP_W/(−a_x))`, the axis point at `x = CAP_W + h`. The right leg ends there; the left leg's top stays at `−CAP_LEFT`, cut along `SHIELD_SLOPE`.
- `cross_r = corner + a·(STROKE/(−a_x))` (axis meets the right leg's inner side `x = CAP_W − h`). `span = (CAP_W − STROKE)/(−a_x)` (axis length between the inner sides).
- `D = |b − d|` (centres), stem-tip gap `g = D − 2(ASCENDER − R + STROKE/2)`, `frac = g/D`. `spike_len = span·(1 − frac)/2`.
- `apex_r = cross_r + a·spike_len`; `apex_l = bc − a·spike_len`; right spike lower edge returns to `base_r = (CAP_W − h, cross_r.y + 1.25·STROKE)` (unchanged rule).
- Outline order as today: left-leg top outer → outer bowl → `corner` → `apex_r` → `base_r` → inner bowl → `base_l_low` → `apex_l` → `base_l_high` → left-leg top inner → Z.
- `cap_u_spikes()` exits with an error (`sys.exit` naming the violated rule) when `frac ≤ 0` or `corner.y ≤ −CAP_LEFT`. Expected with section 1: axis ≈ 44.9° from vertical, `frac` ≈ 0.43, right leg ≈ 0.19 W lower than the left (today 0.38 W), `spike_len` ≈ 8.9.

### 4. Ids, word and icons

- Every SVG the module emits takes an id prefix; every `id` in it starts with `<prefix>-`, including the filter (`<prefix>-glow`, replacing `logo-glow`). Prefixes: full logo `logo`, mark `mark`, word `word`, icons `icon-<name>`. Each SVG appears at most once per page, so no page repeats an id.
- `SMALL_OUTLINE = 2.2` (engineering choice: the outline shows about 1 CSS px at the top-bar sizes below, where 1.7 falls under 1 px). `SMALL_MARGIN = 5.0` (viewBox margin for the glow).
- `word_svg()`: "Unbound" from `word_layout()` (same glyphs and spacing as the logo's word), outline `SMALL_OUTLINE`, fill `GLOW`, glow filter. viewBox = glyph bounds + `SMALL_MARGIN`. Root `<svg>` has `aria-hidden="true"` and `focusable="false"`, no `role`, no `aria-label`.
- `icon_svg(name)`, `name` in `ICON_NAMES = ("play", "record", "settings", "loadouts", "info")`. Each icon is drawn like a letter: centre lines stroked `STROKE` with round caps and joins, the outer stroke minus the inner (`STROKE − 2·SMALL_OUTLINE`) as the mask, a rect with `fill="currentColor"` through it, and the glow filter. viewBox `-24 -24 48 48`, root attributes as for the word. Centre lines, icon units, y down:
  - play: `M -8 -14 L 14 0 L -8 14 Z`
  - record: a circle of radius `R` at the origin, plus a dot (`M 0 0 l 0 0.01`)
  - settings: a circle of radius 8, plus six spokes from radius 8 to 15 at 30° + k·60°
  - loadouts: blades `M -14 14 L 14 -14` and `M 14 14 L -14 -14`; guards `M -13.5 6.5 L -6.5 13.5` and `M 13.5 6.5 L 6.5 13.5`
  - info: stem `M 0 15 L 0 -1`, dot `M 0 -14 l 0 0.01`
- `header()` emits, in this order, each with a one-line `/// \brief`: `k_logo_svg`, `k_logo_mark_svg`, `k_logo_word_svg`, `k_icon_play_svg`, `k_icon_record_svg`, `k_icon_settings_svg`, `k_icon_loadouts_svg`, `k_icon_info_svg`. `outputs()` keeps its three files.
- `ROOT = pathlib.Path(os.path.abspath(__file__)).parents[2]` (no `resolve()`, so a py_test reads its runfiles, as `maps/tutorial_source/gen_tutorial.py` does).

### 5. Pages

- `config_page.html`:
  - Markup: `<a id="nav-home" class="wordmark" href="#" aria-label="unbound, home"><!--__LOGO_WORD_SVG__--></a>`. Each section button's content becomes `<!--__ICON_PLAY_SVG__-->`, `<!--__ICON_RECORD_SVG__-->`, `<!--__ICON_SETTINGS_SVG__-->`, `<!--__ICON_LOADOUTS_SVG__-->`, `<!--__ICON_INFO_SVG__-->`; ids, `data-section`, `title` and `aria-label` stay unchanged.
  - CSS: `.wordmark { display:inline-flex; align-items:center; text-decoration:none; }`, `.wordmark svg { display:block; height:36px; width:auto; }`; the `.wordmark:hover` drop-shadow stays; the gradient-text rules go. `#sections button svg { display:block; width:24px; height:24px; }`, `#sections #nav-record, #sections #nav-record.active { color:#e05555; }`. `.rec-dot` and `.info-i` go (no other user).
- `config_server.cpp` `pageHtml()`: one table of `{marker, constant}` pairs (the existing mark marker plus the six new ones), each replaced once.
- `info_page.html`: wordmark link content `<!--__LOGO_WORD_SVG__-->`, the same two `.wordmark` CSS rules; `html.embedded .wordmark { display:none; }` stays.
- `make_info_page.py`: `logo_svg(hpp_path, name)` extracts the named constant; `build()` fills `LOGO_SVG` (`k_logo_svg`) and `LOGO_WORD_SVG` (`k_logo_word_svg`). `info_page`'s genrule needs no new input.

### 6. Bazel

- New `tools/logo/BUILD.bazel` (load `py_test` from `@rules_python//python:defs.bzl`; `legacy_create_init = False`; `target_compatible_with = ["@platforms//os:linux"]` as in `maps/tools/BUILD.bazel`):
  - `make_logo_check_test`: `srcs = ["make_logo.py"]`, `main = "make_logo.py"`, `args = ["--check"]`, data = the three outputs.
  - `make_logo_test`: `srcs = ["make_logo.py", "make_logo_test.py"]`, `main = "make_logo_test.py"`, data = the three outputs.
- New `docs/art/logo/BUILD.bazel`: `exports_files(["unbound_logo.svg", "unbound_mark.svg"], visibility = ["//tools/logo:__pkg__"])`. `src/unbound/serve/BUILD.bazel`: `exports_files(["logo_svg.hpp"], visibility = ["//tools/logo:__pkg__"])`.

### Public API sketch

C++ contract: replace these sentences in `src/unbound/serve/config_server.hpp`.

GET / "Navigation:" paragraph, the part from "Navigation:" to "`page-<name>`":
```cpp
//                                 Navigation: a top bar `topbar` holds, in this order, the
//                                 wordmark link `nav-home` (aria-label "unbound, home"; its
//                                 only content is one inline <svg> with aria-hidden="true"
//                                 drawing the word "Unbound" in the logo's glyphs, no text),
//                                 the section buttons `nav-play`, `nav-record`, `nav-settings`,
//                                 `nav-loadouts`, `nav-info` (each with a `data-section` of
//                                 play / record / settings / loadouts / info, a non-empty
//                                 `title` and `aria-label`, and as its only content one inline
//                                 <svg> with aria-hidden="true" in the logo's glyph style: no
//                                 text, no character reference), then `player-plate`. No `id`
//                                 value occurs twice in the served page, the inline SVGs' ids
//                                 included.
```
And in the same paragraph "the word logo is not on the page" becomes "the full logo (shield and word) is not on the page".

GET /info: append after "the bytes served are the same with or without the query.":
```cpp
//                                 The wordmark (class `wordmark`) holds one inline <svg> with
//                                 aria-hidden="true" drawing the word in the logo's glyphs and
//                                 no text. No `id` value occurs twice in the page.
```

Python contract (`tools/logo/make_logo.py`; docstrings in the repo's `r"""\brief ..."""` form, as in `scripts/depgraph.py`; the module docstring gains the spacing contract of Design §1 and the shield and spike rules in one paragraph each):

```python
LETTER_NAMES = ("U", "n1", "b", "o", "u", "n2", "d")
ICON_NAMES = ("play", "record", "settings", "loadouts", "info")

def letter_centres() -> dict[str, tuple[float, float, float]]:
    r"""\brief Centre and turn of each letter in the shield, keyed by LETTER_NAMES.
    \detail The centre is the bowl or arch centre (for U the bowl centre) in shield coordinates
    (SVG, y down); the turn is the glyph's rotation in degrees. Centres lie on the letter path
    (path_point) at arc lengths 0 (o), -/+PATH_STEP_CURVE (b, u), -/+(PATH_STEP_CURVE +
    PATH_STEP_ARM) (n1, n2), -/+(PATH_STEP_CURVE + PATH_STEP_ARM + PATH_STEP_TOP) (U, d). Turns:
    U and o 0; n1, n2 the path turn; b so that its stem points at d's centre; d that + 180; u
    minus b's turn. Mirror pairs (b,u), (n1,n2), (U,d) share a y."""

def shield_layout() -> list[tuple[str, str]]:
    r"""\brief (glyph letter, SVG transform) for the seven letters, in LETTER_NAMES order,
    placed at letter_centres()."""

def glyph_points(letter: str, transform: str) -> list[tuple[float, float]]:
    r"""\brief Samples, no more than 0.5 units apart, of the glyph's stroke centre line after
    `transform`.
    \pre letter is one of "o", "n", "u", "b", "d", "U"; anything else raises KeyError.
    \detail For "U" the centre line is the bowl (radius CAP_W/2) and both legs up to their
    tops (left: CAP_LEFT; right: the spike corner's y); the spikes are not sampled.
    The clear gap between two placed glyphs is the minimum sample distance minus STROKE."""

def cap_u_spikes() -> dict[str, tuple[float, float]]:
    r"""\brief The capital U's spike points in letter space (baseline y = 0, left leg centre
    line x = 0): "corner", "cross_r", "apex_r", "base_r", "base_l_low", "base_l_high", "apex_l".
    \detail The axis runs from "corner" through the left spike's base centre, parallel to the
    line from d's centre to b's centre. "base_l_low" is (STROKE/2, -CAP_W/2). "corner" has
    x = CAP_W + STROKE/2. |apex_r - apex_l| divided by the axis length between the legs'
    inner sides equals (D - 2*(ASCENDER - R + STROKE/2)) / D, D the b-d centre distance.
    Exits (SystemExit) when that fraction is not positive or the corner is not below the left
    leg's top."""

def shield_geometry() -> dict[str, float]:
    r"""\brief The fitted shield: "left", "right" (x of the straight sides), "top_left",
    "top_right" (y of the top edge's ends), "side_end" (y where the sides end), "tip" (y of the
    bottom point), "cx" (x of the axis).
    \detail Design: the nearer straight side is SHIELD_MARGIN from the lettering's stroke edge;
    the bottom curves keep at least SHIELD_MARGIN and, at the tip found by bisection, come
    within 0.05 units of it; side_end is the letter path's circle centre y; at the capital U's
    left-leg centre x the top edge is SHIELD_TOP_GAP above that leg's top centre."""

def shield_outline_points() -> list[tuple[float, float, str]]:
    r"""\brief Samples, no more than 0.5 units apart, of the shield outline, each tagged
    "top", "side" or "bottom"."""

def word_svg() -> str:
    r"""\brief "Unbound" set from the logo's glyphs as a standalone SVG for the top bars.
    \detail Root <svg> carries aria-hidden="true", no aria-label; ids prefixed "word-";
    outline SMALL_OUTLINE; colour GLOW."""

def icon_svg(name: str) -> str:
    r"""\brief One navigation icon drawn in the logo's glyph style.
    \pre name in ICON_NAMES; anything else raises KeyError.
    \detail viewBox "-24 -24 48 48"; root <svg> carries aria-hidden="true", no aria-label;
    ids prefixed "icon-<name>-"; the visible outline is filled with currentColor."""

def svg(with_word: bool) -> str:      # unchanged signature; ids prefixed "logo-" (True) / "mark-" (False)
def header(full: str, mark: str) -> str:   # emits the eight constants of Design §4
def outputs() -> dict[pathlib.Path, str]:  # unchanged: the three files
```

## Acceptance criteria

1. `letter_centres()["U"][1] == letter_centres()["d"][1]` and `CAP_W == W`: the capital U's and d's bowls have equal radius and level centres, so their lowest bowl points are level.
2. The spacing contract of Design §1 holds (all six gaps ≥ 5.5; spread ≤ 0.40; o–u/o–b ≥ 0.72).
3. Shield: the lettering lies inside it; the nearer straight side is `SHIELD_MARGIN` (±0.25) from the lettering's stroke edge; the bottom curves' minimum clearance is `SHIELD_MARGIN` (±0.25); the sides end at the path circle's centre y; the top edge sits `SHIELD_TOP_GAP` above the capital U's left-leg top at that leg's x.
4. The shield edge shows a glowing band one `OUTLINE` wide, in `GLOW`, inside the black fill.
5. Capital U: spike axis parallel to the d→b line (within 0.5°), `base_l_low = (STROKE/2, −CAP_W/2)`, apex-gap fraction equal to the b–d stem-tip fraction (within 0.01); the right leg ends below the left leg's top.
6. Every SVG the module emits has unique ids, all starting with its own prefix; no two emitted SVGs share an id.
7. `logo_svg.hpp` holds the eight constants in the Design §4 order; `make_logo.py --check` exits 0; the two `tools/logo` py_tests pass under `tools/run_tests.sh`.
8. GET /: `nav-home` and each of the five section buttons hold exactly one inline `<svg aria-hidden="true" …>` and no text or character reference; the top-bar order test and the single `aria-label="unbound"` mark test stay green; no `id` value occurs twice in the page.
9. GET /info and the standalone `info.html`: the wordmark holds the word SVG and no text; `html.embedded .wordmark` still hides it; no `id` value occurs twice.
10. At 1280x720 and 1920x1080 browser windows (zoom 100 %), the panel's top bar stays one line; the wordmark is 36 px tall, the icons 24 px; idle icons show the button grey, the active icon the active colour, and record stays red in every state.
11. Docs in code: `make_logo.py`'s module docstring describes the new rules (no history wording); `config_server.hpp` carries the Public API sketch text; the `serve` BUILD comment on `logo_svg.hpp` still names the generator.

## Test contract

Python (`tools/logo/make_logo_test.py`, unittest, imports the module; the tester writes it from the docstrings):
- `letter_centres()`: keys are exactly `LETTER_NAMES`. The mirror pairs (b,u), (n1,n2), (U,d) share y (abs < 1e-9) and lie symmetric about `shield_geometry()["cx"]`. u's turn is minus b's. o is the lowest centre.
- Spacing (via `shield_layout()` + `glyph_points()`): the three bounds of Design §1.
- `glyph_points`: every letter of "onubdU" returns a non-empty list with consecutive points ≤ 0.5 + 1e-9 apart along each stroke piece (pieces may jump). `glyph_points("x", …)` raises KeyError. An identity transform `"translate(0 0) rotate(0)"` on "o" gives points at distance `R` from `(R, −R)`.
- `cap_u_spikes()`: criterion 5; `apex_l` and `apex_r` lie strictly between the legs' inner sides; `corner[1] > −CAP_LEFT`.
- `shield_geometry()` / `shield_outline_points()`: criterion 3 using the tagged samples ("side" for the side margin, "bottom" for the bottom clearance). Every lettering sample is inside the outline polygon. `left < right`, `top_left < side_end < tip`.
- `word_svg()`, `icon_svg(name)` for every name in `ICON_NAMES`, `svg(True)`, `svg(False)`: each parses with `xml.etree.ElementTree`; the root has the documented `aria-hidden` / `aria-label` attributes; ids are unique and correctly prefixed; the id sets of all nine SVGs are pairwise disjoint. `icon_svg` output contains `currentColor`. `icon_svg("home")` raises KeyError.
- `outputs()`: three paths; the header text contains the eight constant names in order, and each constant's literal equals the matching function's output (`k_logo_svg` = `svg(True)` stripped, `k_logo_mark_svg` = `svg(False)` stripped, `k_logo_word_svg` = `word_svg()` stripped, `k_icon_<n>_svg` = `icon_svg(n)` stripped).
- `make_logo_check_test`: `--check` on the committed outputs exits 0.
- Precondition violations of `cap_u_spikes()` are not provoked: they need constant edits, and tests do not monkeypatch constants.

C++ (`src/unbound/serve/config_server_test.cc`, from the `config_server.hpp` text):
- GET /: for `nav-home` (up to `</a>`) and each `nav-<section>` button (up to `</button>`): the content holds exactly one `<svg`, whose start tag has `aria-hidden="true"` and no `aria-label="unbound"`; with that `<svg …</svg>` removed, only whitespace remains; no `&#`.
- GET /: every `id="…"` value in the served bytes is unique.
- GET /info: the element with class `wordmark` holds exactly one `<svg` with `aria-hidden="true"` and no other text; ids unique; the existing `html.embedded .wordmark` test stays.
- Existing tests stay green unchanged (top-bar order, section attributes, single mark inside `page-home`).

Smoke scenario: `tools/run_tests.sh` builds `logo_svg.hpp` into `serve`, and builds the info page from it through `make_info_page.py`. The C++ tests above then fetch GET / and GET /info from a live `ConfigServer`: the generated word and icons arrive in both pages with unique ids, and `make_logo_check_test` proves the committed header is what the generator writes.

Must not be tested: the values of `PATH_*`, `SHIELD_MARGIN`, `SHIELD_TOP_GAP`, `SMALL_OUTLINE` and the other constants; exact SVG bytes or coordinates; the icon centre-line geometry; colours other than the presence of `currentColor` in icons; CSS sizes (36 px / 24 px are playtest items).

## Playtest steps

The orchestrator adds these to PLAYTEST.md and rewords P-CFG-21 ("glyph wordmark at left"; "symbols render as colour emoji" becomes "an icon renders as text or emoji").

- P-CFG-22 Logo: open `bazel-bin/src/unbound/serve/info.html` in a browser at 1280x720 and at 1920x1080 (landing logo), and `./play --configure` → click the wordmark (home mark).
  - Correct: the capital U's bowl and d's bowl end at one height; u no longer sits visibly closer to o than b does; the shield's sides run parallel to the letter arms with about the same black margin as under b, o and u; the edge glows as a thin line like the letters; the capital U's two spikes point at each other along the same slant as the b and d stems, with a clear gap.
  - Wrong: U's bowl lower than d's, a spike touching the other leg or the other spike, the edge a thick solid bar.
  - Over-corrected: the shield so tight that the glow of b, u or the U touches the edge, or a large empty field above the U.
- P-CFG-23 Glyph navigation: `./play --configure` in a browser window at 1280x720, then 1920x1080, zoom 100 %.
  - Correct: the wordmark is the logo's word (capital U with spikes, outline letters, green glow); the five section icons (play triangle, record ring with dot, gear, crossed swords, i) are drawn in the same outline style. Idle icons are grey, the active one bright, record red in every state; tooltips still name each section; the bar stays one line. In the info section the embedded page shows no wordmark; the standalone `info.html` shows the glyph wordmark.
  - Wrong: emoji or text glyphs, solid-filled icons, outlines that vanish at 1280x720, a wrapped bar.
  - Over-corrected: icons glowing so much that neighbours blur into each other, or a wordmark taller than the player plate's row.

Screenshots for the art critic (into `generated/sv/logo-and-nav-glyphs/`):
- `rsvg-convert -w 700 -b '#14141e' -o generated/sv/logo-and-nav-glyphs/logo.png docs/art/logo/unbound_logo.svg`
- Start `./play --configure` (it prints `[config] launcher at <URL>`), then `chromium --headless=new --window-size=1280,720 --screenshot=generated/sv/logo-and-nav-glyphs/panel_720.png <URL>` and the same at `1920,1080`.
- `chromium --headless=new --window-size=1280,720 --screenshot=generated/sv/logo-and-nav-glyphs/info_720.png file://$PWD/bazel-bin/src/unbound/serve/info.html`

## Sequencing

Each step leaves `bazel build //...` and `tools/run_tests.sh` green. Steps 1–3 touch only `tools/logo/` and generated outputs; this plan touches `serve`, so it does not run in parallel with another plan that does.

1. `make_logo.py` geometry: Design §1 (constants, `PATH_STEP_TOP`, `letter_centres()`, the u turn, `glyph_points()`), §3 (`cap_u_spikes()`, `cap_u_outline()` from it, `CAP_RIGHT_DROP` removed), §2 (`shield_geometry()`, `shield_outline_points()`, `shield_path()`, edge glow, viewBox, word baseline), id prefixes for `svg()`, `ROOT` without `resolve()`, module docstring. Run `python3 tools/logo/make_logo.py`, then `--check`. Render both SVGs with `rsvg-convert` and compare against P-CFG-22 before committing. The header keeps its two constants, so `serve` builds unchanged.
2. `make_logo.py` word and icons: `SMALL_OUTLINE`, `SMALL_MARGIN`, `ICON_NAMES`, `word_svg()`, `icon_svg()`, `header()` with eight constants; regenerate. Unused `inline constexpr` constants do not break the build.
3. Bazel: `docs/art/logo/BUILD.bazel`, `exports_files` in `src/unbound/serve/BUILD.bazel`, `tools/logo/BUILD.bazel` with `make_logo_check_test`. (The tester adds `make_logo_test.py` and its target.) Run the merge gates (`scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check`, `python3 scripts/check_docs_refs.py --check`).
4. Pages: markers and CSS in `config_page.html`; marker table in `config_server.cpp`; marker and CSS in `info_page.html`; `logo_svg(hpp_path, name)` and `LOGO_WORD_SVG` in `make_info_page.py`; `config_server.hpp` contract text. Shoot the three screenshots above at both sizes.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer decision, today's measured shield, planning sweep, or a stated engineering choice).
- [x] No new dependency edge violates MAP.md; no include cycle (py_tests only; `serve` gains markers, no deps).
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

After landing (orchestrator): STATUS "Browser panel" line (glyph wordmark and icons); MAP entry for the `tools/logo` package and its tests; PLAYTEST P-CFG-21 rewording, P-CFG-22, P-CFG-23.
