# PLAN-advent-logo-fade: advent logo fades from a faction colour to the unbound green

Status: ready
Pair: low
Backlog source: developer request in the planning session (no backlog file); parent runway `docs/plans/PLAN-RUNWAY-advent-videos.md`, section "V2-asm and the series timing".
Concept sources: none (video tooling, no game rule). Colours come from `src/unbound/world/team_palette.hpp`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Today each advent video opens with a still logo in its own colour.
The developer wants the opening logo to **fade from a start colour to the unbound green**, with the start colours taken from the game's faction palette.
The order is CORE effect, CORE player, DEEP effect, DEEP player, MERC effect, MERC player, then the cycle repeats.
That ties every video's opening to a faction without leaving the brand green.

## Scope

- In:
  - `series.json` per video: `"logo_from"`, a palette token, replaces `"logo_color"`. The timing gains `logo_hold_ms` and `logo_fade_ms`.
  - `assemble.py`: renders two logo stills and joins them with a plain crossfade. The logo span on the timeline stays `logo_ms`, so the video length formula is unchanged.
  - `make_logo_anim.py --color` also accepts a palette token (`core.effect` … `merc.player`), resolved from `team_palette.hpp`.
  - `logo_anim.faction_colours`: the six effect and player colours read from the palette header.
  - `ASSEMBLY.md` documents the new keys, colours and still points.
- Out:
  - Titles and the ad card keep their mint colour. Whether they take the video's colour is a separate open question, already noted in P-REP-40.
  - No per-frame colour render: the crossfade of two stills is the fade.
  - No change to the 11 s animation, its committed SVG or header, or `glow_rgb`.
  - No fix for ISSUE 26-12-07-02 (lopsided fade through black) or 26-12-07-06 (series path not overridable).
  - Re-assembling `generated/advent/final/*.mp4` is a run after the merge, not a coder step.

## Current state

- `tools/capture/advent/assemble.py`:
  - `load_series` checks `timing` keys `TIMING_KEYS = ("logo_ms", "title_ms", "ad_ms", "fade_ms")`. The first three must be positive ints, and `0 <= fade_ms < min(logo_ms, title_ms, ad_ms)`.
  - Per video it requires `logo_color` (`#rrggbb` lowercase, `COLOR_RE`) and `titles`; `sections` is optional.
  - `build_edit` emits 8 clips. Clip 0 is `{"image": assets["logo"], "duration_ms": logo_ms}`; each later clip has `xfade_ms: fade_ms` and `transition: "black"`, or `xfade_ms: 0` and no transition when `fade_ms` is 0.
  - `main` renders `logo.png` with `[py, make_logo_anim.py, "--still", logo, "--color", logo_color]`.
  - `expected_length_ms = logo_ms + 3*title_ms + ad_ms + sections - 7*fade_ms`.
- `tools/capture/advent/series.json`:
  - timing is `logo_ms 2000, title_ms 1500, ad_ms 2500, fade_ms 300`;
  - the videos are 02 `#ffb347`, 03 `#5cc8ff`, 04 `#c77dff`, 05 `#ff5c8a`.
- `tools/logo/make_logo_anim.py`:
  - `--still OUT.png [--color HEX]` renders the finished logo (`frame_svg(DURATION_S, …, glow)`) on black.
  - `--color` recolours only the glowing elements, glow included.
  - Without `--color` the still is drawn in `make_logo.GLOW = "#8fd6a0"` (`glow_rgb(t)` returns GLOW for `t >= pulse.end`). That is the unbound green.
  - `parse_colour(text)` accepts `#rrggbb` or `rrggbb` in any case and raises `ValueError("not a colour: <text>")` for anything else.
- `tools/logo/logo_anim.py`:
  - `faction_effect_rgb(header_text)` reads the effect colours of MERC, CORE and DEEP from `team_palette.hpp`. For each faction it takes the second `Color{r,g,b,a}` after its anchor: `k_merc_colors\s*\{`, `case\s+1\s*:` or `case\s+2\s*:`.
  - `PALETTE_HEADER = m.ROOT / "src/unbound/world/team_palette.hpp"`.
- `src/unbound/world/team_palette.hpp`: `TeamColors{team, effect, player}`, so the second `Color` is effect and the third is player.
  - CORE: effect (53,182,164), player (85,205,235).
  - DEEP: effect (242,193,78), player (240,120,60).
  - MERC: effect (184,33,50), player (240,82,82).
