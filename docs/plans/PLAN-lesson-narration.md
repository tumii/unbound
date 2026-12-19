# PLAN-lesson-narration: Kokoro reads a learning video's cards

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-18-spawning.md ("card texts (including the 'today we learn') shall be read by kokoro (interview advent videos' voice)")
Concept sources: none (video tooling)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 6. Independent of 5a/5b (disjoint files).

## Goal

Video 18 speaks its texts: the interviewer's voice (Kokoro `af_heart`, as in the interview videos 12–14) reads the title card, every point panel, every design-note card and the summary. The developer chose all four card kinds. A card stretches when its narration is longer than the card. The game sound under a point is ducked while the voice speaks. Narration is opt-in per lesson, so videos 06–10 rebuild exactly as before.

## Scope

- In: a lesson key `"narration": true`; optional `say` overrides (title, segments, summary rows); the spoken text of each card by a fixed rule; Kokoro synthesis through `tools/voice/speak.py` with a cache; stretching title, segments, design cards, coda entries and summary to fit; mixing the voice over each segment's audio with ducking; the title and summary as clips with audio when narrated.
- Out: the ad card and the outro title (not chosen); other voices or languages; subtitles; any change to un-narrated lessons' output.

## Current state

- `tools/capture/advent/lesson.py` (1482 lines), format in `tools/capture/advent/LESSON.md`. `load_lesson` (`:545`) validates the lesson's keys ("No other key is allowed", LESSON.md line 63). `expected_length_ms` (`:867`) and `build_edit` (`:888`) build the timeline. Title (`timing["title_ms"]`, 1500 in `series.json`), summary (`lesson["summary_ms"]`) and ad are **image clips without audio**. Segments, design segments, outro and coda clips are rendered mp4s with `"audio": true`, made by `_segment_command` (`:1044`), `_design_command` (`:1153`) and `_outro_command` (`:1189`) with ffmpeg filter graphs. Their audio is the capture's, cut to the played span and padded with silence through the hold, or `anullsrc=r=48000:cl=stereo` without one.
- Texts: `kicker`, `title`, `points` (1–6 keywords), each split/grid segment's `point` (1-based), `body` (a text, or a list of 1–6 lines, `""` a blank line) and optional `note`; a design segment's `design.heading` and `design.lines` (a text, or `{"text", "level"?, "accent"?}`); `summary` rows `{"key", "body"}`. In a run of segments of one point, the body list grows by lines from one segment to the next (video 10, runway `PLAN-RUNWAY-advent.md` "2a").
- Kokoro: `tools/capture/advent/INTERVIEW.md:82-95`: `generated/kokoro/venv/bin/python tools/voice/speak.py --model generated/kokoro/models/kokoro-v1.0.onnx --voices generated/kokoro/models/voices-v1.0.bin --voice af_heart --lang en-us --text "<T>" --out <wav>`. `speak.py` arguments (`:46-52`): `--model --voices --voice --lang --text --out`, optional `--speed` (default 1.0).
- Tests: `tools/capture/advent/lesson_test.py` (pure functions) and `lesson_smoke_test.py` (renders with ffmpeg, tagged smoke), both under `//tools/capture/advent`.

## Design

All changes are in `tools/capture/advent/lesson.py`, its tests and `LESSON.md`, which the coder may edit: it is the tool's format doc beside the code, not a knowledge doc. If the path guard refuses `LESSON.md`, the coder hands the text to the orchestrator.

### Lesson keys

- `"narration"`: optional boolean, default false. False: nothing below happens and the output is unchanged.
- `"title_say"` (top level), `"say"` (on a split, grid or design segment, a coda entry, a summary row): optional text replacing the automatic spoken text; `""` means that card is silent. Allowed only with `"narration": true` (`load_lesson` names the key otherwise: `lesson: say needs narration`). `say` texts are printable ASCII, not only spaces unless exactly `""`.

### Spoken text (`spoken_texts(lesson)`, pure)

One entry per narrated card, in timeline order: `("title", text)`, `("segment_<k>", text)` for k from 1, `("coda_<j>", text)`, `("summary", text)`. Rules, where `sentence(s)` strips trailing spaces and appends "." unless s already ends in `.`, `!`, `?` or `:`:
- title: `title_say`, else `kicker + " " + title`.
- split or grid segment k: `say`, else the sentences of these parts, joined by one space:
  1. the point keyword (`points[point-1]`), when k starts a run (as `_starts_run`);
  2. the body's new lines. For a list body: the entries after the previous segment's body when that segment has the same point, is not a design segment, and its body is a list that is a prefix of this one; otherwise all entries. Blank `""` entries are skipped. For a text body: the text, unless the previous same-point segment's body is the same text;
  3. the note, when present and not equal to the previous same-point segment's note.
  An empty result means the segment is silent.
- design segment and coda entry: `say`, else the sentences of the heading, then each line's text and, when present, its accent.
- summary: the sentences of each row's `say`, else `key + ": " + body`, joined by one space; empty when every row's say is `""`.

### Synthesis

