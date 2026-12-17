# PLAN-advent-17-shenanigans: video 17 with a thanks card, one mortar, the stats card and Busch's betrayal as the shenanigans

Status: ready
Pair: low
Backlog source: docs/backlog/advent-improve-17.md
Concept sources: none (presentation data)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Second of two plans from the backlog item. Runs after `PLAN-playtest-stats.md` is merged: it uses that plan's `generated/advent/17/stats.mp4` (9000 ms, written by `tools/capture/advent/17/stats.sh`), and rewrites the `series.json` entry and `17/README.md` that plan touched.

## Goal

The developer's critique of video 17 (quoted from the backlog):

> * add the "thanks for the playtest" after the intro logo
> * the Busch as Hof receives the flag scene:
>   - will be the "... and shenangians" scene (after the statistics page)
>   - show from tumi pov the approach to Hof; play the "take the flag from me" vgs
>   - switch to Busch pov, aiming, shooting the boom blaster; play the "thanks" vgs
>   - switch to static cam in front of stand, replaying the pass, the betrayal, the crater and the capture (as last moment before fade to black)
> * the final mortar is currently played twice? one time is enough!

Decisions from the planning session: the scene is today's s5 (arx novena, gameplay 30-38 s), so s5 leaves the gameplay cut; the mortar's instant replay `s6_replay` goes, `s6_tp` (bullet cam, fixed camera on the blast) stays; neither voice line was said in the match (no voice line is recorded in the window), so the clips of the shipped CORE stand-in pack (tumi and Busch are team 1, CORE) are mixed into the first-person shots.

## Scope

- In: the thanks card first in the reel; s5 and s6_replay out of `gameplay.sh` and `gameplay_edit.json`; new `17/shenanigans.sh` with three tracks, voice mixing, `shenanigans_edit.json` and speed marks; the reel order thanks, gameplay, stats card, "... and shenanigans", shenanigans; README; ISSUE 26-12-17-02 narrowed to its s3 item.
- Out: the stats tool and card (`PLAN-playtest-stats.md`); s3's bullet cam (the remaining issue item); other videos; the carried-flag render issue 26-12-17-03.

## Current state

`tools/capture/advent/17/` on main: `gameplay.sh` (11 captures, header "about 45 s", R_DROP1, R_ARX, R_DC; renders marks x0.3, x4, x0.4, x0.25, x0.5; `capture NAME REPLAY FROM TO TRACK HUD`, `still CLIP FRAME NAME`), `gameplay_edit.json` (11 clips; s5_throw 0-2680 with x0.4 1170-2680, s5_catch 0-6960 with x0.4 3127-4868, s6_pov xfade 200 black, s6_tp 0-3130, s6_replay 0-2110 with x0.5), tracks `s1`-`s6`, `s6_replay`; `s5.track.ubd` line 2 is the only link of ISSUE 26-12-17-02 (`docs/issues/low-26-12-17-02-advent-17-camera-leftovers.md`: two s5 items and the s3_ride blast). `tools/capture/advent/15/shenanigans.sh` and `15/shenanigans_edit.json` are the pattern for a shenanigans script. After `PLAN-playtest-stats.md`, `series.json` video 17 is `{"logo_from": "deep.player", "reel": ["gameplay.mp4", "stats.mp4"]}`; video 15's reel opens with `{"message": {"lines": ["thanks for the playtest, guys!"], "ms": 2500}}`. Voice clips: `sounds/voice/standin_core/take_flag.wav` (1.68 s) and `thanks.wav` (0.68 s), 24 kHz mono. `tools/clip_edit/edit.py` mixes no extra sounds (only an optional music bed), so the voices are mixed into the clips by ffmpeg before the edit.

## Design

### Facts (probes advent17-stats-1, BASE 6e5f27a91, and advent17-stats-2, BASE b1bdbfc2d; every sanity line passed; fixes only a compile rename and an absolute map path; `probes/advent17-stats-{1,2}/`)

