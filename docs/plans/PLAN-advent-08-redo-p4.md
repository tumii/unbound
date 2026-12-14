# PLAN-advent-08-redo-p4: video 08 rework, point 4, the design card's clips and the coda

Status: ready
Pair: low
Backlog source: `docs/backlog/advent-learning-improve-08.md`:
- "grapple scene: can we get a smooth look up (looks at E, looks smoothly up to the orb (until the X disappears), fire, hit, initial pull just shortly, cut to third person (that part is fine))";
- "design slide – B leg: does not need to overshoot the catch, can stop jetting after initial burn – both videos: show closeup of the initial throw, then go to the far-away cam". Developer's decision in planning: leg B ends caught on pillar B;
- "coda scene: ego shall look smoothly down, fire the grapple, then look smoothly to the horizontal (or better slightly tilted down, like looking at the landing site), should also jet at least one longer burst after it grapplegrabbed the flag, not just plummet down."

Concept sources: as for the original footage (`guidance/unbound - weapons - public summary.csv` row "grappling hook"; `guidance/unbound - gunplay.csv` row "the arm slot"). No row changes.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Rework three parts of video 08 after the developer's review: point 4's first-person shot, the design card's two tutorial clips, and the coda swoop.
- **Point 4:** the light looks at the roof's E, sweeps its view smoothly up to the orb while the aim help shows the X, and fires as the orb appears. The pull is cut short, and the third-person shot takes over.
- **Leg B:** the jump stops jetting after a shorter burn and ends caught on pillar B.
- **Design card:** both clips open on a close-up of the throw before cutting to today's far camera.
- **Coda:** the light turns its view smoothly down to the flag and back up toward the landing site, and jets a 2 s burst after the hook.

This plan is the third of five video-08 rework plans. It also adds the `scene08_sweep` helper, which the point-3 plan reuses.

## Scope

- In, all under `tools/capture/advent/08/`:
  - `scene_lib.sh`: the new function `scene08_sweep`;
  - `grapple.sh`: scene `s4` with the swept look; `s4_miss` moved to the sweep's pose 1.46° below the orb; capture `c4_pov` cut to rec 0–3000 through `pov`;
  - delete `s4_pov.track.ubd` (no longer used); `s4_tp.track.ubd` and `c4_tp` unchanged;
  - `notes.sh`: scene `sn_b` (yaw 176, a 3300 ms burn) and its checks; both captures longer;
  - `sn_b.track.ubd`, `sn_d.track.ubd`: a close-up key, then a cut to today's far follow key;
  - `coda.sh`: scene `s_coda` with the two sweeps and the jet burst, and its checks;
  - `lesson.json`: the `c4_pov` segment and the design segment;
  - `SCENES.md`: sections "Point 4 and the design note" and "Coda" rewritten to the new scenes, plus the lesson length.
- Out:
  - `throw.sh`, `flag.sh`, `weapon.sh` and their segments (other rework plans);
  - the coda card's text; `c4_tp`'s camera; `sn_d`'s scene (only its track and capture length change);
  - any C++ or `lesson.py` change.

## Current state

- `scene_lib.sh` defines `scene08_setup`, `scene08_run`, `scene08_expect_trace` and `scene08_capture` (header comment lines 3–21). The time rule is in `08/SCENES.md` "Time rule": trace tick = scene ms + 3010; recording ms = scene ms − 10.
- `look:<yaw>,<pitch>@<ms>` is a level that holds until the next `look` of the same agent; the latest `at_ms` wins (`tools/scene_viewer/scene_script.hpp`, `inputForTick`). There is no interpolated look. Video 07's `scene07_looks` (`07/scene_lib.sh`) already feeds per-tick `look` lines through `mapfile -t`, which is the pattern this plan follows.
- `grapple.sh`, `notes.sh`, `coda.sh` and the tracks are as quoted in `08/SCENES.md` "Point 4 and the design note" and "Coda".
- Track grammar (`src/unbound/shell/camera_track.hpp`): a later `follow` key with no blend is a cut; camera keys and speed keys are independent; times are multiples of 10. `pov` is `08/pov.track.ubd`.
- The aim help draws in a first-person replay follow (`docs/status/presentation.md`, "A replay or spectator following an agent in first person shows that agent's grapple aim help"): an orb when the hook would attach, otherwise a red X.
- `lesson.json`:
  - the `c4_pov` segment is `in_ms` 100, `out_ms` 4983, with an `x2` mark 2600–3600 and boxes 190–1990 and 3900–4200;
  - the design segment is `duration_ms` 4800, `hold_ms` 2200, `cn_b` and `cn_d` from `in_ms` 100.

