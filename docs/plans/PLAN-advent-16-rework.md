# PLAN-advent-16-rework: video 16 with Peero's two shots, a rabbit hole midair and speed marks

Status: ready
Pair: low
Backlog source: docs/backlog/advent-improve-16.md
Concept sources: none (presentation data)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Runs after `PLAN-advent-speed-marks.md` is merged: it uses that plan's `overlays` key of `tools/clip_edit/edit.py` and `tools/capture/advent/speed_mark.py`.

## Goal

The developer's critique of video 16 (quoted from the backlog):

> Peero on imot midair:
> - show shooting itself from first person (2 shots, second one is the one that hits)
> - the hit is not shown currently, the perspective from up top is fine, would be best to stop near the hit location and then only turn to track the disc and after the hit, track imot (who should have been pushed off a bit => the static cam shows that relative movement then), the current last shot of imot jetting down again can go (shows nothing but the shield)
> last shot:
> - does not need a bullet cam
> extension:
> - did we use: rabbit hole │ 3140.3 │ Busch (25.7 m/s) │ imot (34.6 m/s) │ disc launcher S │ 37.8 m already? if not, maybe we can add this in to feature a 4th map in this video (and go to the 1min mark)

Decisions from the planning session: the last scene drops both bullet cams (live chase and instant replay) and stays in imot's first person; the rabbit hole midair (unused in videos 15-17) becomes scene 2, so the scenes renumber s1-s6; every slowed or sped stretch carries a speed mark; s4_climb's speeds stay (the x4 marks show the speed-up).

## Scope

- In: new scene s2 (rabbit hole); Peero's scene in his first person through both shots, the bullet cam, then a camera that stops below the hit and turns with the disc onto imot; the orbit after the hit removed; the last scene in first person only; the renumbering; speed marks on every clip; README, stills, lengths; ISSUE 26-12-17-01 closed.
- Out: other scenes' cameras (s1, the conc scene, the Katar scene, imot's climb keep their tracks, only renamed); re-uploading; the carried-flag render issue (26-12-17-03, whose text names the old `s5_tp`; the orchestrator may reword it).

## Current state

