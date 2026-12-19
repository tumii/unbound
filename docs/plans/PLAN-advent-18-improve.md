# PLAN-advent-18-improve: video 18 "spawning", second cut

Status: ready
Pair: normal
Backlog source: docs/backlog/advent17-improve.md (human-owned; its slides are video 18's points)
Concept sources: none (video texts; the game facts were checked in `PLAN-RUNWAY-advent-18.md`, "What the draft's cards claim")
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Depends on: `PLAN-capture-audio-pacing.md` merged (the re-capture needs its audio fix).

## Goal

Re-cut advent video 18 the way the developer reviewed it:
- one main text per card, with the details as small text;
- narration that reads only the main text;
- a "warmup" point instead of "ready";
- an extra voice-over while the loadout is built;
- a cursor that rests on each loadout-editor click so the stat differences can be read;
- roles split into two cards;
- a V-R voice line that sounds when the chat line appears (the capture fix of the first plan, re-captured here).

## Scope

- In:
  - `lesson.py`'s automatic narration of a split or grid segment reads only its body (no keyword, no note);
  - video 18's `lesson.json` (texts, points, segments, summary);
  - `s12_pov.uis` (click pauses, a `build` mark);
  - Ann's script only if her quit would precede the POV's end;
  - `README.md` of video 18;
  - both scenes re-captured and `generated/advent/final/18.mp4` re-rendered.
- Out:
  - the other leftovers of issue `26-12-19-04` (summary hold, segment 7 (build to end) over 20 s, overhang, build tag, voice-page truncation, role-label colours, red pillars, funnel header, arm label);
  - design and coda narration (unchanged);
  - `s3_pov.uis` (unchanged);
  - any game change.

## Current state

- `tools/capture/advent/lesson.py:950` `spoken_texts`: a split/grid segment without `say` reads its point's keyword when it starts a run, then its body's new lines, then its note when it changed (`_segment_sentences`, ending line 947). `tools/capture/advent/LESSON.md` "Narration" (line 115) says the same. Only `18/lesson.json` sets `"narration": true`.
- `tools/capture/advent/18/lesson.json`: points team, loadout, spawn, ready, loadout menu, roles; 7 segments (s12 × 6, s3 × 1); summary rows with `say` on ready and loadout menu. `18/README.md` holds the marks, the segment table (in = from-mark − 200, out = to-mark) and the deviations.
- `18/s12_pov.uis` between `mark menu` and `mark respawn`: 22 `click`s in the loadout screen and editor, each right after its `move`; waits after clicks 500–1200 ms, except the click on the name field, which is followed directly by `keydown Left Ctrl`.
- `18/s12_a.uis` (Ann) quits at script 105 100 ms; the POV's `end` mark is at 86 620.
- `18/scenes.sh` prints each mark's `video_ms`. Marks' `video_ms` equal their script ms: README, and probe `probes/advent18-audio-2/` (all six s3 marks equal).
- Live captures lose audio time under load; `PLAN-capture-audio-pacing.md` fixes it. With the fix, the V-R clip starts 214 ms after the second R (probe `probes/advent18-audio-2/`, BASE 4bce1250c: onset 31.234 s, R at 31.020 s). Before the fix it started 3.76 s early (`probes/advent18-audio-1/`).
- Issue `low-26-12-19-04-advent-18-refine-leftovers.md`: item 1 (the `{!\/}ready` set notation) and the segment-7 half of item 3 (segment 7 at 20.5 s) are resolved by this plan; the orchestrator ticks them at merge.

## Design

### 1. Narration rule (`lesson.py`, `LESSON.md`)

A split or grid segment without `say` speaks only its body's new lines (rule unchanged):
- a list body reads the entries after the previous segment's body, when that segment has the same point, is not a design segment, and its body is a list that is a prefix of this one; otherwise it reads all entries, skipping `""`;
- a text body is read unless that same-point previous segment's body is the same text.

The keyword and the note are never read. An empty result is a silent segment. Title, design, coda and summary narration are unchanged. In `LESSON.md` line 115 and `spoken_texts`' `\detail`, drop "the point's keyword when the segment starts a run" and "then the note when it changed".

### 2. Video 18 texts (`18/lesson.json`)

Developer decisions (2026-12-19):
- narration reads the main text only, as a rule;
- "warmup" replaces "ready" everywhere;
- the spawn summary row is the first spawn card's main text;
- roles keeps its summary.

Every listed line below was measured with `lesson.text_width`: widest body 270 px, widest note 314 px (limit 328), last panel baseline 512 (limit 1040).

```json
{
  "logo_from": "merc.effect",
  "kicker": "today we learn about",
  "title": "spawning",
  "narration": true,
  "points": ["team", "loadout", "spawn", "warmup", "loadout menu", "roles"],
  "summary_ms": 6000,
  "summary": [
    {"key": "team", "body": "select your team"},
    {"key": "loadout", "body": "select your loadout"},
    {"key": "spawn", "body": "click a spot, drag a direction"},
    {"key": "warmup", "body": "ready up to start the round"},
    {"key": "loadout menu", "body": "select from 9 slots", "say": "loadout menu: select from nine slots."},
    {"key": "roles", "body": "pick one, score by it"}
  ],
  "segments": [
    {"split": "s12.mp4", "in_ms": 20300, "out_ms": 26980, "point": 1,
     "body": ["select your team"],
     "note": ["auto joins smaller team", "spectator mode available"]},
    {"split": "s12.mp4", "in_ms": 26780, "out_ms": 30660, "point": 2,
     "body": ["select your loadout"],
     "note": ["selection stays", "can be re-selected", "- in game: via hotkey", "- spawn screen (M)", "- loadout screen (L)"]},
    {"split": "s12.mp4", "in_ms": 30460, "out_ms": 37740, "point": 3,
     "body": ["click a spot,", "drag a direction"],
     "note": ["selection stays", "can be re-selected", "- via spawn screen (M)", "minimum distance", "is enforced"]},
    {"split": "s12.mp4", "in_ms": 37740, "out_ms": 43580, "point": 3,
     "body": ["spawn hold"],
     "note": ["invulnerable during", "countdown", "release on click"]},
    {"split": "s12.mp4", "in_ms": 43380, "out_ms": 50140, "point": 4,
     "body": ["rounds start once", "everybody is ready"],
     "note": ["use text commands", "- !ready  /ready  \\ready", "or vgs menu", "- V-W (forward)"]},
    {"split": "s12.mp4", "in_ms": 49940, "out_ms": BUILD, "point": 5,
     "body": ["select from 9 slots"],
     "note": ["menu shows stats", "select from 3 suits", "selecting new items", "shows the difference", "weapons and throwables:", "see earlier videos"],
     "say": "select from nine slots."},
    {"split": "s12.mp4", "in_ms": BUILD, "out_ms": END, "point": 5,
     "body": ["select from 9 slots"],
     "note": ["menu shows stats", "select from 3 suits", "selecting new items", "shows the difference", "weapons and throwables:", "see earlier videos"],
     "say": "customize your loadouts any time. A new loadout applies on the next spawn."},
    {"split": "s3.mp4", "in_ms": 18680, "out_ms": 25860, "point": 6,
     "body": ["select your role"],
     "note": ["CTF only", "roles are:", "- capper, offense,", "- defense, on flag,", "- (flex)"]},
    {"split": "s3.mp4", "in_ms": 25860, "out_ms": 34260, "point": 6,
     "body": ["scoring depends", "on your role"],
     "note": ["more details in", "tomorrow's video"]}
  ]
}
```

`BUILD` and `END` are the new s12 capture's `build` and `end` mark `video_ms`, as `scenes.sh` prints them.

The other times follow the README rule from the printed marks:
- a segment that starts a point: in = its from-mark − 200, out = its to-mark;
- a continuation of the same point (a cut join): in = the previous segment's out, so no frames repeat.

The values above are those rules applied to the marks before `menu`, which the script does not change. If the new capture prints different `video_ms` for them, use the printed values.

Spoken texts this produces:
- segments 1–5: "select your team.", "select your loadout.", "click a spot, drag a direction.", "spawn hold.", "rounds start once everybody is ready." (sentence-joined as `spoken_texts` does);
- segments 6–7: their `say`;
- segments 8 and 9: "select your role.", "scoring depends on your role.";
- summary: each row's `key: body`, the loadout-menu row via its `say`.

### 3. Click pauses and the build mark (`18/s12_pov.uis`)

Between `mark menu` and `mark respawn`:
- every `click` has `wait 500` directly before it (after its `move`);
- after every `click`, at least 500 ms of `wait` pass before the next `move`, `key`, `keydown` or `type`. Raise a shorter wait to 500, or insert `wait 500` where none is; existing waits of 500 or more stay.

Insert `mark build` on the line after `type Test` (the build starts with the suit pick). The 22 clicks add 11 000 ms, plus 500 after the name-field click: `end` moves from 86 620 to about 98 120 script ms.

Ann (`s12_a.uis`) quits at 105 100. If the POV's `end` mark ends up above 100 100, raise Ann's last `wait` so she quits at least 5000 ms after the POV's `end`; otherwise leave her script alone.

No other script changes. `s3_pov.uis`, `s3_b.uis` and `s3_c.uis` stay as they are; s3 is re-captured for the audio fix only.

### 4. Capture and render

From the coder's worktree, with `PLAN-capture-audio-pacing.md` merged into it, a display, sound, and an otherwise idle machine:

```sh
bazel build //...
tools/capture/advent/18/scenes.sh all
python3 tools/capture/advent/lesson.py 18 --dry-run
python3 tools/capture/advent/lesson.py 18 --kokoro /ai/unbound/generated/kokoro
```

The render writes the main checkout's `generated/advent/final/18.mp4` (README, "Captures").

Measure the V-R clip onset in s3:

```sh
ffmpeg -hide_banner -nostats -ss 18 -t 17 -i generated/advent/18/s3.mp4 -vn \
  -af silencedetect=n=-45dB:d=0.2 -f null - 2>&1 | grep silence_
```

The onset is the first `silence_end` after the `voice` mark (+ 18 s).

### 5. README (`18/README.md`)

Update:
- the marks table (s12 gains `build`; new times);
- the segment table (9 rows, the values used);
- the capture summaries;
- the stills list (keep the existing still times relative to their marks; re-take those after `menu` at the shifted marks).

Add a line "V-R clip onset in s3.mp4: <ms> (second R at voice + 1200 = <ms>)".

Deviations to change:
- replace "Lines wider than 328 px…" with the new splits;
- replace "Segments 6 … and 7 … over 20 s" with "Segment 7 (build to end) is over 20 s; segment 6 and the roles cards are under";
- add "The loadout editor's clicks rest 500 ms before and after, so each stat-difference view is on screen."

Blast radius: Python and data only. `//tools/capture/advent:lesson` and its tests; no C++ target. 6 changed files in one tool directory, about 60 coder turns (most of them the capture and render runs).

### Derived data

- `generated/advent/18/` (captures) and `generated/advent/final/18.mp4` are rebuilt.
- The narration cache `generated/advent/18/lesson/narration/` gains new clips; old ones stay unused.
- No sim, map or version data.
- `docs/status/presentation.md`'s lesson line ("each point's first segment names its point" wording, if present) is the orchestrator's at merge.

## Acceptance criteria

- `spoken_texts` and `LESSON.md` "Narration" state the body-only rule; no keyword or note text is produced for a split or grid segment without `say`.
- `18/lesson.json` equals the JSON above with `BUILD`/`END` (and any differing pre-menu values) taken from the new s12 capture, and `lesson.py 18 --dry-run` exits 0.
- In `s12_pov.uis`, between `mark menu` and `mark respawn`:
  - every `click` line is directly preceded by `wait 500`;
  - every `click` line is followed by `wait` lines totalling at least 500 before the next non-wait line;
  - `mark build` directly follows `type Test`.
- Ann's quit is at least 5000 script ms after the POV's `end` mark.
- `18/README.md` records both `capture.json` summaries; `repeated + dropped + unread` is at most 1 % of frames in each (`scenes.sh` checks it).
- `18/README.md` records the V-R onset; onset − (s3 `voice` video_ms + 1200) lies in [0, 400] ms.
- `generated/advent/final/18.mp4` is rendered with `--kokoro` and its length is in README.
- `tools/run_tests.sh` and `tools/merge_gate.sh --config=quiet` pass.

## Test contract

`spoken_texts(lesson)` (`tools/capture/advent/lesson_test.py`):
- A first segment of a point with a list body and a note: the text is the body's entries as sentences only. It contains neither the keyword nor any note line.
- A segment whose point differs from the previous one: no keyword. This rewrites `test_a_segment_of_another_point_reads_its_keyword`.
- A same-point continuation whose list body extends the previous list: only the added entries.
- A continuation with an equal text body and a changed note: `""` (silent). This rewrites `test_a_changed_note_is_read_and_an_unchanged_one_is_not`.
- A continuation with a different list body (not a prefix): all its entries.
- `say` present: exactly the `say`; `say: ""`: silent.
- Unchanged classes: lessons without narration give `[]`; design segments, coda entries, title and summary as before.

Smoke: the existing lesson smoke test (`lesson_smoke_test.py`) keeps passing. No new smoke test.

Do not test: video 18's texts, its in/out values, the Kokoro voice, the measured onset.

## Playtest steps

- P-ADV-03 Video 18 (spawning), second cut: play `generated/advent/final/18.mp4` with sound.
  - Correct:
    - The title says "today we learn about spawning". Each card's voice says only the large text: "select your team", "select your loadout", "click a spot, drag a direction", "spawn hold", "rounds start once everybody is ready", "select from nine slots", then "customize your loadouts any time. A new loadout applies on the next spawn." while suit and weapons are being picked, "select your role", "scoring depends on your role".
    - In the loadout editor the cursor stops on each item for about half a second before and after its click, and the stat-difference view is readable each time.
    - In the roles card the V-R voice line starts as the role line appears in chat.
    - Game sound in both scenes plays without stutter, dropouts or crackle.
  - Wrong:
    - a small text read aloud;
    - the extra voice-over before the editor opens or after the respawn;
    - the V-R line before the V menu shows;
    - choppy or crackling game sound.
  - Over-corrected: the cursor resting so long (over about 1 s) that the editor beats drag.

Supersedes:
- P-ADV-02 (the first cut of video 18);
- P-ADV-01 (its "each point's first segment names its point" is no longer the rule; the body-only rule is covered by the test contract and P-ADV-03).

## Sequencing

1. `lesson.py` rule and `LESSON.md`. Builds and tests alone.
2. `18/s12_pov.uis` (pauses, `build`); `18/s12_a.uis` only if step 4's `end` requires it, then re-capture s12.
3. `18/lesson.json` with placeholders resolved after the capture: write it with the current values first, then fill `BUILD`/`END` in step 4.
4. Captures (`scenes.sh all`), `lesson.json` times, `--dry-run`, render, onset measurement, README.

Steps 1–3 can be committed before 4; each commit leaves `tools/run_tests.sh` green. Do not run while another capture or a heavy build runs on the machine (live captures need an idle machine). Runs after `PLAN-capture-audio-pacing.md` merged; disjoint files from it.

## Out of scope / follow-ups

- The rest of issue `26-12-19-04`.
- Segment 7 (build to end) is still over 20 s. A real speed-up in `lesson.py` (today a speed mark is a label only) would be its own plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (One changed function, `spoken_texts`; its rule is stated in Design 1.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probe results cited (`probes/advent18-audio-1/`, `probes/advent18-audio-2/`, BASE 4bce1250c); derived data listed.
- [x] Playtest steps hold only what a human must hear or see, in absolute terms, and name the steps they supersede.
- [x] P-ADV-03 is free; issue `26-12-19-04` exists; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