- `synthesize(text, out_wav, kokoro_dir)`: runs `<kokoro_dir>/venv/bin/python tools/voice/speak.py --model <kokoro_dir>/models/kokoro-v1.0.onnx --voices <kokoro_dir>/models/voices-v1.0.bin --voice af_heart --lang en-us --text <text> --out <out_wav>` through `_run_tool("speak", ...)` (exit 1 "lesson: speak failed" on failure). The voice and language are the constants `NARRATION_VOICE = "af_heart"` and `NARRATION_LANG = "en-us"`.
- Cache: `<work>/narration/<sha1 of voice + "\n" + text, first 16 hex>.wav`; an existing file is reused.
- New argument `--lesson FILE` (default `tools/capture/advent/NN/lesson.json`): the lesson file to load in place of the video's own; everything else (sections, work, out, timing) still follows NN. `_parse_args` (`:946`) takes it like `--work`.
- New argument `--kokoro DIR` (default `<checkout>/generated/kokoro`). With narration on and `<DIR>/venv/bin/python` missing: exit 3 with `lesson: missing <DIR>/venv/bin/python` (the "missing input" code). A `--dry-run` measures existing cached narration and treats a missing one as 0 ms without synthesizing.
- `synthesize` is a module-level function that the tests replace (monkeypatch) with a stub writing a tone WAV through ffmpeg.

### Timing (pure)

- `NARRATION_LEAD_MS = 400` (the voice starts this far into its card: after the 300 ms fade plus 100 ms), `NARRATION_TAIL_MS = 400`.
- `narrated_card_ms(card_ms, voice_ms)` = `max(card_ms, NARRATION_LEAD_MS + voice_ms + NARRATION_TAIL_MS)`; voice_ms 0 (silent) gives card_ms.
- Title: the effective `title_ms` is `narrated_card_ms(timing["title_ms"], voice)`. Summary likewise with `summary_ms`.
- Segment k, design segment, coda entry: its length (played span + hold_ms) grows by extending `hold_ms` by `max(0, narrated_card_ms(length, voice) - length)`; the played span never changes. The outro is untouched.
- The existing `expected_length_ms`/`build_edit` run unchanged on a copy of `timing` and `lesson` carrying these effective values (title_ms, summary_ms, hold_ms), so their contracts and tests stay as they are. `build_edit` gains `narrated_cards=frozenset()`: a key in it (`"title"`, `"summary"`) makes that clip `{"file": assets[key], "in_ms": 0, "out_ms": <its ms>, "audio": true}` in place of the image clip, with the same join.

### Mixing

- Title and summary when narrated: rendered to `<work>/title.mp4` / `summary.mp4`. The card PNG loops for the effective length, the voice is delayed by `NARRATION_LEAD_MS` and padded with silence to the length. AAC 48 kHz stereo, video settings as the segments' (`assemble.OUTPUT`).
- Segments, design segments and coda entries with a voice: their existing ffmpeg graph gains the voice WAV as one more input. The source audio (capture or silence) is ducked to 0.3 (about −10.5 dB) for t in `[NARRATION_LEAD_MS, NARRATION_LEAD_MS + voice_ms]` (`volume='if(between(t,a,b),0.3,1)':eval=frame`). The voice, resampled to 48 kHz stereo and delayed by `NARRATION_LEAD_MS` (`adelay`), is mixed in with `amix=inputs=2:normalize=0:duration=first`. The output keeps the segment's length.

### Public API sketch (Python, in `lesson.py`)

```python
NARRATION_VOICE = "af_heart"
NARRATION_LANG = "en-us"
NARRATION_LEAD_MS = 400
NARRATION_TAIL_MS = 400

def spoken_texts(lesson):
    r"""\brief The narrated cards of `lesson` in timeline order as (key, text) pairs: "title",
    "segment_<k>" (k from 1, every segment), "coda_<j>" (j from 1), "summary"; text "" for a
    silent card. Rules: Design "Spoken text". Empty list when lesson lacks "narration": true.
    \pre lesson passed load_lesson. Pure."""

def sentence(text):
    r"""\brief `text` with trailing spaces removed and "." appended unless it ends in ".",
    "!", "?" or ":". Pure."""

def narrated_card_ms(card_ms, voice_ms):
    r"""\brief max(card_ms, NARRATION_LEAD_MS + voice_ms + NARRATION_TAIL_MS), or card_ms when
    voice_ms is 0. \pre card_ms >= 0, voice_ms >= 0. Pure."""

def narrated_timing(timing, lesson, voice_ms):
    r"""\brief (timing', lesson') copies with title_ms, summary_ms and every segment's and coda
    entry's hold_ms extended per Design "Timing"; voice_ms maps spoken_texts keys to measured
    ms (a missing key counts as 0). The inputs are not modified. Pure."""

def narration_path(work, text):
    r"""\brief <work>/narration/<first 16 hex of sha1(NARRATION_VOICE + "\n" + text)>.wav.
    Pure."""

def synthesize(text, out_wav, kokoro_dir):
    r"""\brief Runs speak.py with af_heart / en-us (Design "Synthesis") to write out_wav;
    exits 1 with "lesson: speak failed" when it fails."""
```

