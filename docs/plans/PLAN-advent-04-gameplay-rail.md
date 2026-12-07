# PLAN-advent-04-gameplay-rail: "Rail a friend", three railgun kills rendered for advent video 4

Status: ready
Pair: low
Backlog source: `docs/backlog/short-videos.md` (4th video: `Gameplay: "Rail a friend" find an interesting scene from playtest (maybe some railgun kill)`)
Concept sources: guidance/unbound - weapons - public summary.csv row `railgun,"as many shots as grenade slots, shots special reeeealy fast projectile"` (the reason the shot is drawn as one beam; nothing here changes the weapon). No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 4's middle section shows a railgun kill from the 12-02 playtest. The developer chose to have the three best kills rendered and to pick one himself in `series.json`, as for video 3. Each render opens in the shooter's first person, then cuts to a fixed eye behind the victim looking back along the shot, slowed to quarter speed, so the beam and the hit read in one frame.

## Scope

- In:
  - `tools/capture/advent/04/gameplay.sh`, which renders `generated/advent/04/gameplay_long.mp4`, `gameplay_moving.mp4` and `gameplay_arx.mp4`;
  - their three camera tracks and three clip edit lists;
  - `tools/capture/advent/04/GAMEPLAY.md`;
  - the `"sections"` entry for video `04` in `tools/capture/advent/series.json`.
- Out:
  - Any change to `assemble.py`: its optional per-video `"sections"` key already exists (video `03` uses it).
  - Fixes to the replay viewer's respawn ghost (ISSUE 26-12-06-17); the edit list cuts it, as in video 3.
  - The feature and shenanigans sections of video 4, and running `assemble.py 04` (V3..5-asm in the runway).

## Current state

- `tools/capture/advent/03/gameplay.sh`, `gameplay_fast.track`, `gameplay_standing.track`, `gameplay_*_edit.json` and `GAMEPLAY.md` are the template. This plan copies their structure:
  - a config dir `generated/advent/04/config` holding the shipped defaults with `self_view = high`;
  - `killfeed.hud.cfg`, the video HUD without its score and announce elements;
  - replays read from the main checkout's `replays/` via `git rev-parse --path-format=absolute --git-common-dir`;
  - `mux.py`, then `clip_edit/edit.py`.
- The camera track grammar (`pov`, `speed … ramp`, `pose … eye … at … fov`) is documented in `src/unbound/shell/camera_track.hpp`. Times are multiples of 10 ms.
- `assemble.py` reads `videos.<NN>.sections`. Keys are section names and values are file names ending in `.mp4`; a missing key means `<section>.mp4` (`tools/capture/advent/ASSEMBLY.md`).
- Railgun kills, from `bazel run //src/unbound/replay:replay_info -- --kills <file>` over every replay in the main checkout's `replays/`: six kills, none of them midair. The three chosen:

| render | file (main checkout `replays/`) | kill ms (K) | killer, victim | gap | killer, victim speed |
|---|---|---|---|---|---|
| long | `20261202-212413-ubd_drop-client-low.ubreplay` | 408870 | 1 (tumi), 2 (hendrik) | 62.5 m | 0.0, 20.4 m/s |
| moving | `20261202-202000-arx_novena_ta-client-low.ubreplay` | 513400 | 0, 1 | 44.3 m | 18.5, 30.3 m/s |
| arx | `20261202-202000-arx_novena_ta-client-low.ubreplay` | 256890 | 1, 0 | 58.3 m | 8.3, 12.9 m/s |

  The drop roster (imot 0, tumi 1, hendrik 2) is in `tools/capture/advent/03/GAMEPLAY.md`. The arx names are not recorded anywhere yet; the kill feed shows them.