## Design

All numbers below come from probes `redo08-p12-1` … `-4` (`probes/redo08-p12-{1,2,3,4}/`, BASEs `22b95fd`, `d555037`, `f5283e2`, see `BASE` files). They ran `scene_replay` with exactly the commands below. Sanity rows passed in rounds 2–4, reproducing today's `grapple.sh`, `notes.sh` and `coda.sh` checks.

### `scene08_sweep` (scene_lib.sh)

Header comment, added after `scene08_capture`'s:

```
# scene08_sweep Y0 P0 Y1 P1 FROM TO [PREFIX]: prints, two lines per look, --do and
#   <PREFIX>look:<yaw>,<pitch>@<t> for every t = FROM, FROM + 10, ..., TO: yaw = Y0 + (Y1 - Y0) w,
#   pitch = P0 + (P1 - P0) w, w = s^2 (3 - 2 s), s = (t - FROM) / (TO - FROM) (s = 1 when
#   FROM == TO), both printed %.2f. FROM and TO are multiples of 10 with FROM <= TO. For mapfile -t.
#   The turn eases in and out; the yaw goes from Y0 to Y1 the way the numbers run (no wrap).
```

Body (the probes ran exactly this awk):

```bash
scene08_sweep() {
    awk -v y0="$1" -v p0="$2" -v y1="$3" -v p1="$4" -v t0="$5" -v t1="$6" -v pre="${7:-}" 'BEGIN {
        for (t = t0; t <= t1; t += 10) {
            s = (t1 == t0) ? 1 : (t - t0) / (t1 - t0); w = s * s * (3 - 2 * s)
            printf "--do\n%slook:%.2f,%.2f@%d\n", pre, y0 + (y1 - y0) * w, p0 + (p1 - p0) * w, t
        } }'
}
```

Use: `mapfile -t up < <(scene08_sweep 99.15 5.5 98.28 49.46 400 1700)`, then `"${up[@]}"` among the `scene08_run` arguments.

### Point 4 (`grapple.sh`)

```sh
mapfile -t s4_up < <(scene08_sweep 99.15 5.5 98.28 49.46 400 1700)
scene08_run s4 --mode ctf --suit light --arm-item grapple --spawn-xy 158000,-70000 --until 8000 \
    --do look:99.15,5.5@0 --do throw_hold:1800@200 "${s4_up[@]}" \
    --do move:f:3000@2800 --do throw_hold:150@4900

scene08_run s4_miss --mode ctf --suit light --arm-item grapple --spawn-xy 158000,-70000 --until 3000 \
    --do look:98.31,48@0 --do throw_hold:150@200
```

- (99.15, 5.5) looks from the light's eye on pillar D at the roof's E:
  - the sign is at (148.5, −11, 42) m (`gen_tutorial.py` `signs()`: `ROOF_X[1] − LETTER_E_INSET[0]`, `−ROOF_HALF_Y + LETTER_E_INSET[1]`, `TOP_Z + LETTER_H`);
  - the light's eye is 1665 mm over its feet (probe round 1).
- The sweep ends at 1700 on today's cast pose (98.28, 49.46). The release at 2000 casts from that pose, so everything after 2000 is today's scene.
- **Measured** (rounds 1 and 2):
  - casts at pitch 0 … 48 along the sweep's line all miss; only the end pose attaches;
  - `s4` with the sweep ends on today's rest line.
- So the aim help shows the X from 200 until the view nears the orb, and the orb from at most 1700 to the release.
- `s4_miss` pins the X band: the sweep's pose at pitch 48, yaw 99.15 + (98.28 − 99.15) · 48 / 49.46 = 98.31, does not attach (round 1, `g_48`).

