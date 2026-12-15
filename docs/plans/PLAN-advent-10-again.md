# PLAN-advent-10-again: video 10, one camera per category, a frag the view follows, the disc main line in the open

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-learning-improve-10-again.md (quoted per item under Design)
Concept sources: as `docs/plans/PLAN-RUNWAY-advent.md` "Video 10" (weapons public summary and loadout CSV rows). No weapon, suit or sim number changes; no deviation file touches the scenes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Video 10's first point currently shows every category twice. After this plan, each category uses the one camera that reads best:
- large keeps both shots;
- medium and small play in first person only;
- side arm plays in third person only.

The medium scene is restaged as the developer asked. The heavy stays at its spot and turns from the gangway. It knocks a CORE medium off the top of the switchback with one disc.

The small scene keeps the first-person view on the frag, following the pieces as they fall.

The disc main line uses the same open set-up as the other main lines. The first disc throws the light off the bastion, and the second kills it in mid-air.

## Scope

- In:
  1. `s1b` restaged: the heavy keeps its spot, turns, fires one disc, and the medium is thrown off the switchback's top. First person only (`c1b_fp`); `c1b` is removed.
  2. `s1c`: after the kill, the first-person view follows the falling pieces for 1.5 s (new helper `scene10_frag_looks`, two-pass run). First person only (`c1c_fp`, longer window); `c1c` is removed.
  3. `s1d`: third person only (`c1d`); `c1d_fp` is removed.
  4. `s1a`: unchanged (`c1a_fp` and `c1a`).
  5. `s2_disc_launcher_m` moves to the shared main-line set-up. Its checks and span are re-pinned.
  6. `lesson.json` point 1 and point 2 segment 1, `SCENES.md`, track files.
- Out:
  - Points 3–6 and the summary.
  - Issue 26-12-15-10 (the first-person mortar targets are tiny) stays open: the developer kept `c1a_fp` and `c1a` as they are.
  - Issue 26-12-14-16 (the breakup starts about 5 frames after a direct kill) is not fixed here.
  - Any sim, renderer or `lesson.py` change.

## Current state

- `tools/capture/advent/10/cats.sh`:
  - runs `s1a`–`s1d` with the heavy "Bastion" (`heavy=(--suit heavy --name Bastion --ego-team 2 --weapons buckler,shotgun,impaler_s,disc_launcher_m,mortar)`);
  - has 19 trace checks;
  - makes eight captures (`c1a_fp`, `c1a`, `c1b_fp` 1500–4400, `c1b` 2000–4400, `c1c_fp` 3500–6050, `c1c`, `c1d_fp` via `s1d_pov`, `c1d`).
  - `s1b` today is a gangway climber at (70000, 284500) that the disc shoves along the gangway.
- `scene_lib.sh`: `scene10_setup`, `scene10_run`, `scene10_expect_trace`, `scene10_no_fire_after`, `scene10_capture`, `scene10_sweep` (smoothstep look sweep, `%.2f`, every 10 ms, yaw runs the way the numbers run).
- `lines.sh`: `s2_disc_launcher_m` stands the Keeper at (−60000, 280500) and the light at (−60000, 288500) against the back wall. The other three main lines use Keeper (−32000, 258500) and light (−32000, 250500). The disc checks are `37 projectile`, `36 projectile`, `1 1 223 environment`, death, 2 hits, and `scene10_no_fire_after ... 1260`.
- `lesson.json`: 23 segments. Point 1 is segments 1–8 (fp/tp pairs); `c2_disc_launcher_m` is 300–1550.
- Tracks: `pov` (`pov @0 0`), `s1a`, `s1b`, `s1c`, `s1d`, `s1d_pov`, `s2`, `s4*`, `s5_*`.
- Scene rules relied on (`tools/scene_viewer/scene_script.hpp`, `scene_runner.hpp` `sceneInputsForTick`):
  - Among a suit's `aim_at`, `aim_lead` and `aim_point` actions, the greatest `at_ms` wins.
  - When the winning `aim_lead`/`aim_at` names a dead (pruned) agent, the view is held, and a later `look` does not override it.
  - A winning `aim_point` leaves the view to `look`.
  - So a post-kill `aim_point` releases the hold and lets `look` keys steer the view.
