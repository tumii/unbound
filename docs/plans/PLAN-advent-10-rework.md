# PLAN-advent-10-rework: video 10 "weapons", first-person categories and main lines, a main-line alts point, faction slot rows

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-learning-improve-10.md (quoted per item under Design)
Concept sources: `guidance/unbound - weapons - public summary.csv` and `guidance/unbound - loadout.csv`, the rows quoted in `docs/plans/PLAN-RUNWAY-advent.md` "Video 10". No deviation or under-playtest file touches them, except `deviation-mortar-fuse.md` (mortar fuse, unchanged scene).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Third of three plans. It waits for `PLAN-scene-aim-hold.md` (post-kill aim hold; every scene below is pinned with it) and `PLAN-lesson-pair-grid.md` (2-tile grid and blank note lines).

## Goal

Video 10 is re-cut so that it reads as one story:
- The DEEP heavy defends its bastion from one slowly drifting spot. Every category opens in its first person and is then repeated in third person.
- The main lines play one after another in first person.
- A new point compares each main line with its no-splash alternative, side by side.
- The size point gets clearer text.
- The slot point shows a light/medium/heavy row per faction, each suit with its own default-config loadout.

## Scope

- In:
  1. Point 1 "categories":
     - the bullets become "large", "medium", "small", "side arm";
     - scene 1b is re-staged near the mortar spot;
     - every category plays a first-person capture, then a third-person repeat.
  2. Point 2 "main lines": four first-person splits, played in turn. The light is at full health, 8 m in front of the shooter. The disc kills it in two direct hits. Fire stops at the kill.
  3. New point 3 "main line alts": two 2-tile grids, disc M beside shuriken M, then imploder M beside impaler M, all against a full-health medium, in first person.
  4. Point 4 "in every size": footage unchanged, new body and note text.
  5. Point 5 "unique weapons": text `name (cat)`.
  6. Point 6 "slots per suit": three orbits, each round a row of light, medium and heavy of one faction, with loadouts 1–9 of `configs/default.loadouts.cfg`.
  7. Summary: the last three rows replaced.
  8. `10/SCENES.md` rewritten for the changed scenes.
- Out:
  - The 4×4 grid's framing (ISSUE 26-12-14-18 stays open).
  - Any `lesson.py` change (done by `PLAN-lesson-pair-grid.md`).
  - Sim or weapon tuning.
  - Videos 06–09 and 11.

## Current state

- `tools/capture/advent/10/`:
  - `cats.sh` (scenes `s1a`–`s1d`, captures `c1a`–`c1d`);
  - `lines.sh` (`s2_<w>`, 6 weapons, and `s3_<w>`, 15 weapons; captures `c2_<w>` and `c3_<w>` through the fixed side-on track `s2`);
  - `orbits.sh` (`s4a`–`s4c`, `s5a`–`s5c`);
  - `scene_lib.sh` (`scene10_setup/run/expect_trace/capture/sweep`);
  - tracks `s1a`, `s1b`, `s1c`, `s1d`, `s2`, `s4a`, `s4bc`, `s4c`, `s5a`, `s5`;
  - `lesson.json` (5 points, 20 segments, 58.9 s);
  - `SCENES.md` (scenes, checks, captures, spans, stills).
- Stage and time rule: `SCENES.md` "Time rule" and "Map frame". In `ctf` the trace's tick runs 3010 ms ahead of the scene ms, and capture and track times are scene ms − 10.
- Point 1 spots today: 1a (33000, 278000), 1b (−55000, 251000), 1c (25000, 252000), 1d (3000, 257000).
- Point 2 today: medium "Keeper" at (−32000, 258500); light at (−32000, 243500), `shield=0`; taps every 100 ms to 5400, so the shooter keeps firing after the kill. This is the impaler's extra shot into its zero view that the draft names.
- First person in a capture is the track key `pov @<ms> <agent>` (as in `tools/capture/advent/09/pov.track.ubd`: `pov     @0 0`). A first-person camera draws enemies by that agent's side's knowledge (`docs/status/presentation.md`, "Enemy information").
- Saved loadouts: `--loadout N` / `--agent loadout=N` read the checked-in `configs` default set (`scene_runner.cpp` `loadSceneConfig`/`sceneConfigDir`). The rows of `configs/default.loadouts.cfg`:

