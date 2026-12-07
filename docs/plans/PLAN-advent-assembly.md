# PLAN-advent-assembly: one assembler for advent videos 2–5, and the finished video 2

Status: ready
Pair: low
Backlog source: `docs/backlog/short-videos.md`. Its blueprint is "Logo (always the same) / Feature / Gameplay / Shenanigans / Advertising Text (always the same)"; transitions "just fade to black with next title text for now"; titles "in unbound font, centered, with 'in unbound' lower right"; advertising text "I will provide it later, just make sure we can fit a short still in the time budget". Runway `docs/plans/PLAN-RUNWAY-advent-videos.md`, pieces V2-asm and V3..5-asm.
Concept sources: none (video tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

One command turns a video's three sections into the finished advent video: `generated/advent/final/NN.mp4` of the main checkout, about 30 s long.
Video 2 is finished with it now. Videos 3–5 are assembled by the same command, with no further plan, as soon as their feature and gameplay sections exist.
Before the assembly, video 2's two raindance clips are re-rendered on the green raindance maps.

## Scope

- In:
  - Re-render video 2's sections on the green raindance maps: `tools/capture/advent/02/feature.sh` and `gameplay.sh` (they are already on `main`), run in the main checkout. The Q2 quick kill and the raindance route clip were both captured before the green palette.
  - `tools/capture/advent/assemble.py`: renders the logo still, the title cards and the ad still, measures the sections, writes the `clip_edit` list and runs `tools/clip_edit/edit.py`.
  - `tools/capture/advent/series.json`: the per-video logo colour and titles, the ad text and the timing.
  - `tools/capture/advent/BUILD.bazel`: a `py_library` for the tests.
  - `tools/capture/advent/ASSEMBLY.md`: usage, the series table, and the commands for video 2.
  - `generated/advent/final/02.mp4`.
  - This plan's edit to the runway's "V2-asm and the series timing" and "Pieces" "waits for" column (planner-owned; done by the planner with this plan).
- Out:
  - The feature and gameplay sections of videos 3–5: their own runway pieces.
  - Logo animations per video (the runway's "animate one letter" alternative).
  - Music.
  - The final ad text: the developer gives it later, and changing it is one string in `series.json`.

## Current state

- **Logo still in a colour (runway piece T2) has landed:** `python3 tools/logo/make_logo_anim.py --still OUT.png [--color HEX] [--width 1920] [--height 1080]`.
  - It writes the finished logo on black.
  - `--color` (`#rrggbb` or `rrggbb`) recolours the glowing elements, glow included.
  - Exit codes: 0; 1 for an rsvg/ffmpeg failure; 2 for a bad argument.
  - (Module docstring of `make_logo_anim.py`.) The default glow is `#8fd6a0` (`make_logo.py` `GLOW`).
- **Title cards:** `python3 tools/logo/make_title.py TEXT OUT.png [--tagline TEXT] [--size WxH]`.
  - The default tagline is "in unbound"; `--tagline ""` draws none.
  - It accepts lowercase a–z, `.` and space.
  - It refuses a line wider than 0.9 of the frame (exit 2).
  - Checked with `title_layout` at 1920×1080, every title in the table below fits; the widest, "... and shenanigans", spans x 203–1717 px.
- **`tools/clip_edit/edit.py EDIT.json OUT.mp4 [--dry-run]`** (`load_edit` docstring):
  - A video clip is `{"file", "in_ms", "out_ms", "audio"}`; an image clip is `{"image", "duration_ms"}`.
  - Both kinds take `xfade_ms` and `transition` (`"fade"` or `"black"`, which applies to the join into the clip). A crossfade must be shorter than both neighbouring clips.
  - Paths are absolute or relative to the list.
  - The timeline total is the sum of the clip lengths minus the crossfades. Its dry-run total is not frame-exact: issue `26-12-06-26`.
- **Sections in the main checkout:**
  - `generated/advent/02/{feature,gameplay,shenanigans}.mp4`: 8.00 s, 8.05 s and 5.52 s (run log `docs/reports/2026-12-06-ready-plans.md`).
  - `generated/advent/0{3,4,5}/shenanigans.mp4`: 5.42 s, 4.60 s and 5.52 s.
- **feature.mp4 and gameplay.mp4 are older than the green maps:** they were written 2026-12-06 19:15, and the green palette merged at 20:10 (`f7fd41a`).
  - That change touches only the three raindance map JSONs' `fill_color`, `grid_color` and `height_line_color`, so the recorded sim and `feature.sh`'s digest check are unaffected.
  - `feature.sh` records `raindance_t1`; `gameplay.sh`'s Q2 replays `raindance_ta`.
- Scripts write to `generated/advent/NN/` of the checkout they run in. Replays and finals are reached through `$(git rev-parse --path-format=absolute --git-common-dir)/..`, the main checkout (runway "Outputs").
- `tools/capture/BUILD.bazel` shows the Python pattern: `py_library(name = "mux", srcs = ["mux.py"], imports = ["."], visibility = ["//visibility:public"])`, loaded from `@rules_python//python:defs.bzl`.

## Design

### Series data: `tools/capture/advent/series.json` (committed, edited by hand)

```json
{
  "timing": {"logo_ms": 2000, "title_ms": 1500, "ad_ms": 2500, "fade_ms": 300},
  "ad": {"text": "coming soon", "tagline": ""},
  "videos": {
    "02": {"logo_color": "#ffb347", "titles": ["grab a flag", "midair a friend", "... and shenanigans"]},
    "03": {"logo_color": "#5cc8ff", "titles": ["stop a capper", "lance a friend", "... and shenanigans"]},
    "04": {"logo_color": "#c77dff", "titles": ["spot an enemy", "rail a friend", "... and shenanigans"]},
    "05": {"logo_color": "#ff5c8a", "titles": ["protect yourself", "outlast a friend", "... and shenanigans"]}
  }
}
```

Where each value comes from:
- The titles are the draft's. V5's gameplay title is not in the draft; "outlast a friend" is the planner's choice, after the draft's "the one defended winning the duel", and is one string to change.
- Colours (planner's choice, developer: "each video gets its own logo colour"):
  - amber, ice blue, violet and rose;
  - none of them is the default green `#8fd6a0` or the series red `#e05555`.
- The ad text is a placeholder (developer: "placeholder for now").
- Timing (engineering choice):
  - Logo 2.0 s, each title card 1.5 s, ad still 2.5 s.
  - A 300 ms fade through black on every join after the logo. There are 7 such joins: logo to title 1 is the first, shenanigans to ad the last.

### Order and length

The clip order is: logo, title 1, feature, title 2, gameplay, title 3, shenanigans, ad.
Length = logo_ms + 3·title_ms + ad_ms + feature + gameplay + shenanigans − 7·fade_ms = 2000 + 4500 + 2500 − 2100 + sections = 6900 ms + sections.
Video 2: 6900 + 8000 + 8050 + 5520 = 28 470 ms. Each section must be longer than 300 ms (the fade); every real one is over 4 s.

### `tools/capture/advent/assemble.py`

Usage: `python3 tools/capture/advent/assemble.py NN [--sections DIR] [--work DIR] [--out FILE] [--dry-run]`

- **Defaults:**
  - `--sections` is `<main>/generated/advent/NN`.
  - `--work` is `<checkout>/generated/advent/NN/asm`.
  - `--out` is `<main>/generated/advent/final/NN.mp4`.
  - `<main>` is `$(git rev-parse --path-format=absolute --git-common-dir)/..` and `<checkout>` is `git rev-parse --show-toplevel`, both run with the script's own directory as cwd.
- **Steps:**
  1. Load and check `series.json` (the file next to the script).
  2. Check that NN is in `videos`.
  3. Check that the three section files `feature.mp4`, `gameplay.mp4` and `shenanigans.mp4` exist in `--sections`.
  4. Measure each with `ffprobe -v error -show_entries format=duration -of csv=p=0`, floored to whole ms.
  5. Render into `--work`:
     - `logo.png` (`make_logo_anim.py --still logo.png --color <logo_color>`);
     - `title_1.png`..`title_3.png` (`make_title.py <title> title_k.png`);
     - `ad.png` (`make_title.py <ad.text> ad.png --tagline <ad.tagline>`).
  6. Write `--work/assembly.json` = `build_edit(...)`.
  7. Run `python3 tools/clip_edit/edit.py <work>/assembly.json <out>`, creating `<out>`'s directory.
  8. Print `assemble: wrote <out> (<expected> ms)`.
- **Tool paths:** every tool runs as `[sys.executable, <repo>/tools/...]` without a shell, where `<repo>` is the checkout the script lies in (`Path(__file__).resolve().parents[3]`).
- **`--dry-run`:** steps 1–4, then prints the edit list as JSON to stdout, with the asset paths it would write, and writes nothing.

### Public API sketch (`assemble.py`; docstrings as in `tools/capture/mux.py`)

```python
SECTIONS = ("feature", "gameplay", "shenanigans")
OUTPUT = {"width": 1920, "height": 1080, "fps": 60, "crf": 18}


class SeriesError(Exception):
    r"""\brief A bad series file; str() is the message printed after "assemble: "."""


def load_series(path):
    r"""\brief The series file at `path`, checked, as a dict with exactly the keys "timing",
    "ad" and "videos" of the format below.
    \detail Format: "timing" {logo_ms, title_ms, ad_ms, fade_ms}: logo_ms, title_ms and ad_ms
    positive ints, fade_ms an int with 0 <= fade_ms < min(logo_ms, title_ms, ad_ms); "ad"
    {text: non-empty string, tagline: string, may be empty}; "videos": a non-empty object whose
    keys are two decimal digits, each {logo_color: "#rrggbb" in lowercase hex, titles: a list of
    exactly 3 non-empty strings}. No other key is allowed at any level. bool is not an int.
    Raises SeriesError on the first violation in document order (timing, ad, videos in file
    order), with messages "<path>: cannot read (<reason>)", "<path>: invalid JSON (<detail>)",
    "<where>: unknown key '<key>'", "<where>: <key> is required", "<where>: <key> must be
    <what>", <where> being "timing", "ad", "videos" or "videos.<NN>". Title text is not
    checked against the alphabet here (make_title refuses it at render time)."""


def expected_length_ms(timing, section_ms):
    r"""\brief The finished video's timeline length in ms: logo_ms + 3 * title_ms + ad_ms +
    sum(section_ms[s] for s in SECTIONS) - 7 * fade_ms.
    \pre `timing` is load_series's "timing"; section_ms holds every SECTIONS name. Pure."""


def build_edit(series, video, section_ms, section_files, assets):
    r"""\brief The clip_edit list of one video: {"output": OUTPUT, "clips": [8 clips]}.
    \pre video is a key of series["videos"]; section_ms maps every SECTIONS name to an int >
    series["timing"]["fade_ms"]; section_files maps every SECTIONS name to an absolute path
    string; assets maps "logo", "title_1", "title_2", "title_3", "ad" to absolute path strings.
    \detail Clips in order: {"image": logo, "duration_ms": logo_ms}; {"image": title_1,
    "duration_ms": title_ms}; {"file": section_files["feature"], "in_ms": 0, "out_ms":
    section_ms["feature"], "audio": true}; title_2; gameplay; title_3; shenanigans;
    {"image": ad, "duration_ms": ad_ms}. The first clip has no "xfade_ms" and no "transition"
    key; each of the other seven has "xfade_ms": fade_ms and "transition": "black". The list
    has exactly the keys "output" (== OUTPUT) and "clips". Its clip_edit length (load_edit's
    rule) equals expected_length_ms(series["timing"], section_ms). Pure."""


def main(argv):
    r"""\brief The command line; returns the exit code.
    \detail argv = [NN] [--sections DIR] [--work DIR] [--out FILE] [--dry-run]. Exit codes:
    0 done (or the dry run printed); 1 an external tool failed (ffprobe, make_logo_anim,
    make_title, edit.py; its stderr is passed through and "assemble: <tool> failed" printed);
    2 a bad command line ("usage: assemble.py NN [--sections DIR] [--work DIR] [--out FILE]
    [--dry-run]"), a SeriesError, or NN not in videos ("assemble: no video NN in
    <series path>"); 3 one or more section files missing, one line "assemble: missing <path>"
    per missing file in SECTIONS order, nothing rendered. The dry run prints build_edit's list
    (json.dumps, indent 2) to stdout and writes no file."""
```

### `tools/capture/advent/BUILD.bazel`

```python
load("@rules_python//python:defs.bzl", "py_library")

# Assembles an advent video from its three sections (logo, titles, ad still, fades).
py_library(
    name = "assemble",
    srcs = ["assemble.py"],
    data = ["series.json"],
    imports = ["."],
    visibility = ["//visibility:public"],
)
```

### Blast radius

- A new Bazel package with no dependents: 0 rdeps. No C++ header changes.
- Four new files under `tools/capture/advent/`, one module subtree. About 40–60 coder turns, including the two re-render runs.

### Derived data

- `generated/advent/02/feature.mp4` and `gameplay.mp4` are re-rendered, and so are their stills (`02/README.md` "Stills").
- The kernel hash and snapshot version are untouched.

## Acceptance criteria

1. `generated/advent/02/stills/` of the main checkout holds the README's stills, re-extracted after the re-render. On them, the raindance stills (`feature_05`–`feature_09` and `gameplay_01`–`gameplay_04`) show the green ground.
   `feature.sh` passed its digest check: its run printed no mismatch, and the run log line is in the commit message of the step.
2. `tools/capture/advent/series.json` equals the Design block.
3. `assemble.py` implements `load_series`, `expected_length_ms`, `build_edit` and `main` as the API sketch states.
4. `python3 tools/capture/advent/assemble.py 02 --dry-run` in the main checkout prints a list of 8 clips in the stated order, with seven `"transition": "black"` and `"xfade_ms": 300`.
5. `python3 tools/capture/advent/assemble.py 03` exits 3 and prints `assemble: missing .../generated/advent/03/feature.mp4` and `.../gameplay.mp4`, and nothing else is written. The same holds for 04 and 05 while their sections are missing.
6. After `python3 tools/capture/advent/assemble.py 02`, `generated/advent/final/02.mp4` of the main checkout exists. It is 1920×1080 at 60 fps, and its `ffprobe` duration is within 100 ms of `expected_length_ms` for the measured sections (28 470 ms with 8000/8050/5520).
7. The stills `generated/advent/final/stills/02_*.png` are listed in ASSEMBLY.md with their frame numbers, at these points:
   - 1000 ms: the logo in amber;
   - the middle of each title card, which reads the title text with "in unbound" under it;
   - the middle of each section;
   - the middle of the ad still, which reads "coming soon";
   - the middle of each of the 7 fades, which are dark.
8. `tools/capture/advent/ASSEMBLY.md` gives the usage, the series table, the length formula and the two re-render commands. The runway's V2-asm text points here (planner).
9. No file outside `tools/capture/advent/` and `docs/` changes.

## Test contract

Tests go in `tools/capture/advent/assemble_test.py` (a `py_test` depending on `:assemble`) and, for the smoke test, `assemble_smoke_test.py` (tags `manual`, `smoke`, as `mux_smoke_test`).

- `load_series`:
  - The committed `series.json` loads.
  - Each violation class gives `SeriesError` with the documented message shape:
    - an unknown key at each level;
    - a missing key;
    - `logo_ms` 0 and -1;
    - `fade_ms` equal to `min(logo_ms, title_ms, ad_ms)` (rejected) and one below it (accepted);
    - `fade_ms` -1;
    - `true` as an int;
    - `logo_color` `#FFB347` (upper case, rejected), `ffb347` (no `#`, rejected) and `#ffb34` (rejected);
    - `titles` with 2 and with 4 entries, and one empty title;
    - a video key `2` and a video key `002`;
    - an empty `videos`;
    - invalid JSON;
    - a missing file.
- `expected_length_ms`: equals the formula for two section sets. It increases by exactly d when one section grows by d.
- `build_edit`:
  - 8 clips in order, with image and video kinds where stated.
  - The first clip has no `xfade_ms` and no `transition`; the other seven have `fade_ms` and `"black"`.
  - Video `out_ms` equals `section_ms`.
  - The written list loads with `tools/clip_edit/edit.py`'s `load_edit`, and its clip lengths minus the crossfades equal `expected_length_ms`.
  - `fade_ms` 0 gives `xfade_ms` 0 and is still accepted by `load_edit`.
- `main`:
  - A bad command line gives exit 2 and the usage line.
  - An NN not in the series gives exit 2.
  - Missing sections in a temp `--sections` dir give exit 3, one line per missing file in `SECTIONS` order, and an empty `--work`.
  - `--dry-run` over three sections made with ffmpeg (`lavfi` colour, 1 s each, when ffmpeg is present; otherwise skip) gives exit 0, JSON on stdout and no file in `--work` or at `--out`.
- Smoke (manual): the same three 1 s sections, a real run with `--work` and `--out` in a temp dir. `ffprobe` of `--out` is within 100 ms of `expected_length_ms`. Skip without ffmpeg, ffprobe or rsvg-convert.
- Not tested: the colours, the title strings and the timing values of the committed file (tuning), and pixel content.

## Playtest steps

- P-REP-40 Advent video 2 finished. Watch `generated/advent/final/02.mp4` (about 28.5 s).
  - Correct:
    - The amber logo for 2 s.
    - "grab a flag / in unbound", then the three route clips.
    - "midair a friend", then the kills, with Q2 on green ground.
    - "... and shenanigans", then tumi swinging imot.
    - The "coming soon" still.
    - Each join a short dip to black.
  - Wrong: a hard cut, a section cut short, a brown raindance clip, or a title card that is clipped or off-centre.
  - Over-corrected: fades long enough that the clips' key moments (grab, hit, swing) fall into the dark.

## Sequencing

1. Re-render video 2's sections (no code). In the main checkout (it needs a display):
   - `tools/capture/advent/02/feature.sh`, then `tools/capture/advent/02/gameplay.sh`;
   - then the README's "Stills" block.
   Record the durations of `feature.mp4` and `gameplay.mp4`. If `feature.sh` stops on a digest mismatch, stop and report it: the premise that only colours changed is then wrong.
2. `series.json`, `BUILD.bazel`, and an `assemble.py` that holds only `SECTIONS`, `OUTPUT`, `SeriesError` and `load_series`.
3. `expected_length_ms`, `build_edit`, `main` and the `__main__` guard.
4. Run `assemble.py 02 --dry-run`, then `assemble.py 02`, both in the main checkout. Then `assemble.py 03`, which must exit 3. Extract the stills of criterion 7.
5. `ASSEMBLY.md`.

Each step leaves `bazel build //...` and `tools/run_tests.sh` green. This plan's files do not overlap any other open plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source. Length 6900 + sections was recomputed: 2000 + 3·1500 + 2500 − 7·300.
- [x] The current-state claims are cited from `make_logo_anim.py`, `make_title.py` (`title_layout` run on every title), `edit.py` `load_edit`, `gameplay.sh`, the `f7fd41a` diff and the file times.
- [x] No geometry premise. The "colours only" premise is from the `f7fd41a` diff, and step 1 checks it through `feature.sh`'s digest.
- [x] P-REP-40 is the next free id after P-REP-39 (this session's shenanigans plan). No coder step says "with tests".
- [x] No C++ edge. A new Python package with no dependents.
- [x] Blast radius 0. Four files.
- [x] No sim change.
- [x] The acceptance criteria and test contract cover every "In" line.
- [x] Open questions are empty.