- Debris (`src/unbound/render/debris.hpp` `spawnDebris`/`stepDebris`):
  - Pieces keep the body's velocity plus a 1.5 m/s scatter outward from the body's middle and fall under `k_gravity` = 9810 mm/s² (`unbound/kinematics/tuning.hpp`).
  - No blast term applies to the impaler (no explosion).
  - So the pieces' centre follows the body centre's ballistic path. The light is 1800 mm tall (`unbound/common/suit/suits.hpp`), so its middle is feet + 900 mm.
- Trace agent line: `agent <id> <team> <x> <y> <z> <vx> <vy> <vz> ...`. A dead agent's lines stop (`scene_runner.hpp` `appendTrace`).
- Playtest step P-REP-98 describes today's video.

## Design

### Probe results this plan rests on

All world mm, scene ms. Sanity passed in each run: today's `s1b` explosion `48451 284114 184403` and `623 explosion`, today's `s1c` `211 projectile` and death, and today's wall disc `1 1 223 environment` and `36 projectile`. The runs used a probe-only trace line with the view and eye; the simulation is unchanged.

- `probes/learn10-again-2/` (BASE `bfaad82bc`):
  - **Disc main line in the open** (Keeper (−32000, 258500), light (−32000, 250500), `aim_lead:1@0`):
    - discs fired at 510 and 1210 hit at 560 (37 projectile + 624 explosion) and 1380 (31 + 308);
    - the light dies at 1380 in mid-air, 25.1 m from the Keeper. On its last line (1370) it is at (−31760, 233490, 185231), vz −5240, 12.5 m south of the edge, falling;
    - no self-damage. A second disc at 1250 also kills (at 1440); from 1300 on the second disc misses;
    - taps every 100 ms from 500 to 1300 fire exactly at 510 and 1210 (the next would be 1910, after the death).
    - One disc alone throws the light off; it falls to z 123 m by 4500.
  - **Frag tracking in `s1c`:**
    - The light dies at K = 6070. Its last line (6060) is at (41311, 229619, 192992) with v (−33592, 16119, −13214).
    - The Bastion's held view at K is yaw 296.51 (= −63.49), pitch 7.339; its eye is at (25034, 251932, 188695).
    - With an `aim_point` at K+10 and `look` keys along the body centre's ballistic path, blended in from the held view over 200 ms, the trace up to K is identical to the run without them.
    - The largest per-tick view step over [K−100, K+2000] is 1.64° (yaw) and 0.84° (pitch); there is no snap.
    - The view runs one tick behind its look key (the residual peaked at 1.6° at the fastest turn), so the helper below aims each key at the target 10 ms ahead.
    - At K+1500 the centre is at z 162.8 m, 43 m from the eye, pitch about −37°.
- `probes/learn10-again-3/` (BASE `9544fcf09`), **medium knock-off**:
  - The heavy is at (30000, 270000), first looking yaw 3.75, pitch 0.
  - The climber is a medium at (−60000, 245000) walking east (yaw 0) up strip 0 of the serpentine; it reaches the terrace top at x −37 m at 3000.
  - A `scene10_sweep`-equivalent turn from (3.75, 0) to (−158.98, 0.65) over 2500–3300, then `aim_lead:1:60@3310`, then `fire@3500`:
    - the disc fires at 3510 and hits at 3960 (34 projectile + 623 explosion) at (−29625, 245000, 186670), 64.7 m out;
    - at 4460 the climber is at (−30025, 239391, 190645), thrown past the front edge (the floor at y 241 falls to 152 m there) and up;
    - it lands far below (z 67.9 m by 9000 ms) and survives; no self-damage.
  - Neighbours (turn start ±500 ms, fire 1000 ms after it): 3000 throws it off (falling at 4940); 2000 hits but leaves it on the floor.
  - Unshot, the climber walks off the front by itself at x ≈ −21.5 m from about 5000, so the hit at 3960 comes 1 s before that.
  - Two discs and the spots nearer the flag do not throw it off (probe 2 and 3, terrace-walking mediums).

### Point 1, categories

Backlog: "medium is only first person, climber comes up the switchback, is shot once (shot down)"; "small is also only first person, make sure to show the successful frag (parts flying, view shall track it)"; "sidearm: only show third person". Developer: the heavy does not move, it turns around; the medium is already on the bastion; large stays as it is.

