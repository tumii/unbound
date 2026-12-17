# PLAN-advent-speed-marks: speed marks on the advent gameplay videos

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-improve-16.md (the developer's note while it was planned: "do not forget to put the speed up/slow down marker on the videos"; scope settled in the planning session: videos 15, 16 and 17, 15 to be re-uploaded; slow stretches use the same fast-forward symbol, as video 06 does)
Concept sources: none (presentation tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

This is the first of two plans. The second, `PLAN-advent-16-rework.md`, reworks video 16 and puts its marks on with the tools of this plan; it starts after this one is merged.

## Goal

A viewer of the advent highlight videos sees when the picture runs slowed or sped up: a mark (two right-pointing triangles and a label such as `x0.25` or `x4`) at the top centre of the frame for exactly the stretches the capture track slows or speeds. The lesson videos have such a mark; the gameplay edit tool cannot draw one. This plan adds a generic image overlay to `tools/clip_edit/edit.py`, a small tool that renders the mark PNG, a dark rim on the mark so it reads over grey sky, and the marks on videos 15 (gameplay and shenanigans) and 17.

## Scope

- In:
  - `edit.py`: an optional per-clip `overlays` list (an image shown at a pixel position over a window of the clip's own clock).
  - `tools/capture/advent/speed_mark.py`: writes the 320x80 mark PNG for a label.
  - `lesson.py` `mark_svg`: a dark rim under symbol and label (closes ISSUE 26-12-11-07).
  - Video 15: marks in `gameplay_edit.json`; `shenanigans.sh` goes through a new one-clip `shenanigans_edit.json` with its marks; both scripts render the mark PNGs and take one more still each.
  - Video 17: marks in `gameplay_edit.json`; `gameplay.sh` renders the PNGs and takes two more stills.
  - READMEs of 15 and 17: one paragraph on the marks.
- Out:
  - Video 16 (the next plan).
  - Deriving marks automatically from tracks; the windows are data in the edit lists, measured by the probe below.
  - Re-rendering lesson videos 06-10 (their marks get the rim only when they are next rendered).
  - Re-uploading video 15 (the developer's action).

## Current state

- `tools/clip_edit/edit.py` (600 lines): `load_edit` validates a JSON edit list into clips (`file`/`image`, `in_ms`, `out_ms`, `xfade_ms`, `transition`, `audio`, `speed_percent`), titles and music; `_clip` does the per-clip checks; `build_command` builds one ffmpeg argv: one `-i` per clip, then music, then a second `-i` per clip with audio; each video chain is `trim,setpts[,speed],scale,pad,fps,format=yuv420p` into `[v<k>]`, joined by `xfade`/`concat`, then titles (`drawtext`). `main` checks every input file exists (`missing file '<path>'`) unless `--dry-run`. `assemble.py`, `lesson.py` and `interview.py` call it (tests: `//tools/clip_edit:edit_test`, `:edit_smoke_test`; advent `assemble_test`, `lesson_test`, `interview_test` depend on `//tools/clip_edit:edit`).
- `tools/capture/advent/lesson.py` `mark_svg(kind, label)` (line 818, under `# ISSUE 26-12-11-07 Lesson speed mark loses contrast over pale terrain`): a 320x80 SVG, `fast` = two triangles 40x48, label in 40 px bold sans ending at x 300, all `#ffffff` in one group of opacity 0.85, no rim. `MARK["label_chars"]` = 6. Lesson renders it with `rsvg-convert -w 320 -h 80 -o <png>` (SVG on stdin) and overlays it with `-loop 1 -t <len+1> -i <png>` and `overlay=...:shortest=1:enable='gte(t,a)*lt(t,b)'`. Video 06 uses kind `fast` for its x0.5 marks too. `rsvg-convert` here is 2.63.4 (supports `paint-order`).
- HUD at the top of the advent captures (`tools/capture/advent/config.sh` from `configs/video.hud.cfg` / `configs/pov.hud.cfg`): the event log sits top-right (offset -8,8, 396x208), the minimap top-left in `ego` (8,8, 180x180); `score` and `announce` are blanked in both `ego` and `killfeed`; `match_strip` (top, y 72) only draws in slice-wars modes, `banner` (top, y 260) only on round changes. The top centre is free in CTF replays.
- Video 15: `gameplay.sh` (14 captures, `gameplay_edit.json`), `shenanigans.sh` (mux straight to `shenanigans.mp4`, stills at frames 241 and 450). Video 17: `gameplay.sh` (11 captures). Edit lists' `in_ms`/`out_ms` are in each capture's own clock (video ms from the capture's first frame).
- ISSUE 26-12-11-07 (`docs/issues/low-26-12-11-07-*.md`): the mark loses contrast over pale backgrounds; "done when the mark keeps the symbol and label crisp against any background (a thin dark rim or soft shadow)". Its only link is the comment above `mark_svg`.

## Design

### Mark windows (probe advent16-rework-1)

`probes/advent16-rework-1/` (BASE 5ffefa16c; sanity lines passed: 17 s2 total 13933 = the measured mp4, 16 s2_after 4826 inside its planned range; no fixes) ran each capture's track through `shell::parseCameraTrack` and `replay::TimeRemap(speed_keys, from, 100)`, the capture's own remap. For each speed key with a percent other than 100 it gives the window [V(key, or capture start), V(next speed key, or capture end)) in the capture's clock, clipped to the clip's [in_ms, out_ms]. So a mark starts when the slow-down or speed-up ramp starts and ends when the ramp back to 100 % starts.

Rule applied to the probe rows: a window shorter than 300 ms is dropped, except one that ends where the next window starts, which that next window absorbs (its start moves back). Label: `x` and the percent / 100 without trailing zeros (25 → `x0.25`, 30 → `x0.3`, 40 → `x0.4`, 50 → `x0.5`, 300 → `x3`, 400 → `x4`).

Video 15 (`gameplay_edit.json`, clip by `file` name; `from_ms`-`to_ms` label):

| clip | marks |
|---|---|
| s1 | 2000-4263 x0.3 |
| s2 | 1710-4639 x0.3 |
| s3_pov | 1590-2190 x0.4 |
| s3_tp | 0-1131 x0.25 (the probe's 0-100 x0.4 absorbed) |
| s4_m1, s4_m2, s4_m3 | none |
| s4_tumi | 1800-2990 x0.4 |
| s4_pov | 1660-3142 x0.5; 3142-7151 x3; 7151-7780 x0.5 |
| s4_cap | 0-1400 x0.5 |
| s5 | 1600-4710 x0.25 |
| s5_replay | 0-3990 x0.25 |
| s6_pov | 2070-2810 x0.3 |
| s6_tp | 696-2694 x0.25 (the probe's 0-33 x0.3 dropped) |

Video 15 shenanigans (`shenanigans_edit.json`, one clip `shenanigans_raw.mp4`, in 0, out 10380): 1000-5949 x4; 6698-9013 x0.4.

Video 17 (`gameplay_edit.json`):

| clip | marks |
|---|---|
| s1 | 1520-4649 x0.3 |
| s2 | 4560-11584 x4 |
| s3_pov1 | 1470-2210 x0.3 |
| s3_ride | 0-760 x0.3 |
| s3_pov2 | none |
| s4 | 1480-4176 x0.3 |
| s5_throw | 1170-2680 x0.4 |
| s5_catch | 3127-4868 x0.4 (the probe's 0-125 x0.4 dropped) |
| s6_pov | 1920-2660 x0.3 |
| s6_tp | 486-1684 x0.25 (the probe's 0-33 x0.3 dropped) |
| s6_replay | 0-2110 x0.5 |

Every window lies inside its clip's [in_ms, out_ms] of today's edit lists (checked row by row against `15/gameplay_edit.json` and `17/gameplay_edit.json`).

### Placement

Each mark is the 320x80 PNG overlaid at x 800, y 24 of the 1920x1080 output, i.e. horizontally centred ((1920 - 320) / 2 = 800) at the top, where no HUD element of the `ego` or `killfeed` sets draws in a CTF replay (Current state). The mark's own content is right-aligned in its box (label ending at x 300), as in the lessons.

### The rim

`mark_svg`'s group gets `stroke="#000000" stroke-width="4" stroke-linejoin="round" paint-order="stroke"`: the stroke is painted under the fill, so every triangle, bar and glyph shows a 2 px dark rim outside its white shape; the group opacity (0.85) applies to both. Shape, size and positions do not change.

### Files

- `tools/clip_edit/edit.py`: `overlays` (contract below). `IMAGE_FORBIDDEN` gains `overlays`; `CLIP_KEYS` gains `overlays`.
- `tools/capture/advent/speed_mark.py` (new) and a `py_library(name = "speed_mark", srcs = ["speed_mark.py"], imports = ["."], deps = [":lesson"])` in `tools/capture/advent/BUILD.bazel`.
- `tools/capture/advent/lesson.py`: the rim; delete the `# ISSUE 26-12-11-07 ...` line; delete `docs/issues/low-26-12-11-07-*.md`.
- `tools/capture/advent/15/gameplay.sh`, `15/gameplay_edit.json`, `15/shenanigans.sh`, `15/shenanigans_edit.json` (new), `15/README.md`.
- `tools/capture/advent/17/gameplay.sh`, `17/gameplay_edit.json`, `17/README.md`.

Each script, after `advent_config` and before its edit, renders the labels it uses into `$out/marks/` (`python3 tools/capture/advent/speed_mark.py "$out/marks/<label>.png" <label>`; 15 gameplay: x0.3 x0.4 x0.25 x0.5 x3; 15 shenanigans: x4 x0.4; 17: x0.3 x4 x0.4 x0.25 x0.5). Each overlay in an edit list is `{"image": "../../../../generated/advent/<NN>/marks/<label>.png", "from_ms": F, "to_ms": T, "x": 800, "y": 24}`.

`15/shenanigans.sh`: the mux writes `$out/shenanigans_raw.mp4`; then `python3 tools/clip_edit/edit.py "$here/shenanigans_edit.json" "$out/shenanigans.mp4"`; its stills keep reading `$out/shenanigans.mp4`. `shenanigans_edit.json` is `{"clips": [{"file": "../../../../generated/advent/15/shenanigans_raw.mp4", "in_ms": 0, "out_ms": 10380, "audio": true, "overlays": [<the two marks>]}]}` (10380 = the measured 10400 less 20, the series' out-point rule; README's shenanigans row says so).

New stills of the edited videos (frame = round(timeline ms x 60 / 1000); timeline = the clip's start on the cut, previous lengths less fades, plus (ms - in_ms)):

- 15 `gameplay.mp4` frame 180 (timeline 3000, s1 inside x0.3) → `stills/gameplay_mark_x0.3.png`; frame 1560 (timeline 26000: s4_pov starts at 22290, capture 4710 inside x3) → `stills/gameplay_mark_x3.png`.
- 15 `shenanigans.mp4` frame 180 (3000, inside x4) → `stills/shenanigans_mark_x4.png`.
- 17 `gameplay.mp4` frame 180 (timeline 3000, s1 inside x0.3) → `stills/gameplay_mark_x0.3.png`; frame 720 (timeline 12000: s2 starts at 5530, capture 7470 inside x4) → `stills/gameplay_mark_x4.png`.

Lengths do not change (no in/out point moves except shenanigans' new out 10380).

### Public API sketch

```python
# tools/clip_edit/edit.py

CLIP_KEYS = (..., "speed_percent", "overlays")
IMAGE_FORBIDDEN = ("in_ms", "out_ms", "audio", "speed_percent", "overlays")

def load_edit(path: pathlib.Path) -> dict:
    """... (existing text) ...
    A video clip may hold "overlays": a list (may be empty) of objects with exactly the keys
    "image" (a non-empty string, a path relative to the edit list's directory), "from_ms",
    "to_ms", "x" and "y" (each a non-negative integer); from_ms and to_ms are in the clip's
    source clock, like in_ms and out_ms, and must satisfy in_ms <= from_ms < to_ms <= out_ms.
    Each clip in the result has "overlays": a list of {"image": absolute path string,
    "from_ms", "to_ms", "x", "y"} in list order ([] when absent and for every image clip).
    Overlays are checked after the clip's other rules (after "transition needs xfade_ms above
    0"), overlay by overlay, keys in the order image, from_ms, to_ms, x, y, then the window.
    Messages (<where> = clips[<k>], <o> = clips[<k>].overlays[<j>]):
    - `<where>: overlays is not allowed on an image clip` (in the IMAGE_FORBIDDEN order, after
      speed_percent);
    - `<where>: overlays must be a list`;
    - `<o>: must be an object`; `<o>: unknown key '<key>'`; `<o>: <key> is required`;
    - `<o>: image must be a string`; `<o>: <key> must be a non-negative integer` (from_ms,
      to_ms, x, y);
    - `<o>: needs in_ms <= from_ms < to_ms <= out_ms`.
    """

def build_command(edit: dict, out_path: pathlib.Path, font: str) -> list[str]:
    """... (existing text) ...
    Overlays: after the music input and the per-clip audio inputs, one input per overlay, clips
    in order and each clip's overlays in order: "-loop", "1", "-framerate", "<fps>", "-t",
    "<clip length_ms / 1000 + 1, three decimals>", "-i", "<image>". A video clip with overlays
    ends its chain (after format=yuv420p) in an intermediate label instead of [v<k>]; then per
    overlay j an overlay filter onto the previous label: overlay=x=<x>:y=<y>:shortest=1:
    enable='gte(t,<a>)*lt(t,<b>)' with a = (from_ms - in_ms) * 100 / speed_percent / 1000 and
    b = (to_ms - in_ms) * 100 / speed_percent / 1000 seconds (three decimals); the last one is
    followed by ,format=yuv420p and ends in [v<k>]. So an overlay shows exactly while the
    clip's source time is in [from_ms, to_ms), and it fades with the clip in a join. A clip
    dict without an "overlays" key (built by a caller, not load_edit) has none. Clips without
    overlays give the same argv as before.
    """

def main(argv: list[str]) -> int:
    """... (existing text) ... The missing-file check also covers every overlay image
    (`missing file '<path>'`)."""
```

```python
# tools/capture/advent/speed_mark.py
"""Renders the advent speed mark: python3 tools/capture/advent/speed_mark.py OUT.png LABEL"""

def mark_command(out_path, label) -> tuple[list[str], str]:
    r"""\brief The rsvg-convert argv and the SVG document that render the fast-kind mark with
    `label` to `out_path`: (["rsvg-convert", "-w", "320", "-h", "80", "-o", str(out_path)],
    lesson.mark_svg("fast", label)). Pure.
    \pre label is 1 to lesson.MARK["label_chars"] printable ASCII characters, not all spaces."""

def main(argv: list[str]) -> int:
    r"""\brief CLI OUT.png LABEL: creates OUT's parent directory, runs mark_command's argv with
    the SVG on stdin and returns 0.
    \detail Exit 2 with "usage: speed_mark.py OUT.png LABEL" on stderr for a wrong argument
    count; exit 2 with "speed_mark: label must be 1 to 6 printable characters" for a label that
    breaks mark_command's precondition (6 = lesson.MARK["label_chars"]); exit 1 with
    "speed_mark: rsvg-convert failed (<code>)" when rsvg-convert returns non-zero or is missing
    ("speed_mark: rsvg-convert not found")."""
```

```python
# tools/capture/advent/lesson.py
def mark_svg(kind, label):
    r"""... (existing text) ... The group also carries stroke #000000, stroke-width 4,
    stroke-linejoin round and paint-order stroke: every shape and the label get a 2 px dark rim
    outside their white fill."""
```

### Blast radius

Python tools only; no C++ header changes. `//tools/clip_edit:edit` is a dependency of 5 test targets (`edit_test`, `edit_smoke_test`, advent `assemble_test`, `lesson_test`, `interview_test`); `:lesson` of `lesson_test`, `lesson_smoke_test` and the new `:speed_mark`. Changed files: 12 plus 1 deleted issue (edit.py, speed_mark.py, advent BUILD.bazel, lesson.py, 15: gameplay.sh, gameplay_edit.json, shenanigans.sh, shenanigans_edit.json, README.md; 17: gameplay.sh, gameplay_edit.json, README.md). One module subtree (`tools/`). About 60-90 coder turns.

### Derived data

- `generated/advent/15/{gameplay,shenanigans}.mp4`, `generated/advent/17/gameplay.mp4` and `generated/advent/final/15.mp4`, `17.mp4` change (marks drawn; shenanigans 20 ms shorter, so the final 15 is 20 ms shorter). The orchestrator re-runs the scripts and `assemble.py 15` / `17` from the main checkout after merge (the coder runs them in the worktree for the stills).
- Lesson videos 06-10: their `mark_svg` output gains the rim; not re-rendered here.
- No snapshot, map or kernel data.

## Acceptance criteria

- `edit.py`: an edit list with overlays validates and renders; every message of the `load_edit` sketch is produced by the case it names; an edit list without overlays produces the same `--dry-run` argv as on `main` before this plan.
- `speed_mark.py OUT.png x0.25` writes a 320x80 PNG with transparency.
- `mark_svg` carries the stroke attributes of the sketch; `docs/issues/low-26-12-11-07-*.md` and its `ISSUE 26-12-11-07` comment are gone.
- `15/gameplay_edit.json`, `15/shenanigans_edit.json` and `17/gameplay_edit.json` hold exactly the overlays of the Design tables (image, from_ms, to_ms, x 800, y 24); `python3 tools/clip_edit/edit.py <list> /tmp/x.mp4 --dry-run` accepts each.
- The scripts render the mark PNGs they use before the edit and write the five new stills; the stills show the mark at the top centre, with the label matching the still's name, and the rim visible where the mark crosses sky (art critic).
- `15/README.md` and `17/README.md` state that marks show slowed and sped stretches and name the label rule; the 15 README's shenanigans row says out 10380.

## Test contract

- `load_edit` overlays: valid list with 0, 1 and 2 overlays (normalised dict, absolute image path, `[]` when absent); on an image clip; not a list; element not an object; unknown key; each key missing; image empty or not a string; each integer key negative, a float, a bool; window classes: from_ms = in_ms (ok), to_ms = out_ms (ok), from_ms = in_ms - 1, to_ms = out_ms + 1, from_ms = to_ms, from_ms > to_ms (each the window message). First-violation order as the sketch states (e.g. an image clip with a bad overlay reports the image-clip message).
- `build_command`: overlay inputs after the audio inputs in clip-then-overlay order with the `-loop 1 -framerate -t` prefix; the enable window for a clip at speed_percent 100 and one at 200 (`a` and `b` scale by 100/speed); `format=yuv420p` after the last overlay; a caller-built clip dict without "overlays" works; argv without overlays unchanged.
- `main`: a missing overlay image gives `missing file '<path>'` and 2; `--dry-run` does not check it.
- `speed_mark.mark_command`: argv and SVG equal `lesson.mark_svg("fast", label)`; `main`: wrong argument count, empty label, 7-character label, non-ASCII label (exit 2, messages); smoke (skips without rsvg-convert): writes a 320x80 RGBA PNG.
- `mark_svg`: the group has the four stroke attributes for both kinds; existing mark tests keep passing.
- Smoke (edit_smoke_test, skips without ffmpeg): a 2-clip edit with one overlay on clip 2 renders; a probed frame inside the window differs from the same frame of a render without the overlay, a frame outside it does not.
- Do not test: the table windows, x 800 / y 24, label strings of the videos, PNG pixels beyond size and alpha.

## Playtest steps

- P-REP-108 Advent speed marks. From the main checkout with a display: run `tools/capture/advent/15/gameplay.sh`, `tools/capture/advent/15/shenanigans.sh`, `tools/capture/advent/17/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 15` and `python3 tools/capture/advent/assemble.py 17`; watch `generated/advent/final/15.mp4` and `17.mp4` at 1080p. Correct: a mark appears at the top centre as each slow-down or speed-up begins and is gone once the picture is back at normal speed; its number matches what you feel (`x0.25` clearly slow, `x4` clearly fast). Wrong: a mark at normal speed for more than a moment, a slowed or sped stretch without one, a mark covering a player or the kill feed. Over: marks flickering on and off within a second.

Supersedes none (P-REP-104 and P-REP-107 stay; they judge the scenes).

## Sequencing

1. `edit.py` overlays (validation, argv, missing-file check, docstrings). Builds alone.
2. `lesson.py` rim; delete the issue file and its comment line.
3. `speed_mark.py` and its `py_library`.
4. Video 15: `gameplay.sh`, `gameplay_edit.json`, `shenanigans.sh`, `shenanigans_edit.json`, README; run both scripts in the worktree.
5. Video 17: `gameplay.sh`, `gameplay_edit.json`, README; run the script.

Disjoint from `PLAN-advent-16-rework.md` only in files; that plan uses step 1-3's tools, so it runs after this one is merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief` (or its docstring), and `\pre` where a precondition is real.
- [x] Every number has a source (probe advent16-rework-1 rows, frame and timeline arithmetic shown), and every criterion was recomputed.
- [x] Current-state claims cited from code read for this plan (`edit.py`, `lesson.py`, `config.sh`, HUD configs, `rsvg-convert --version`).
- [x] Probe result with passed sanity lines; derived data listed.
- [x] Playtest step holds only motion-at-frame-rate judgement; ID P-REP-108 is free.
- [x] No C++; no dependency edge outside `tools/`.
- [x] Blast radius filled; 12 changed files in one subtree.
- [x] Open questions empty.

Not established: that `paint-order` renders as a rim in the installed librsvg (2.63.4 documents support; the art critic confirms on the stills); the probe's windows assume each capture runs at base speed 100, as every advent script does (`--capture-speed` unset).
