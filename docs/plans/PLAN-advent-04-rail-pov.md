# PLAN-advent-04-rail-pov: video 04's rail section becomes tumi's own shot in first person

Status: ready, held: the render (step 3) waits until PLAN-replay-unseen-beams has merged
Pair: low
Backlog source: docs/backlog/improve-advent-videos-2-4.md (video 04: "a slower rail"), plus the developer's verdict of 12-07: "the railgun in 04 is still unusable (does not read as fired from imots perspective) ... worst case, take the next best shot", then "try the next best then".
Concept sources: guidance/unbound - numbers - weapons.csv row 41 "... railgun (nigh-hitscan, only 3/4/5 shots) ...".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 04's "rail a friend" section (`gameplay_moving.mp4`, imot rails tumi) does not read as imot's shot. The recording is tumi's client: imot's aim moves in 20 Hz steps and sits 55–65 px off the target (probe `advent-rail-1`).
The section becomes tumi's own railgun kill on imot in the same file, in tumi's first person with the ego HUD and the same slow motion. Tumi's aim stays on imot (within about 5 px at 960 px wide, probe `advent-rail-2`), and with PLAN-replay-unseen-beams his beam is drawn from his arm muzzle to imot at the shot's tick (probe `advent-rail-4`).

## Scope

- In:
  - New `tools/capture/advent/04/gameplay_pov.track` and `gameplay_pov_edit.json`.
  - `gameplay.sh` renders `gameplay_pov` in place of `gameplay_moving`. The long and arx candidates are unchanged.
  - Deleted: `gameplay_moving.track`, `gameplay_moving_edit.json`.
  - `tools/capture/advent/series.json` `"04"` `"sections"` `"gameplay"` becomes `"gameplay_pov.mp4"`.
  - `tools/capture/advent/04/GAMEPLAY.md` updated (table row, capture line, "Picking one", removed-frames paragraph).
  - Render, then re-assemble `final/04.mp4`.
- Out:
  - Code changes. The beam fix is PLAN-replay-unseen-beams.
  - The "ROUND OVER" announce text: it shows in this kill too, because the kill ends the round. It stays an open "decide while watching" item of P-REP-52, and this plan does not change the `ego` set.
  - The server replay `replays/20261202-201205-arx_novena_ta-server-low.ubreplay`. It has smooth aim for imot's shot but no game events, so no beam (probe advent-rail-1). It is not used.

## Current state

- `tools/capture/advent/04/gameplay.sh` captures moving from `$arx` (`replays/20261202-202000-arx_novena_ta-client-low.ubreplay`), 510800–514500, with `gameplay_moving.track` (`pov @510800 0`, `speed @513100 15 ramp 200`, `speed @513900 100 ramp 300`) and `--capture-hud ego`. It then muxes to `gameplay_moving_raw.mp4` and edits it with `gameplay_moving_edit.json` (`in_ms` 1300, `out_ms` 7880, audio). The same script captures arx (the same kill as this plan, killfeed HUD, cut to a fixed eye) with `gameplay_arx.track`.
- `series.json` `"04"`: `"sections": {"gameplay": "gameplay_moving.mp4"}`. The final `final/04.mp4` measured 30.68 s with the 6.58 s moving section (`PLAN-RUNWAY-advent-videos.md` R-asm).
- `replay_info --kills` on `$arx` lists `kill time_ms=256890 killer=1 victim=0 weapon=railgun ... gap_mm=58311` (tumi = 1, imot = 0, `GAMEPLAY.md` roster).
- Probe `advent-rail-4` (BASE f8872e0, the replay-unseen-beams rule applied): this plan's track and capture range gave 473 frames, 7.883 s. The beam is drawn from raw frame 180 to at least 300, the kill feed appears at frame 208, and imot stays at the crosshair (`generated/probe/advent-rail-4/tumi_*.png`). Without the rule (`advent-rail-2`) there is no beam.

## Design

The track is the moving track's shape moved to tumi's kill: first person from kill − 2600 ms, slowed to 15 % from kill − 300 ms (ramp 200), back to 100 % from kill + 500 ms (ramp 300). Capture runs from kill − 2600 to kill + 1100. With the same shape the raw length equals moving's (7.883 s, measured in advent-rail-4), so the edit list keeps `in_ms` 1300 and `out_ms` 7880 (6.58 s). `final/04.mp4` therefore keeps its length, 30.68 s, inside 28–32 s.

`tools/capture/advent/04/gameplay_pov.track`, verbatim:
```
# arx_novena_ta replay 12-02 20:20, agent 1's (tumi) railgun kill on agent 0 (imot): kill 256890.
# Agent 1's first person throughout; slowed to 15 % from 300 ms before the kill to 500 ms after it.
pov     @254290 1
speed   @256590 15 ramp 200
speed   @257390 100 ramp 300
```

`tools/capture/advent/04/gameplay_pov_edit.json`, verbatim:
```json
{
  "output": {"width": 1920, "height": 1080, "fps": 60, "crf": 18},
  "clips": [
    {"file": "../../../../generated/advent/04/gameplay_pov_raw.mp4", "in_ms": 1300, "out_ms": 7880, "audio": true}
  ]
}
```

