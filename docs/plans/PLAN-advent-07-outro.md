# PLAN-advent-07-outro: an optional "... and shenanigans" outro in learning videos

Status: ready
Pair: low
Backlog source: the developer's video 07 brief, recorded in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 07: skiing", finale row; piece L-07-outro)
Concept sources: none (video tooling; no game rule changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 07 ends on a short full-screen "... and shenanigans" clip after the summary card and before the ad, as videos 02–05 did. `lesson.py` builds every learning video from its `lesson.json` and has no full-screen segment, so the lesson file gains an optional `outro` block. It is a title card in the logo lettering followed by one or more full-screen capture clips.

## Scope

- In:
  - the optional top-level key `outro` in `lesson.json`, checked by `load_lesson`;
  - its title card `outro_title.png`;
  - its clips rendered as `outro_<j>.mp4`;
  - its place in `build_edit` and `expected_length_ms`;
  - its captures in the missing, short and fade checks of `main`;
  - `LESSON.md` updated to match.
- Out:
  - speed marks, holds or an info panel on outro clips;
  - more than one outro;
  - any change to `assemble.py`, `series.json`, `edit.py` or the 06 lesson;
  - video 07's `lesson.json` (piece L-07-asm);
  - the finale captures (piece L-07-wall).

## Current state

All in `tools/capture/advent/lesson.py` (880 lines), documented in `tools/capture/advent/LESSON.md`:
- **`load_lesson(path, point_limit)`:**
  - The top-level keys are exactly `logo_from`, `kicker`, `title`, `points`, `segments`, `summary_ms`, `summary`, checked by `_keys(lesson, "lesson", (...))`; there are no optional keys yet.
  - Helpers: `_text`, `_is_file`, `_is_int`, `_object`, `_keys(block, where, required, optional)` and `_require(ok, where, key, what)`.
  - Messages read `"<where>: <key> must be <what>"`.
  - `kicker` and `title` additionally pass `alphabet.check_text`; a refusal raises `LessonError(f"lesson: {key}: {problem}")`.
- **`expected_length_ms(timing, lesson, segment_ms)`:** `logo_ms + title_ms + sum(segment_ms) + summary_ms + ad_ms - (runs + 3) * fade_ms`.
- **`build_edit(timing, lesson, segment_ms, assets)`:**
  - The clips are logo_from, logo, title, `segment_<k>` files (`in_ms` 0, `out_ms` segment_ms, `"audio": true`), summary, ad.
  - The fade joins carry `"xfade_ms": fade_ms, "transition": "black"` (`join(clip, faded)`), and a cut carries `"xfade_ms": 0`.
  - Its clip_edit length equals `expected_length_ms` (pinned by `lesson_test.py`).
- **`main`:**
  - It collects the capture uses with `_segment_uses` and prints `lesson: missing <path>` (exit 3).
  - It measures each distinct file once with `_measure_ms` and prints `lesson: <path> is <m> ms, shorter than <n> ms` (exit 3).
  - It refuses any segment not longer than `fade_ms` (exit 3).
  - Then it renders the PNGs (`make_title` through `_run_tool`) and each `segment_<k>.mp4` with ffmpeg (`_segment_command`: trim, `fps=60`, `_fit`, audio or `anullsrc` silence when `_has_audio` says none).
  - Finally it writes `assembly.json` and runs `tools/clip_edit/edit.py`.
- **Batch 1's "... and shenanigans" card:** `assemble.py` renders it with `make_title.py TEXT OUT` and the default tagline "in Unbound" (`assemble.py` line 388), shown for `title_ms`, then the section after a fade. The outro repeats that look.
- **Timing:** `series.json` sets `title_ms` 1500 and `fade_ms` 300. `edit.py` scales and pads every clip to the output size itself, but `lesson.py` renders its segments to 1920 × 1080 at 60 fps with an audio track first, and the outro does the same so every edit clip has audio.
- **Tests:** `lesson_test.py` (unit) and `lesson_smoke_test.py` (a two-point lesson built for real from generated captures, `manual`/`smoke`, part of `//:smoke`).

## Design

Files: `tools/capture/advent/lesson.py` and `tools/capture/advent/LESSON.md`. No BUILD change, no new dependency.

### The `outro` block

```json
"outro": {"title": "... and shenanigans",
          "clips": [{"file": "finale_pov.mp4", "in_ms": 100, "out_ms": 3100},
                    {"file": "finale_stay.mp4", "in_ms": 100, "out_ms": 3100}]}
```

- Optional top-level key, placed in the file after `summary` (key order in JSON does not matter; the check runs after `summary`).
- `title`: a text (`_text`) that also passes `alphabet.check_text` (the logo lettering).
- `clips`: a list of 1 to 4 clips (`OUTRO_CLIP_LIMIT = 4`, an engineering choice: a finale is a few shots). Each clip has exactly the keys `file` (`_is_file`), `in_ms` (int ≥ 0) and `out_ms` (int > `in_ms`), times in the capture file's clock.

### Timeline

After the summary: the outro title card (`title_ms`, fade through black from the summary), then clip 1 (fade through black from the card), then each further clip (hard cut), then the ad (fade through black, as today).

```
length = logo_ms + title_ms + sum(segments) + summary_ms + ad_ms - (runs + 3) * fade_ms
         + [outro] (title_ms + sum(clips) - 2 * fade_ms)
```

A clip lasts `out_ms - in_ms`. Without an outro, the timeline and the length are unchanged.

### Rendering

- `outro_title.png` is rendered by `make_title.py <outro title> <work>/outro_title.png`, with no `--kicker` and the default tagline. It runs after `summary.png` and before `ad.png` in the render order.
- Each clip j (1-based) is rendered to `<work>/outro_<j>.mp4` by `_outro_command`, after the segments:
  - it plays the clip's `[in_ms, out_ms)` at `fps=60`, fitted to 1920 × 1080 with `_fit(FRAME_W, FRAME_H)`;
  - H.264 yuv420p at `assemble.OUTPUT["crf"]`, AAC 48 kHz;
  - audio is the capture's own, cut to the span, or silence when `_has_audio` reports no audio stream.
- The edit list takes `outro_<j>.mp4` as `{"file", "in_ms": 0, "out_ms": out_ms - in_ms, "audio": true}`.

### Checks in `main`

- The outro's files join the capture uses after the segments' (tiles row-major as today, then clips in order): missing files, the measure (each distinct file once) and the short check all cover them, with the same messages.
- A clip whose `out_ms - in_ms` is not longer than `fade_ms` prints `lesson: outro.clips[<j>] is <m> ms, not longer than fade_ms` (j 0-based). This runs after the segment lines and the summary line, in the same exit-3 group.

### Public API sketch

```python
OUTRO_CLIP_LIMIT = 4

def load_lesson(path, point_limit=POINT_LIMIT):
    r"""... (existing text unchanged, plus:)
    Optional top-level key "outro": {"title": text, "clips": list of 1..OUTRO_CLIP_LIMIT
    {"file": file, "in_ms": int >= 0, "out_ms": int > in_ms}} (no other key in the block or a
    clip). Checked after summary, in this order: "outro: must be an object"; its keys (unknown
    first, then required) with <where> "outro"; "outro: title must be a non-empty string of
    printable ASCII, not only spaces"; alphabet.check_text(title), a refusal giving
    "outro: title: <message>"; "outro: clips must be a list of 1 to 4 clips"; per clip j
    (0-based, <where> "outro.clips[<j>]"): "<where>: must be an object", its keys, "<where>:
    file must be a file name ending in .mp4", "<where>: in_ms must be a non-negative integer",
    "<where>: out_ms must be an integer above in_ms". A lesson without "outro" loads as
    before."""

def expected_length_ms(timing, lesson, segment_ms):
    r"""\brief logo_ms + title_ms + sum(segment_ms) + summary_ms + ad_ms - (runs + 3) * fade_ms,
    plus, when lesson has "outro", title_ms + sum(out_ms - in_ms over its clips) - 2 * fade_ms.
    \pre as before. Pure."""

def build_edit(timing, lesson, segment_ms, assets):
    r"""... (existing text, with:)
    \pre assets also maps "outro_title" and "outro_<j>" (j from 1) when lesson has "outro".
    \detail ... summary (summary_ms); when lesson has "outro": outro_title (title_ms, an
    image clip, "xfade_ms" fade_ms, "transition" "black"), then each clip j as {"file":
    outro_<j>, "in_ms": 0, "out_ms": out_ms - in_ms, "audio": true}, clip 1 faded ("xfade_ms"
    fade_ms, "transition" "black"), later clips cut ("xfade_ms" 0, no "transition"); then ad
    (ad_ms, faded). With fade_ms 0 no join after the logo has a "transition". Its clip_edit
    length equals expected_length_ms(timing, lesson, segment_ms). Pure."""

def _outro_command(clip, sections, audio_file, out):
    r"""\brief The ffmpeg argv rendering one outro clip to a 1920x1080, 60 fps mp4: the
    capture <sections>/<file> over [in_ms, out_ms) fitted to 1920x1080 on black, H.264
    yuv420p at assemble.OUTPUT["crf"], AAC 48 kHz; audio from audio_file cut to the same span,
    or silence when audio_file is None; the output lasts out_ms - in_ms."""
```

In `main`'s docstring:
- the outro uses join the missing, short and measure lines;
- the new fade line, `lesson: outro.clips[<j>] is <m> ms, not longer than fade_ms`;
- the renders `outro_title.png` (after `summary.png`, before `ad.png`) and `outro_<j>.mp4` (after the segments);
- the dry run lists the outro clips in the edit.

The `LESSON.md` text follows the same contract:
- the `outro` example and rules in "The lesson file";
- "Order and length" gains the outro clips and the extended formula;
- the `--work` list gains `outro_title.png` and `outro_<j>.mp4`.

### Blast radius

`//tools/capture/advent:lesson`: 4 rdeps (`lesson`, `lesson_test`, `lesson_smoke_test`, `//:smoke`; `bazel query 'rdeps(//..., //tools/capture/advent:lesson)'`). Two files for the coder, one module (`tools/capture/advent`), about 25 coder turns.

### Derived data

None. `06/lesson.json` has no `outro`, so its edit list and length stay byte-identical. No rendered video is checked in.

## Acceptance criteria

- `load_lesson` accepts every lesson that loads today unchanged. It accepts an `outro` with 1 to 4 valid clips and refuses each violation listed in the API sketch with the exact message.
- For a lesson with an outro, `build_edit`'s clip list ends with summary, outro_title, outro_1 … outro_n, ad, joined as the API sketch says, and its clip_edit length equals `expected_length_ms`.
- For a lesson without an outro, `build_edit` and `expected_length_ms` return what they return today (the existing `lesson_test.py` cases pass unchanged).
- `lesson.py NN --dry-run` on a lesson with an outro whose clip file is missing prints `lesson: missing <sections>/<file>` and exits 3. If the file is shorter than the clip's `out_ms`, it prints the short line and exits 3. If a clip is not longer than `fade_ms`, it prints `lesson: outro.clips[<j>] is <m> ms, not longer than fade_ms` and exits 3.
- A real build of a lesson with an outro writes `outro_title.png`, `outro_<j>.mp4` (each 1920 × 1080, 60 fps, with an audio stream) and an output whose duration matches `expected_length_ms` within 17 ms, the tolerance `lesson_smoke_test.py` already uses (line 147).
- `LESSON.md` documents the `outro` key, its order and the extended length formula.
- `tools/run_tests.sh` is green.

## Test contract

- **`load_lesson`:**
  - Valid classes: no `outro`; an `outro` with 1 clip; an `outro` with 4 clips; a title using `.` and spaces ("... and shenanigans").
  - Refusals, one case each, asserting the documented message:
    - `outro` not an object;
    - an unknown key in the block or in a clip;
    - a missing `title` or `clips`;
    - a title that is only spaces or non-ASCII;
    - a title the logo alphabet refuses (an upper-case letter other than U);
    - `clips` empty, 5 clips, or not a list;
    - a clip that is not an object;
    - a file with a `/` or without `.mp4`;
    - `in_ms` −1, or `in_ms` as a bool;
    - `out_ms` equal to `in_ms`.
  - Boundaries: `in_ms` 0 accepted; `out_ms` = `in_ms` + 1 accepted.
- **`expected_length_ms` / `build_edit`:**
  - With an outro, the length equals the clip_edit length of the list (`edit.py`'s own length rule, as the existing tests do).
  - The outro adds exactly `title_ms + sum(clips) - 2 * fade_ms` to the same lesson without it.
  - The joins: summary → outro_title faded; outro_title → clip 1 faded; clip 1 → clip 2 a cut; the last clip → ad faded. With `fade_ms` 0, no `transition` after the logo.
- **`main`:**
  - Dry run with a temp `LESSON_ROOT` and sections dir:
    - the outro's missing file gives the missing line and exit 3;
    - a capture shorter than `out_ms` gives the short line and exit 3;
    - a clip of `fade_ms` ms gives the fade line and exit 3;
    - a valid outro prints an edit list that contains the outro clips.
  - A file used by both a segment and an outro clip is measured once and listed missing once.
- **Smoke** (`lesson_smoke_test.py`): the existing two-point lesson plus an `outro` with two generated captures, one with an audio stream and one without. The build exits 0. `ffprobe` shows `outro_1.mp4` and `outro_2.mp4` at 1920 × 1080, 60 fps, each with an audio stream, and the output's duration matches `expected_length_ms` within 17 ms.
- **Not tested:** the title card's pixels, exact ffmpeg argv strings, the value of `OUTRO_CLIP_LIMIT` beyond the 4/5 boundary the contract names.

## Playtest steps

- P-REP-71 Lesson outro (`bazel test //tools/capture/advent:lesson_smoke_test --test_output=errors`, then open `lesson.mp4` from `bazel-testlogs/tools/capture/advent/lesson_smoke_test/test.outputs/outputs.zip`).
  - Correct: after the summary card, a black fade, then a full-screen card reading the outro title in the logo lettering with "in Unbound" under it; a fade, then the outro clips full screen with no info column, the second following the first by a hard cut; a fade to black, then the ad.
  - Wrong: the info column or a speed mark over an outro clip; an outro clip squeezed into the left four fifths; the outro before the summary.
  - Over-corrected: a fade between the outro clips.
- Supersedes nothing.

## Sequencing

1. `lesson.py`: `OUTRO_CLIP_LIMIT` and the `outro` check in `load_lesson` (the top-level `_keys` call gains `optional=("outro",)`), with its docstring. The tree stays green: no lesson has an outro.
2. `lesson.py`: `expected_length_ms` and `build_edit` with the outro, with their docstrings.
3. `lesson.py`: `_outro_command`, and in `main` the outro uses, the fade line, `outro_title.png`, the `outro_<j>.mp4` renders and the assets, with the docstring.
4. `LESSON.md`.

Disjoint from L-07-map, L-07-trail and L-07-wall; runs in parallel with any of them.

## Open questions

None.

Decided with the batch-1 convention, not asked: the outro opens with a "... and shenanigans" title card (`title_ms`, default tagline) as videos 02–05 did, and the finale ends on the standard `fade_ms` fade to black into the ad.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none here.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants: not touched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
