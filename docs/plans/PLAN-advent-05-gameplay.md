# PLAN-advent-05-gameplay: "protect a friend", a scripted protector scene and a real drop cut

Status: ready
Pair: normal (no C++; shell, track and JSON files only, but two renders whose framing the reviewer judges from stills)
Backlog source: `docs/backlog/short-videos.md`, 5th video: "Gameplay: "P find a playtest scene with protector turret intercepting a projectile and the one defended winning the duel"; runway `docs/plans/PLAN-RUNWAY-advent-videos.md` piece V5-game.
Concept sources: none (video tooling; no game rule changes).
Owner of the plan: planner + developer.

## Goal

The middle section of advent video 5. Two renders, and the developer picks one in `series.json`, as for videos 3 and 4:
- `gameplay_scripted.mp4`: a scripted scene where a protector turret shoots down three discs aimed at a team-mate, who then kills the shooter.
- `gameplay_real.mp4`: the only protector scene in the 12-02 playtest. An imploder salvo flies at imot past hendrik's turret, one round bursts on the turret, and 11 s later imot kills the shooter, tumi.

The gameplay title becomes "protect a friend" (developer).

## Scope

- In:
  - `tools/capture/advent/05/gameplay.sh`: records the scripted scene, checks it, captures both renders and cuts them.
  - The three track files and two edit lists those captures use.
  - `tools/capture/advent/05/GAMEPLAY.md`.
  - In `series.json`, video `05`: title 2 becomes "protect a friend" and `"sections": {"gameplay": "gameplay_scripted.mp4"}`.
  - The 05 row of the titles table in `ASSEMBLY.md`.
- Out:
  - The feature section (`PLAN-advent-05-feature.md`) and the assembly of `final/05.mp4`, which follows once the feature section exists.
  - Any change to `src/`, to `scene_replay` or to the capture tools.
  - ISSUE 26-12-06-05 (slowed capture draws discs at whole ticks): if it shows, the fallback below applies; the issue is not fixed here.

## Current state

- Video 05 in `tools/capture/advent/series.json`: `"05": {"logo_from": "deep.player", "titles": ["protect yourself", "outlast a friend", "... and shenanigans"]}`. "outlast a friend" was a placeholder. `assemble.py` reads `"sections"` (`_check_sections`) and uses `<section>.mp4` when a section is not named.
- `tools/capture/advent/05/` holds only `shenanigans.track`. `generated/advent/05/shenanigans.mp4` exists (5.50 s, `SHENANIGANS.md`).
- Model scripts:
  - `tools/capture/advent/04/feature.sh` runs `scene_replay` with `--digest`/`--trace`, checks digest lines with an `expect` helper before any capture, then captures with `./play --replay ... --capture ... --capture-track ... --capture-hud ...`, muxes with `tools/capture/mux.py` and cuts with `tools/clip_edit/edit.py`.
  - `tools/capture/advent/04/gameplay.sh` reads the main checkout's `replays/` by `$(git rev-parse --path-format=absolute --git-common-dir)/../replays`.
  - `advent_config` (`tools/capture/advent/config.sh`) writes the config dir with the `killfeed` HUD set (event log with the kill feed only).
- Track grammar: `src/unbound/shell/camera_track.hpp` `parseCameraTrack`:
  - keys `pose @<ms> eye <x,y,z> at <x,y,z> [fov <deg>]`, `look_at @<ms> <id> eye <x,y,z> [fov]`, `pov @<ms> [<id>]`, `speed @<ms> <percent> [ramp <ms>]`;
  - times are multiples of 10 ms.
- Playback back-fills late rounds when a replay is opened (`docs/status/network.md`, `replay/round_backfill.hpp` `backfillRounds`). A capture of the original client replay therefore draws the turret rounds that only `replay_enrich` shows in the file.
- Digest ms equal the recording ms of a capture (`tools/capture/advent/04/FEATURE.md`).
- The first capture frame misses the match strip (ISSUE 26-12-06-01): every edit list starts at `in_ms` 100.

## Design

### The scripted scene (probe `generated/probe/advent05-6/`, BASE `fd4ac71`, variant D1)

`scene_replay` invocation (team 1 is drawn CORE, team 2 DEEP; the names follow `04/feature.sh`):

