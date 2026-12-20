# PLAN-advent-19-fix: role names in the narration, grab clock in the timed grabs

Status: ready
Pair: normal
Backlog source: developer review of the second render of video 19 (`generated/advent/final/19.mp4`), 2026-12-20; runway `docs/plans/PLAN-RUNWAY-advent-19.md`, piece 12
Concept sources: none (tooling and a replay HUD defect; no game rule or number changes)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Two defects of the second render of video 19.
The role points are narrated without saying whose points they are, so "score depends on enemy flag vicinity and timing" lacks its subject; the narration names the role first.
After the "a few moments later..." card, the three timed grabs show the highlight box on an empty spot: Vex's "grab Ns" row is missing from the offense timer box, so the clip that teaches the grab clock does not show the clock.

## Scope

- In: a `say` on the first narrated segment of points 3–6 of `tools/capture/advent/19/lesson.json`, prefixing the role name.
- In: the offense timer row "Vex  grab Ns" is drawn in `c_vr8_x3.mp4`, `c_vr8_x2.mp4` and `c_vr8_x15.mp4`, under the existing highlight box; root cause found and fixed.
- In: re-capture the three clips, re-render the video.
- Out: any change to the texts on screen, notes, callouts, box positions, segment lengths, other captures, `lesson.py`, game rules or numbers. "ctf (shared)" and "non-ctf modes" keep their narration.

## Current state