- `tools/clip_edit/edit.py`:
  - `TRANSITIONS = ("fade", "black")`, and `transition` defaults to `"fade"` (ffmpeg `xfade=transition=fade`, a linear blend).
  - Rules: `xfade_ms` must be below both neighbouring clip lengths; a `transition` key needs `xfade_ms > 0`; clip 0 must have `xfade_ms` 0 (lines 128–151).
  - The timeline length is `sum(length_ms) - sum(xfade_ms)`.
- Tests: `tools/capture/advent/assemble_test.py` and `assemble_smoke_test.py` use `logo_color` and the 8-clip list. `tools/logo/logo_anim_test.py` has `ParseColour` and `Glow` and already carries `//src/unbound/world:team_palette.hpp` as data.
- Playtest: P-REP-40 says "amber logo 2 s". It goes stale with this plan (see Derived data).

## Design

Only Python tools are touched, in `tools/logo/` and `tools/capture/advent/`. There is no C++ change, no new Bazel target and no new dependency edge.
`assemble.py` keeps calling the logo tool as a subprocess.

**Fade by crossfade.**
The logo becomes two image clips:
- `logo_from.png`: the finished logo with `--color <token>`;
- `logo.png`: the finished logo without `--color`, so in GLOW green.

A plain `fade` crossfade joins them. Only the glow colour differs between the two stills, and both lie on black, so the blend is the colour fade.

**Timeline of the logo** (values from `series.json`, decided by the developer: 300 / 1000 / 700):

| span | from | to | shows |
|---|---|---|---|
| start colour alone | 0 | `logo_hold_ms` = 300 | `logo_from.png` |
| colour fade | 300 | `logo_hold_ms + logo_fade_ms` = 1300 | crossfade to green |
| green alone | 1300 | `logo_ms - fade_ms` = 1700 | `logo.png` |
| fade to black into title 1 | 1700 | `logo_ms` = 2000 | unchanged join |

Clip lengths:
- clip 0 is `logo_hold_ms + logo_fade_ms` = 1300;
- clip 1 is `logo_ms - logo_hold_ms` = 1700, with `xfade_ms = logo_fade_ms` = 1000;
- span = 1300 + 1700 − 1000 = 2000 = `logo_ms`.

So `expected_length_ms` keeps its formula and every video keeps its length.

The new timing rule is `logo_hold_ms ≥ 1`, `logo_fade_ms ≥ 1` and `logo_hold_ms + logo_fade_ms + fade_ms < logo_ms` (300 + 1000 + 300 = 1600 < 2000). It implies clip_edit's rules for the new join and for the black join after it:
- `logo_fade_ms < clip 0` holds because `logo_hold_ms ≥ 1`;
- `logo_fade_ms < clip 1` and `fade_ms < clip 1` hold because of the sum rule.

**Colour tokens.**
A token is `<faction>.<role>`, faction `core|deep|merc` and role `effect|player`, lowercase.
The palette header stays the single source of the colours. `series.json` names the role, not a hex copy.
`assemble.py` checks the token against `LOGO_FROM` and passes it unchanged to `make_logo_anim.py --color`, which resolves it.
The token list exists twice, as `assemble.LOGO_FROM` and as the keys of `logo_anim.faction_colours`, because `assemble.py` does not import the logo tools. A drift shows as `make_logo_anim` exit 2, which makes `assemble` exit 1.

**Series (developer, decided: faction pairs, cycle starts at video 02):**

| video | `logo_from` |
|---|---|
| 02 | `core.effect` |
| 03 | `core.player` |
| 04 | `deep.effect` |
| 05 | `deep.player` |
| (06, 07 if added) | `merc.effect`, `merc.player`; then the cycle repeats |

The new `series.json` `timing` is `{"logo_ms": 2000, "logo_hold_ms": 300, "logo_fade_ms": 1000, "title_ms": 1500, "ad_ms": 2500, "fade_ms": 300}`, in that key order.

### Public API sketch

`tools/logo/logo_anim.py` (new):