```sh
bazel-bin/tools/scene_replay/scene_replay --out generated/advent/05/gameplay_scene.ubreplay \
    --digest generated/advent/05/gameplay_scene.digest --trace generated/advent/05/gameplay_scene.trace \
    --mode tdm --map ubd_drop --viewer 0 --suit light --ego-team 2 \
    --weapons "sword,pistol,disc_launcher_s" --slot 2 --armor 20 --name "deep light" --until 12000 \
    --spawn-xy 78494,78781 \
    --agent 'suit=heavy,team=1,x=78494,y=36781,yaw=90,arm=protector,name=core heavy' \
    --agent 'suit=medium,team=1,weapons=sword;pistol;chaingun_s;disc_launcher_m,slot=2,name=core medium,x=81494,y=30781,yaw=90' \
    --do '1:look:90,-20@0,1:throw@500,0:aim_at:2@0,0:fire@1500,0:fire@2400,0:fire@3300,2:aim_at:0@0,2:fire_hold:5000@4500'
```

Agents: 0 the light (team 2, 40 m north), 1 the heavy (places the protector 2 m ahead), 2 the medium (the friend, 8 m behind the turret and 3 m east).

Measured (D1):
- The protector lands at (78494, 38781, 2753) mm. The turret centre is the spot of hendrik's turret in the 12-02 drop 21:24 playtest.
- Discs fired at 1500, 2400 and 3300. Each is shot down by a turret round 135 mm away, 8.5 m north of the turret: at 1720, 2620 and 3520. The first explodes at (80460, 46700, 5170).
- The light dies at 6050 to the medium's chaingun S (19 hits, 48.4 m). The heavy and the medium take no damage.

`gameplay.sh` stops before any capture with `gameplay: scene: expected '<line>'` unless the digest has these lines (from the probe's digest):

```
kill t_ms=6050 killer="core medium" victim="deep light" weapon=chaingun_s
final agent="deep light" alive=0 armor=0
final agent="core heavy" alive=1 armor=3500
final agent="core medium" alive=1 armor=1500
```

It also stops with `gameplay: scene: the light hit a team-1 agent` when any digest line starts with `hits source="deep light"`, and with `gameplay: scene: expected 'deployable 1 1 protector 78494 38781 2753 1500 0'` when the trace has no such line.

### Scripted capture: `gameplay_scripted.track`, recording 1100–6600, HUD `killfeed`

```
# Scripted protector scene on ubd_drop (gameplay.sh): the turret at (78494, 38781, 2753) shoots
# down discs fired at 1500, 2400 and 3300; the first bursts at (80460, 46700, 5170) at 1720.
# A fixed eye west-south-west of the turret looks at the first burst: turret and heavy lower
# centre, the medium right, the light far ahead. Then the medium's first person to the kill at 6050.
pose    @1100 eye 72494,32781,6253 at 80460,46700,5170 fov 65
speed   @1500 25 ramp 100
speed   @1850 100 ramp 100
pov     @4400 2
```

- Eye: 6 m west and 6 m south of the turret, 3.5 m above its centre. The heavy (78494, 36781) is 3.7 m right of the eye's sight line to the first burst, so it does not cover the turret.
- Raw length by the 04 rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms):

  | stretch | speed | ms |
  |---|---|---|
  | 1100–1500 | 100 % | 400 |
  | ramp 1500–1600 | 100 → 25 % | 160 |
  | 1600–1850 | 25 % | 1000 |
  | ramp 1850–1950 | 25 → 100 % | 160 |
  | 1950–6600 | 100 % | 4650 |
  | total | | 6370 |

- The first intercept (1720) lies in the 25 % stretch; the second (2620) and the third (3520) run at full speed; the medium's chaingun fire runs from 4500 and the kill is at 6050, all in first person from 4400.
- Edit list `gameplay_scripted_edit.json`: one clip, `in_ms` 100, `out_ms` = the measured raw length (ffprobe) floored to 10 ms, `audio` true. Expected about 6270 ms of clip.

### Real capture: drop 21:24, two shots, HUD `killfeed`

Replay `20261202-212413-ubd_drop-client-low.ubreplay`, from the main checkout's `replays/`. Roster: imot = 0, tumi = 1, hendrik = 2 (probe `advent05-1`).