Checks:
- `s4`'s exact line, unchanged: `agent 0 1 147429 -5246 36000 0 0 39 496 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0`.
- `s4_miss`'s last-line check, unchanged in form and line (`agent 0 1 158000 -70000 36000 0 0 0 500 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0`).

Captures:
- `scene08_capture c4_pov s4 pov 0 3000 keys 1536x1080 config`:
  - raw ≈ 3000 ms, 1x throughout;
  - attach at raw 2510; at scene 3000 the light is 2 m along its swing (round 2: (157660, −67946, 37361));
  - delete `s4_pov.track.ubd`.
- `c4_tp`: unchanged (`s4_tp`, rec 1500–7000).

### Leg B (`notes.sh`)

```sh
scene08_run sn_b --mode ctf --suit light --arm-item grenade --grenade impact:impulse \
    --spawn-xy 158000,70000 --until 12000 \
    --do look:176,-89@0 --do throw_hold:150@0 --do jump@350 --do jet:3300@350 \
    --do thrust_z:u:3300@350 --do move:f:6000@700 --do look:176,0@700
```

- Measured (round 3, `snb_e_176_3300`; reproduced in round 4):
  - burst at 630 (125 damage);
  - apex 128.3 m at 5300;
  - B's east rim (x 50 m) crossed at 9660 at z 40.4 m, so the stopper ring catches the light;
  - landing at 9780 (161 environment damage);
  - rest on B at (42162, 67331, 36000), 3.4 m from B's centre (40000, 70000).
- Why yaw 176: at yaw 180 the light drifts 10–15 m south of B (round 3, every yaw-180 run).
- Margins: 3200 ms falls short (rest at x 55.2 m, off the pillar); 3400 lands 8.2 m from the centre, still on B (radius 10 m). The 3300 burn is the middle of a 200 ms band.
- `sn_d`: unchanged.

Checks (replace both of today's `sn_b` lines; `sn_d`'s stay):

| scene | line |
|---|---|
| `sn_b` | `event explosion 0 0 grenade 157734 70157 36070` |
| `sn_b` | `agent 0 1 42162 67331 36000 0 0 0 339 500 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0` |

Tracks (each starts with its `#` comment line, rewritten to say what the shot shows):
- `sn_b.track.ubd`:
  ```
  follow  @0 0 eye -3500,-1500,1200 at 0,1000,0 fov 70
  follow  @1000 0 eye -30000,0,20000 at 0,15000,-10000 fov 70
  speed   @1000 200 ramp 100
  ```
  The close-up sits 3.5 m on the light's left (south, the open side of A's ring, as for today's far eye), 1.5 m behind and 1.2 m up, looking at a point 1 m ahead of the feet. It shows the downward throw, the lift-off at 350 and the burst at 630, then cuts to today's far eye.
- `sn_d.track.ubd`:
  ```
  follow  @0 0 eye -1500,-3000,1800 at 0,8000,-4000 fov 70
  follow  @1000 0 eye -20000,-10000,10000 at 0,0,900 fov 70
  speed   @1000 200 ramp 100
  ```
  The close-up sits behind the light's left shoulder (north, the open side of C's ring), looking down the throw toward pad 1. The cut lands before the burst on the pad at 1650.

Captures (lengths for the longer design card, below):
- `cn_b` rec 0–10200: raw 1067 + (10200 − 1100) / 2 = 5617 ms. The landing at rec 9770 falls at raw 1067 + (9770 − 1100) / 2 = 5402.
- `cn_d` rec 0–10200: raw 5617. Rest on D from rec 10500 is outside; `sn_d`'s `--until 11000` covers the capture.

### Coda (`coda.sh`)