```python
PALETTE_ROLES = ("core.effect", "core.player", "deep.effect", "deep.player",
                 "merc.effect", "merc.player")

def faction_colours(header_text):
    r"""\brief The six palette colours read from the text of src/unbound/world/team_palette.hpp,
    as a dict from each PALETTE_ROLES token to an (r, g, b) tuple of ints 0..255.
    \detail Uses the same anchors as faction_effect_rgb: merc after `k_merc_colors{`, core after
    `case 1:`, deep after `case 2:`. "<faction>.effect" is the second `Color{r, g, b, a}` after
    the anchor and "<faction>.player" the third. Whitespace between tokens is free. For every
    faction, faction_colours(text)["<faction>.effect"] == faction_effect_rgb(text)[FACTION].
    \pre header_text holds the three blocks; a missing anchor raises
    ValueError("team palette: no block for <FACTION>"), fewer than three Color entries after
    an anchor raise ValueError("team palette: no player colour for <FACTION>") (FACTION in
    upper case)."""
```

`faction_effect_rgb`, `glow_rgb` and `frame_svg` are unchanged.

`tools/logo/make_logo_anim.py` (changed):

```python
def parse_colour(text):
    r"""\brief The colour `text` names, as "#rrggbb" in lowercase.
    \detail Accepts "#rrggbb" or "rrggbb" with hex digits in any case, or a palette token of
    logo_anim.PALETTE_ROLES (lowercase only, e.g. "core.player"), which yields that entry of
    logo_anim.faction_colours over the repository's team_palette.hpp (read at most once per
    process). Anything else (another length, a non-hex digit, an empty string, "#rgb", an
    unknown or upper-case token such as "CORE.effect" or "core.team") raises
    ValueError("not a colour: <text>")."""
```

The module docstring and `--color` usage read `--color HEX|TOKEN`, where `TOKEN` is one of the six palette roles. A bad value is still exit 2 with `make_logo_anim: --color: not a colour: <text>`.

`tools/capture/advent/assemble.py` (changed). Public API: `SECTIONS, OUTPUT, LOGO_FROM, SeriesError, load_series, expected_length_ms, build_edit, main`.

```python
LOGO_FROM = ("core.effect", "core.player", "deep.effect", "deep.player",
             "merc.effect", "merc.player")
TIMING_KEYS = ("logo_ms", "logo_hold_ms", "logo_fade_ms", "title_ms", "ad_ms", "fade_ms")

def load_series(path):
    r"""\brief The series file at `path`, checked, as a dict with exactly the keys "timing",
    "ad" and "videos" of the format below.
    \detail Format: "timing" {logo_ms, logo_hold_ms, logo_fade_ms, title_ms, ad_ms, fade_ms}:
    the first five positive ints, checked in that order ("timing: <key> must be a positive
    integer"); then 0 <= fade_ms < min(logo_ms, title_ms, ad_ms) (the existing message); then
    logo_hold_ms + logo_fade_ms + fade_ms < logo_ms, else "timing: logo_hold_ms + logo_fade_ms +
    fade_ms must be below logo_ms". "ad" as before. "videos": a non-empty object whose keys are
    two decimal digits, each {logo_from: one of LOGO_FROM, titles: a list of exactly 3 non-empty
    strings, and optionally sections: as before}; a bad logo_from gives "videos.<NN>: logo_from
    must be one of core.effect, core.player, deep.effect, deep.player, merc.effect,
    merc.player". "logo_color" is no longer a key: it gives "videos.<NN>: unknown key
    'logo_color'". Order inside a video: logo_from, titles, sections. Every other rule and
    message is unchanged (no other key at any level, bool is not an int, first violation in
    document order)."""

def expected_length_ms(timing, section_ms):
    r"""\brief Unchanged: logo_ms + 3 * title_ms + ad_ms + sum(section_ms[s] for s in SECTIONS)
    - 7 * fade_ms. The logo's colour fade overlaps inside logo_ms and does not change it.
    \pre `timing` is load_series's "timing"; section_ms holds every SECTIONS name. Pure."""

def build_edit(series, video, section_ms, section_files, assets):
    r"""\brief The clip_edit list of one video: {"output": OUTPUT, "clips": [9 clips]}.
    \pre as before, and assets maps "logo_from", "logo", "title_1", "title_2", "title_3", "ad"
    to absolute path strings.
    \detail Clips in order: {"image": logo_from, "duration_ms": logo_hold_ms + logo_fade_ms};
    {"image": logo, "duration_ms": logo_ms - logo_hold_ms, "xfade_ms": logo_fade_ms,
    "transition": "fade"}; title_1; feature; title_2; gameplay; title_3; shenanigans; ad, these
    seven exactly as before (each "xfade_ms": fade_ms and "transition": "black"; with fade_ms 0,
    "xfade_ms": 0 and no "transition" key). The second clip always carries its "fade" join,
    also when fade_ms is 0. The first clip has no "xfade_ms" and no "transition" key. Its
    clip_edit length (load_edit's rule) equals expected_length_ms(series["timing"],
    section_ms). Pure."""
```

`main`:
- Docstring addition: `--work` receives `logo_from.png` as well.
- Renders, in this order, `[py, make_logo_anim.py, "--still", <work>/logo_from.png, "--color", <logo_from token>]`, then `[py, make_logo_anim.py, "--still", <work>/logo.png]` (no `--color`), then the three titles and the ad as before.
- Exit codes and messages are unchanged.

### Blast radius

- No C++ header is changed.
- `//tools/capture/advent:assemble` has 4 rdeps (itself, `assemble_test`, `assemble_smoke_test`, `//:smoke`).
- `//tools/logo:logo_anim.py` and `make_logo_anim.py` are used by `logo_anim_test` and `make_logo_anim_check_test`.
- Size: 5 changed files in 2 tool packages (`logo_anim.py`, `make_logo_anim.py`, `assemble.py`, `series.json`, `ASSEMBLY.md`), plus 3 test files for the tester. About 30 coder turns.

### Derived data

- `docs/art/logo/unbound_anim.svg` and `src/unbound/serve/logo_anim_svg.hpp`: unchanged. `make_logo_anim_check_test` must stay green.
- `generated/advent/final/02.mp4` and `03.mp4` are stale after the merge. Re-assemble them with `python3 tools/capture/advent/assemble.py 02` and `03` from the main checkout (out of scope for the coder).
- `docs/PLAYTEST.md` P-REP-40 ("amber logo 2 s") is stale. The orchestrator replaces that phrase with a reference to P-REP-46.
- `docs/plans/PLAN-RUNWAY-advent-videos.md`: its logo bullet already points here (planner-updated).
- Kernel hash, snapshot version, maps: none.

## Acceptance criteria

- `tools/capture/advent/series.json`:
  - `videos` 02, 03, 04 and 05 carry `logo_from` `core.effect`, `core.player`, `deep.effect` and `deep.player`, and no `logo_color`;
  - `timing` is the six-key object in Design, in that order.
- `python3 tools/capture/advent/assemble.py 02 --dry-run` (with the sections present) prints 9 clips:
  - clip 0 is `logo_from.png` at 1300 ms;
  - clip 1 is `logo.png` at 1700 ms with `xfade_ms` 1000 and `transition` `fade`;
  - clips 2–8 match today's clips 1–7.
- The assembled length of every video is unchanged against today's for the same sections (`expected_length_ms` is unchanged and the smoke test's 100 ms bound holds).
- `python3 tools/logo/make_logo_anim.py --still X.png --color core.player` writes a PNG. `--color CORE.effect` exits 2 with `make_logo_anim: --color: not a colour: CORE.effect`.
- `logo_anim.faction_colours` reads the effect and player colours from `team_palette.hpp`. Each `.effect` entry equals `faction_effect_rgb`'s entry for that faction.
- `make_logo_anim_check_test` passes without regenerating the committed SVG or header.
- `ASSEMBLY.md`:
  - names the six timing keys with their committed values;
  - has a table of each video's `logo_from` (in the colour column);
  - documents the token list;
  - in its stills table replaces the single `logo | 1000 ms` row with three rows:
    - `logo start` at `logo_hold_ms / 2` = 150 ms, start colour;
    - `logo fade` at `logo_hold_ms + logo_fade_ms / 2` = 800 ms, half way;
    - `logo green` at `(logo_hold_ms + logo_fade_ms + logo_ms - fade_ms) / 2` = 1500 ms, green.