- Narration: `lesson.py` `spoken_texts` reads a segment's `say` verbatim when present, else the body's new lines through `sentence`; the point's keyword is never read. Segments with the same point and body as the previous one are silent (`_segment_sentences`), which `say` on another segment does not change.
- First narrated segment per role point in `lesson.json`: `c_walk.mp4` (point 3, "grabbing score depends on speed"), `r_offense.mp4` (point 4, "score depends on enemy flag vicinity and timing"), the first `r_defense.mp4` segment (point 5, "score rewards defense and returns"), the `r_onflag.mp4` segment with point 6 ("score depends on own flag vicinity and timing").
- Timer row (`tools/capture/advent/19/capper.sh`, README "Video 19: capper scenes"): `c_vr8_x3/x2/x15` call `--voice 1=VR8@0` (40 s, zero at 40000 ms) and capture recording 37970–39620, 35970–37620, 33970–35620 ms with HUD set `cap` (offense `voice_timers` box, `scene_lib.sh` `scene19_cap_hud`). Still `generated/advent/19/stills/c_vr8_x3_700.png`: no timer box drawn at all. The box and row do draw in `c_vr8_call.mp4` (call at 3000, still `c_vr8_call_4000.png`: "Vex  grab 39s"), in `r_offense.mp4` (VR1 at 0, capture from 4300) and in probe 6a-1's earlier VR4 set (VR4 at 0, captures from about 14970–18970). So the row is lost only when the capture starts long after the call.
- Client path of the row: the call is a chat line with `voice_call`, published into the chat ring (`session/session_feed.cpp` `publishChatLine`, ring capped at `k_max_chat_backlog` = 16, `world/chat.hpp`), folded by `shell/voice_timers.hpp` `foldVoiceTimers` (resets the state when the ring's last tag is older than `last_ns`), drawn by `render/hud.cpp` `drawVoiceTimersElement`. Replay playback publishes the chat through `session/live_spool.cpp` (`spool->view.setChat(*live.chat)`); capture timing is `app/replay_capture.cpp` (`--capture-from`).

## Design

1. **Narration.** Add to the four segments named above, nothing else changed:
   - `c_walk.mp4`: `"say": "Capper: grabbing score depends on speed."`
   - `r_offense.mp4`: `"say": "Offense: score depends on enemy flag vicinity and timing."`
   - first `r_defense.mp4`: `"say": "Defense: score rewards defense and returns."`
   - `r_onflag.mp4` with point 6: `"say": "On stand: score depends on own flag vicinity and timing."`
   The README's "Video 19: lesson" Segments table gains a "say" note on those four rows.

2. **Timer row.** Find why the row is gone when the capture starts about 34–38 s after the call, before fixing anything: replay `c_vr8_x3` without `--capture-from` (or with from 0) and see at which recording time the row disappears; then follow the call's chat tag through live_spool's chat publishing, the chat ring and `foldVoiceTimers` to the frame where it is lost. Fix it where it is lost:
   - a defect in replay playback, the chat ring or the timer fold (a row of a running timer must not vanish while its end + blink + fade lies ahead): fix it in that module, with its Doxygen updated, and the tester covers the contract change;
   - a staging cause (for example, more than 16 chat lines after the call in these scenes pushing the call out of the ring): fix it in `capper.sh` only if the game's own behaviour is right for a live player; otherwise it is a game defect and gets the module fix above.
   The fix must not move the grab or score times: the six capper checks keep their logged values.

3. **Re-capture and render.** `tools/capture/advent/19/capper.sh` (all capper clips; only the three VR8 grab clips must change), then `python3 tools/capture/advent/lesson.py 19 --kokoro <dir>`. Replace `stills/c_vr8_x3_700.png` with the new one. Record the new ffprobe length in the runway's last line and the README.

### Blast radius

Step 1: one JSON file and the README. Step 2: unknown until diagnosed; if the fix lands in `//src/unbound/shell:voice_timers`, `//src/unbound/session` or `//src/unbound/app`, the coder states the target's `rdeps` count in the hand-off. Expected size: under 6 files, at most 2 modules, about 40 turns. If the diagnosis points at a change over a dozen files or into the server or sim, stop and report instead of fixing.

### Derived data

None in the game (no kernel, snapshot or map change). The three VR8 grab clips, the still and `generated/advent/final/19.mp4` are regenerated.

## Acceptance criteria

- `python3 tools/capture/advent/lesson.py 19 --dry-run` exits 0.
- `spoken_texts` of the lesson gives exactly the four `say` texts above for those segments, and every other segment's text is unchanged from `main` before this plan.
- `CAPPER_CHECKS_ONLY=1 tools/capture/advent/19/capper.sh` prints the six step lines of the README unchanged (+300 at 780, +600 at 990, +900 at 1030, +2700 at 39000, +1800 at 37000, +1350 at 35000).
- In each of `c_vr8_x3.mp4`, `c_vr8_x2.mp4`, `c_vr8_x15.mp4`, a frame at video 500 ms shows the offense timer box with the row "Vex" and "grab Ns" (N = 2, 4, 6 respectively, ±1 for rounding) inside the lesson's box rectangle (x 532, y 72, w 236, h 40 at 1536x1080).
- `c_vr8_call.mp4` and `r_offense.mp4` still show their timer rows (stills `c_vr8_call_4000.png`, `r_offense_600.png`).
- The README states the cause of the missing row in one sentence, as a fact of the present code.

## Test contract

If the fix changes a public contract (replay chat publishing, the chat ring or `foldVoiceTimers`), the tester adds a test from that header: a voice-timer call published N seconds before the first frame a client shows still gives its row while `now < end + blink + fade`, for N = 5 and N = 38 (the two capture offsets of the video), and gives none after the fade. If the fix is in `capper.sh` only, no new unit test; the capper checks and the stills are the evidence. Do not test the narration texts in code; the dry run and `spoken_texts` cover them.

## Playtest steps

None new. The developer reviews the render as part of the video's acceptance (runway).

## Sequencing

1. `lesson.json` says and README (independent of 2).
2. Diagnose and fix the timer row; commit the fix separately from the scripts.
3. Re-capture the capper clips, check the stills, render, record the length.

Disjoint from every other open plan except one that edits `tools/capture/advent/19/`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real. (No new API.)
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. (No geometry; the timer cause is the coder's diagnosis step, bounded above.)
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
