# PLAN-advent-08-weapon: video 08 point 3 (weapon arm), scenes 3a and 3b

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-arm-slot.md` (point 3 "weapon arm" a and b), refined in `docs/plans/PLAN-RUNWAY-advent-learn.md` ("Video 08: arm slot", point 3 rows a and b; piece L-08-weapon)
Concept sources:
- `guidance/unbound - loadout.csv` row "small (s)": "all armors; small versions of all default weapons, some (very few) armor specific weapons";
- `guidance/unbound - loadout.csv` row "very special: the arm slot" / "general" (the arm as a slot of its own);
- `guidance/unbound - gunplay.csv` row "the arm slot".

No deviation or under-playtest file touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Footage for point 3 ("arm key: select weapon", "any light weapon", "with ballistic guidance"):
- **3a:** six suits stand in a line on the team-1 bridge deck, three CORE (team 1) and three DEEP (team 2), each with a different small weapon on its arm. All of them fire out over the right side of the bridge while the camera moves slowly along it.
  - In first person, the first suit taps the arm key: the F badge lights, its arm weapon (`chaingun_s`) becomes current, and it fires.
  - MERC is not shown, by the developer's decision: every team mode has two teams, and MERC exists only where all agents are MERC.
- **3b:** in first person, the Clear on the deck fires the arm's grenade launcher S (`grenade_launcher_s`) with the laser guide on:
  - a low, a mid and a high shot land on their laser marks at 30, 49 and 59 m, while the crosshair tilts;
  - then it aims too far: the crosshair shows the X, and the grenade bursts in the air 35 m short of the mark.

## Scope

- In:
  - `tools/capture/advent/08/weapon.sh`: two scenes, their checks and three captures;
  - two new tracks: `s3a.track.ubd` and `s3b_pov.track.ubd`. `c3a_pov` uses the existing `pov.track.ubd`;
  - the point-3a/3b sections of `tools/capture/advent/08/SCENES.md`.
- Out:
  - 3c (merged with L-08-flag), point 4, the notes and the coda (L-08-grapple), and `lesson.json` (L-08-asm);
  - any C++ change, including the probe-only `ballistic` trace line;
  - a third faction in 3a.

## Current state

- **`08/scene_lib.sh`:** `scene08_setup`, `scene08_run` (map `dangerous_crossing_t1`, `--viewer 0`), `scene08_expect_trace` (`grep -qxF`) and `scene08_capture`.
  - `throw.sh` and `flag.sh` are the models: checks before captures, and `<NAME>_CHECKS_ONLY=1`.
  - The time rule is in `08/SCENES.md`: recording ms = scene ms − 10.
- **Track fov is horizontal** (`src/unbound/render/fov.hpp`). At 1536x1080 the half-angles are 35° horizontal and 26.2° vertical. A blended key (`linear <ms>`) starts at its own `@` time (`camera_track.hpp`, `cameraTrackShot`: `u = (recording_ns - at_ns) / blend_ns`).
- **The arm key with an arm weapon:** in the game the arm key selects the arm slot through the client keymap (`src/unbound/input/keymap.cpp`, `arm_is_weapon`), not through the simulation (`unbound/game/arm.hpp` `armUsesThrowKey`).
  - A scene therefore selects the arm slot with `switch:5`.
  - `throw_hold` records the arm key, so the HUD's F badge lights (`render/hud.cpp`, arm row `hud_state.keys.arm`).
  - Issue 26-12-13-08: the F row's label reads dim when lit.
- **F badge rectangle:** `1324,1038,22,20` in a 1536x1080 `keys` capture (`08/SCENES.md` "F badge"). It is the same HUD set and frame size here.
- **Modes:** `ctf` and `tdm` refuse team 3 (`scene_replay: agent 2: team 3 is beyond ctf's 2 teams`, probe `learn08-weapon-1`). Factions: team 1 CORE, team 2 DEEP (`render/faction_style.hpp` `factionOfTeam`).
- **Single-shot weapons:** `disc_launcher_s`, `shuriken_launcher_s` and `grenade_launcher_s` fire once per `fire_hold`; they need `fire` taps (probe `learn08-weapon-2`).
- **Deck frame:** the team-1 bridge deck (z 99963) runs from (−122000, −113000) along u = (0.5786, 0.8156), at yaw 54.64°. Left of the deck is L = (−0.8156, 0.5786). P(s) = (−122000, −113000) + s·u (s in metres). Source: runway round 9 and `08/SCENES.md` s1c.
- **Measurements:** probes `learn08-weapon-1`, `-2` and `-3`, BASE `efa1214`. They ran the exact `scene_replay --mode ctf --viewer 0` commands below.
  - They also used a probe-only trace line `ballistic <id> <reaches> <mark>`. It is the value `crosshairOutOfReach` draws the X from (`app/ballistic_tilt.hpp`).
  - Sanity rows passed: the stand z; round 20's low shot (mark 29.5 m, touchdown 27 mm off), reproduced in all three rounds; the unchanged agents of round 3 against round 2.

