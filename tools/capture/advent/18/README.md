# Advent video 18: spawning

A learning video built by `lesson.py` from two live `--ui-capture` runs of scripted games.

## How to run

From the repo root, with a display, an otherwise idle machine and the client built:

```sh
bazel build //...
tools/capture/advent/18/scenes.sh all          # or s12 / s3
python3 tools/capture/advent/lesson.py 18 --dry-run
python3 tools/capture/advent/lesson.py 18 --kokoro <dir holding venv/ and models/>
```

`scenes.sh` writes everything under `generated/advent/18/`: the config dirs `config/<scene>_<client>/`, the logs `<scene>_<client>.log`, the raw capture `cap_<scene>/` and the copied `<scene>.mp4`.
It prints each mark's `video_ms`; `lesson.json`'s `in_ms` is a from-mark's `video_ms` − 200 and its `out_ms` the to-mark's `video_ms`.

## Scenes

| scene | map, mode | clients | marks (in order) |
|---|---|---|---|
| s12 | `ubd_drop`, tdm, port 7781 | POV tumi (host, 1536x1080), Ann (+2 s) | teams, auto, loadout, refused, spot, drag, views, release, ready, menu, build, respawn, end |
| s3 | `arx_novena_ta`, ctf, port 7782 | POV tumi (host, 1536x1080), Bob (+2 s), Cid (+4 s) | teams, roles, loadout, spot, voice, end |

Every client uses the HUD set `voice` (written by `scenes.sh`). Helpers run at 1280x720, `max_render_fps = 30`, `vsync = false`, `mesh_quality = low`.

Script times of the marks (ms); the video times come from each scene's `capture.json`:

| s12 | teams 20500, auto 24700, loadout 26980, refused 30660, spot 33940, drag 35640, views 37740, release 41080, ready 43580, menu 50140, build 59280, respawn 90160, end 98120 |
|---|---|
| s3 | teams 14000, roles 18880, loadout 25860, spot 27940, voice 29820, end 34260 |

Staging geometry (UI scale 1 at both window sizes, so script coordinates are logical px):
- funnel column x 1200..1520 (POV) and 944..1264 (helpers); team or role rows y 24..60 and 64..100, AUTO y 104..132, loadout row i centred on y 151 + 30 i, EDIT LOADOUTS y 434..462;
- the map fits at 1.591 px/m (POV) and 1.061 px/m (helpers) on `ubd_drop`, 0.2428 and 0.1618 px/m on `arx_novena_ta`, north up, centred at (592, 540) and (464, 360);
- Ann's spot is world (0, −150 m); the POV's refused click is 3.2 m west of it, its valid spot 13.2 m east (21 px at 1.591 px/m), on the far side from the cursor's approach, and the cursor then leaves both markers; the map screen has no zoom a script can reach (the wheel is not in the script language);
- the POV's s3 spot is world (169, −420 m) in CORE's zone, south of CORE's flag; Bob at (100, −450 m), Cid at (250, −450 m);
- the loadout editor steps were laid out against the editor drawn headless at 1536x1080.

## Segments

| seg | file | in_ms | out_ms | point |
|---|---|---|---|---|
| 1 | s12.mp4 | 20300 | 26980 | team |
| 2 | s12.mp4 | 26780 | 30660 | loadout |
| 3 | s12.mp4 | 30460 | 37740 | spawn |
| 4 | s12.mp4 | 37740 | 43580 | spawn |
| 5 | s12.mp4 | 43380 | 50140 | warmup |
| 6 | s12.mp4 | 49940 | 59280 | loadout menu |
| 7 | s12.mp4 | 59280 | 98120 | loadout menu |
| 8 | s3.mp4 | 18680 | 25860 | roles |
| 9 | s3.mp4 | 25860 | 34260 | roles |

These equal the captures' mark `video_ms`. A segment that continues the previous one's point starts at that segment's `out_ms`, so no frames repeat.

## Captures