`build_edit(timing, lesson, segment_ms, assets, coda_ms=(), narrated_cards=frozenset())`: doc adds the `narrated_cards` rule above; with the default it is unchanged.

### Blast radius

Python only: `tools/capture/advent/lesson.py`, `lesson_test.py`, `lesson_smoke_test.py`, `LESSON.md`, and `BUILD.bazel` if the smoke test needs a data dep. No C++ target changes. Size: 4–5 files, one tool, about 80 coder turns.

### Derived data

None. Existing lessons have no `"narration"` key and render unchanged: `lesson_test.py`'s existing cases stay green untouched.

## Acceptance criteria

- `load_lesson` accepts `narration`, `title_say` and `say` as specified and refuses `say`/`title_say` without narration with `lesson: say needs narration`.
- `spoken_texts`, `sentence`, `narrated_card_ms`, `narrated_timing`, `narration_path` exist as sketched; `build_edit` without `narrated_cards` returns exactly what it returns today.
- A lesson with `"narration": true` renders a video whose title card, segments, design cards and summary carry the voice, with each card at least `NARRATION_LEAD_MS + voice + NARRATION_TAIL_MS` long; a `--dry-run` prints the stretched edit list.
- Without `"narration"` the edit list and all renders are byte-for-byte the current ones (the existing tests stay green unchanged).
- `LESSON.md` documents the three keys, the spoken-text rule, the lead and tail, ducking and `--kokoro`.

## Test contract

- `sentence`: "a" gives "a."; "a." unchanged; "a?" unchanged; "a:" unchanged; "a  " gives "a.".
- `spoken_texts`: no narration gives []; the title without and with `title_say`; a run of three segments of point 1 with growing list bodies ["x"], ["x", "y"], ["x", "y", "z"] gives "kw. x.", "y.", "z."; a segment of another point repeats that point's keyword; a text body equal to the previous same-point segment's is skipped; a changed note is read, an unchanged one is not; `say: ""` gives ""; a design card reads heading, lines and accents; the summary reads "key: body." per row; a row's `say` replaces it.
- `narrated_card_ms`: (1500, 0) gives 1500; (1500, 600) gives 1500 (400 + 600 + 400 = 1400 < 1500); (1500, 1000) gives 1800; boundary (1500, 700) gives 1500 (exactly 1500).
- `narrated_timing`: title_ms and summary_ms extended; a segment of 4000 played + 0 hold with a 3500 ms voice gets hold_ms 300; the input dicts unchanged; a missing voice key counts as 0.
- `narration_path`: equal texts give equal paths, different texts different paths, under `<work>/narration/`.
- `load_lesson`: the new keys' type errors and the `say needs narration` refusal.
- `_parse_args`: `--lesson FILE` and `--kokoro DIR` accepted with a value, refused (None) without one; defaults unchanged when absent.
- Smoke (`lesson_smoke_test.py`, existing smoke tag): a two-segment lesson with `"narration": true`, `synthesize` monkeypatched to write a 1.0 s 440 Hz tone WAV through ffmpeg. The output's duration equals `expected_length_ms` of the narrated timing within one frame; the title clip has an audio stream; the first segment's audio between 400 and 1400 ms holds the tone (its RMS above the ducked capture's).
- Not tested: Kokoro itself, pronunciation, the ducking factor's loudness.

## Playtest steps

- P-ADV-01 (new area ADV, the advent video tools on `main`; the feature branch's area VID stays separate) Narrated lesson: copy `tools/capture/advent/10/lesson.json` to `generated/advent/narration_check/lesson.json`, add `"narration": true`, and run `python3 tools/capture/advent/lesson.py 10 --lesson generated/advent/narration_check/lesson.json --work generated/advent/narration_check/work --out generated/advent/narration_check/10.mp4` (video 10's captures in `generated/advent/10/` must exist, as for its own render).
  - Correct: the title card says "today we learn about weapons" in the interview voice and stays until the sentence ends; each point's first segment names its point, then its new lines; the game sound dips while the voice speaks and comes back; the summary is read row by row; no sentence is cut off at a card's end; the ad card is silent.
  - Wrong: a voice running into the next card, a card read twice, the game sound not ducked.
  - Over-corrected: cards held long after the voice ends (more than about half a second of silence before the fade).

Supersedes no step.

## Sequencing

1. Pure functions and `load_lesson` keys (`sentence`, `spoken_texts`, `narrated_card_ms`, `narrated_timing`, `narration_path`). `bazel test //tools/capture/advent:lesson_test`.
2. `synthesize`, the cache, `--lesson`, `--kokoro`, the dry-run measuring.
3. Rendering: title/summary clips, segment/design/coda voice inputs and ducking, `build_edit`'s `narrated_cards`. The smoke test.
4. `LESSON.md`. Then `tools/run_tests.sh`.

Parallel with `PLAN-capture-taps` and `PLAN-live-capture` (disjoint files).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source: lead 400 = fade_ms 300 (`series.json`) + 100; tail 400 (stated engineering choice); duck 0.3 (stated choice, about −10.5 dB); title_ms 1500 (`series.json`).
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge (Python tool only).
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