`tools/capture/advent/16/` on main: `gameplay.sh` (11 captures, header "about 52 s", 3 replays R_DROP1, R_ARX, R_DC), `gameplay_edit.json`, `README.md`, tracks `s1`, `s2` (conc: pov 6, chase, two poses), `s3` (Katar), `s4_climb`, `s4` (pose over Peero's shoulder @171800, chase @173420 10 `eye 1500,3000,1000 at 0,-6000,0 fov 70`, orbit on imot @176040; line 2 `# ISSUE 26-12-17-01 camera leftovers after the art review`), `s5` (imot pov, chase, follow), `s5_replay`. ISSUE 26-12-17-01 (`docs/issues/low-26-12-17-01-advent-16-camera-leftovers.md`) asks for the s4_pov tag lower and the blast in s5_tp; both shots go away here. Its only link is that line 2. Capture conventions as in `16/gameplay.sh` (`capture NAME REPLAY FROM TO TRACK HUD`, `still CLIP FRAME NAME`).

## Design

### Facts (probe advent16-rework-1 and -2, BASE 5ffefa16c, all sanity lines passed, no fixes; `probes/advent16-rework-{1,2}/`)

- Rabbit hole (R_RABBIT `20261215-192925-ubd_rabbit_hole-server-low.replay.ubd`), Busch = 2, imot = 4. Busch, airborne at 25-28 m/s, fires discs at 3136530, 3138890 and 3140030. The 3138890 disc hits imot standing (knock 3139050, dv 37.8 m/s, shield to 0) and throws him into the air; the 3140030 disc (flight 37.5 m, Busch 25.8 m/s, imot 34.8 m/s at the fire) ends at 3140250; imot's last presence 3140240.
- Dangerous crossing (R_DC), Peero = 10 standing grounded at (-136.0, -190.2, 121.1) m, imot = 8. Peero fires discs at 169150, 172280, 173400 (and 174130). The 172280 disc passes imot at 29.1 m at best; the 173400 disc (138.9 m/s) passes him at 0.84 m at 176050 and is gone after 176090. imot falls at about 75 m/s; the hit knocks him by 5.5 m/s (shield 500 to 0, armor stays), so he falls on with a small sideways push.
- The stop camera: the existing chase's eye at 175850 is (-108818, -100784, 454221) mm, 3.5 m from the disc and 24.5 m from imot's position at the hit. From there the pose keys below aim at the disc every 10 ms (it reaches imot 24.5 m above the eye at 176050), then a `look_at` holds imot; imot falls towards the eye and is 11.1 m from it at 176250 (10.0 m at 176270), so the shot ends at 176250. The disc passes 3.5 m from the stopped eye, so the turn just after 175850 is fast (up to 40 degrees per 10 ms of recording, 25 % speed: about 0.2 s of video for the swing).

### Scenes and tracks

New order: s1 drop (unchanged), **s2 rabbit hole (new)**, s3 arx (was s2), s4 dangerous crossing (was s3), s5 dangerous crossing (was s4_climb and s4), s6 drop (was s5). Renames, done first and in this order with `git mv` so no name collides: `s5.track.ubd` → `s6.track.ubd`, `s4.track.ubd` → `s5.track.ubd`, `s4_climb.track.ubd` → `s5_climb.track.ubd`, `s3.track.ubd` → `s4.track.ubd`, `s2.track.ubd` → `s3.track.ubd`; delete `s5_replay.track.ubd`. `s3`, `s4`, `s5_climb` keep their content.

New `s2.track.ubd`, whole file:
```
# Rabbit hole 12-15 19:29, Busch 2 at about 26 m/s blasts standing imot 4 into the air (fire 3138890, knock 3139050),
# then midairs him at 34.8 m/s from 37.5 m: fire 3140030, round end 3140250, imot last 3140240.
# First person throughout: the first hit at half speed, the midair slowed.
pov   @3136800 2
speed @3138690 50 ramp 200
speed @3139150 100 ramp 200
speed @3139730 30 ramp 200
speed @3140550 100 ramp 300
```

`s5.track.ubd` (was `s4`), whole file:
```
# Dangerous crossing 12-15 22:06, Peero 10 standing at (-136.0, -190.2, 121.1) m fires two discs at imot 8 high above:
# 172280 misses, 173400 hits him from 368.4 m at 176050 (round gone 176090); imot falls on with a small push.
# Peero's first person through both shots, the bullet cam ahead of the disc looking back down its path, then the camera
# stops 24.5 m below the hit (the chase eye at 175850), turns with the disc and holds imot after the hit.
pov   @170500 10
speed @173100 30 ramp 200
chase @173420 10 eye 1500,3000,1000 at 0,-6000,0 fov 70
speed @173450 100 ramp 200
speed @175650 25 ramp 200
pose  @175850 eye -108818,-100784,454221 at -110837,-101910,444492 fov 70
pose  @175860 linear 10 eye -108818,-100784,454221 at -110118,-99874,452393 fov 70
pose  @175870 linear 10 eye -108818,-100784,454221 at -110014,-99510,453724 fov 70
pose  @175880 linear 10 eye -108818,-100784,454221 at -109910,-99146,455055 fov 70
pose  @175890 linear 10 eye -108818,-100784,454221 at -109806,-98782,456386 fov 70
pose  @175900 linear 10 eye -108818,-100784,454221 at -109702,-98418,457717 fov 70
pose  @175910 linear 10 eye -108818,-100784,454221 at -109598,-98054,459048 fov 70
pose  @175920 linear 10 eye -108818,-100784,454221 at -109494,-97690,460379 fov 70
pose  @175930 linear 10 eye -108818,-100784,454221 at -109390,-97326,461710 fov 70
pose  @175940 linear 10 eye -108818,-100784,454221 at -109286,-96962,463041 fov 70
pose  @175950 linear 10 eye -108818,-100784,454221 at -109182,-96598,464372 fov 70
pose  @175960 linear 10 eye -108818,-100784,454221 at -109078,-96234,465702 fov 70
pose  @175970 linear 10 eye -108818,-100784,454221 at -108974,-95870,467032 fov 70
pose  @175980 linear 10 eye -108818,-100784,454221 at -108870,-95506,468363 fov 70
pose  @175990 linear 10 eye -108818,-100784,454221 at -108766,-95142,469693 fov 70
pose  @176000 linear 10 eye -108818,-100784,454221 at -108662,-94778,471023 fov 70
pose  @176010 linear 10 eye -108818,-100784,454221 at -108562,-94429,472300 fov 70
pose  @176020 linear 10 eye -108818,-100784,454221 at -108462,-94079,473577 fov 70
pose  @176030 linear 10 eye -108818,-100784,454221 at -108363,-93730,474853 fov 70
pose  @176040 linear 10 eye -108818,-100784,454221 at -108263,-93380,476130 fov 70
pose  @176050 linear 10 eye -108818,-100784,454221 at -108163,-93031,477407 fov 70
pose  @176060 linear 10 eye -108818,-100784,454221 at -108163,-93031,477407 fov 70
pose  @176070 linear 10 eye -108818,-100784,454221 at -108163,-93031,477407 fov 70
pose  @176080 linear 10 eye -108818,-100784,454221 at -108163,-93031,477407 fov 70
pose  @176090 linear 10 eye -108818,-100784,454221 at -108163,-93031,477407 fov 70
look_at @176100 linear 60 8 eye -108818,-100784,454221 fov 70
```
(The 175850 key reproduces the chase's frame at that instant, so the stop is seamless; each linear 10 blend ends exactly at the next key, which the parser allows.)

`s6.track.ubd` (was `s5`), whole file:
```
# Drop 12-15 20:27, imot 4 at 33.5 m/s discs tumi 1 from 82.2 m: fire 353270, round end 353950, tumi last 353940.
# First person throughout, slowed from just before the fire to the hit.
pov   @351000 4
speed @352970 30 ramp 200
speed @353950 100 ramp 300
```

### Captures (`gameplay.sh`)

Add `r_rabbit="$replays/20261215-192925-ubd_rabbit_hole-server-low.replay.ubd"`. Capture list, in this order (10 captures):
```
capture s1 "$r_drop1" 490400 493900 s1 ego
capture s2 "$r_rabbit" 3136800 3141000 s2 ego
capture s3_pov1 "$r_arx" 1689870 1693380 s3 ego
capture s3_ride "$r_arx" 1693380 1693770 s3 killfeed
capture s3_after "$r_arx" 1693770 1700400 s3 killfeed
capture s4 "$r_dc" 317200 325000 s4 ego
capture s5_climb "$r_dc" 129700 171000 s5_climb killfeed
capture s5_pov "$r_dc" 170500 173420 s5 ego
capture s5_tp "$r_dc" 173420 176250 s5 killfeed
capture s6 "$r_drop1" 351270 354600 s6 ego
```
Before the edit, render the marks (plan A's tool): `for l in x0.25 x0.3 x0.4 x0.5 x3 x4; do python3 tools/capture/advent/speed_mark.py "$out/marks/$l.png" "$l"; done`.

Header comment: "(about 55 s", "from four server recordings", "in 10 captures", and the six scene lines in the new order (s2: "rabbit hole: Busch blasts imot into the air, then midairs him from 37.5 m"; s5: "dangerous crossing: imot's sped-up climb on three rubber grenade bounces, then Peero's two discs from his first person, the bullet cam, a camera that stops below the hit and turns onto imot"; s6: "drop: imot's 82.2 m disc on tumi in his first person").

### Edit list (`gameplay_edit.json`)

Lengths are the probe's total video ms (`marks` mode: the capture's own `TimeRemap`), `out_ms` = total floored to 10 less 20; marks per plan A's rule (windows from the probe, under 300 ms dropped unless touching the next); overlays `{"image": "../../../../generated/advent/16/marks/<label>.png", "from_ms", "to_ms", "x": 800, "y": 24}`.

| clip | in_ms | out_ms | join | expected total | marks |
|---|---|---|---|---|---|
| s1 | 0 | 5610 | first | 5619 | 1060-1822 x0.5; 2304-4534 x0.3 |
| s2 | 1000 | 6450 | xfade 200 black | 6479 | 1890-2692 x0.5; 3354-5784 x0.3 |
| s3_pov1 | 1000 | 3630 | xfade 200 black | 3640 | 3300-3630 x0.4 |
| s3_ride | 0 | 960 | cut | 975 | 0-960 x0.4 |
| s3_after | 0 | 4810 | cut | 4826 | 0-575 x0.4; 2647-3853 x3 |
| s4 | 0 | 10560 | xfade 200 black | 10576 | 1420-3049 x0.3; 7834-9731 x0.3 |
| s5_climb | 0 | 14260 | cut | 14272 | 1900-4194 x4; 5813-9662 x4; 11211-14260 x4 |
| s5_pov | 1000 | 3340 | cut | 3363 | 2600-3340 x0.3 |
| s5_tp | 0 | 4440 | cut | 4460 | 2463-4440 x0.25 (the probe's 0-100 x0.3 dropped) |
| s6 | 1000 | 5530 | xfade 200 black | 5558 | 1700-4663 x0.3 |

All `audio: true`. Timeline: 5610 + 5450 + 2630 + 960 + 4810 + 10560 + 14260 + 2340 + 4440 + 4530 = 55590, less four 200 ms fades = **54790 ms** (range 51500-58000). `assemble.py 16` final: 2000 + 54790 + 4000 - 600 = 60190 ms.

A capture is right when its measured length is within 8 % of the table's expected total; the four new ones: s2 5960-7000, s5_pov 3090-3630, s5_tp 4100-4820, s6 5110-6000. If a measured length differs from the expected total by more than 20 ms, set that clip's `out_ms` to the measured length floored to 10 less 20 and keep the marks (clip a mark's `to_ms` to the new `out_ms`).

### Stills (`gameplay.sh`)

Frame = round(video ms x 60 / 1000) of the capture (before `in_ms`); video ms of the new captures computed from the remap (ramp factors 100↔50: 1.389, 100↔30: 1.748, 100↔25: 1.900 video ms per recording ms), each within one frame:

- s1 as today (`s1 178 s1_492600`, `s1 208 s1_492750`).
- s2: `s2 130 s2_3138890` (Busch's first fire, imot standing ahead), `s2 242 s2_3140030` (the midair fire, imot in the air), `s2 286 s2_3140250` (the disc at imot).
- s3: today's s2 stills renamed (`s3_pov1 216 s3_pov1_1693370`, `s3_ride 33 s3_ride_1693600`, `s3_after 20 s3_after_1693900`, `s3_after 140 s3_after_1695600`, `s3_after 200 s3_after_1697800`, `s3_after 264 s3_after_1700000`, `s3_after 276 s3_after_1700100`).
- s4: today's s3 stills renamed (`s4 126 s4_318920`, `s4 136 s4_318970`, `s4 279 s4_320610`, `s4 508 s4_324040`, `s4 518 s4_324090`).
- s5_climb: today's s4_climb stills renamed (`s5_climb 96 s5_climb_131300`, `330 …_141950`, `652 …_158750`, `498 …_152000`, `808 …_168000`).
- s5_pov: `s5_pov 107 s5_pov_172280` (first shot), `s5_pov 197 s5_pov_173400` (second shot).
- s5_tp: `s5_tp 90 s5_tp_174700` (bullet cam), `s5_tp 171 s5_tp_175850` (the stop), `s5_tp 195 s5_tp_175950` (the disc on its way to imot), `s5_tp 219 s5_tp_176050` (the hit), `s5_tp 265 s5_tp_176250` (imot after the hit).
- s6: `s6 143 s6_353270` (the fire, tumi ahead), `s6 277 s6_353940` (the disc at tumi), `s6 320 s6_354400` (the kill line).
- Marks on the cut: `gameplay.mp4` frame 540 → `gameplay_mark_x0.3` (timeline 9000, s2 inside x0.3) and frame 2220 → `gameplay_mark_x4` (timeline 37000: s5_climb starts at 29420, capture 7580 inside x4). Clip starts on the cut: s1 0, s2 5410, s3_pov1 10660, s3_ride 13290, s3_after 14250, s4 18860, s5_climb 29420, s5_pov 43680, s5_tp 46020, s6 50260.

### README and issue

`16/README.md` rewritten for the new state: the four replays (add R_RABBIT); the scenes table in the new order (s2 and s5, s6 as above; s3, s4 the old s2, s3 rows); the "changes against planned keys" list kept for s3 (old s2 notes, if any) and s4_climb (now s5_climb), the s4 pose and s5 follow bullets deleted (those shots are gone), one bullet for s5's stop camera (the chase eye at 175850, 24.5 m below the hit, the 0.2 s swing as the disc passes); a sentence that marks show every slowed or sped stretch; the captures table with the 10 captures and their expected and measured lengths; the gameplay and final length lines; the stills list above. Delete `docs/issues/low-26-12-17-01-advent-16-camera-leftovers.md` (its link line goes with the old `s4.track.ubd` content).

### Blast radius

Data only, one directory: `tools/capture/advent/16/` (gameplay.sh, gameplay_edit.json, README.md, s2 new, s5 rewritten, s6 rewritten, three renamed tracks, one deleted track) plus the issue file. No code, no BUILD. About 30-50 coder turns, mostly the capture run (about 10 minutes).

### Derived data

`generated/advent/16/*` (captures renamed: the old `s2_*`, `s4_*`, `s5_*` mp4s are stale leftovers, not read), `gameplay.mp4`, `generated/advent/final/16.mp4` (re-assembled by the orchestrator after merge). No other data.

## Acceptance criteria

- Track files are exactly the blocks above (comments included); `s3`, `s4`, `s5_climb` are byte-identical to today's `s2`, `s3`, `s4_climb`; `s5_replay.track.ubd` is gone.
- `gameplay.sh` holds the 10 capture lines above in that order, the `r_rabbit` line, the mark rendering loop before the edit, the still lines above and the header changes.
- `gameplay_edit.json` has the 10 clips of the table in order, with in/out, joins and overlays as listed (out points adjusted only under the 20 ms rule, stated in the README).
- Each new capture's measured length lies in its range; `gameplay.mp4` measures in 51500-58000 ms; README records the measured values.
- `docs/issues/low-26-12-17-01-*` is gone and `grep -rn '26-12-17-01' tools docs` finds nothing.
- Stills (art critic): `s2_3140030` shows imot in the air ahead of Busch; `s5_pov_173400` shows Peero's view at his second shot; `s5_tp_176050` shows the disc at imot from below; `s5_tp_176250` shows imot falling, larger than at the hit; `s6_353940` shows the disc at tumi in imot's view; both `gameplay_mark_*` stills show the mark at the top centre.

## Test contract

No code changes; nothing for the tester. The coder checks each track with the capture itself (a parse error stops `./play`).

## Playtest steps

- P-REP-109 Advent video 16, "highlights II". From the main checkout, with a display: run `tools/capture/advent/16/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 16`; watch `generated/advent/final/16.mp4` at 1080p (about 60 s).
  - Correct:
    - six scenes on four maps (drop, rabbit hole, arx novena, dangerous crossing twice, drop);
    - in s2, Busch's first disc throws imot up and the slowed second disc catches him in the air;
    - in s3 (the conc story) and s4 (Katar) everything as before: the burst knocks the flag loose, Katar craters, tumi's walk under 2 s, the capture between two slowed midairs;
    - imot's three bounces at normal speed, the climbs between them fast with an x4 mark;
    - Peero's first disc misses and the second, slowed, leaves towards imot; the bullet cam crosses the map; the camera stops, swings once as the disc passes, follows the disc up to imot and holds imot falling after the hit;
    - s6 stays in imot's first person, slowed from the fire to the hit, the kill line shows before the end;
    - a speed mark at the top centre for every slowed or sped stretch.
  - Wrong: a cut onto an unrelated first-person view; a victim invisible at the fire; the stopped camera looking at empty sky when the disc arrives; the swing after the stop longer than about half a second.
  - Over: the swing so fast the disc is never seen leaving the camera.

Supersedes P-REP-106.

## Sequencing

1. Renames in the stated order, delete `s5_replay.track.ubd`, delete the issue file.
2. Write `s2`, `s5`, `s6` tracks.
3. `gameplay.sh` (replay, captures, marks loop, stills, header) and `gameplay_edit.json`.
4. Run `gameplay.sh` in the worktree; check lengths against the ranges; adjust `out_ms` only under the 20 ms rule.
5. README.

Each step leaves the tree buildable (no Bazel target reads these files).

## Open questions

None.

## Ready checklist (planner)

- [x] No API; test contract states why.
- [x] Every number comes from probes advent16-rework-1/-2 (sanity passed, no fixes) or arithmetic shown here.
- [x] Current state cited from the files read (`16/*`, the issue, `camera_track.hpp` grammar and blend rule).
- [x] Playtest ID P-REP-109 free; supersedes P-REP-106; all shot times multiples of 10 ms.
- [x] One directory, no code; fits the size limit.
- [x] Open questions empty.

Not established: whether imot reads in Peero's first person at 172280 and 173400 (an earlier cut found him an untagged speck in grey sky at the second fire; the developer asked for first person anyway); how fast the swing after the stop feels at frame rate (40 degrees per 10 ms of recording at peak, P-REP-109); still frames of the new captures are computed from the ramp factors, so they can be off by one frame.
