# PLAN-advent-18-final: video 18 summary card says one line

Status: ready
Pair: low
Backlog source: docs/plans/PLAN-RUNWAY-advent-18.md (final cut, developer request)
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The summary card of advent video 18 stops reading its six rows aloud; the voice says only "Today we learned about spawning in Unbound." The card then holds for its authored `summary_ms` (6000 ms, within the 6000–9000 ms of videos 06–10) instead of about 18 s of static frame.

## Scope

- In: `tools/capture/advent/18/lesson.json` summary rows' `say`; re-render of `generated/advent/final/18.mp4`; `tools/capture/advent/18/README.md` render length; the summary item of issue `26-12-19-04`.
- Out: any change to `lesson.py`, `LESSON.md` or the narration rules; any re-capture (`scenes.sh` is not run); the other leftovers of issue `26-12-19-04`.

## Current state

- `spoken_texts` (`tools/capture/advent/lesson.py:944`) reads the summary as each row's `say`, else `key: body`, through `sentence`, joined by a space; a row whose `say` is `""` is skipped.
- `narrated_card_ms` (`lesson.py:982`) makes the card `max(summary_ms, 400 + voice_ms + 400)`; today the six rows make `summary.mp4` 17.97 s against `summary_ms` 6000.
- Row 4 (`loadout menu`) already carries a `say`; the other rows have none.

## Design

Data only, in `18/lesson.json`:
- row 0 (`team`) gets `"say": "Today we learned about spawning in Unbound."`;
- rows 1–5 get `"say": ""` (row 4's existing `say` is replaced).

The line is about 3 s of Kokoro speech, so the card stays at `summary_ms` 6000 (`400 + ~3000 + 400 < 6000`). The card's drawn text does not change.

### Blast radius

One JSON file, one README and one issue file; no Bazel target depends on `lesson.json`. Derived data: `generated/advent/18/lesson/summary.mp4`, the narration cache entry for the new line, `generated/advent/final/18.mp4`.

## Acceptance criteria

- `python3 tools/capture/advent/lesson.py 18 --dry-run` succeeds and its summary clip lasts 6000 ms.
- After the Kokoro render, `ffprobe` gives `summary.mp4` 6.0 s (±0.05 s) and `final/18.mp4` about 12 s shorter than the README's previous 114223 ms; the README states the new length.
- `spoken_texts` for lesson 18 ends with `("summary", "Today we learned about spawning in Unbound.")`.
- Issue `26-12-19-04`'s summary-card item is ticked `[x]`.
- `tools/merge_gate.sh --config=quiet` passes.

## Test contract

None new: `lesson.py` is unchanged and `lesson_test.py` already covers `say: ""` rows and the card stretch.

## Playtest steps

None new; P-ADV-03 (watch `final/18.mp4` with sound) covers it.

## Sequencing

1. Edit `lesson.json`; dry run.
2. Kokoro render (README "How to run", last line, with `--kokoro generated/kokoro`); measure with ffprobe.
3. Update README's render length and tick the issue item; one commit.

## Open questions

## Ready checklist (planner)

- [x] Every number has a source (`summary_ms` from `lesson.json`, 17.97 s from issue `26-12-19-04`, usual hold from lessons 06–10).
- [x] "Current state" cited from `lesson.py` read for this plan.
- [x] No code, header or dependency change; fits the size limit.
- [x] Open questions empty.