- `tools/run_tests.sh` is green.

## Test contract

`logo_anim.faction_colours(header_text)`:
- On the repository's `team_palette.hpp` it returns exactly the `PALETTE_ROLES` keys.
- Each value is a 3-tuple of ints in 0..255.
- `.effect` equals `faction_effect_rgb` for that faction. `.player` differs from `.effect` for each faction (relation, not literals).
- Whitespace spread between tokens gives the same result (as the existing `faction_effect_rgb` test does).
- A text without the `case 2:` block raises `ValueError("team palette: no block for DEEP")`.
- A block with only two `Color` entries after its anchor raises `"team palette: no player colour for <FACTION>"`. Build the text so that the block is the last one, for example MERC alone with two entries.

`make_logo_anim.parse_colour(text)`:
- The hex classes stay as they are.
- Every `PALETTE_ROLES` token returns `"#%02x%02x%02x" % faction_colours(<repo palette text>)[token]`.
- `"CORE.effect"`, `"core.team"`, `"core."`, `".effect"` and `"core effect"` raise ValueError.
- CLI: `--color core.player` with `--frame 11 OUT.svg` writes an SVG that contains the resolved hex. `--frame` needs no rsvg, which keeps the test hermetic. `--color nope` with `--still` returns 2.

`assemble.load_series`:
- The committed `series.json` loads.
- Each new timing key: 0, −1, `true` and a float are rejected with `timing: <key> must be a positive integer`.
- Sum rule at the boundary, with `logo_ms` 2000 and `fade_ms` 300:
  - `logo_hold_ms + logo_fade_ms` = 1699 loads;
  - 1700 is rejected with the sum message.