`capture.json` summaries (marks omitted; each mark's `video_ms` equals its script ms above):

- s12: `{"fps": 60, "width": 1536, "height": 1080, "frames": 5919, "repeated": 0, "dropped": 0, "unread": 0, "video_ms": 98650, "audio": true}`
- s3: `{"fps": 60, "width": 1536, "height": 1080, "frames": 2087, "repeated": 2, "dropped": 0, "unread": 0, "video_ms": 34783, "audio": true}`

Stills for review, in `generated/advent/18/stills/`: `s12_refused_32960` (the refusal beside Ann's marker), `s12_spot_34940` (the POV's marker beside Ann's), `s12_drag_36340` (the facing arrow, markers separated), `s12_views_39240` (left shoulder, capsule in view), `s12_respawn_95000` (the body back in "Test"), `s3_roles_21480` (role counts), `s3_voice_31320` (the role line in chat while the body is held).

The respawn after the suicide is in live play, so it releases at once: no capsule shows in the "Test" respawn.

V-R clip onset in s3.mp4: 31243 ms (second R at voice + 1200 = 31020 ms).

The Kokoro render wrote `generated/advent/final/18.mp4` at 114223 ms. `expected_length_ms` (assemble.py) applies only to videos listed in `series.json`, which 18 is not, so there is no expected length to compare against.

The output path does not follow `--sections`: run from a worktree, the render still writes to the main checkout's `generated/advent/final/18.mp4`.

## Deviations

- s12 `warmup_s` is 30, not 5. Warmup goes live on its clock while no counting human is on a team, and once a ready countdown starts it runs to live whoever counts. With 5 s the match would go live before Ann joins; 30 s outlasts her join and still lets the POV's V W start the countdown.
- Ann types `/ready` after the POV's `refused` mark, not before `auto`. Before the POV is on CORE, Ann alone is CORE's majority, so her ready would start the countdown and go live in the middle of the funnel beats.
- `release` has no input: a first spawn releases by itself when its countdown ends (K there would be a suicide). The `release` mark follows the views.
- `respawn` presses K twice after closing the editor. With a live body past its countdown, the "Test" pick only reserves; the first K returns to play, the second is the suicide, and after the 3 s death countdown a third K respawns the body at the remembered spot in "Test", held with a fresh countdown.
- Every client uses the HUD set `voice` (ego with chat and the voice menu kept), not `ego`. The chat element also draws the chat field, so under `ego` the typed `/bot spawn 2 5` and `/ready` were never sent: DEEP got no bots and AUTO put the POV on DEEP.
- The role step never counts the player's own pick (a reopened role step still reads ON FLAG (0/3)), so the "(1/3)" beat is not shown. Role hovers rest on the button's title line so the counts stay readable.
- s3's voice call follows the spot pick within 0.6 s, so the chat line appears while the body is still held.
- Stills are taken after their mark, where the effect is on screen: refused +2300 ms, spot +1000, views +1500 (left shoulder), respawn +4840, roles +2600, drag +700 (the facing arrow beside the separated markers; the map closes before +1000), voice +1500.
- The POV's valid spot is 13.2 m from Ann's, not 6–9 m: Ann's marker ring is 24 px across and the POV's marker 12 px, so at 1.591 px/m the markers only separate beyond 11.3 m.
- Every client sets `third_3_enabled = false`, so C cycles first person, behind, left shoulder, first person.
- Each card's main text is short and its details are small text; lines wider than 328 px are split at a word: "click a spot, / drag a direction", "rounds start once / everybody is ready", "scoring depends / on your role", and the notes "invulnerable during / countdown", "minimum distance / is enforced", "more details in / tomorrow's video".
- Segment 7 (build to end) is over 20 s; segment 6 and the roles cards are under. A lesson speed mark is a label only and does not speed up the clip.
- The loadout editor's clicks rest 500 ms before and after, so each stat-difference view is on screen.
- Every client's config dir has an `active.cfg` naming the `player` set; without one the client opens the first-start setup instead of playing.