Facts (probe `generated/probe/advent05-2/`, BASE `e2a8898`, enriched file):
- Hendrik's turret centre is (78494, 38781, 2797); at 630000 its shield is 204.
- Tumi fires imploder M rounds at 631010, 631160, 631310 and 631460 from about (72451, 85031, 7206), toward imot at about (81183, 26271, 3088).
- The second round bursts 2.1 m from the turret at 631600 (turret shield 204 → 164 at 631650). The third passes 0.17 m from imot.
- Imot kills tumi with the chaingun M at 642960. At 642900 imot is at (179313, 71661, 6169) moving 19.5 m/s, tumi at (177384, 80741, 5716).

`gameplay_real_1.track` (capture 630200–632300):

```
# Drop replay 12-02 21:24: tumi's imploder salvo at imot (fired 631010-631460) flies past
# hendrik's turret at (78494, 38781, 2797); the second round bursts on the turret at 631600.
# A fixed eye west-south-west of turret and imot, slowed to quarter speed over the burst.
pose    @630200 eye 60494,30781,8797 at 79800,33000,3500 fov 70
speed   @631300 25 ramp 100
speed   @631800 100 ramp 100
```

Raw: 1100 + 160 + 1600 + 160 + 400 = 3420 ms.

`gameplay_real_2.track` (capture 641360–643960):

```
# Drop replay 12-02 21:24: imot's chaingun kill on tumi at 642960. A fixed eye 25 m to imot's
# right of the imot-to-tumi line at 642900, 4 m up, keeps imot centred; tumi stays in frame.
look_at @641360 0 eye 203768,76856,10169 fov 60
speed   @642760 50 ramp 100
speed   @643160 100 ramp 100
```

- Eye: imot's position at 642900 plus 25 m along r = (0.978, 0.208), the right normal of the unit vector from imot to tumi; z = imot's + 4000. From the eye, tumi at 642900 is 22.5° off the centre line, inside the 30° half-width.
- Raw: 1400 + 133 + 600 + 133 + 700 = 2966 ms.
- This file is tumi's recording, so imot's view moves in 20 Hz steps (`04/GAMEPLAY.md`). `look_at` follows imot's body, not his view, so the steps do not show.

`gameplay_real_edit.json`: two clips, hard cut, each `in_ms` 100, `out_ms` = its measured raw length floored to 10 ms, `audio` true. Expected about 3320 + 2866 = 6186 ms.

### Framing fallbacks (the coder applies them after looking at the stills below)

Ground heights near the turret: heavy 2453, medium 2372 (D1 trace). Under the eyes the ground is not measured.
- If a still shows an eye inside terrain or a structure, raise only that eye by 1500 mm in z.
- If a still shows the turret or imot out of frame, move only that eye 4 m further from its target along the eye-to-target line.
- If ISSUE 26-12-06-05 shows (a disc not drawn for a stretch or no blast in a 25 % stretch), change that track's quarter-speed key to 50 and recompute the raw length. Name the issue in `GAMEPLAY.md`.

### Stills

`gameplay.sh` writes no stills. `GAMEPLAY.md` lists the commands (as `SHENANIGANS.md` does) for frames of the finished mp4s. Frame = round(t × 60) of the clip time t:
- scripted: the first burst (recording 1720), the second (2620), and the kill (6050);
- real: the turret burst (631600) and the kill (642960).

`GAMEPLAY.md` states each clip time from the rule above.

### Lengths and the series

- Each candidate is about 6.2–6.3 s.
- `final/05.mp4` = 8400 + feature + gameplay + shenanigans 5500 ms (`ASSEMBLY.md` formula). With gameplay 6270 ms, the feature must be 7.83–11.83 s for 28–32 s; with 6186 ms, 7.91–11.91 s. The feature plan targets about 9 s.
- `series.json` video 05: `"titles": ["protect yourself", "protect a friend", "... and shenanigans"]`, `"sections": {"gameplay": "gameplay_scripted.mp4"}`. `GAMEPLAY.md` says how to switch to `gameplay_real.mp4`, as `04/GAMEPLAY.md` "Picking one" does.

### Blast radius

No header or C++ target changes. `bazel query 'rdeps(//..., //tools/capture/advent:all)'` is unaffected; the `assemble_test` and `assemble_smoke_test` targets in `tools/capture/advent/BUILD.bazel` do not read video 05's titles (grep: no "outlast" or "05" in `*.py`). Files: 1 script, 3 tracks, 2 edit lists, 1 md, `series.json`, `ASSEMBLY.md` (9 files, one subtree). About 30–50 coder turns.

### Derived data