| N | name | suit | melee | weapons 1–4 | arm |
|---|---|---|---|---|---|
| 1 | LD | light | speed_lance | pistol, disc_launcher_s | grenade |
| 2 | MD | medium | shock_baton | revolver, disc_launcher_s, imploder_m | weapon (railgun) |
| 3 | HoF | heavy | buckler | shotgun, disc_launcher_s, chaingun_m, boom_blaster | grenade |
| 4 | Bounce Cap | light | speed_lance | impaler_xs, disc_launcher_s | grenade |
| 5 | Grapple | medium | speed_lance | revolver, disc_launcher_s, imploder_m | grapple |
| 6 | Protector | heavy | buckler | imploder_xs, disc_launcher_s, grenade_launcher_m, chaingun_l | protector |
| 7 | Cap | light | speed_lance | impaler_s, thumper | grenade |
| 8 | Clear | medium | sword | pistol, disc_launcher_s, grenade_launcher_m | grenade |
| 9 | HO | heavy | buckler | shotgun, disc_launcher_s, chaingun_m, mortar | grenade |

- Playtest step P-REP-96 describes the current video.

## Design

### Probe results this plan rests on

`probes/learn10-improve-1/` (BASE `e5d8857`, sanity passed: today's `s2_disc_launcher_m` reproduces `event damage 0 1 464 explosion` and `event death 0 1`). It was run without the aim-hold rule, which only acts after a target's death, so pre-death outcomes carry over. Times are scene ms.
- Main lines, light at full health, 8 m south of the Keeper (S family, d = 8 m):
  - disc M: 2 direct hits (560, 1380), dead at 1380, no self-damage;
  - GL M: first hit 610, 3 direct hits, light survives;
  - chaingun M: first hit 1000, dead at 2500;
  - imploder M: first hit 570, dead at 1470.
  - At d = 4 m the disc damages the shooter (362), so 8 m is the closest clean distance.
- Alts, a full-health medium at the same spot:
  - disc M: 4 direct hits, dead at 2730;
  - shuriken M: 3 direct hits (831, 831, 338), dead at 1960;
  - imploder M: dead at 2670 (first hit + 2100);
  - impaler M: 5 hits of about 400, dead at 1970 (first hit + 1400).
  - No self-damage at 8 m.
- 1b re-stage: the heavy at (30000, 270000) with `aim_lead:1@0` and `fire@2500`, at a medium spawned on the gangway at (70000, 284500, z 183340) walking west. The disc hits at 2670 (40 projectile + 623 explosion) at 23.8 m. The medium survives and is thrown 10.2 m within 1.5 s. Fire at 1500 or 3500 gives the same outcome at 30.5 m and 18.2 m (margins).

### Point 1, categories

Backlog: "only do the bullet points 'large', 'medium', 'small', 'side arm' (do not state which exactly are used)"; "the heavy protagonist is basically 'static', the cuts should always start in first person, there can be a third person repeat ... it should read like ONE sequence". Developer: one spot close to the mortar shot, drifting slowly toward the flag from scene to scene.

- The heavy's spots, in scene order: 1a (33000, 278000) → 1b (30000, 270000) → 1c (25000, 252000) → 1d (3000, 257000). `s1a`, `s1c` and `s1d` keep their scripts.
- `s1b` new, in `cats.sh`:
  ```
  scene10_run s1b --mode ctf "${heavy[@]}" --slot 3 --spawn-xy 30000,270000 --until 5000 \
      --do aim_lead:1@0 --do fire@2500 \
      --agent suit=medium,team=1,x=70000,y=284500,z=183340,yaw=180,name=Climber \
      --do 1:look:180,0@0 --do 1:move:f:20000@0
  ```
- New tracks:
  - `pov.track.ubd`: `pov     @0 0`.
  - `s1d_pov.track.ubd`: `pov @0 0` plus `s1d`'s two speed keys (`speed @1350 10 ramp 40`, `speed @1460 100 ramp 40`).
  - `s1b.track.ubd` replaced by an over-the-shoulder follow: `follow  @0 0 eye 1200,-3500,2200 at 0,6000,1500 fov 70` (the `s1a` follow line).
- Captures, all 1536×1080 with the `keys` HUD:

| name | scene | track | from–to (rec ms) |
|---|---|---|---|
| `c1a_fp` | s1a | pov | 0–4400 |
| `c1a` | s1a | s1a | 0–4400 (unchanged) |
| `c1b_fp` | s1b | pov | 1500–4400 |
| `c1b` | s1b | s1b | 2000–4400 |
| `c1c_fp` | s1c | pov | 3500–6050 |
| `c1c` | s1c | s1c | 3500–6050 (unchanged) |
| `c1d_fp` | s1d | s1d_pov | 0–2400 |
| `c1d` | s1d | s1d | 0–2400 (unchanged) |

- Segments in order, each pair a first-person shot and then its repeat:
  - `c1a_fp` (100 → its end), then `c1a` from the telephoto cut (rec 1300 → raw 1300) to 4400;
  - `c1b_fp`, then `c1b`, each spanning the hit at rec 2660 to the medium's landing. The coder measures the spans from the captures and records them in `SCENES.md`;
  - `c1c_fp`, then `c1c` (100–2550 each);
  - `c1d_fp`, then `c1d` (100–3183 each, both with the existing `x0.1` slow mark at 1350–2200 measured on their own capture; if `c1d_fp`'s raw stretch differs, the coder measures it as `SCENES.md` does for `c1d`).
- Bodies grow by one category per pair, and the repeat shows the same body as its first-person shot: `["large"]`, `["large","medium"]`, `["large","medium","small"]`, `["large","medium","small","side arm"]`.

### Point 2, main lines

Backlog: "switch from 2x2 to single view and from third to first person; play one after the other; Disc shall kill on two shots, place the light closer, so you do not shoot it off with the first shot; the impaler shot artefakt must be removed". Developer: the light is closer to the shooter.

- `lines.sh` `s2_<w>` for `w` in `disc_launcher_m grenade_launcher_m chaingun_m imploder_m`:
  - the Keeper as today at (−32000, 258500), with `--weapons sword,pistol,<w> --slot 2`, `--do aim_lead:1@0` and `--until 3500`;
  - `--agent suit=light,team=1,x=-32000,y=250500,yaw=90,name=Runner` (full health: no `shield=`).
- Fire per weapon:
  - disc: taps every 100 ms from 500 to 1300;
  - GL: taps 500–1400;
  - chaingun: `fire_hold:2000@500`;
  - imploder: taps 500–1400.
  - Rule: no tap after the kill. The disc's next cooldown after its 1310 shot is past 1380, and the imploder's reload ends after 1470.
- `s2_shuriken_launcher_m` and `s2_impaler_m` are removed (their comparison moves to point 3).
- Captures `c2_<w>`: track `pov`, HUD `keys`, 1536×1080, rec 0–2600.
- Splits, one per weapon in that order, each from `in_ms` 300 to about 300 ms after its kill (GL: to 1500). The coder measures and records the spans. Bodies grow as today: "disc: all-rounder", "grenades: area denial", "chaingun: sustain", "imploder: burst".

### Point 3, main line alts (new)

Backlog: `"main line alts:"`; shuriken "no splash" "more dps" (in the lighter gray); impaler the same; "both show first person scenes (2x1 layout, i.e., disc and shuriken side by side and playing simultaneously) and compare how many shots/time it takes"; "Disc M vs Shuriken M vs Medium => 3 vs 4 direct hits"; "Imploder M vs Impaler M vs Medium => far different ttk".

- `lines.sh` `s2x_<w>` for `w` in `disc_launcher_m shuriken_launcher_m imploder_m impaler_m`:
  - the same Keeper set-up, `--until 3500`;
  - `--agent suit=medium,team=1,x=-32000,y=250500,yaw=90,name=Climber` (full health).
- Taps every 100 ms from 500: disc to 2700, shuriken to 1900, imploder to 2600, impaler to 1900. No tap after the kill.
- Captures `c2x_<w>`: track `pov`, HUD `keys`, 1536×1080, rec 0–3000.
- Two 2-tile grid segments, both tiles playing from `in_ms` 300:
  - `[c2x_disc_launcher_m, c2x_shuriken_launcher_m]`, body `["shuriken"]`, note `["no splash", "more dps"]`;
  - `[c2x_imploder_m, c2x_impaler_m]`, body `["impaler"]`, note `["no splash", "more dps"]`.
  - `duration_ms` per grid covers the slower kill plus about 300 ms (disc, kill at rec 2720; imploder, kill at rec 2660). The coder measures and records it.
- Widths at their sizes: keyword "main line alts" 269 px; "no splash" and "more dps" 117 px each (limit 328).

### Point 4, in every size

Backlog: `"main-line weapons" "exist in ever size" "=> pick your priorites"` and the lighter-gray list.
- Footage, scenes, checks and spans as today (`c3_*`, three 4×4 segments).
- Body on all three segments: `["main-line weapons", "exist in every size", "=> pick your priorities"]`. The draft's typos are corrected.
- Note: `["discs scale damage", "grenades scale damage", "chaingun scales RoF", "imploder scales burst", "", "other stats remain"]`.
- Fit: widths 266, 245 and 305 px (body), 235–290 px (note), all within 328. The last baseline is 590, within 1040.

### Point 5, unique weapons

Backlog: "instead of `name: cat`, do `name (cat)`".
- Bodies: "railgun (arm only)"; then "revolver (side arm)", "shotgun (side arm)"; then "mortar (large)", "boom blaster (large)". The note "slugs regrow" stays on the first. Widths 197–286 px.

### Point 6, slots per suit

Backlog: "do a light/medium/heavy per faction (i.e., always three in a row) and give each a distinct loadout ... (you can use the default config ones)". Developer: orbit behind each row, each suit with a different loadout from `default.loadouts.cfg`.

- `orbits.sh`: `s5a`–`s5c` are replaced by `s5_merc`, `s5_core` and `s5_deep`.
  - Each row stands at y 256000, all suits at yaw −90 (south) and pitch 10, with the melee in hand (slot 0): light at x −80000, medium at −82000, heavy at −84000. Seen from behind (north), that reads light, medium, heavy from left to right.
  - `s5_merc`: the ego is parked as in today's `s5a` (`--suit light --ego-team 1 --spawn-xy 40000,285000`). Three team-0 agents: `suit=light,loadout=1` (agent 1), `suit=medium,loadout=2` (agent 2), `suit=heavy,loadout=3` (agent 3), each with `slot=0`.
  - `s5_core`: the ego is `--suit medium --loadout 5 --ego-team 1 --slot 0 --spawn-xy -82000,256000`, plus agents `suit=light,loadout=4,team=1` and `suit=heavy,loadout=6,team=1`.
  - `s5_deep`: the ego is `--suit medium --loadout 8 --ego-team 2 --slot 0 --spawn-xy -82000,256000`, plus `suit=light,loadout=7,team=2` and `suit=heavy,loadout=9,team=2`.
  - Each scene runs `--until 3100` with `look:-90,10@0` for every suit.
- Tracks:
  - `s5_row.track.ubd`: `orbit @0 0 radius 6000 height 1500 rate 90 phase -45 fov 70`, round the ego (the medium);
  - `s5_merc.track.ubd`: the same round agent 2.
  - The orbit runs 270° from front-left round the back to front-right in 3 s, as today's `s5`.
  - Radius 6000 keeps at least 4 m from each end suit (2 m off centre). The floor is flat within 7 m of (−82000, 256000) and the ceiling at least 32.5 m above (probe `learn10-stage-11`, `PLAN-RUNWAY-advent.md`).
- Captures `c5_merc`, `c5_core`, `c5_deep`: HUD `no`, 1536×1080, rec 0–3000.
- Segments in the order MERC, CORE, DEEP. Every segment shows all three lines: "light: side arm, small", "medium: + medium", "heavy: + large".

### Summary

Rows 4–6 replaced; rows 1–3 kept:

| key | body |
|---|---|
| slots (light) | side arm, small |
| slots (medium) | side arm, small, medium |
| slots (heavy) | side arm, small, medium, large |

Key widths at 48 px bold are 269, 356 and 302 px (limit 520). Body widths at 38 px are at most 551 px (limit 1000).

### Points list

`"points": ["categories", "main lines", "main line alts", "in every size", "unique weapons", "slots per suit"]` (6, the limit).

### Checks

Each script checks its traces before the first capture, through `scene10_expect_trace`. One new helper goes in `scene_lib.sh`: `scene10_no_fire_after NAME MS`. It exits 1 with "`<script>: scene NAME: fire after MS`" when an `event fire 0 ...` line follows a `tick` line whose scene ms (tick ns / 1e6 − 3010) exceeds MS. The coder pins whole trace lines from the first run on the tree with the aim-hold rule.

Each scene must pin at least:
- `s1b`: `event fire 0 0 disc`, `event damage 0 1 623 explosion`, `event damage 0 1 40 projectile`, and one agent line of the Climber 1500 ms after the hit (alive). The trace holds no `event death 0 1`.
- `s2_disc_launcher_m`: two `event damage 0 1 <n> projectile` ticks, then `event death 0 1`, and `scene10_no_fire_after s2_disc_launcher_m 1380`. The death follows the second direct hit.
- `s2_grenade_launcher_m`: its first explosion damage line, and `scene10_no_fire_after ... 1500`.
- `s2_chaingun_m` and `s2_imploder_m`: a projectile damage line, `event death 0 1`, and no fire after the measured death.
- `s2x_*`: `event death 0 1`, and no fire after the death. Disc: 4 projectile ticks; shuriken: `event damage 0 1 831 projectile` and 3 projectile ticks. The tick counts are checked with `grep -c` against the trace as the script runs.
- `s5_*`: one agent line per suit (position, team, slot 0 with its loadout's melee).
- The unchanged scenes keep their checks, re-pinned only where the aim-hold rule moved a line. The coder names each such line in the commit message.

## Public API sketch

No C++ or Python API. The script contract that the tester and reviewer read:

```sh
# scene10_no_fire_after NAME MS: exits 1 unless no "event fire 0 ..." line of
#   $scene10_out/NAME.trace comes after a "tick" line with scene ms (ns / 1e6 - 3010) above MS.
#   On failure it prints "SCRIPT: scene NAME: fire after MS" to stderr.
```

### Blast radius

- No Bazel target: the files under `tools/capture/advent/10/` are scripts and data, not built.
- Changed or new files, all in `tools/capture/advent/10/`: `cats.sh`, `lines.sh`, `orbits.sh`, `scene_lib.sh`, `lesson.json`, `SCENES.md`, `pov.track.ubd`, `s1d_pov.track.ubd`, `s1b.track.ubd`, `s5_row.track.ubd`, `s5_merc.track.ubd`. Deleted: `s5a.track.ubd`, `s5.track.ubd`.
- That is 11 files in 1 module subtree. About 120 coder turns, mostly captures and span measurement.

### Derived data

- No kernel hash, snapshot or map change.
- Generated: everything under `generated/advent/10/` is re-made by the three scripts. `generated/advent/final/10.mp4` is rendered from `main` after merge (the orchestrator, per the runway).
- Docs: `docs/status/presentation.md`'s video-10 sentence (points, segments, length) is updated by the orchestrator at merge from `SCENES.md`.

## Acceptance criteria

- `CATS_CHECKS_ONLY=1`, `LINES_CHECKS_ONLY=1` and `ORBITS_CHECKS_ONLY=1` runs of the three scripts pass, printing their "all N checks pass" lines.
- `s1b`: the heavy's spawn lies between 1a's and 1c's spots (30000, 270000), and the disc hit, the survival and the throw are pinned as under Checks.
- In `s2_disc_launcher_m` the light dies on the second direct hit, at full health, 8 m from the shooter.
- No `s2_*` or `s2x_*` scene fires after its kill (or, for the GL, after 1500), as checked by `scene10_no_fire_after`.
- In `s2x_*`, the shuriken M kills the medium with 3 direct hits and the disc M with 4, as pinned.
- `lesson.json`:
  - 6 points as listed;
  - point 1 has 8 segments in first-person/repeat pairs, with bodies holding only category names;
  - point 2 has 4 splits;
  - point 3 has 2 two-tile grids;
  - point 4 has the body and note above;
  - point 5 bodies are in `name (cat)` form;
  - point 6 has 3 row orbits;
  - the summary's last three rows are as in the table.
- `python3 tools/capture/advent/lesson.py 10 --dry-run` passes. Its reported length equals the length formula of `LESSON.md` over the segments, and `SCENES.md` records it.
- `SCENES.md` describes every new or changed scene, check, capture, span and still. It records one still per first-person capture showing the target in view at the shot (enemy drawn).

## Test contract

No unit tests. The scripts' trace checks are the contract (they run before any capture), together with `lesson.py`'s load checks in the dry run. The tester has nothing to add for this plan.

## Playtest steps

- P-REP-98 Advent video 10, "weapons", re-cut. From the main checkout, with a display, run `tools/capture/advent/10/cats.sh`, `lines.sh` and `orbits.sh`, then `python3 tools/capture/advent/lesson.py 10`, and watch `generated/advent/final/10.mp4` at 1080p.
  - Correct:
    - point 1: four first-person shots, each followed by its third-person repeat. The heavy stands at the bastion's back and moves only a few metres toward the flag between categories. The list reads "large", "medium", "small", "side arm" with no weapon names;
    - point 2: four first-person shots in turn. The disc needs exactly two discs, and no weapon fires after its target dies;
    - point 3: two side-by-side first-person pairs, 16:9 with black above and below, both tiles starting together. The gray note reads "no splash / more dps";
    - point 4: the 4×4 grid with the three white lines and the gray list, which has a blank line before "other stats remain";
    - point 5: names written as "railgun (arm only)" and so on;
    - point 6: three rows of light, medium and heavy, one per faction, each suit carrying different weapons on its back;
    - the summary: rows "slots (light)", "slots (medium)" and "slots (heavy)".
  - Wrong:
    - a shooter's view jumping when its target dies;
    - a round fired after a kill;
    - the heavy visibly teleporting across the terrace between categories;
    - a fade between the first-person shot and its repeat;
    - a suit in a row cut by the frame edge during the orbit.
  - Texts: edit `tools/capture/advent/10/lesson.json` and re-run the last command.
- Supersedes P-REP-96.

## Sequencing

1. `scene_lib.sh`: `scene10_no_fire_after`. `cats.sh`: new `s1b`, the first-person captures and the new tracks.
2. `lines.sh`: new `s2_*` set-up and fire, the `s2x_*` scenes and captures. `s3_*` stays.
3. `orbits.sh`: the row scenes and tracks. Delete `s5a.track.ubd` and `s5.track.ubd`.
4. Run the three scripts, pin the checks, measure the spans.
5. `lesson.json` and the `--dry-run`, then `SCENES.md` (scenes, checks, captures, spans, stills, length).

Each step leaves the tree green (no Bazel target reads these files). This plan cannot run in parallel with another video-10 plan.

## Open questions

None.

## Ready checklist (planner)

- [x] No API beyond the script helper, which is documented.
- [x] Every number is sourced from the probe, the runway or a text width measured with `lesson.text_width`; criteria recomputed (disc 2 hits at d = 8 m; shuriken 3 and disc 4 on the medium; panel last baseline 590).
- [x] Current state read from the scripts, tracks, `scene_runner.cpp` and `default.loadouts.cfg`.
- [x] Probe `learn10-improve-1` (BASE `e5d8857`, sanity passed) for the main lines, alts and 1b. Orbit clearance from `learn10-stage-11`.
- [x] Playtest absolute; supersedes P-REP-96; P-REP-98 is free.
- [x] No "with tests" in coder steps.
- [x] No dependency edge.
- [x] Blast radius: 11 files, one subtree.
- [x] No sim change.
- [x] Every "In" line covered.
- [x] Open questions empty.