`gameplay.sh`: the moving capture line becomes
```sh
./play --config-dir "$config" --replay "$arx" --capture "$out/cap_gameplay_pov" \
    --capture-from 254290 --capture-to 257990 \
    --capture-track "$here/gameplay_pov.track" --capture-hud ego
```
`rm -rf` and the mux/edit loop use `pov` in place of `moving` (`for s in long pov arx`). In the header comment, the moving bullet becomes "pov: agent 1 on agent 0 in arx_novena_ta, 58.3 m gap, kill at 256890, in agent 1's first person (gameplay_pov.track)". The sentence about which HUD set each render draws says "pov its ego set".

`GAMEPLAY.md`:
- The table's moving row becomes `gameplay_pov.mp4` (same replay, tumi (1) on imot (0), 256890 ms, 58.3 m, 8.3 and 12.9 m/s, 254290 to 257990, 6.58 s).
- The "Moving stays ..." paragraph and the moving capture line become pov's.
- The removed-frames paragraph is replaced by: "Pov: raw 473 frames, 7.883 s (probe advent-rail-4). The beam is drawn from raw frame 180, the kill feed from frame 208; the edit keeps 1300 to 7880 ms (frames 78 to 472)."
- "Picking one" names `gameplay_pov.mp4` as the default, "the only render whose beam runs from the shooter's arm to the victim".
- One line under "Picking one": "imot's shot on tumi (513400, the former `gameplay_moving`) is not used: this file is tumi's recording, so imot's aim moves in 20 Hz steps and sits off the target; the host's server replay of the match has smooth aim but no game events, hence no beam."

## Blast radius

No code. Files: 2 new and 2 deleted under `tools/capture/advent/04/`, plus `gameplay.sh`, `GAMEPLAY.md` and `series.json`. Check that no test reads `series.json`'s 04 section by name: `assemble_test.py` and `assemble_smoke_test.py` are in `tools/capture/advent/BUILD.bazel`, and the coder greps them for `gameplay_moving`, renaming it there if found. About 20 coder turns.

## Derived data

`generated/advent/04/gameplay_pov{_raw,}.mp4` (new) and `final/04.mp4` (re-assembled). The old `gameplay_moving*.mp4` in `generated/` are left alone (untracked).

## Acceptance criteria

- `gameplay_pov.track` and `gameplay_pov_edit.json` match the verbatim blocks above, `gameplay_moving.track` and `gameplay_moving_edit.json` are deleted, and `git grep gameplay_moving -- tools/` finds nothing.
- `series.json` `"04"` names `gameplay_pov.mp4`.
- After `tools/capture/advent/04/gameplay.sh` (step 3), `ffprobe` gives `gameplay_pov_raw.mp4` 7.88 ± 0.02 s and `gameplay_pov.mp4` 6.58 ± 0.02 s.
- Stills `generated/advent/04/stills/rail_pov_180.png`, `rail_pov_208.png` and `rail_pov_240.png` (raw frames 180, 208 and 240 of `gameplay_pov_raw.mp4`) each show the rail beam ending at imot near the crosshair. 208 and 240 also show the kill-feed line "tumi — Railgun → imot".
- `python3 tools/capture/advent/assemble.py 04`, run from the main checkout after merge, gives `final/04.mp4` of 28.0–32.0 s (`ffprobe`; predicted 30.68 s).

## Test contract

No code, so nothing for the tester. `bazel test //tools/capture/advent/...` must stay green.

## Playtest steps

P-REP-54 Advent 04 rail, tumi's shot. Watch `generated/advent/04/gameplay_pov.mp4` and `final/04.mp4`.
- Correct: tumi tracks imot with the crosshair. The shot's beam comes in from above right (the shoulder arm) to imot as he is hit, then the kill feed "tumi — Railgun → imot" shows. The slow motion covers the hit.
- Wrong: no beam; a beam that starts at imot and leaves the screen without reaching the camera side; the beam appearing only with the kill feed.
- Over-corrected: none expected (the timings are unchanged from moving).

## Sequencing

1. Add `gameplay_pov.track` and `gameplay_pov_edit.json`; delete the moving pair; edit `gameplay.sh` and `GAMEPLAY.md`; check the advent tests for `gameplay_moving`. Commit.
2. `series.json` → `gameplay_pov.mp4`. Commit.
3. After PLAN-replay-unseen-beams has merged into this branch's base: run `tools/capture/advent/04/gameplay.sh` (needs a display) and extract the three stills: `ffmpeg -v error -i generated/advent/04/gameplay_pov_raw.mp4 -vf "select=eq(n\,N)" -vframes 1 generated/advent/04/stills/rail_pov_N.png` for N = 180, 208 and 240.
4. The orchestrator re-runs `python3 tools/capture/advent/assemble.py 04` in the main checkout after merge.

Steps 1–2 can run in parallel with PLAN-replay-unseen-beams; step 3 cannot.

## Open questions

None.

## Ready checklist (planner)

- [x] No API.
- [x] Numbers sourced: kill and gap from `replay_info --kills`, raw length and frames from probe advent-rail-4 (BASE f8872e0), lengths recomputed (7880 − 1300 = 6580 ms, equal to moving's section, so 04 stays 30.68 s).
- [x] Current state cited from the files read.
- [x] Premise probed (advent-rail-1 to -4, sanity lines passed).
- [x] P-REP-54 is free; track times are multiples of 10 ms.
- [x] No dependency edges.
- [x] Fits low: 7 files, no code, literal sequencing.
- [x] No sim change.
- [x] Acceptance covers every In line.
- [x] Open questions empty.