**`s1b`** (replaces today's call in `cats.sh`):
```sh
mapfile -t turn < <(scene10_sweep 3.75 0 -158.98 0.65 2500 3300)
scene10_run s1b --mode ctf "${heavy[@]}" --slot 3 --spawn-xy 30000,270000 --until 6500 \
    --do look:3.75,0@0 "${turn[@]}" --do aim_lead:1:60@3310 --do fire@3500 \
    --agent suit=medium,team=1,x=-60000,y=245000,yaw=0,name=Climber \
    --do 1:look:0,0@0 --do 1:move:f:20000@0
```

**`s1c`, two passes:**
- Pass 1 is today's call with `--until 8000`.
- Then:
  ```sh
  mapfile -t frag < <(scene10_frag_looks s1c 1 900 -63.49 7.339 25034 251932 188695 1500 200)
  ```
- Pass 2 repeats the `s1c` call with `"${frag[@]}"` appended. Pass 2's trace is the one that is checked and captured.
- The six numbers after `900` are the Bastion's held view and eye at the kill (probe `learn10-again-2`).
- The checks pin the light's last line before the kill, so a moved scene stops the script before the looks can drift.

**Captures** (1536x1080, config `config`, HUD `keys`):

| name | scene | track | from–to (rec ms) |
|---|---|---|---|
| `c1a_fp` | s1a | pov | 0–4400 (unchanged) |
| `c1a` | s1a | s1a | 0–4400 (unchanged) |
| `c1b_fp` | s1b | pov | 2000–6000 |
| `c1c_fp` | s1c | pov | 3500–7560 |
| `c1d` | s1d | s1d | 0–2400 (unchanged) |

Removed: the `c1b`, `c1c` and `c1d_fp` captures and the tracks `s1b.track.ubd`, `s1c.track.ubd` and `s1d_pov.track.ubd`. The comment in `pov.track.ubd` becomes "every first-person capture of video 10 uses it".

**Segments of point 1** (5; bodies grow by one category per category):

| capture | in_ms | out_ms | body | why |
|---|---|---|---|---|
| `c1a_fp` | 100 | 4400 | large | unchanged |
| `c1a` | 1300 | 4400 | large | unchanged |
| `c1b_fp` | 400 | 4000 | + medium | rec 2400–6000: the heavy looking east, the turn (2490–3290), the shot (3500), the hit (3950), and the climber thrown off and falling |
| `c1c_fp` | 100 | 4050 | + small | rec 3600–7550: the light's flight, the kill (rec 6060) and 1.5 s of falling pieces |
| `c1d` | 100 | 3183 | + side arm | unchanged, with the `x0.1` slow mark 1350–2200 |

### `scene10_frag_looks` (new, in `scene_lib.sh`)

See the API sketch. The rule is the probe's, with one change: each key aims 10 ms ahead (`u` uses `t + 10`).

### Point 2, the disc main line

Backlog: "disc shall have same setup as others, not against the wall. if target is shot off, so it is, if we can midair it, even better (doesn't matter if it is far away)".

- `lines.sh`:
  - drop the disc's own spot: every `s2_<w>` uses `--spawn-xy -32000,258500 --agent suit=light,team=1,x=-32000,y=250500,yaw=90,name=Runner`;
  - the disc's fire stays as taps every 100 ms from 500 to 1300.
- Its checks become:
  - `event damage 0 1 37 projectile`;
  - `event damage 0 1 31 projectile`;
  - `event damage 0 1 308 explosion`;
  - `event death 0 1`;
  - `hits_count ... 2`;
  - `scene10_no_fire_after s2_disc_launcher_m 1380`;
  - the Runner's agent line at scene 1370 (expected to begin `agent 1 1 -31760 233490 185231`, vz −5240; the coder copies the whole line from the trace).
- The wall check `event damage 1 1 223 environment` and the old `36 projectile` line are removed.
- Segment `c2_disc_launcher_m`: `in_ms` 300, `out_ms` 2300. The kill is at rec 1370, so the segment shows about 0.9 s of the pieces falling. The capture window (0–2900) is unchanged.
- The header comments of `lines.sh` and `SCENES.md` drop the wall wording.

### Checks (cats.sh)

Before any capture:
- **`s1a`:** unchanged.
- **`s1b`:**
  - `event fire 0 0 disc`;
  - `event damage 0 1 34 projectile`;
  - `event damage 0 1 623 explosion`;
  - the Climber's agent line at scene 4460 (expected to begin `agent 1 1 -30025 239391 190645`; copied whole from the trace);
  - no `event death 0 1` (the message stays "unexpected 'event death 0 1'");
  - `scene10_no_fire_after s1b 3510`.
  - The old `48451 284114 184403` explosion, `40 projectile` and agent lines go.
- **`s1c`:**
  - today's five lines;
  - the light's last agent line before the kill (scene 6060, expected to begin `agent 1 1 41311 229619 192992 -33592 16119 -13214`; copied whole), checked on pass 2's trace.
- **`s1d`:** unchanged.

The count in the "all N checks pass" line is updated to the new total.

## Public API sketch

No C++ or Python API. The shell contract (comment block in `scene_lib.sh`, like the others):

```sh
# scene10_frag_looks NAME VICTIM HALF_MM YAW0 PITCH0 EYE_X EYE_Y EYE_Z DUR_MS BLEND_MS: prints, two
#   lines per action for mapfile -t, the actions that make the viewer's first-person view follow
#   VICTIM's falling pieces after its death in $scene10_out/NAME.trace.
#   K = the scene ms (tick ns / 1e6 - 3010) of the first tick holding "event death <any> VICTIM";
#   the last "agent VICTIM" line at or before K gives tl (its tick's scene ms), x y z (fields 4-6)
#   and vx vy vz (fields 7-9, mm/s). Without such a death or line it prints
#   "SCRIPT: scene NAME: no death of VICTIM" to stderr and exits 1.
#   c(t) = (x + vx u, y + vy u, z + HALF_MM + vz u - 4905 u^2), u = (t + 10 - tl) / 1000 (one tick
#   ahead: a look key shows one tick later; 4905 = k_gravity / 2 in mm/s^2).
#   First "--do" "aim_point:<cx>,<cy>,<cz>@<K+10>" with c(K + 10) truncated to integer mm (it
#   releases the post-kill aim hold); then for t = K+10, K+20, ..., K+DUR_MS: "--do"
#   "look:<yaw>,<pitch>@<t>" with yc, pc the yaw and pitch in degrees from (EYE_X, EYE_Y, EYE_Z) to
#   c(t) (yaw atan2(dy, dx), pitch atan2(dz, hypot(dx, dy))), s = min(1, (t - K) / BLEND_MS),
#   w = s^2 (3 - 2 s), yaw = YAW0 + w * d with d = yc - YAW0 wrapped to (-180, 180], the result
#   wrapped to (-180, 180]; pitch = PITCH0 + w (pc - PITCH0); both printed %.2f.
#   YAW0/PITCH0 are the viewer's held view at K and EYE_* its eye point (measured for the scene).
```

### Blast radius

- No Bazel target reads these files.
- Changed: `cats.sh`, `lines.sh`, `scene_lib.sh`, `lesson.json`, `SCENES.md`, `pov.track.ubd`.
- Deleted: `s1b.track.ubd`, `s1c.track.ubd`, `s1d_pov.track.ubd`.
- That is 9 files in `tools/capture/advent/10/`, about 60–90 coder turns (mostly captures and checking stills).

### Derived data

- Everything under `generated/advent/10/` is regenerated by `cats.sh` and `lines.sh` (`orbits.sh` does not need a re-run).
- `generated/advent/final/10.mp4` is rendered after merge.
- `docs/status/presentation.md`'s video-10 sentence (fp/tp pairs, "the disc's light backed against a wall", 68.9 s, 23 segments) is rewritten by the orchestrator from `SCENES.md`.
- No kernel hash, snapshot or map change.

## Acceptance criteria

- `CATS_CHECKS_ONLY=1 tools/capture/advent/10/cats.sh` and `LINES_CHECKS_ONLY=1 tools/capture/advent/10/lines.sh` pass and print their "all N checks pass" lines with the new counts.
- `s1b`:
  - the heavy spawns at (30000, 270000), today's `s1b` spot;
  - one disc is fired, at 3510;
  - the climber is hit by a direct disc (`34 projectile`, `623 explosion`) and is past the front edge (y < 241000) at 4460;
  - no `event death 0 1`.
- `s1c`:
  - pass 2's trace holds today's five checks and the pinned last line;
  - `scene10_frag_looks s1c 1 900 ...` prints exactly 150 look actions after its single `aim_point` (t = 6080 … 7570).
- `s2_disc_launcher_m`:
  - the Keeper and Runner stand where the other three main lines' do;
  - two direct hits;
  - the light dies at 1380 in mid-air (pinned line with non-zero vz);
  - no fire after 1380.
- `lesson.json`:
  - 20 segments;
  - point 1 is exactly the five rows of the table above (captures, spans, bodies, the `c1d` mark);
  - `c2_disc_launcher_m` is 300–2300;
  - nothing else changes.
- `python3 tools/capture/advent/lesson.py 10 --dry-run` passes; `SCENES.md` records its reported length, equal to `lesson.expected_length_ms`.
- `SCENES.md`:
  - describes the new `s1b`, the `s1c` two-pass run, the captures table and spans;
  - lists three stills, each confirmed on the capture: `c1b_fp` at the hit (raw 1950, the burst at the climber), `c1c_fp` at raw 2900 (pieces in the frame's middle third, falling below the terrace edge), and `c2_disc_launcher_m` at raw 1370 (the second disc's burst at the airborne light).
  - If a still fails (e.g. the pieces leave the middle third), the coder says so in `SCENES.md` and the commit message rather than retuning.
- `tools/capture/advent/10/` no longer contains `s1b.track.ubd`, `s1c.track.ubd` or `s1d_pov.track.ubd`, and no script names them.

## Test contract

No unit tests. The scripts' trace checks (run before any capture) and `lesson.py`'s load checks are the contract. The tester has nothing to add.

## Playtest steps

- P-REP-99 Advent video 10, "weapons". From the main checkout, with a display:
  - run `tools/capture/advent/10/cats.sh`, `lines.sh` and `orbits.sh`, then `python3 tools/capture/advent/lesson.py 10`;
  - watch `generated/advent/final/10.mp4` at 1080p.
  - Correct:
    - point 1 plays five shots: the mortar in first person, then its telephoto repeat; the medium in first person only; the small in first person only; the side arm in third person only.
    - In the medium shot the heavy looks along the gangway, turns smoothly about 160° to the right toward the flag side, and fires one disc. The CORE medium at the top of the switchback is thrown off the edge and the view follows it down.
    - In the small shot the light breaks apart in mid-air and the view follows its pieces down the cliff for about 1.5 s, the pieces staying near the middle of the frame.
    - Point 2's disc shot: the first disc throws the light off the bastion, the second hits it in the air and it breaks apart, and no third disc follows.
    - The list on the right reads "large", "medium", "small", "side arm".
  - Wrong:
    - the view jumping at the kill or at the start of the turn;
    - the pieces leaving the frame while the view tracks;
    - the medium falling off before the disc hits it;
    - a disc fired after either kill.
- Supersedes P-REP-98.

## Sequencing

1. `scene_lib.sh`: `scene10_frag_looks` with its comment block.
2. `cats.sh`:
   - new `s1b`;
   - `s1c` two-pass;
   - the checks;
   - the five captures.
   - Delete the three tracks; edit the `pov.track.ubd` comment; update the header comment.
3. `lines.sh`: disc set-up and checks, header comment.
4. Run both scripts with `*_CHECKS_ONLY=1`, pin the full agent lines, then run them fully and take the stills.
5. `lesson.json` (point 1, the `c2_disc_launcher_m` span), `--dry-run`, then `SCENES.md`.

Each step leaves the tree green (no Bazel target reads these files). Cannot run in parallel with another video-10 plan.

## Open questions

None.

## Ready checklist (planner)

- [x] The only API is the shell helper; its contract is written out.
- [x] Every number is from probes `learn10-again-2` (BASE `bfaad82bc`) and `learn10-again-3` (BASE `9544fcf09`), all sanity lines passed. Look count recomputed: t from K+10 = 6080 to K+1500 = 7570 in 10 ms steps is (7570 − 6080) / 10 + 1 = 150 keys; `c1c_fp` rec 3500–7560 covers scene 7570; `c1b_fp` rec 2000–6000 lies inside `--until 6500`.
- [x] Current state read from `cats.sh`, `lines.sh`, `scene_lib.sh`, `lesson.json`, `SCENES.md`, `scene_script.hpp`, `scene_runner.hpp`, `debris.hpp`, `tuning.hpp`, `suits.hpp`.
- [x] Playtest absolute; supersedes P-REP-98; P-REP-99 is free.
- [x] No "with tests" in coder steps; no dependency edge; no sim change.
- [x] Every draft line covered: medium, small, side arm, disc main line.