## Design

### Measured results

**3a** (`learn08-weapon-3`). Fire counts and windows are in scene ms. Agent 0 holds `pistol` up to 300 and `chaingun_s` from 310.

| agent | suit | team | arm weapon | fire input | fired |
|---|---|---|---|---|---|
| 0 (ego) | light | 1 | `chaingun_s` | `fire_hold:4000@900` | 54 × `bullet_light`, 1150–4860 |
| 1 | medium | 2 | `disc_launcher_s` | `fire` taps 750..4250, step 700 | 6 × `disc` |
| 2 | heavy | 1 | `shuriken_launcher_s` | taps 900..4400 | 6 × `disc` |
| 3 | light | 2 | `impaler_s` | `fire_hold:4000@1050` | 10 × `bolt` |
| 4 | medium | 1 | `imploder_s` | `fire_hold:4000@1200` | 10 × `bolt` |
| 5 | heavy | 2 | `grenade_launcher_s` | taps 1350..4150 | 5 × `launcher_grenade` |

No damage or death event occurs.

**3b** (`learn08-weapon-2`, X at pitch 1.4). All four shots are fired from `grenade_launcher_s` in the arm.

| shot | look | fire | mark (dist) | reaches | first touchdown | burst |
|---|---|---|---|---|---|---|
| low | −125.36, −3.57 | 1700 | 29.5 m | 1 | 2130, 27 mm off the mark | 2770 at (−98239, −80091, 100003) |
| mid | −125.36, −2.14 | 3900 | 49.3 m | 1 | 4630, 15 mm off | 5240 at (−108194, −93871, 100003) |
| high | −125.36, −1.79 | 6100 | 59.1 m | 1 | 6980, 71 mm off | 7620 at (−114744, −103059, 100003) |
| X | −125.36, 1.40 | 8300 | 163.0 m | 0 | none | 10310 in the air at (−131265, −125994, 110044), 128.0 m out: 35.1 m short |

- A reaching round touches down on its mark, then skips along the deck and bursts on its 2 s fuse far beyond.
- Pitches 0.4–1.2 are also out of reach, but their marks lie within 1–12 m of where the round bursts. From 1.4 up, the mark jumps past 163 m (2.0 and 3.0 burst 35.5 and 37.4 m short).

### Scenes (`weapon.sh`)

```sh
scene08_run s3a --mode ctf --suit light --ego-team 1 \
    --weapons speed_lance,pistol,disc_launcher_s,none,none,chaingun_s --arm-item weapon --slot 1 \
    --spawn-xy -104642,-88532 --until 6000 \
    --do look:-35.36,3@0 --do throw_hold:150@300 --do switch:5@300 --do fire_hold:4000@900 \
    --agent suit=medium,team=2,x=-102328,y=-85270,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;disc_launcher_s,arm=weapon,slot=5,name=a1 \
    --do 1:look:-35.36,3@0 --do 1:fire@750 --do 1:fire@1450 --do 1:fire@2150 --do 1:fire@2850 --do 1:fire@3550 --do 1:fire@4250 \
    --agent suit=heavy,team=1,x=-100013,y=-82007,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;shuriken_launcher_s,arm=weapon,slot=5,name=a2 \
    --do 2:look:-35.36,3@0 --do 2:fire@900 --do 2:fire@1600 --do 2:fire@2300 --do 2:fire@3000 --do 2:fire@3700 --do 2:fire@4400 \
    --agent suit=light,team=2,x=-97699,y=-78745,yaw=-35.36,weapons=speed_lance\;pistol\;disc_launcher_s\;none\;none\;impaler_s,arm=weapon,slot=5,name=a3 \
    --do 3:look:-35.36,3@0 --do 3:fire_hold:4000@1050 \
    --agent suit=medium,team=1,x=-95384,y=-75482,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;imploder_s,arm=weapon,slot=5,name=a4 \
    --do 4:look:-35.36,3@0 --do 4:fire_hold:4000@1200 \
    --agent suit=heavy,team=2,x=-93070,y=-72220,yaw=-35.36,weapons=sword\;pistol\;disc_launcher_m\;none\;none\;grenade_launcher_s,arm=weapon,slot=5,name=a5 \
    --do 5:look:-35.36,3@0 --do 5:fire@1350 --do 5:fire@2050 --do 5:fire@2750 --do 5:fire@3450 --do 5:fire@4150

scene08_run s3b --mode ctf --suit medium --ego-team 2 \
    --weapons sword,pistol,disc_launcher_s,grenade_launcher_m,none,grenade_launcher_s --arm-item weapon \
    --spawn-xy -57180,-21663 --until 11000 \
    --do switch:5@0 --do throw_hold:150@0 --do laser:100@300 \
    --do look:-125.36,-3.57@500 --do fire@1700 --do look:-125.36,-2.14@2700 --do fire@3900 \
    --do look:-125.36,-1.79@4900 --do fire@6100 --do look:-125.36,1.40@7100 --do fire@8300
```

