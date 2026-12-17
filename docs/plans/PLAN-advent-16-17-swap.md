# PLAN-advent-16-17-swap: the conc story replaces video 16's s2, imot's 61.7 m/s grab replaces video 17's s2

Status: ready
Pair: low
Backlog source: none. Developer notes relayed by the orchestrator on 2026-12-16:
- "Video 17 s2 (vorpalkitty's speed peak behind the base): not interesting. Speed only matters around the grab or cap, or when something is done at high speed. Drop or replace s2."
- "Candidate material for 16 or 17: the conc (impulse-grenade flag drop) and the return."
- "Search the replays for busy flag returns."

Developer decisions in the planning session:
- The conc story goes into video 16 in place of its s2 (imot's shuriken double).
- Its shape, verbatim: "a still cam that shows the flag lying, him moving on and cratering and tumi casually walking to return the flag (speed up if that takes too long); so 1st person chase cam, bullet cam for grenade, fixed cam of the aftermath".
- Video 17's s2 is replaced by imot's 61.7 m/s flag grab and its capture ("add imots grab to 17"). Statistics cards fill the rest of 17 (not this plan).

Concept sources: none (capture data only).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

**Video 16** gets a scene in which something is done at high speed:
- tumi, diving at 46 m/s after Katar, who carries the flag of tumi's team, throws an impact impulse grenade;
- it bursts 1.9 m from Katar and knocks the flag out of his hands, with Katar still alive;
- a fixed camera holds the aftermath: the flag tumbling and coming to rest, Katar skiing on and cratering 1.9 s after the burst, and tumi walking to the flag and returning it 6.3 s after the burst.

**Video 17** swaps the speed-peak scene the developer found dull for a grab at speed: imot takes the flag in the air at 61.7 m/s, takes two hits and keeps it, and captures 31.7 s later.

Only capture data under `tools/capture/advent/16/` and `17/` changes, plus one issue file.

## Scope

- **In:**
  - Video 16:
    - s2 rewritten as the conc story in three captures (`s2_pov1`, `s2_ride`, `s2_after`) from `s2.track.ubd`;
    - `gameplay.sh`, `gameplay_edit.json` and `README.md` updated.
  - Video 17:
    - s2 rewritten as imot's grab (one capture `s2`, same name and place in the edit);
    - its `ISSUE 26-12-17-02` link moved to `s5.track.ubd`, and the issue's s2 bullet removed;
    - `gameplay.sh`, `gameplay_edit.json` and `README.md` updated.
- **Out:**
  - The other leftovers of ISSUE 26-12-17-02 (s5_throw side camera, s3_ride hold) and ISSUE 26-12-17-01 (video 16 s4/s5 framing) are not touched.
  - No renaming of the other scenes.
  - No busy-return scene: none exists (see Current state).
  - The statistics cards for video 17.

## Current state

Read at HEAD 9b6eb9b03.

- **`tools/capture/advent/16/`:**
  - `gameplay.sh` captures `s2` from `$r_arx` [2773600, 2787100], HUD ego, from `s2.track.ubd` (imot's shuriken double).
  - It writes the stills `s2_2775660`, `s2_2775920`, `s2_2780000` and `s2_2786080` (frames 135, 174, 267, 447).
  - `gameplay_edit.json` has the clip `s2.mp4` (`out_ms` 9330, `xfade_ms` 200 black: arx after drop).
  - `README.md`: expected gameplay 53107 (the captures' expected lengths less three 200 ms fades), measured 53317; `s2` expected 9296, measured 9350.
- **`tools/capture/advent/17/`:**
  - `gameplay.sh` captures `s2` from `$r_arx` [3670600, 3674800] ego, with still `still s2 162 s2_3673100`, and its header line reads "- s2, arx novena: vorpalkitty in first person through his 100.5 m/s peak, at half speed;". The header says "(about 36 s, …) … in 11 captures".
  - `gameplay_edit.json`'s second clip is `s2.mp4` (`in_ms` 0, `out_ms` 4930, `xfade_ms` 200 black); `s3_pov1.mp4`, `s4.mp4` and `s6_pov.mp4` carry the other three fades.
  - `README.md` says "six scenes on three maps", lists s2 in the scene, capture and still tables, and has the note "s2 is kept: …". Expected gameplay is 37255, measured 37350 (range 33000-39500).
  - `s2.track.ubd` carries `# ISSUE 26-12-17-02 camera leftovers after the art review` on line 2, the issue's only code link. The issue file `docs/issues/low-26-12-17-02-advent-17-camera-leftovers.md` lists s2, s5_throw and s3_ride.
- **Track grammar, HUD sets, conventions** (rigs `RIDE(a)` = `chase @T a eye 0,-2500,600 at 0,4000,0 fov 70`; first person captured `ego`, everything else `killfeed`; splits outside speed ramps; `out_ms` = measured floored to 10, minus 20; a capture is right within ±8 % of its expected length) are as in `tools/capture/advent/16/README.md` and `src/unbound/shell/camera_track.hpp`.
  - `chase <id>` rides the newest round of `<id>` spawned at or before the key's tick.
  - `pose @T eye x,y,z at x,y,z fov F` holds a fixed camera in world mm and is never clipped.
  - A `pov` view draws enemies by that side's knowledge, empty at the capture start.
- **Busy flag returns:** probe `probes/playtest-returns-1/` (BASE f0cfbaf4b; sanity passed) covered all eight 12-15 server recordings: 21 agent returns, none with more than one other agent within 30 m, so no busy return exists to film.
- **The conc** (all arx novena 12-15 20:44):
  - Probe `playtest-returns-1`: `k_flag_dropped` subject 5 (Katar) at 1693780, detail 0, Katar alive; `k_kill` 5>5 detail 253 (crater) at 1695650; `k_flag_returned` subject 6 (tumi), detail 0 (touch), at 1700050.
  - Probe `probes/playtest-conc-1/` (BASE d1c362c7d; sanity passed): tumi fires a thumper round at 1693320 and the impact impulse grenade at 1693370; it bursts at 1693780 1.9 m from Katar. tumi dives at 39-47 m/s, lands at 1694500 and walks round (28-35, −88…−98) m; Katar skis on without the flag at up to 54.6 m/s along +y until he leaves the world at 1695650.
  - Probe `probes/playtest-conc-2/` (BASE 9b6eb9b03; all three sanity lines passed, no fixes):
    - The flag (team 1's) is carried (phase 1) at 1693760, flies (phase 2) from the burst until about 1696000, lies (phase 3) at (19.8, −100.8, 11.3) m from 1696260, and is home (phase 0) at 1700260.
    - Burst point (26.5, −105.1, 12.6) m; Katar's last position before the crater (40.7, −13.8, 8.5) m.
    - A grid of 162 fixed cameras behind the lying flag, looking toward the crater: 120 have a clear eye, and all 120 see the burst point and Katar through his last 200 ms. The camera taken below (the best-ranked at fov 75) keeps Katar and tumi in frame and in line of sight at every 20 ms sample over [1693780, 1700800], and the flag at 88.6 % of them. The probe's flag window ran 750 ms past the return, when the flag is home 260 m away: 38 of the 352 samples fall after 1700050, so at most 2 samples before the return miss the flag.
- **imot's grab** (arx novena 12-15 20:44):
  - `probes/playtest-stats-1/output.txt`: `flag_taken` subject 8 (imot) at 3381640, value 61653 (mm/s), and `flag_captured` subject 8 at 3413340, with no kill, drop or return of that flag between.
  - Probe `probes/playtest-imot-grab-1/` (BASE 9b6eb9b03; sanity passed, no fixes), imot every 250 ms:
    - 3376000-3381500: skiing at 52-55 m/s, then airborne from 3377750, climbing to 50 m and speeding up to 60.6 m/s; flag=1 from the 3381750 row.
    - Two hits: KICK at 3383050 (dv 40.9, armor 3500→2418) and 3383350 (dv 37.6, armor →1447); he keeps the flag.
    - 3383500-3413250: the run home at 26.7-55 m/s; his shield is chipped to 0 between 3393250 and 3404000; one KICK without damage at 3407950 (dv 12.4); he fires two thumpers and a mortar at 3399370-3401170. His speed is under 30 m/s only from 3396750 to 3397250.
    - Capture KICK at 3413350; flag=0 from 3413500; he stands at (−170.4, 319.4, 49.0) m from 3414000.

## Design

All times are recording ms, lengths video ms at 60 fps. Ramp factors are video ms per recording ms of a ramp, from the 16 README conventions:
- 100↔40: 1.536; 400↔100: 0.475.
- 100↔300 is not in the measured table. It is estimated as 0.55: the integral of 100/p over a linear ramp, plus the 3 % the table's other ramps run above that integral.

### Video 16, s2: the conc

Three shots: tumi's first person through the dive and the throw; the bullet cam on the grenade; a fixed camera on the aftermath from 10 ms before the burst to 350 ms after the return.

`tools/capture/advent/16/s2.track.ubd`, whole file:
```
# Arx novena 12-15 20:44, tumi 6 dives after Katar 5, who carries tumi's flag: tumi's impact impulse grenade (fired 1693370)
# bursts 1.9 m from Katar at 1693780 and knocks the flag loose; Katar craters at 1695650; tumi returns the flag at 1700050.
# First person to the throw, the bullet cam on the grenade, then a fixed camera behind the lying flag looking toward the crater.
pov   @1689870 6
speed @1693170 40 ramp 200
chase @1693380 6 eye 0,-2500,600 at 0,4000,0 fov 70
pose  @1693770 eye 28528,-128650,31349 at 26065,-74720,10497 fov 75
speed @1694000 100 ramp 300
speed @1695900 300 ramp 300
speed @1699300 100 ramp 300
```
- The chase key at 1693380 rides the grenade: tumi's newest round at or before that tick. The thumper round of 1693320 is older, and no tumi round spawns before 1694170.
- The cut to the fixed camera at 1693770 lies 10 ms before the burst, so the chase never outlives its round.
- The pose is the `playtest-conc-2` row back 25 m, side −15 m, up 20 m, aim 0.3, fov 75. It stands 35 m behind the flag's resting point, 20 m up, and looks toward the crater 89 m beyond the flag. The fov 90 rows rank higher only by being 4 m closer; fov 75 matches the other fixed shots of the reels.
- Normal speed from 1694300 to 1695900 covers the flag's flight and Katar's ski to the crater. 300 % from 1696200 to 1699300 covers tumi's walk; normal speed again from 1699600 covers the jump and the touch at 1700050.

Captures replacing `capture s2 …`:

| capture | from | to | HUD | expected length |
|---|---|---|---|---|
| `s2_pov1` | 1689870 | 1693380 | ego | 3300 + 200·1.536 + 10·2.5 = 3632 |
| `s2_ride` | 1693380 | 1693770 | killfeed | 390·2.5 = 975 |
| `s2_after` | 1693770 | 1700400 | killfeed | 230·2.5 + 300·1.536 + 1600 + 300·0.55 + 3100/3 + 300·0.55 + 800 = 4799 |

- `s2_pov1`'s edit clip has `in_ms` 1000, the knowledge warm-up used for the advent 15 montage cuts, so it shows 2632.
- Scene on screen: 2632 + 975 + 4799 = 8406 (old s2: 9296).
- The killfeed shows Katar's crater line and tumi's return line inside `s2_after`.

Edit list, replacing the `s2.mp4` clip in place: `s2_pov1.mp4` (`in_ms` 1000, `xfade_ms` 200 black), then `s2_ride.mp4`, then `s2_after.mp4`, hard cuts. Three fades in the list, as today.

Expected gameplay: 53107 − 9296 + 2632 + 975 + 4799 = 52217. Accepted range 49000-55500. Final `assemble.py 16`: 2000 + gameplay + 4000 − 600 ≈ 57.6 s.

Stills (frame = round(video ms · 60 / 1000) from the capture start, before `in_ms`). Replace the four `s2_*` stills with:

| still | clip | frame | what it shows |
|---|---|---|---|
| `s2_pov1_1693370` | s2_pov1 | 216 | (3607 ms) tumi's view at the grenade throw, Katar ahead and below with the flag |
| `s2_ride_1693700` | s2_ride | 48 | (800 ms) the bullet cam, the grenade close to Katar |
| `s2_after_1693900` | s2_after | 20 | (325 ms) the fixed camera just after the burst, the flag loose near Katar |
| `s2_after_1695600` | s2_after | 140 | (2336 ms) Katar far up the frame just before the crater, the flag in the foreground |
| `s2_after_1697800` | s2_after | 200 | (3334 ms) inside the 300 % stretch, the flag lying, tumi walking |
| `s2_after_1700050` | s2_after | 267 | (4449 ms) tumi at the flag, the return line in the killfeed |

**Knowledge rule (from the 16 README):** if `s2_pov1_1693370` shows no Katar, `pov @1689870` and the `s2_pov1` start move 1000 ms earlier (to 1688870; tumi is already airborne and diving), and the README records it.

Video 16 `gameplay.sh` header line for s2 becomes: "s2, arx novena: tumi's impact impulse grenade knocks the flag out of Katar's hands, the bullet cam on the grenade; a fixed camera on Katar cratering and tumi returning the flag". Change "(about 54 s, …) … in 9 captures" to "(about 52 s, …) … in 11 captures".

README 16:
- scene row s2: "arx novena | tumi's impact impulse grenade knocks the flag out of diving Katar's hands (Katar lives, craters 1.9 s later); a fixed camera holds the flag, the crater and tumi's return 6.3 s after the burst | `s2`";
- capture table: the three captures with expected and measured lengths;
- stills list as above;
- gameplay and final lengths re-measured;
- the R_ARX source note stays.

### Video 17, s2: imot's grab at 61.7 m/s

imot's first person: the last 1.5 s of the climb, the grab in the air and both hits at normal speed; the run home at 400 %; the last 1.5 s and the capture at normal speed. The two short moments in the run that a strict rule would keep at normal speed (under 30 m/s for 500 ms at 3396750, a kick without damage at 3407950) are sped through: neither is a hit.

`tools/capture/advent/17/s2.track.ubd`, whole file:
```
# Arx novena 12-15 20:44, imot 8 grabs the flag in the air at 61.7 m/s (3381640), takes two hits at 3383050 and 3383350
# and keeps it, and captures at 3413340 after a 30 s run home.
# First person: the grab and the hits at normal speed, the run home at 400 %, the capture at normal speed.
pov   @3379140 8
speed @3383700 400 ramp 300
speed @3411500 100 ramp 300
```

Capture, replacing `capture s2 …`: `capture s2 "$r_arx" 3379140 3414000 s2 ego`.
- Expected length: 4560 + 300·0.475 + 27500/4 + 300·0.475 + 2200 = 13921.
- Its edit clip has `in_ms` 1000 (knowledge warm-up), so it shows 12921 and starts at 3380140, 1.5 s before the grab.

Edit list: the `s2.mp4` clip keeps its place and its fade, with `in_ms` 1000. Four fades remain (s2, s3_pov1, s4, s6_pov).

Expected gameplay: 37255 − 4934 + 13921 − 1000 = 45242. Accepted range 43000-47500. Final `assemble.py 17`: 2000 + 45242 + 4000 − 600 ≈ 50.6 s.

Stills: replace `still s2 162 s2_3673100` with:

| still | frame | what it shows |
|---|---|---|
| `s2_3381640` | 150 | (2500 ms) imot's view at the grab, high over the flag stand |
| `s2_3383350` | 253 | (4210 ms) imot's view at the second hit, armor down, the flag still carried |
| `s2_3398000` | 492 | (8203 ms) inside the 400 % stretch, the speed bars |
| `s2_3413340` | 796 | (13261 ms) imot's view at the capture, the "imot captured" line in the feed |

**Knowledge rule:** if `s2_3383350` shows no enemy, nothing changes (the hits read from the armor bar); the README records it.

Video 17 `gameplay.sh` header: the s2 line becomes "- s2, arx novena: imot grabs the flag in the air at 61.7 m/s, takes two hits and keeps it, the run home at 400 % and the capture;"; "(about 36 s, …)" becomes "(about 45 s, …)"; "11 captures" stays.

README 17:
- scene row s2: "arx novena | imot grabs the flag in the air at 61.7 m/s, takes two hits and keeps it; the 30 s run home at 400 %, the capture at normal speed | `s2`";
- delete the note "s2 is kept: …";
- capture row s2: 3379140, 3414000, expected 13921, measured;
- stills: the four new s2 stills replace `s2_3673100`;
- the list of first-person stills at each fire is unchanged (s2 has no fire);
- gameplay re-measured, range 43000-47500.

ISSUE 26-12-17-02:
- The new `s2.track.ubd` has no ISSUE line. Add `# ISSUE 26-12-17-02 camera leftovers after the art review` as line 2 of `tools/capture/advent/17/s5.track.ubd`, after its first header comment line.
- In `docs/issues/low-26-12-17-02-advent-17-camera-leftovers.md`:
  - delete the s2 bullet;
  - drop `s2.track.ubd` from "Where";
  - change "Done when the replaced s2 and both reframed shots read in the stills" to "Done when both reframed shots read in the stills".

### Blast radius

No Bazel target includes `tools/capture/advent/16/` or `17/` (no BUILD file names them), so the dependent count is 0.

Size: 10 files in all:
- Video 16: `s2.track.ubd`, `gameplay.sh`, `gameplay_edit.json`, `README.md`.
- Video 17: `s2.track.ubd`, `s5.track.ubd` (link line), `gameplay.sh`, `gameplay_edit.json`, `README.md`.
- One issue file.

Expect 20-40 coder turns plus two capture runs.

### Derived data

`generated/advent/16/`, `generated/advent/17/` and the final renders are regenerated by the scripts. The READMEs' measured columns are refilled. Nothing else is invalidated.

## Acceptance criteria

- **`tools/capture/advent/16/s2.track.ubd`** is exactly the file above (or with the knowledge-rule start, if the README records it).
- **Video 16 `gameplay.sh`** captures:
  - `s2_pov1` [1689870, 1693380] ego;
  - `s2_ride` [1693380, 1693770] killfeed;
  - `s2_after` [1693770, 1700400] killfeed.

  There is no `capture s2 ` line.
- **Video 16 `gameplay_edit.json`:**
  - The order is s1, s2_pov1 (`in_ms` 1000, fade), s2_ride, s2_after, s3 (fade), s4_climb, s4_pov, s4_tp, s5_pov (fade), s5_tp, s5_replay.
  - Exactly three fades.
- **Measured lengths in the 16 README:**

  | capture | allowed range |
  |---|---|
  | `s2_pov1` | 3340-3920 |
  | `s2_ride` | 900-1060 |
  | `s2_after` | 4410-5180 |
  | `gameplay.mp4` | 49000-55500 |

- **Video 16 stills:** the six new files exist.
  - `s2_ride_1693700` shows the grenade and Katar.
  - `s2_after_1695600` shows Katar in the frame.
  - `s2_after_1700050` shows tumi at the flag.
- **`tools/capture/advent/17/s2.track.ubd`** is exactly the file above.
- **Video 17 `gameplay.sh`** captures `s2` [3379140, 3414000] ego and writes the four new s2 stills; `s2_3673100` is gone.
- **Video 17 `gameplay_edit.json`:** 11 clips in today's order; `s2.mp4` has `in_ms` 1000 and its fade; four fades.
- **Measured lengths in the 17 README:** `s2` 12810-15030; `gameplay.mp4` 43000-47500.
- **Video 17 stills:** `s2_3381640` shows imot's view with the flag stand below or ahead; `s2_3413340` shows the capture line in the feed.
- **No stale text:** `grep -rn "100.5\|vorpalkitty in first person\|s2 is kept" tools/capture/advent/17` finds nothing.
- **ISSUE 26-12-17-02:**
  - `grep -rn "ISSUE 26-12-17-02"` finds exactly one link, in `tools/capture/advent/17/s5.track.ubd`.
  - The issue file no longer mentions s2.
- **Scope:** no file outside `tools/capture/advent/16/`, `tools/capture/advent/17/` and that issue file changes.

## Test contract

No public function changes, so there is nothing for the tester. The checks are the capture runs, the measured lengths and the stills above.

## Playtest steps

These supersede P-REP-102 and P-REP-103; the orchestrator deletes those at merge.

- P-REP-106 Advent video 16, "highlights II". From the main checkout, with a display: run `tools/capture/advent/16/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 16`; watch `generated/advent/final/16.mp4` at 1080p.
  - Correct:
    - five scenes on three maps;
    - in s2, tumi's dive reads as a chase of the flag carrier;
    - the bullet ride on the grenade ends at Katar;
    - on the fixed camera, the burst knocks the flag loose, Katar visibly skis on and is gone at the crater while the flag is still settling, and tumi's walk to the flag reads as one unhurried stretch under 2 s;
    - the return plays at normal speed with the return line in the killfeed;
    - in s3 the flag carrier's capture plays at normal speed between two slowed midairs;
    - imot's three bounces play at normal speed and the climbs between them fast, each bounce reaching higher;
    - s4's bullet ride shows the disc crossing the map for about 2 s before it slows at imot;
    - s5's instant replay follows at once.
  - Wrong:
    - a cut lands on an unrelated first-person view;
    - a victim is invisible at the fire;
    - the grenade ride jumps to another round;
    - on the fixed camera, Katar's crater is too small or too far to notice.
- P-REP-107 Advent video 17, "highlights III". From the main checkout, with a display: run `tools/capture/advent/17/gameplay.sh`, then `python3 tools/capture/advent/assemble.py 17`; watch `generated/advent/final/17.mp4` at 1080p.
  - Correct:
    - six scenes on three maps;
    - in s2 the grab reads as taken in flight at speed, both hits land at normal speed, the run home reads as fast travel rather than a blur, and the capture plays at normal speed;
    - in s5 the flag is visible in the air from Busch's first person before the catch, and the capture follows within about 2 s at normal speed;
    - the mortar ride ends on tumi without the camera jumping to another player.
  - Wrong:
    - a cut lands on an unrelated first-person view;
    - in s2 the 400 % stretch is too long to watch (it lasts about 7 s);
    - the flag is never on screen in s5;
    - the slowed stretches drag past the hit.

## Sequencing

Nothing here is built by Bazel, so every step leaves a green tree.

1. **Video 17:** rewrite `s2.track.ubd`; move the ISSUE link to `s5.track.ubd`; edit the issue file; update `gameplay.sh`, `gameplay_edit.json` (provisional `out_ms` = expected − 20) and `README.md` (provisional lengths). Commit.
2. **Video 16:** rewrite `s2.track.ubd`; update `gameplay.sh` (captures, stills, header) and `gameplay_edit.json` (provisional `out_ms` = expected − 20). Commit.
3. **Capture and measure:** run both `gameplay.sh` (display needed). Apply the knowledge rule if its still asks for it. Set every changed `out_ms` from the measured lengths, rerun the edits and fill both READMEs. Commit.

This can run in parallel with PLAN-advent-15-refine (disjoint directories).

## Out of scope / follow-ups

- **Video 17's length:** about 51 s with the logo and ad. The developer's statistics cards are meant to fill it to a minute.
- **vorpalkitty's 64.1 m/s grab** (dangerous crossing 542010, the night's fastest): not used. He throws the flag 6.6 s later, Busch picks it up and loses it 70 ms later, and vorpalkitty picks it up again and captures at 569200; it would need cuts across a throw and two pickups. Usable as a statistics card.
- **Returns that could be kill-then-return scenes:**
  - arx 3321080 → 3323520: imot kills carrier Busch and returns 2.4 s later;
  - arx 4098710 → 4101200: Busch discs carrier imot and returns 2.5 s later;
  - dangerous crossing 513850 → 519160: tumi discs carrier vorpalkitty, returns at 29.5 m/s.

  All are quiet (one player near the flag).

## Open questions

None.

## Ready checklist (planner)

- [x] No API change.
- [x] Every number sourced: probes playtest-returns-1, playtest-conc-1, playtest-conc-2 and playtest-imot-grab-1, all sanity lines passed, no fixes; the README conventions; one estimated ramp factor is labelled and sits inside the ±8 % length rule's ranges.
- [x] Current state read at 9b6eb9b03.
- [x] Playtest IDs P-REP-106/107 are free (104 and 105 are taken by the advent-15-refine and voice-recording plans); issue 26-12-17-02 exists; all times are 10 ms multiples.
- [x] No dependency edge; blast radius 0.
- [x] Open questions empty.
- Not established: whether Katar's crater reads at 89 m on the fixed camera (the probe checks line of sight and frame, not size on screen); P-REP-106 asks it. The conc-2 decision rule (flag in frame at ≥ 95 % of samples) did not fire as written because its window ran past the return; the camera is taken on the argument in Current state.