- None in the sim, maps or snapshot.
- The scripted scene's numbers belong to the current kernel (`k_kernel_identity_hash` 0xee984015f120775c, snapshot 84; runway "Branch rule"). A sim change moves them, and `gameplay.sh` then stops at its digest checks.

## Acceptance criteria

1. `tools/capture/advent/05/gameplay.sh` exists and is executable. Run from a checkout with a display, it writes `generated/advent/05/gameplay_scripted.mp4` and `generated/advent/05/gameplay_real.mp4` (1920×1080, 60 fps).
2. Before any `./play` call, `gameplay.sh` runs the scene of "The scripted scene" and checks the digest and trace as listed there. It exits non-zero with the stated message when a check fails. A reviewer can read the checks in the script.
3. The track files are exactly as listed, apart from fallbacks named in `GAMEPLAY.md` with the still that triggered them. Every `@` time is a multiple of 10.
4. Each edit list starts at `in_ms` 100, and its `out_ms` equals its raw mux length floored to 10 ms; `GAMEPLAY.md` gives the measured lengths.
5. `series.json` video 05 has titles `["protect yourself", "protect a friend", "... and shenanigans"]` and `"sections": {"gameplay": "gameplay_scripted.mp4"}`. `python3 tools/capture/advent/assemble.py 05 --dry-run` either prints an edit list or exits 3, because `feature.mp4` is missing; it never exits 2.
6. The 05 row of the `ASSEMBLY.md` titles table reads "protect a friend".
7. `GAMEPLAY.md` names, for both renders: replay or scene, agents, times, eyes, raw and clip lengths, the stills commands, and how to switch the section in `series.json`.
8. `tools/run_tests.sh` stays green (the advent Python tests included).

## Test contract

No public C++ or Python function is added. The tester adds nothing. The existing `assemble_test.py`/`assemble_smoke_test.py` must pass unchanged. Do not pin titles, times or eye coordinates in tests.

## Playtest steps

Next free `P-REP-NN` in `docs/PLAYTEST.md` at merge time (P-REP-54 is the last today). "Advent 05 gameplay":
- Watch `generated/advent/05/gameplay_scripted.mp4` and `gameplay_real.mp4` at 1080p (rebuild with `tools/capture/advent/05/gameplay.sh` from the main checkout; needs a display).
- Correct:
  - scripted: a disc flies in from the north and bursts in the air in front of the turret, slowed, with the turret's tracer meeting it; two more discs burst the same way at full speed; the cut to the medium's first person, chaingun fire, and the light's death in the kill feed;
  - real: tumi's imploder salvo comes in, one round bursts on hendrik's turret, slowed; then imot, centred, kills tumi (kill feed "imot ... tumi").
- Wrong: a disc that reaches the medium or the heavy; a disc not drawn in the slowed stretch (ISSUE 26-12-06-05); the turret or imot out of frame; an eye inside terrain.
- Over-corrected: the eye so far out that the turret's tracer cannot be seen.
- Decide: which render video 5 uses. Set `series.json` `"05"` `"sections"` `"gameplay"` and re-run `assemble.py 05` once the feature exists.

## Sequencing

1. `series.json` and the `ASSEMBLY.md` row (criteria 5 and 6). This builds on its own; run `tools/run_tests.sh`.
2. The three track files, the two edit lists with provisional `out_ms` (the rule values 6270, 3320 and 2860), and `gameplay.sh` with the scene, the checks and the captures.
3. Run `gameplay.sh`, measure the raw lengths, set the `out_ms` values, take the stills, and apply a fallback where a still calls for one.
4. Write `GAMEPLAY.md` with the measured numbers.

This plan runs in parallel with `PLAN-advent-05-feature.md` (disjoint files except `series.json`, which only this plan edits) and with any non-advent plan.

## Open questions

None.

## Ready checklist (planner)

- [x] No API; the scripts' checks are listed.
- [x] Numbers from probes advent05-2 and advent05-6, lengths recomputed by the 04 rule.
- [x] Current state cited from `series.json`, `assemble.py`, `04/feature.sh`, `04/gameplay.sh`, `config.sh`, `camera_track.hpp`, `docs/status/network.md`.
- [x] Probe results with sanity lines passed (advent05-1, -2, -6).
- [x] Shot times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No dependency edge.
- [x] Blast radius filled.
- [x] No sim change.
- [x] Criteria cover every "In" line.
- [x] Open questions empty.