The suits stand at P(30), P(34), ..., P(50), 4 m apart along the deck. They face yaw −35.36°, which is the deck's right normal, at pitch +3°.

### Checks

Exact lines (`scene08_expect_trace`):

| scene | line |
|---|---|
| `s3a` | `agent 0 1 -104642 -88532 99963 0 0 0 500 500 1000 5 chaingun_s 3 weapon 0 0 0 0 0 0 0` |
| `s3b` | `event explosion 0 0 launcher_grenade -98239 -80091 100003` |
| `s3b` | `event explosion 0 1 launcher_grenade -108194 -93871 100003` |
| `s3b` | `event explosion 0 2 launcher_grenade -114744 -103059 100003` |
| `s3b` | `event explosion 0 3 launcher_grenade -131265 -125994 110044` |

Pattern checks in `weapon.sh` (`grep -qE` on `generated/advent/08/s3a.trace`), one per agent of 3a, for its arm weapon's projectile:
- `^event fire 0 [0-9]+ bullet_light$`
- `^event fire 1 [0-9]+ disc$`
- `^event fire 2 [0-9]+ disc$`
- `^event fire 3 [0-9]+ bolt$`
- `^event fire 4 [0-9]+ bolt$`
- `^event fire 5 [0-9]+ launcher_grenade$`

A negative check: `! grep -q '^event damage ' generated/advent/08/s3a.trace`.

Messages on failure:
- `weapon: scene s3a: no <body> fire by agent <i>`;
- `weapon: scene s3a: unexpected damage`.

Both exit with status 1.

### Tracks (`tools/capture/advent/08/`)

Each file starts with a `#` comment line in the style of `s1b_tp.track.ubd`.

- `s3a.track.ubd`:
  ```
  pose @0 eye -114847,-96005,103000 at -103826,-89111,100500 fov 70
  pose @500 linear 4000 eye -100961,-76431,103000 at -89940,-69537,100500 fov 70
  ```
  - The eye is 4 m left of the deck line (the side the suits turn their backs to) and 3 m over the deck. It moves from P(18) to P(42), 24 m in 4 s.
  - It looks 12 m ahead at a point 1 m right of the line, so the view axis is 22.6° right of the deck and pitched −10.9°.
  - The suits stand 4 m right of the eye, so one 2.5 m or more ahead lies inside the 35° half-angle. The shots leave toward the frame's right edge.
  - Look points: A(18) = P(30) + 1 m right, A(42) = P(54) + 1 m right. Eyes: E(s) = P(s) + 4 L.