```sh
mapfile -t coda_down < <(scene08_sweep 125 0 138.08 -74.16 850 1150)
mapfile -t coda_up < <(scene08_sweep 138.08 -74.16 125 -15 1500 2300)
scene08_run s_coda --mode ctf --suit light --ego-team 2 --arm-item grapple \
    --spawn-xy -168375,-163277,151500 --until 7000 \
    --do look:125,0@0 --do jump@500 --do move:f:4000@500 --do jet:1500@500 \
    --do thrust_z:u:600@500 --do throw_hold:150@740 "${coda_down[@]}" "${coda_up[@]}" \
    --do jet:2000@1700 --do thrust_z:u:2000@1700 \
    --agent suit=light,team=2,x=-174488,y=-159866,z=140486,flag=1,name=thrower \
    --do 1:look:110.84,20@0 --do 1:throw_hold:150@300
```

- The down-sweep ends at 1150 on today's snap pose, so the cast at 1240 is today's. The hook on the flag is at 1410, as today (round 2: agent and flag lines at 1500 equal across variants).
- The up-sweep turns toward the landing site: yaw 125 is the heading, and pitch −15 looks about 18° below the horizon toward where it lands (61 m ahead, 20 m down at 2300).
- The 2 s burst with lift from 1700, at energy 100 of 1000 then, ends the run 5.5 m farther than a 1 s burst (round 2: `850_1000_u` vs `850_2000_u`), so the jet keeps burning past 1 s. The landing is softer: 30 damage at 4340, against 65 without the burst.
- The tow holds: the flag's last line is 36.7 m from its untowed rest (−188190, −125507).