- Probe `generated/probe/advent04-1/` (BASE `9e9e213`) decoded the three kills. Its `SANITY back=100` rows reproduce `replay_info`'s gap and speeds for all three.
  - Positions at the last world at or before K: long killer (6192,-99030,4684), victim (63701,-121852,13642); moving killer (-146795,-114719,7908), victim (-107026,-130760,3286); arx killer (147206,-51994,1109), victim (131847,-106931,12427).
  - The eye 7 m beyond the victim along the shot, 2.5 m to the right of it and 2.5 m above the victim's feet is free and sees both the victim and the killer in all three (`EYE … REV p1=7000 p2=-2500 p3=2500 … valid=1`).
  - The victim leaves the world records at K or within 30 ms after it in all three (`BODY` lines). What the viewer draws after that is the respawn ghost of ISSUE 26-12-06-17.
  - The rail slug's own records in these low-fidelity client files do not line up with the kills. In long and arx a slug of the killer is seen 1.7 and 2.2 s before K and flies elsewhere; in moving it is first seen 50 ms after K. The plan therefore does not time anything to the beam. The beam stays at full brightness for `k_beam_hold_ns` (1.3 s, `src/unbound/render/visuals.hpp`), which covers the whole slowed stretch.
  - Recording ms equal the ms in `replay_info` and the camera track (V3's tracks use the same times).

## Design

### Shot (same for all three)

With K the kill ms and k the killer id:

```
pov     @K-2600 k
speed   @K-500 25 ramp 300
pose    @K-200 eye <REV eye> at <killer at K + (0,0,1200)> fov 60
speed   @K+600 100 ramp 300
```

The capture runs from K−2600 to K+1100. The first 100 ms are cut (ISSUE 26-12-06-01: the first capture frame misses the match strip).

| render | track file | k | REV eye | at | capture |
|---|---|---|---|---|---|
| long | `gameplay_long.track` | 1 | 69285,-126758,16142 | 6192,-99030,5884 | 406270–409970 |
| moving | `gameplay_moving.track` | 0 | -101469,-135697,5786 | -146795,-114719,9108 | 510800–514500 |
| arx | `gameplay_arx.track` | 1 | 127555,-112999,14927 | 147206,-51994,2309 | 254290–257990 |

Key times per render:

| render | pov | speed 25 | pose | speed 100 |
|---|---|---|---|---|
| long | 406270 | 408370 | 408670 | 409470 |
| moving | 510800 | 512900 | 513200 | 514000 |
| arx | 254290 | 256390 | 256690 | 257490 |

Each track file starts with a `#` comment naming the replay, the kill, killer and victim, and the shot, as in video 3's tracks.

Framing, recomputed from the positions above at fov 60 (vertical; about 46° horizontal half-angle at 16:9):
- The killer sits at the centre.
- The victim sits about 17° to the side in all three: about 19.7° from the shot line, minus the killer's 2–3°.
- Vertically the victim is within 12° of the centre.
- So both are in frame, and the beam runs from the victim in the foreground to the killer.

Length of each raw render:
- K−2500 to K−500 at 100 %: 2000 ms.
- The 300 ms ramp down averages 62.5 %: 480 ms.
- K−200 to K+600 at 25 %: 3200 ms.
- The ramp up: 480 ms.
- K+900 to K+1100: 200 ms.
- Total: 6360 ms after the 100 ms cut, before any ghost cut.

### Edit lists

There is one `gameplay_<s>_edit.json` per render, in video 3's form: one clip from `../../../../generated/advent/04/gameplay_<s>_raw.mp4`, `audio: true`, output 1920×1080, 60 fps, crf 18.
- `in_ms` is 100.
- `out_ms` is the end of the raw file, or the last frame before the victim is drawn away from its body (ISSUE 26-12-06-17), whichever comes first.
- The coder finds that frame in the raw file (stills, as `03/GAMEPLAY.md` "Removed frames" did) and writes it into GAMEPLAY.md.

### `gameplay.sh`

Video 3's script, with these changes:
- `here=tools/capture/advent/04`, `out=generated/advent/04`;
- two replay variables (drop and arx);
- three `./play … --capture "$out/cap_gameplay_<s>" --capture-from … --capture-to … --capture-track "$here/gameplay_<s>.track" --capture-hud killfeed` lines with the windows above;
- the loop over `long moving arx` for `mux.py` and `edit.py`;
- the header comment updated to the three renders.

The config and HUD set are built exactly as in video 3.

### `series.json`

Video `04` gets `"sections": {"gameplay": "gameplay_long.mp4"}`; the longest shot is the default, and the developer switches it. Nothing else in the file changes.

### `GAMEPLAY.md`

In `03/GAMEPLAY.md`'s shape:
- a table of the three renders: killer and victim by name and id, kill time, gap, speeds, capture window and finished length;
- the rebuild command and the capture lines;
- "Removed frames" per render (raw frame count, kill frame, cut frame);
- "Picking one" naming `series.json`, `"sections": {"gameplay": …}`, and `python3 tools/capture/advent/assemble.py 04`.

The arx names come from the kill feed in the render.

### Public API sketch

No C++ and no Python API changes.

The only contract is the files' shape:
- `series.json` must still pass `assemble.py`'s `load_series`;
- `"sections"` is an object whose keys are section names and whose values are file names ending in `.mp4`.

### Blast radius

`tools/capture/advent:assemble` reads `series.json` as data. The plan changes no target's sources. New files: 8 in `tools/capture/advent/04/`, 1 edit to `series.json`. One module, about 20 to 40 coder turns, most of them render time.

### Derived data

None in the tree. The renders depend on the snapshot-84 replays and kernel `0xee984015f120775c` (runway "Branch state"). A snapshot bump makes the replays unreadable; the runway's fork rule covers that.

## Acceptance criteria

- `tools/capture/advent/04/` holds `gameplay.sh` (executable), `gameplay_long.track`, `gameplay_moving.track`, `gameplay_arx.track`, `gameplay_long_edit.json`, `gameplay_moving_edit.json`, `gameplay_arx_edit.json` and `GAMEPLAY.md`.
- Each track holds exactly the four keys of "Shot", with the times, ids, eyes and look points of its row. Every time is a multiple of 10.
- `gameplay.sh` captures each render over the window of its row, with `--capture-hud killfeed`.
- Each edit list has `in_ms` 100.
- `series.json` video `04` has `"sections": {"gameplay": "gameplay_long.mp4"}`, and `python3 tools/capture/advent/assemble.py 04 --dry-run` gets past the series check: it exits 0, or 3 for missing sections, never 2.
- `GAMEPLAY.md` lists, per render: names, kill time, gap, capture window, raw frame count, the kill frame, the frame where the edit list cuts and the finished length.
- `tools/run_tests.sh` passes, as do the merge-gate scripts in CLAUDE.md.

## Test contract

No new tests. `assemble_test.py` already covers `"sections"`.
The tester checks that `series.json` still loads through `load_series` with the `04` entry. That is an existing case's shape; add a case only if none loads the committed file.
Do not test track contents, eye coordinates or clip lengths: they are tuning.

Smoke: `tools/capture/advent/04/gameplay.sh` on a machine with a display writes the three mp4s (P-REP-44).

## Playtest steps

- P-REP-44 Advent 04 rail renders: from the main checkout run `tools/capture/advent/04/gameplay.sh` (needs a display), then watch `generated/advent/04/gameplay_long.mp4`, `gameplay_moving.mp4` and `gameplay_arx.mp4`.
  - Correct for each:
    - about 2.5 s of the shooter's first person;
    - a slow-down;
    - a cut to an eye behind the victim, with the victim in the foreground on one side, the shooter small near the centre, and the rail beam between them;
    - the victim's death at quarter speed;
    - the kill feed line naming the railgun.
  - Wrong:
    - no beam in the slow shot;
    - the victim out of frame;
    - a second, sliding figure (the ghost, ISSUE 26-12-06-17) before the cut.
  - Decide while watching: which one goes into video 4. Set `series.json` `"04": … "sections": {"gameplay": "gameplay_<s>.mp4"}` and run `python3 tools/capture/advent/assemble.py 04` once the feature section exists.

## Sequencing

1. The three tracks and `gameplay.sh`. Run it and check the raw files with stills at about K−1000, K, and the last frame. If a still at K shows the victim hidden behind geometry, or out of frame, move that render's eye only:
   - first to p3 = 1000 (eye z 1500 lower), where the probe lists it valid for long and arx;
   - for moving, to the probe's SIDE p1=50 p2=-1 p3=2000 eye (-134977,-142739,7597).

   Note the change in GAMEPLAY.md.
2. The edit lists from the stills, rerun to get the finished mp4s, then `GAMEPLAY.md`.
3. `series.json`.

This plan touches only `tools/capture/advent/04/gameplay*`, `GAMEPLAY.md` and one `series.json` line, so it runs in parallel with `PLAN-advent-04-feature` (whose files are `04/feature*` and `FEATURE.md`). If both edit `series.json`, the second merge keeps both keys; only this plan writes that file.

## Open questions

None.