- `s3b_pov.track.ubd`: `pov @0 0`, then these speed lines (recording ms; 200 % between aiming and firing, 100 % for every shot's flight):
  ```
  speed @700 200 ramp 100
  speed @1500 100 ramp 100
  speed @2300 200 ramp 100
  speed @3700 100 ramp 100
  speed @4700 200 ramp 100
  speed @5900 100 ramp 100
  speed @7100 200 ramp 100
  speed @8000 100 ramp 100
  ```

### Captures (1536x1080, config `config`)

| name | scene | track | from–to (rec ms) | HUD | expected raw |
|---|---|---|---|---|---|
| `c3a_pov` | `s3a` | `pov` | 0–2500 | `keys` | 2500 ms |
| `c3a` | `s3a` | `s3a` | 500–4500 | `no` | 4000 ms |
| `c3b_pov` | `s3b` | `s3b_pov` | 400–10400 | `keys` | 7786 ms |

`c3b_pov`'s raw length counts each 100 ms ramp at its average speed (67 ms). Its key moments in raw ms:
- low: fire 874, touchdown 1304;
- mid: fire 2358, touchdown 3088;
- high: fire 3942, touchdown 4822;
- X: the look turns up at 4942 and the X shows, fire at 5676, air burst at 7686.

`c3a_pov`: the F badge is lit over raw 290–439, `chaingun_s` is current from raw 300, and the first round leaves at raw 1140.

Measured raw lengths go into `SCENES.md`. Earlier captures ran 17–33 ms over the computed lengths, which is fine.

## Acceptance criteria

- `WEAPON_CHECKS_ONLY=1 tools/capture/advent/08/weapon.sh` exits 0: five exact lines, six fire patterns and the no-damage check hold.
- `weapon.sh` without the variable makes the three captures.
- `SCENES.md` gains "Point 3a and 3b":
  - the scenes in words;
  - the checks;
  - the captures with their measured raw lengths and `c3b_pov`'s speed spans;
  - a note that `c3a_pov`'s F badge rectangle is `1324,1038,22,20`, as measured in `c1a_pov` (re-checked on the still below);
  - the stills below with what each shows;
  - any fallback applied.
- Stills:
  - `c3a_pov` at raw 350: the F badge lit at `1324,1038,22,20`, the arm row current;
  - `c3a_pov` at raw 1800: the chaingun firing from the arm;
  - `c3a` at raw 800: at least four suits in frame, firing to the right;
  - `c3a` at raw 3200: the last two suits in frame, firing;
  - `c3b_pov` at raw 900: the laser beam on the deck, the crosshair tilted below centre;
  - `c3b_pov` at raw 1304: the grenade at the beam's end on the deck;
  - `c3b_pov` at raw 5200: the X in place of the crosshair's centre tick;
  - `c3b_pov` at raw 7686: the burst in the air short of the laser's end.
- **Framing fallbacks** (no question needed; record each one applied in `SCENES.md`):
  - `c3a` shows the near suits cut at the right edge: move both look points 2 m further right (A + 3 m right instead of 1 m).
  - `c3a`'s eye is inside a bridge railing: move both eyes to 6 m left (E(s) = P(s) + 6 L), keeping z.
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-79 (video 08 point 3a/3b footage): with a display, from the repo root, run `tools/capture/advent/08/weapon.sh`. It ends without an error line.
- Correct:
  - In `c3a_pov` the arm key's badge lights and the arm's chaingun comes up and fires.
  - In `c3a` six suits in a row on the bridge fire different small weapons from their arms over the side, as the camera moves along them.
  - In `c3b_pov` three laser-guided grenades land where the beam meets the deck, at increasing range, with the crosshair tilting lower for each. Then the view lifts, the crosshair shows an X, and the last grenade bursts in the air well short of the beam's end.
- Wrong: a grenade that reaches lands visibly off the beam's end; the X does not show on the last aim.

No existing step is superseded.

## Sequencing

1. `weapon.sh` with both runs and all checks. `WEAPON_CHECKS_ONLY=1` passes.
2. The two tracks and the captures. View the stills and apply the fallbacks if needed.
3. `SCENES.md`.

The tree is green after every step (no target).

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the script follows `throw.sh` and `flag.sh`.
- [x] Every number comes from probes `learn08-weapon-1` to `-3` (BASE `efa1214`, sanity passed) or from the runway and `08/SCENES.md`. The raw lengths and moments were recomputed from the speed keys.
- [x] The track budget uses the 35° horizontal half-angle.
- [x] Manoeuvre premises (arm selection, fire counts, reach and X, short burst) carry probe results. Camera framing rests on the deck frame, with stills and written fallbacks.
- [x] Playtest step absolute; P-REP-79 is the next free id.
- [x] Times are multiples of 10 ms; no "with tests" in coder steps.
- [x] No new dependency edge; no target.
- [x] Open questions empty.
