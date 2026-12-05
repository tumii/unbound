# PLAN-clip-edit-cards: image clips, fade through black and fast forward in clip_edit

Status: ready
Pair: low
Backlog source: docs/backlog/short-videos.md ("transitions: just fade to black with next title text for now"; "Feature: ... fast forward to cap"; "advertising text: ... make sure we can fit a short still in the time budget")
Concept sources: none (tooling).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The advent videos are cut with `tools/clip_edit/edit.py`. They need three things it cannot do yet:
- still images as clips, for the title cards from `tools/logo/make_title.py` and the advertising still;
- a fade through black between clips;
- a sped-up clip, for "fast forward to cap".

Part 2 of the series begun in `PLAN-unbound-alphabet.md`; independent of it (an image clip is any PNG).

## Scope

- In: clip entries of a second kind, `image` + `duration_ms`; a per-clip `transition` (`fade` as today, or `black`); a per-clip `speed_percent` for video clips (100 to 10000, silent when not 100); `load_edit`, `total_ms`, `build_command` and `main`'s docstring updated; tester fixes issue 26-11-30-02 in `edit_test.py`.
- Out: titles drawn as images over footage (the series uses black cards); slow motion here (the capture's track speed keys do it, `replay/time_remap.hpp`); audio time-stretching; changing the 400 % playback cap in `common/playback_speed.hpp`; any change to existing argv for edit lists that use none of the new keys.

## Current state

- `tools/clip_edit/edit.py` (412 lines): `load_edit(path)` validates a JSON list with top-level keys `output`, `font`, `clips`, `titles`, `music`. Each clip has `file`, `in_ms`, `out_ms`, `xfade_ms` and `audio`. Paths resolve against the list's directory. Every violation raises `EditError` with the messages listed in its docstring.
- `total_ms(edit)` = sum(out − in) − sum(xfade).
- `build_command(edit, out_path, font)` builds the argv:
  - inputs: one `-i` per clip, then music;
  - per clip `[k:v]trim=start=S:end=E,setpts=PTS-STARTPTS,scale=W:H:force_original_aspect_ratio=decrease,pad=W:H:(ow-iw)/2:(oh-ih)/2,fps=F,format=yuv420p[vk]`;
  - audio `[k:a]atrim...,aresample=48000[ak]`, or `anullsrc=r=48000:cl=stereo,atrim=duration=L[ak]` when `audio` is false;
  - joins: `xfade=transition=fade:duration=d:offset=so_far-d` and `acrossfade=d=d`, or `concat` when xfade_ms is 0;
  - then the drawtext titles and the music mix.
- `main` / `_run`:
  - `--dry-run` prints `# total_ms <T>` and the argv;
  - a real run checks that every input file exists (`missing file '<path>'`), resolves the font and runs ffmpeg;
  - exit codes: 0 done, 1 ffmpeg failed, 2 bad input.
- `edit_test.py` (unit, fakes `subprocess.run`), `edit_smoke_test.py` (manual + smoke, real ffmpeg, skips without ffmpeg, ffprobe or an fc-match font).
- Issue `docs/issues/nit-26-11-30-02-clip-edit-fc-match-test-needs-host-tool.md`: `_real_run_with_fc_match` fakes `subprocess.run` but not `shutil.which`, so a host without fc-match fails `test_fc_match_font_with_colon_refused`. Link at `tools/clip_edit/edit_test.py:464`.
- ffmpeg on the dev box is n9.0.2; its `xfade` lists `fadeblack` (transition 12).
- Graph check run for this plan, `-f null` (writes nothing). Inputs: a 6 s testsrc2 clip trimmed to 1 s to 5 s and sped up by `setpts=(PTS-STARTPTS)*100/400,trim=duration=1.000`, then `fadeblack` for 0.4 s into a PNG looped with `-loop 1 -framerate 60 -t 1` through scale, pad, fps, format and `trim=duration=1.000`, plus anullsrc audio and `acrossfade`. Result: exit 0, 96 frames, 1.60 s (= 1 + 1 − 0.4 at 60 fps).

## Design

Only `tools/clip_edit/edit.py` changes (plus tests). An edit list that uses none of the new keys produces exactly today's argv.

Clip keys after this plan: `file`, `image`, `in_ms`, `out_ms`, `duration_ms`, `xfade_ms`, `transition`, `audio`, `speed_percent`.
- Video clip: has `file`; `in_ms` and `out_ms` are required as today; `audio` defaults to true; `speed_percent` is an int from 100 to 10000 and defaults to 100.
  - Timeline length `length_ms` is `out_ms − in_ms` at speed 100, else `(out_ms − in_ms) * 100 // speed_percent`.
  - A clip with speed_percent ≠ 100 is silent whatever `audio` says: fast forward is video only, its audio is `anullsrc` of `length_ms`.
- Image clip: has `image` (a path like `file`) and `duration_ms` (a positive int); `length_ms` is `duration_ms`. It is always silent and allows no `in_ms`, `out_ms`, `audio` or `speed_percent`.
- `transition`: `"fade"` (default) or `"black"`. It applies to the join into this clip, so it needs `xfade_ms > 0`. `black` maps to ffmpeg `xfade=transition=fadeblack`: the outgoing clip fades to black over the first half of `xfade_ms` and the incoming one fades in from black over the second half. Audio uses `acrossfade` for both kinds.
- The crossfade rule and `total_ms` use `length_ms` in place of `out_ms − in_ms`.

Validation order within one clip:
1. which kind it is (`file` vs `image`);
2. forbidden keys for that kind;
3. the fields in the order `file`/`image`, `in_ms`, `out_ms`, `duration_ms`, `xfade_ms`, `transition`, `audio`, `speed_percent`;
4. the cross-field rules: out > in, a speed length of at least 1 ms, the xfade rules, `transition` needing an xfade.

New messages:
- `clips[<k>]: needs exactly one of file, image` (neither or both);
- `clips[<k>]: <key> is not allowed on an image clip` (key one of in_ms, out_ms, audio, speed_percent; first in that order);
- `clips[<k>]: duration_ms is only for an image clip`;
- `clips[<k>]: image must be a string`, `clips[<k>]: duration_ms is required`, `clips[<k>]: duration_ms must be a positive integer` (the existing `_file_field`/`_int_field` forms);
- `clips[<k>]: transition must be one of fade, black`;
- `clips[<k>]: speed_percent must be an integer from 100 to 10000`;
- `clips[<k>]: shorter than 1 ms at speed_percent <p>`;
- `clips[<k>]: transition needs xfade_ms above 0` (on clips[0] the existing `xfade_ms must be 0` comes first).

Argv:
- An image clip's input is `-loop 1 -framerate <fps> -t <length s> -i <image>`, in clip order like the others.
- Its chain is `[k:v]scale=W:H:force_original_aspect_ratio=decrease,pad=W:H:(ow-iw)/2:(oh-ih)/2,fps=F,format=yuv420p,trim=duration=<L>[vk]`, and its audio is `anullsrc=r=48000:cl=stereo,atrim=duration=<L>[ak]`.
- A speed clip's chain is `[k:v]trim=start=S:end=E,setpts=(PTS-STARTPTS)*100/<P>,trim=duration=<L>,scale=...,pad=...,fps=F,format=yuv420p[vk]` with the anullsrc audio.
- `xfade=transition=<fade|fadeblack>`; all else as today. `_run`'s missing-file check covers `image` paths, and `_refuse_unquotable` is not needed for them (they are `-i` arguments, not filtergraph text).

### Public API sketch

```python
def load_edit(path: pathlib.Path) -> dict:
    """Reads and validates an edit list; returns it with every default filled in and every path
    made absolute against the list's directory.

    \\detail Each clip in the result has "kind" ("video" or "image"), "file" (the absolute video
    or image path), "in_ms", "out_ms" (0 and duration_ms for an image clip), "length_ms" (its
    timeline length: out_ms - in_ms for a video clip at speed_percent 100, (out_ms - in_ms) *
    100 // speed_percent otherwise, duration_ms for an image clip), "xfade_ms", "transition"
    ("fade" or "black"), "audio" (False for an image clip and for speed_percent != 100) and
    "speed_percent" (100 for an image clip). A crossfade must be below both neighbouring
    clips' length_ms. <existing message list, plus the messages of the Design section, in the
    stated order>"""

def total_ms(edit: dict) -> int:
    """sum(length_ms) - sum(xfade_ms) over the clips of a validated edit."""

def build_command(edit: dict, out_path: pathlib.Path, font: str) -> list[str]:
    """<existing contract> \\detail An image clip's input is "-loop", "1", "-framerate", "<fps>",
    "-t", "<length s, three decimals>", "-i", "<image>"; its video chain has no trim=start and
    ends in trim=duration=<length s>; a speed clip's chain has
    setpts=(PTS-STARTPTS)*100/<speed_percent>,trim=duration=<length s>; a silent clip's audio is
    anullsrc of its length_ms; a join with transition "black" uses xfade=transition=fadeblack.
    An edit list without image clips, transitions or speed_percent gives the same argv as
    before."""
```

### Blast radius

`tools/clip_edit/edit.py` (`py_library //tools/clip_edit:edit`); `bazel query 'rdeps(//..., //tools/clip_edit:edit)' | wc -l` = 4: the library, `edit_test`, `edit_smoke_test` and the `//:smoke` suite. One module, 1 coder file, about 30 coder turns.

### Derived data

None. `examples/demo_edit.json` stays valid and keeps its argv.

## Acceptance criteria

- `python3 tools/clip_edit/edit.py tools/clip_edit/examples/demo_edit.json out.mp4 --dry-run` prints the same output before and after the change.
- An edit list with an image clip, a `black` join and a `speed_percent` clip loads, and `--dry-run` prints `# total_ms` equal to `sum(length_ms) − sum(xfade_ms)` and an argv with `-loop 1`, `fadeblack` and `setpts=(PTS-STARTPTS)*100/<P>` (pinned by `//tools/clip_edit:edit_test`).
- Each new message is raised for its case (pinned by `edit_test`).
- `//tools/clip_edit:edit_smoke_test` renders an edit with a video clip, a black join into a 1000 ms image clip and a 400 % speed clip; ffprobe's duration equals `total_ms` within one frame.
- The file `docs/issues/nit-26-11-30-02-clip-edit-fc-match-test-needs-host-tool.md` and its link in `edit_test.py` are gone, and `edit_test` passes with `shutil.which("fc-match")` faked to None.

## Test contract

- `load_edit`:
  - Classes: video clip (speed 100, speed > 100), image clip, mixed lists.
  - Boundaries: `speed_percent` 99, 100, 10000 and 10001; `duration_ms` 0 and 1; a speed clip whose length floors to 0 vs to 1 ms (for example out − in = 99 at 10000 vs 100 at 10000); xfade equal to a neighbour's `length_ms` (error) and one below it (ok), for an image neighbour and a sped-up neighbour.
  - Errors: `transition` on clip 0 and on a clip with xfade 0; an unknown transition; `file` and `image` together and neither; each forbidden key on an image clip; `duration_ms` on a video clip.
  - The order of checks: for a clip with two violations, the earlier one in the stated order is raised.
  - The returned fields (`kind`, `length_ms`, `audio` forced false).
- `total_ms`: the sum relation over a mixed list.
- `build_command`:
  - an image input's six-token prefix before its `-i`;
  - a speed chain's setpts and duration tokens;
  - `fadeblack` only on black joins;
  - anullsrc for image and speed clips;
  - the unchanged argv for the demo list (compare against the argv a list without new keys produced at the start of the test file's fixtures, not a stored literal).
- `main`: a missing `image` file gives `edit: missing file '<path>'`, exit 2.
- Smoke (manual, real ffmpeg): the scenario in Acceptance, skipping as the existing smoke does.
- Issue 26-11-30-02: `_real_run_with_fc_match` also fakes `shutil.which`.
- Do not test: ffmpeg's visual output beyond duration, encoder flags, the exact formatting of numbers beyond the three-decimal seconds already pinned.

## Playtest steps

- P-REP-27 Cards and fast forward. Write an edit list in a temp directory with these clips:
  1. 3 s of any capture mp4;
  2. a 1000 ms image clip of `generated/titles/grab.png` (or any 1920x1080 PNG), `xfade_ms` 400, `transition` black;
  3. the same capture at `speed_percent` 800, `xfade_ms` 400, `transition` black.

  Render it and watch. Correct: the footage dims to black, the card fades up from black, stays readable for about half a second and dims to black again, and the sped-up clip fades in silent at 8× speed. Wrong: a hard cut, a grey (not black) midpoint, audio at 8×, or a card shown for less than a few frames. Over-corrected: the fades are so long the card never reaches full brightness.

## Sequencing

1. `edit.py`: validation and the normalised clip fields (`kind`, `length_ms`, `transition`, `speed_percent`), with `total_ms` on `length_ms`. Builds alone; the existing argv is unchanged.
2. `edit.py`: argv for image inputs, speed chains and `fadeblack`; docstrings of `load_edit`, `build_command` and `main` updated to the sketch.
3. Tester: unit and smoke cases, the 26-11-30-02 fix, and the deletion of the issue file and its link.

Disjoint from `PLAN-unbound-alphabet` and every other open plan; runs in parallel.

## Out of scope / follow-ups

- Image titles over footage, if a later video wants titles on moving footage.
- Logo-font "stretch" transitions (backlog stretch goal).
- Next parts of the series: see `PLAN-unbound-alphabet.md` "Out of scope / follow-ups".

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (ffmpeg graph run above).
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed; the ffmpeg graph was run directly.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (no sim code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