- Check order: a file that breaks both a positive-int rule and the sum rule reports the positive-int one.
- `logo_from`:
  - each of the six tokens loads;
  - `"CORE.effect"`, `"#35b6a4"`, `""`, `3` and a missing key are rejected (missing gives `videos.02: logo_from is required`; the others give the "must be one of" message);
  - a video that still has `logo_color` gives `videos.02: unknown key 'logo_color'`.

`assemble.build_edit`:
- Structure: 9 clips, with keys and values as in the sketch for the committed timing and for a second timing (for example `logo_ms 900, logo_hold_ms 100, logo_fade_ms 200, fade_ms 300`).
- The clip_edit length (through `edit.load_edit` on the written list, as today) equals `expected_length_ms`.
- With `fade_ms` 0, clip 1 keeps `xfade_ms = logo_fade_ms` and `"transition": "fade"`, and clips 2–8 have `xfade_ms` 0 and no transition.
- The list passes `edit.load_edit` validation for both timings.

`assemble.main`:
- The dry run prints the 9-clip list and writes nothing.
- With the tools stubbed as the existing tests do, the render order is `logo_from` (with `--color <token>`), then `logo` (argv without `--color`), then the titles and the ad.

Smoke (`assemble_smoke_test`, manual/smoke): the existing real run still lasts `expected_length_ms` within 100 ms, and `<work>/logo_from.png` and `<work>/logo.png` both exist.

Do not test:
- the committed timing values or the per-video token choice (developer data in `series.json`);
- palette literals;
- pixel colours of the rendered stills or the mp4.

## Playtest steps

- P-REP-46 Advent logo fade.
  - Run `python3 tools/capture/advent/assemble.py 02`, then `03`, from the main checkout (the sections exist). Watch the first 2 s of `generated/advent/final/02.mp4` and `03.mp4`.
  - Correct:
    - 02 opens on the logo glowing in CORE's teal effect colour and 03 in CORE's light-blue player colour;
    - after about 0.3 s the glow blends smoothly over 1 s into the unbound mint green;
    - the green holds for about 0.4 s before the dip to black into title 1;
    - the shield and letters do not move or flicker during the blend.
  - Wrong:
    - a hard cut between colours;
    - a dip in brightness half way;
    - the green never reached before the black dip;
    - the start colour not matching the faction.
  - Over-corrected: the start colour shown so briefly that it reads as a flash.
  - Decide while watching: whether 300 ms hold and 1000 ms fade feel right. The values are `logo_hold_ms` and `logo_fade_ms` in `series.json`; change them and re-run.

## Sequencing

1. `tools/logo/logo_anim.py`: `PALETTE_ROLES`, `faction_colours`. Builds alone, and existing tests stay green.
2. `tools/logo/make_logo_anim.py`: `parse_colour` tokens, docstring and usage. The tree is green after this step.
3. `tools/capture/advent/assemble.py` and `series.json` in one commit:
   - `LOGO_FROM`, `TIMING_KEYS`, the `load_series` rules, the 9-clip `build_edit`, the `main` renders and the docstrings.
   - Adjust the existing `assemble_test.py` fixture (`logo_color` → `logo_from`, the new timing keys, the 9-clip expectations) only as far as needed to keep the tree green; the tester owns new cases.
4. `tools/capture/advent/ASSEMBLY.md`: keys, colour table, token list, stills rows.

The plan's files are disjoint from `PLAN-advent-04-feature.md` (`tools/capture/advent/04/`) and `PLAN-advent-04-gameplay-rail.md`, so it can run in parallel with them.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (developer: 300/1000, palette tokens; series.json: 2000/300), and the clip lengths and still times were recomputed from them.
- [x] Every "Current state" claim is cited from code read for this plan (assemble.py, series.json, make_logo_anim.py, logo_anim.py, team_palette.hpp, clip_edit/edit.py).
- [x] No geometric premise; no probe needed. Derived data listed.
- [x] P-REP-46 is free (highest in use: P-REP-45). The issue IDs named exist.
- [x] No new dependency edge.
- [x] Blast radius filled in; no shared header.
- [x] No simulation code touched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