R_ARX `20261215-204411-arx_novena_ta-server-low.replay.ubd`, tumi = 6 (light), Busch = 7 (heavy), both team 1; team 1's stand at (168.96, -311.09, 49.00) m, Busch standing on it at (171.5, -311.0, 49.0) m until 3606500.
- tumi carries team 2's flag in from the south-west: (106.0, -385.1, 105.9) m at 3603000, (122.7, -371.4) at 3604000, (157.8, -329.5, 72.2) at 3606500.
- 3606870 tumi throws (k_flag_dropped detail 1). 3607120 Busch fires the boom blaster (one k_fire message). tumi flies south at about 47 m/s and craters at 3608990 at (164.6, -397.1, 46.5) m (k_kill, detail crater). 3610530 Busch catches the flag in the air (k_flag_taken detail 2, 20.3 m from the throw). 3612690 Busch captures.
- No chat or voice line is recorded in [3590000, 3614000].
- Static camera search (1920 poses round the midpoint of stand and crater, 1776 with a clear eye, 34 meeting every hard requirement: stand and crater in frame and in line of sight, Busch in view at every 100 ms sample of 3606500-3613000, tumi and the flag at >= 95 %): the best, tied with an azimuth-75 pose, is the eye 47 m north of the stand and 30 m up, `eye 166773,-264108,78215 at 166773,-354108,48215 fov 60`; stand 54.9 m and crater 136.8 m from the eye; all targets within u [-0.15, 0.24], v [-0.70, 0.77] of the half-frame (0.77 is 124 px from the top at 1080p, so the speed mark's y 24-104 stays clear by 20 px). The azimuth-90 pose is taken for its centred u range.
- Video lengths through the capture's TimeRemap: `sh_tumi` 3900 ms (no speed key; rec 3604000 at video 1000, the throw at 3870); `sh_busch` 2515 ms (rec 3607120 at 550, 3607300 at 1000, 3607500 at 1500; x0.4 mark 0-2000); `sh_replay` to 3613000 is 7264 ms (throw 423, boom 922, crater 3254, catch 4794, capture 6954; x0.5 mark 200-1682); this plan ends it at 3613300, at 100 % after 3613000, so 7564 ms. Sanity: today's s5_throw measures 2685 by the same rule (README expected 2675).

### Tracks (new, whole files)

`17/sh_tumi.track.ubd`:
```
# Arx novena 12-15 20:44, tumi 6 carries the flag in to Busch 7 on team 1's stand and throws it to him at 3606870.
# tumi's first person from 3603000 to just after the throw.
pov   @3603000 6
```

`17/sh_busch.track.ubd`:
```
# Busch 7's first person from tumi 6's throw: the boom blaster at tumi at 3607120, tumi blown off to the south.
# 40 % until 3607700.
pov   @3606900 7
speed @3606900 40
speed @3607700 100 ramp 200
```

`17/sh_replay.track.ubd`:
```
# A fixed camera 47 m north of the stand and 30 m up, looking south over it at the midpoint of stand and crater:
# tumi's throw 3606870, Busch's boom blaster 3607120, tumi's crater 3608990 at (164.6, -397.1, 46.5) m,
# Busch's catch 3610530 and capture 3612690. Half speed over the throw and the blast.
pose  @3606500 eye 166773,-264108,78215 at 166773,-354108,48215 fov 60
speed @3606700 50 ramp 200
speed @3607500 100 ramp 200
```

Delete `17/s5.track.ubd` and `17/s6_replay.track.ubd`.

### `17/shenanigans.sh` (new)

Header in the style of `15/shenanigans.sh`: builds `generated/advent/17/shenanigans.mp4` (about 13.9 s, 1920x1080, 60 fps) from the 12-15 arx recording: tumi's first person as he brings the flag in and asks Busch to take it, Busch's first person as he boom-blasts tumi off the stand, then a fixed camera replaying the pass, the blast, tumi's crater and Busch's catch and capture; three captures with hard cuts by `shenanigans_edit.json`, which puts the speed marks on; the two voice lines come from the shipped CORE stand-in pack, mixed in because the match recorded none. Body (same preamble as `gameplay.sh`: `set -euo pipefail`, repo root, `here`, `out=generated/advent/17`, `config`, `replays`, `r_arx`, `bazel build //src/unbound/app:main`, `advent_config`), then:

```
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.4.png" x0.4
python3 tools/capture/advent/speed_mark.py "$out/marks/x0.5.png" x0.5

# capture NAME FROM TO HUD: captures $out/NAME.mp4 from R_ARX with $here/NAME.track.ubd.
capture() {
    rm -rf "$out/cap_$1" "$out/$1.mp4"
    ./play --config-dir "$config" --replay "$r_arx" --capture "$out/cap_$1" \
        --capture-from "$2" --capture-to "$3" --capture-track "$here/$1.track.ubd" --capture-hud "$4"
    python3 tools/capture/mux.py "$out/cap_$1" "$out/$1.mp4"
}

# voice CLIP WAV AT_MS: $out/CLIP.mp4 with WAV mixed in from video ms AT_MS, as $out/CLIP_voiced.mp4.
voice() {
    ffmpeg -v error -y -i "$out/$1.mp4" -i "$2" -filter_complex \
        "[1:a]aformat=channel_layouts=stereo,adelay=$3:all=1[v];[0:a][v]amix=inputs=2:duration=first:normalize=0[a]" \
        -map 0:v -map "[a]" -c:v copy -c:a aac -b:a 192k -movflags +faststart "$out/$1_voiced.mp4"
}

capture sh_tumi 3603000 3606900 ego
capture sh_busch 3606900 3608100 ego
capture sh_replay 3606500 3613300 killfeed
voice sh_tumi sounds/voice/standin_core/take_flag.wav 1000
voice sh_busch sounds/voice/standin_core/thanks.wav 1000

python3 tools/clip_edit/edit.py "$here/shenanigans_edit.json" "$out/shenanigans.mp4"
```
followed by the `still` helper of `gameplay.sh` (`still CLIP FRAME NAME`) and the stills below. "take the flag from me" starts at rec 3604000 (tumi about 70 m out), "thanks" at rec 3607300, 180 ms after the blast.

### `17/shenanigans_edit.json` (new)

```
{"clips": [
  {"file": "../../../../generated/advent/17/sh_tumi_voiced.mp4", "in_ms": 0, "out_ms": 3880, "audio": true},
  {"file": "../../../../generated/advent/17/sh_busch_voiced.mp4", "in_ms": 0, "out_ms": 2490, "audio": true, "overlays": [{"image": "../../../../generated/advent/17/marks/x0.4.png", "from_ms": 0, "to_ms": 2000, "x": 800, "y": 24}]},
  {"file": "../../../../generated/advent/17/sh_replay.mp4", "in_ms": 0, "out_ms": 7540, "audio": true, "overlays": [{"image": "../../../../generated/advent/17/marks/x0.5.png", "from_ms": 200, "to_ms": 1682, "x": 800, "y": 24}]}
]}
```
`out_ms` = expected total floored to 10 less 20 (3900, 2515, 7564). Hard cuts. Length 3880 + 2490 + 7540 = **13910 ms** (range 13200-14600). If a measured capture differs from its expected total by more than 20 ms, set its `out_ms` to the measured length floored to 10 less 20 and clip a mark's `to_ms` to it (rule of `PLAN-advent-16-rework`); the README states it. The capture at video 6954 leaves 586 ms of the replay clip, the last 300 under the reel's fade to black.

### Gameplay (`gameplay.sh`, `gameplay_edit.json`)

- `gameplay.sh`: delete the captures `s5_throw`, `s5_catch`, `s6_replay`, the speed_mark lines for `x0.4` and `x0.5` (now used only by `shenanigans.sh`), the stills `s5_*` and `s6_replay_*`; header "(about 34 s", "in 8 captures", the s5 line deleted, the s6 line ending "the bullet cam and a fixed camera on the blast."
- `gameplay_edit.json`: delete the clips `s5_throw`, `s5_catch`, `s6_replay`; every other clip unchanged (`s6_pov` keeps its 200 ms black fade, now from s4 on arx to drop).
- Length: 5730 + 12910 + 2210 + 760 + 1740 + 5230 + 2660 + 3130 = 34370, less four 200 ms fades = **33570 ms** (range 32500-34700). The gameplay mark stills (frames 180 and 720) keep their content: s1 and s2 do not move.

### Reel (`series.json` video 17)

```
"17": {"logo_from": "deep.player",
       "reel": [{"message": {"lines": ["thanks for the playtest, guys!"], "ms": 2500}},
                "gameplay.mp4",
                "stats.mp4",
                {"title": "... and shenanigans"},
                "shenanigans.mp4"]}
```
Length (ASSEMBLY.md reel rule): 2000 + 2500 + 33570 + 9000 + 1500 + 13910 + 4000 - 6 x 300 = **64680 ms**.

### Stills

Frame = round(video ms x 60 / 1000) of the capture:
- `sh_tumi 60 sh_tumi_3604000` (the take-flag line starts, the stand ahead), `sh_tumi 232 sh_tumi_3606870` (the throw);
- `sh_busch 33 sh_busch_3607120` (the boom blaster fire, tumi ahead), `sh_busch 90 sh_busch_3607500` (tumi blown off);
- `sh_replay 25 sh_replay_3606870`, `55 sh_replay_3607120`, `195 sh_replay_3608990`, `288 sh_replay_3610530`, `417 sh_replay_3612690`, `450 sh_replay_3613240` (video 7500: the capture line in the feed);
- `shenanigans 293 shenanigans_mark_x0.4` (timeline 4880, sh_busch at 1000) and `shenanigans 442 shenanigans_mark_x0.5` (timeline 7370, sh_replay at 1000).

### README and issue

`17/README.md`: scenes table without s5 and with s6 "bullet cam and a fixed camera on the blast" (tracks `s6`); the s5 and s6_replay deviation bullets deleted; captures table without the three captures; gameplay expected 33570 and measured; the speed-marks paragraph names `shenanigans_edit.json` too; a section "Shenanigans" (the scene, the three tracks and why the voices are mixed in, the camera pose and its search result, the captures table with expected 3900 / 2515 / 7564 and measured, the edit's length, the stills); stills list updated; the "Statistics" section of `PLAN-playtest-stats` kept; the final length 64680 and measured.

ISSUE 26-12-17-02: `Where:` only `tools/capture/advent/17/s3.track.ubd`; delete the two s5 bullets; "Done when the bullet cam holds the blast in the s3_ride still."; the link line `# ISSUE 26-12-17-02 camera leftovers after the art review` moves to line 3 of `s3.track.ubd` (after its two comment lines).

### Blast radius

Data and scripts in `tools/capture/advent/17/` plus `series.json` and the issue file; no code, no BUILD. Files: 3 new tracks, `shenanigans.sh`, `shenanigans_edit.json`, `gameplay.sh`, `gameplay_edit.json`, `s3.track.ubd`, two deleted tracks, `README.md`, `series.json`, the issue. About 40-60 coder turns, mostly the capture runs (about 5 minutes for shenanigans, 8 for gameplay).

### Derived data

`generated/advent/17/` (new `sh_*`, `shenanigans.mp4`; the old `s5_*`, `s6_replay.mp4` are stale, not read), `gameplay.mp4`, `generated/advent/final/17.mp4` (re-assembled by the orchestrator after merge). No other data.

## Acceptance criteria

- The three track files are exactly the blocks above; `s5.track.ubd` and `s6_replay.track.ubd` are gone; `s3.track.ubd` differs only by the issue link line.
- `shenanigans.sh` holds the capture, voice and edit lines above in that order and the stills above; `shenanigans_edit.json` is the block above, out points changed only under the 20 ms rule (stated in the README).
- `gameplay.sh` has 8 captures and no `x0.4`/`x0.5` mark lines; `gameplay_edit.json` has 8 clips; `gameplay.mp4` measures 32500-34700 ms; `shenanigans.mp4` measures 13200-14600 ms; README records both.
- `series.json` video 17 equals the block above; `python3 tools/capture/advent/assemble.py 17 --dry-run` succeeds and reports five items between logo and ad.
- `grep -rn '26-12-17-02' tools` finds only `s3.track.ubd`; the issue file names only s3.
- Stills (art critic): `sh_tumi_3606870` shows the stand with Busch ahead of tumi; `sh_busch_3607120` shows tumi in Busch's view at the fire; `sh_replay_3607120` shows the stand in the foreground and tumi above it; `sh_replay_3608990` shows tumi at the far end of the slope; `sh_replay_3612690` shows Busch on the stand with the flag; `sh_replay_3613240` shows the capture line in the feed; both `shenanigans_mark_*` stills show the mark at the top centre clear of the flag.

## Test contract

No code changes; nothing for the tester. A track parse error stops `./play`; the edit list is checked by `edit.py`.

## Playtest steps

- P-REP-110 Advent video 17, "highlights III". From the main checkout, with a display: run `tools/capture/advent/17/stats.sh`, `tools/capture/advent/17/gameplay.sh` and `tools/capture/advent/17/shenanigans.sh`, then `python3 tools/capture/advent/assemble.py 17`; watch `generated/advent/final/17.mp4` at 1080p (about 65 s), with sound.
  - Correct:
    - the logo, then "thanks for the playtest, guys!", then five scenes on three maps: imot's impaler pair on drop, imot's grab and run on arx, Busch's disc on Katar on dangerous crossing, tumi's impaler pair on arx, Busch's mortar on tumi on drop, which is shown once;
    - the statistics card: weapons, suits and chaingun rounds at once, then longest midair, fastest grab (m/s, km/h and mph) and longest pass fading in one by one about 1.5 s apart, while "we can do better!" under them glows through green and the three faction colours and settles green; the finished card stays about 4 s;
    - "... and shenanigans", then tumi flying in to the stand while "Take the flag from me!" plays; a cut to Busch's view, slowed, as he fires the boom blaster at tumi and says "Thanks!"; a cut to a still camera above and behind the stand where the throw, the blast, tumi's flight to the crater, the catch and the capture play out; the "captured" line shows before the fade to the ad;
    - both voice lines clearly audible over the game sound, in one voice that fits a team-1 player;
    - a speed mark at the top centre exactly while the picture runs slowed or sped.
  - Wrong: the mortar hit shown twice; a voice line that is drowned out, clipped or cut off by a cut; the still camera losing tumi before the crater or Busch before the capture; the video ending before the capture line shows.
  - Over: the voices so loud they clip or drown the blast.

Supersedes P-REP-107.

## Sequencing

1. Delete `s5.track.ubd` and `s6_replay.track.ubd`; move the issue link into `s3.track.ubd`; rewrite the issue file.
2. `gameplay.sh` and `gameplay_edit.json`; run `gameplay.sh`; check the length.
3. The three new tracks, `shenanigans.sh`, `shenanigans_edit.json`; run `shenanigans.sh`; check lengths, apply the 20 ms rule if needed.
4. `series.json`; `assemble.py 17 --dry-run`, then (after `17/stats.sh`) `assemble.py 17`.
5. README.

Each step leaves the tree buildable (no Bazel target reads these files). Not in parallel with `PLAN-playtest-stats.md` (same `series.json` entry and README).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the test contract says why.
- [x] Every number comes from probes advent17-stats-1/-2 (sanity passed) or arithmetic shown here (gameplay, edit and reel lengths, still frames).
- [x] Current state cited from `17/*`, `15/shenanigans.sh`, the issue file, `series.json`, `clip_edit/edit.py`, the voice clips.
- [x] The camera pose is a probe result (search with line of sight), not a derived number.
- [x] Playtest ID P-REP-110 free; supersedes P-REP-107; all track times multiples of 10 ms.
- [x] One directory, no code; fits the size limit.
- [x] Open questions empty.

Not established: whether Busch is in tumi's first-person view at 3604000-3606870 and tumi in Busch's at 3607120 (the probe checked positions, not the view directions; the stills show it); how loud the stand-in clips sit against the capture's game sound (`amix` without normalisation, P-REP-110); the ffmpeg voice mix is untested here (a `-filter_complex` error stops the script with `set -e`).