Checks (replace today's four):

| line | meaning |
|---|---|
| `event flag thrown 1 1 2` | as today |
| `event damage 0 0 30 environment` | the softer landing |
| `agent 0 2 -216224 -88733 134818 48 4 14 470 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` | the ego at the last tick |
| `flag 0 1 dropped 0 -217965 -103967 140334` | the towed flag at the last tick |

Captures: unchanged (`c_coda_pov` and `c_coda_tp`, rec 300–5300). `s_coda_tp` is a `look_at` rig, so it follows the ego's longer flight.

### Lesson (`lesson.json`)

- `c4_pov` segment:
  - `out_ms` 3000;
  - delete `marks`;
  - keep only the first box (190–1990).
- `c4_tp` segment unchanged.
- Design segment: `duration_ms` 5500, so both clips play raw 100–5600 and leg B's landing (raw 5402) is in view. `hold_ms` 2200 unchanged.
- The lesson's length changes by (3000 − 4983) + (5500 − 4800) = −1283 ms.

### Blast radius

No Bazel target and no header. 11 files in `tools/capture/advent/08/` (1 deleted). About 40–60 coder turns.

### Derived data

The checks of `grapple.sh` (`s4_miss`'s pose), `notes.sh` (`sn_b`) and `coda.sh` change as listed. The rendered `generated/advent/final/08.mp4` is rebuilt by the orchestrator's playtest step, not by this plan.

## Acceptance criteria

- `scene_lib.sh` defines `scene08_sweep` with the header comment and body above.
- `GRAPPLE_CHECKS_ONLY=1`, `NOTES_CHECKS_ONLY=1` and `CODA_CHECKS_ONLY=1` runs of the three scripts exit 0 with the lines above.
- The full scripts write `c4_pov` (raw within 50 ms of 3000), `c4_tp`, `cn_b` and `cn_d` (each raw within 50 ms of 5617), `c_coda_pov` and `c_coda_tp`.
- `python3 tools/capture/advent/lesson.py 08 --dry-run` prints a `total_ms` exactly 1283 below the same command on this plan's base commit.
- `SCENES.md` "Point 4 and the design note" and "Coda" describe the new scenes, checks, captures, measured raw lengths and these stills (raw ms), each with what it shows and a verdict:
  - `c4_pov` 300: the aim line ending in a red X, the roof and its E ahead, the F badge lit;
  - `c4_pov` 1200: the view half way up, still the X;
  - `c4_pov` 1850: the aim line ending in the orb;
  - `c4_pov` 2900: the rope on the orb, the view starting to swing;
  - `cn_b` 300: the close-up, the light on pillar A over its throw;
  - `cn_b` 5402: the light at pillar B's ring;
  - `cn_b` 5600: the light standing on B;
  - `cn_d` 300: the close-up of the throw toward pad 1;
  - `cn_d` 2462: the light on the pad (far camera);
  - `c_coda_pov` 900: the view turning down toward the flag;
  - `c_coda_pov` 2500: the view raised toward the slope ahead, below the horizon;
  - `c_coda_tp` 1800: thruster flames while the rope pulls the flag.
- **Fallbacks** (record each applied in `SCENES.md`):
  - if `cn_b` or `cn_d` at raw 300 shows a ring wall filling the frame, change that close-up's eye to `-2500,-2500,2500`;
  - if `c4_pov` at 300 or 1200 shows no X, keep the capture and record "no aim help at <ms>" (the orchestrator opens an issue).
- No file outside `tools/capture/advent/08/` changes. `tools/run_tests.sh` and the three merge-gate scripts exit 0.

## Test contract

None: no public function and no target. The scene checks are the regression net, and the stills are the review material.

## Playtest steps

P-REP-85 (supersedes P-REP-80 and P-REP-81). Video 08 point 4, design-note and coda footage. With a display, from the repo root, run `tools/capture/advent/08/grapple.sh`, `notes.sh` and `coda.sh`. Each ends without an error line, and the clips are in `generated/advent/08/`.
- Correct:
  - In `c4_pov` the view rests on the roof's E with a red X at the end of the aim line, rises smoothly to the orb, the X turns into the orb, and the hook flies and catches. The clip ends as the swing starts.
  - `c4_tp` shows the swing, the cut rope and the landing on the roof.
  - `cn_b` opens close beside the light on pillar A as it throws under its feet and lifts off, then cuts wide; the light arcs high and drops into pillar B's ring, standing on B at the end.
  - `cn_d` opens behind the light as it throws onto the pad below, then cuts wide to the bounce and the landing on pillar D.
  - In `c_coda_pov` the view turns down onto the flying flag, the rope catches it, and the view lifts toward the slope ahead.
  - In `c_coda_tp` the light jets for about two seconds after the catch before it comes down with the flag in tow.
- Wrong:
  - a jump cut in the view's turn;
  - the orb showing before the view reaches the orb;
  - the light in `cn_b` landing beside pillar B;
  - the rope gone after the coda's landing.

## Sequencing

1. `scene_lib.sh`: `scene08_sweep`.
2. `grapple.sh`, then run `GRAPPLE_CHECKS_ONLY=1`; delete `s4_pov.track.ubd`.
3. `notes.sh` and both tracks; run `NOTES_CHECKS_ONLY=1`.
4. `coda.sh`; run `CODA_CHECKS_ONLY=1`.
5. The captures, the stills, the fallbacks.
6. `lesson.json`; the dry run; `SCENES.md`.

Each step leaves a green tree (no target). Parallelism:
- File-disjoint from `PLAN-lesson-spotlight` and `PLAN-advent-08-redo-p12` except `lesson.json` and `SCENES.md` (other sections). Land it after `-p12` so the dry-run base is unambiguous.
- `PLAN-advent-08-redo-p3` uses `scene08_sweep` and lands after this plan; `PLAN-advent-08-redo-rail` lands last.

## Out of scope / follow-ups

- `PLAN-advent-08-redo-p3` (drop `c3a_pov`, the 3b sweep) and `PLAN-advent-08-redo-rail` (scene 3c) follow. The rail plan, which lands last, replaces P-REP-82 with a step for the final video.
- A real interpolated look in `scene_script` (an optional duration on `look`) would replace `scene08_sweep` and `scene07_looks`. Not needed while the footage scripts are the only users.

## Open questions

None.

## Ready checklist (planner)

- [x] No public function; the helper's contract is written out.
- [x] Every scene number comes from probes `redo08-p12-1` … `-4`, which reproduced today's checks as sanity rows. Capture lengths were recomputed from the speed keys (100 ms ramp at 67 ms).
- [x] The sweep's X band was measured (no attach at pitch 0 … 48), not derived.
- [x] Playtest step absolute; it supersedes P-REP-80 and P-REP-81.
- [x] Shot and key times are multiples of 10.
- [x] No target; no dependency edge.
- [x] Leg B's burst line from `redo08-p12-4` (`snb_final`, whose sanity rest line reproduced round 3's).
