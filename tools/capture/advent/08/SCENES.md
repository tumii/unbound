# Video 08, point 1: throw and place (scenes 1a–1d)

`throw.sh` runs four scene_replay scenes in `ctf` on `dangerous_crossing_t1`, checks them and writes seven captures to `generated/advent/08/` (helpers in `scene_lib.sh`; `scene08_map` selects another map for later points). `THROW_CHECKS_ONLY=1 tools/capture/advent/08/throw.sh` runs the scenes and checks and stops before the captures.

## Time rule

`--do` times are scene ms. In `ctf` the trace starts after the pre-roll: its first `tick` line reads 3020000000, and trace block k (the k-th `tick` line, from 0) is the world after scene tick k, scene time 10·(k+1) ms, `tick` value (3010 + 10·(k+1)) ms. Captures (`--capture-from/to`) and track keys take recording ms = scene ms − 10. "At P" below is scene time P.

## Scenes

The Clear is a team-2 medium with sword, pistol, `disc_launcher_s` and `grenade_launcher_m`, sticky explosive grenades, slot 3 (the launcher) in hand. The map's team-1 flag stand is at (−168800, −163656), z 119486, inside the team-1 flag building, whose lower tunnel runs along the building's axis (−0.8732, 0.4873).

- **`s1a`:** the Clear stands 26 m out along −axis and 10 m to the side, aims at the −axis lower door and fires the launcher at 500, 1000, 1500 and 2000; the rounds bank off the tunnel wall and burst at 1740, 2260, 2800 and 3300. The heavy "HoF" (team 1, 10 % armour) on the stand takes 155, 155 and 141, backs out from 2400 and rests at (−174356, −159926) from 3500; the fourth burst misses it. The Clear taps the arm key at 500, during the first launcher shot; the sticky leaves at 1060 between launcher shots 1 and 2 with `grenade_launcher_m` still current and bursts at 3500 beside the −axis lower door (projectile ids: launcher rounds 0, 1, 3, 4, sticky 2).
- **`s1b`:** the Clear stands 34 m out along +axis and 9 m to the side of it (spawn (−202874, −154947), look −9.90, 2), 4 m further out and 1.5 m further right than before, and holds the arm key from 200 to 3000. The HoF (armour 4 %, 140) starts on the stand; the spammer "spam" fires 1a's salvo from 1a's Clear spot, and the HoF backs out at 2400 for 700 ms to 1a's retreat point. The sticky leaves at 3070, hits the HoF at 3750 (1 projectile damage), sticks to it and bursts at 5750 for 188 damage, killing it. At release 3000 or 3200, yaw −9.90 kills at pitches 1 to 4 and yaw −9.40 at 1 to 3; pitches 5 to 14 fly over the HoF. The HoF on the stand is hidden from the Clear's spot (static line-of-sight count 0 of 5, retreat point 5 of 5); that count missed its sanity row (it saw 1 of 5 points of the former 1b heavy that the old capture shows), so it is confirmed by the `c1b_pov` stills below.
- **`s1c`:** team 1 on the team-1 bridge, all facing along the deck (yaw 54.64, pitch −30): a light with a ground mine taps at 300, the medium "mark" with the marker at 800, the heavy "prot" with the protector at 1300. They land at 860, 1360 and 1860, each 2 m ahead of its owner on the deck; the mine arms before 4000.
- **`s1d`:** a team-2 light carrying the team-1 flag, 7 m inside the +axis upper door, taps the arm key at 300; the flag is thrown at 860 and rests on the slope at (−188190, −125507, 106810) from 4280.

## Checks

Before any capture each trace must hold these lines, exactly as in `throw.sh`; a failure prints `throw: scene <name>: expected '<line>'`.

| scene | line |
|---|---|
| `s1a` | `event damage 0 1 141 explosion` |
| `s1a` | `event explosion 0 3 launcher_grenade -168718 -163770 119526` |
| `s1a` | `event explosion 0 2 grenade -156063 -166793 120942` |
| `s1a` | `agent 0 2 -150545 -184680 117442 -7 48 -38 1500 500 2000 3 grenade_launcher_m 3 grenade 0 0 0 0 0 0 0` |
| `s1a` | `agent 1 1 -174356 -159926 119486 0 0 -32 350 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` |
| `s1b` | `event fire 0 0 grenade` |
| `s1b` | `agent 1 1 -174356 -159926 119486 0 0 -32 140 49 4000 4 mortar 5 grenade 0 0 0 0 0 0 0` (the HoF at rest at the retreat point before the burst) |
| `s1b` | `event damage 0 1 1 projectile` |
| `s1b` | `event damage 0 1 188 explosion` |
| `s1b` | `event death 0 1` |
| `s1b` | `event explosion 0 0 grenade -174758 -159444 120677` |
| `s1c` | `deployable 1 0 mine -116213 -104845 100013 1 1` |
| `s1c` | `deployable 2 1 marker -113898 -101583 100063 100 0` |
| `s1c` | `deployable 3 2 protector -111583 -98321 100463 1500 0` |
| `s1d` | `event flag thrown 0 1 2` |
| `s1d` | `flag 0 1 dropped 0 -188190 -125507 106810` |

All four scenes and sixteen checks pass (`THROW_CHECKS_ONLY=1`).

## Captures and measured raw lengths (ffprobe)

All use config dir `generated/advent/08/config` (default bindings), 1536x1080. From–to are recording ms.

| name | scene | track | from–to | HUD | raw length |
|---|---|---|---|---|---|
| `c1a_pov` | `s1a` | `pov` | 300–2400 | `keys` | 2117 ms |
| `c1a_tp` | `s1a` | `s1a_tp` | 300–2400 | `keys` | 2117 ms |
| `c1a_in` | `s1a` | `s1a_in` | 0–3800 | `no` | 3817 ms |
| `c1b_pov` | `s1b` | `s1b_pov` | 0–6400 | `keys` | 5350 ms (5334 computed) |
| `c1c` | `s1c` | `s1c` | 0–2600 | `no` | 2617 ms |
| `c1d_pov` | `s1d` | `pov` | 0–1800 | `keys` | 1817 ms |
| `c1d_tp` | `s1d` | `s1d_tp` | 0–4500 | `no` | 4517 |

## Cameras

- **`pov`:** agent 0 in first person.
- **`s1a_tp`:** follow agent 0, eye 1.2 m right, 3.5 m behind, 2.2 m up, looking 6 m ahead and 1.5 m up (the lower door).
- **`s1a_in`:** a fixed eye inside the lower tunnel, 12 m along +axis on its centre line (2.4 m inside the +axis door), 2.8 m over the floor, looking at the stand.
- **`s1b_pov`:** agent 0 in first person; 200 % speed through the sticky's fuse (recording 3300 to 5500, see the speed spans).
- **`s1c`:** a fixed eye 26 m along the deck, 4 m to its left and 3 m up, looking back at the three suits.
- **`s1d_tp`:** a fixed eye 34 m north of the flag's landing and 40 m over the ground, looking south up the slope at the upper door (the door in the upper part of the frame, the landing in the lower part).

Framing fallbacks (only when a still shows the fault):
- `c1a_tp` shows the Clear under the key caps: lower its look point's `up` from 1500 to 500.
- `c1d_tp`'s landing hidden behind the slope: eye z 155000, look point z 128000.
- `c1a_in` shows the camera outside the tunnel: eye (−177107, −158404, 122300).

Framing fallbacks applied: s1d_tp eye z 155000 and look z 128000 (door clipped at the top edge with the base geometry).

## Speed spans (`c3b_pov`, recording ms; ramps at their average speed)

| recording | speed |
|---|---|
| 1000–3200 | 100 % |
| 3200–3300 | ramp to 200 % |
| 3300–7200 | 200 % |
| 7200–7300 | ramp to 100 % |
| 7300–10800 | 100 % |

Expected raw = (3200 − 1000) + 67 + (7200 − 3300) / 2 + 67 + (10800 − 7300) = 7784.

## F badge

`c3a` has no HUD and `c3b_pov` is first person with the keys HUD; no badge rectangle is measured for point 3.

## Camera of `c3a`

`s3a.track.ubd`: a 4 s move from P(18) to P(42) along the deck, the eye 4 m left of the deck line and 3 m over the deck, looking at a point 1 m right of the line, 12 m ahead (view axis 22.6° right of the deck, pitched −10.9°). Fov 70 is horizontal (half-angles 35° and 26.2°).

Fallbacks (apply only if the still shows the fault):
- near suits cut at the right edge: both look points 2 m further right (3 m right of the line);
- the eye inside a bridge railing: both eyes 6 m left of the line (E(s) = P(s) + 6 L), z kept.

Fallbacks applied: none needed (no suit cut at the right edge at raw 800 and 3200; the camera is never inside a railing).

## Stills

Verdicts for `c3a` are from the first shoot; the `c3b_pov` stills are not taken.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c3a` | 800 | at least four suits in frame, firing to the right | holds |
| `c3a` | 3200 | the last two suits in frame, firing | holds |
| `c3b_pov` | 600 | the laser mark on the ground off the bridge, the crosshair raised above centre with its link line | not taken |
| `c3b_pov` | 2050 | the first burst at the laser's end | not taken |
| `c3b_pov` | 4900 | the crosshair higher than at 600, still with its centre tick | not taken |
| `c3b_pov` | 5000 | the X in place of the centre tick | not taken |
| `c3b_pov` | 6984 | the burst in the air short of the laser's end | not taken |

# Point 4 and the design note (ubd_tutorial)

Scenes run in ctf on `ubd_tutorial` (`grapple.sh`: `s4`, `s4_miss`; `notes.sh`: `sn_b`, `sn_d`). The time rule above holds: trace tick = scene ms + 3010, recording ms = scene ms - 10.

## Scenes

- `s4`: a light on pillar D looks at the roof's E (`look:99.15,5.5`, from its eye 1665 mm over its feet) and holds the arm key (grapple) from 200 to 2000. From 400 to 1700 `scene08_sweep` turns the view to today's cast pose (`98.28,49.46`) with an ease in and out, one `look` per 10 ms. The aim help shows the red X until the view nears the orb and the orb from at most 1700. The cast leaves at 2010 and attaches at 2520. The light walks forward from 2800, swings north and peaks at 4860; a tap at 4900 cuts the rope (idle at 4910); it lands on the East roof at 6490 and rests at (147429, -5246, 36000).
- `s4_miss`: check scene only, the cast at 200 from the sweep's pose at pitch 48 (`look:98.31,48`, 1.46 degrees below the orb): no attach, the light stays on D's centre.
- `sn_b`: a light on pillar A (yaw 176) throws an impulse grenade under its feet at 0, jumps and jets west from 350 for 3300 ms; burst at 630 (125 damage), apex 128.3 m at 5300, crosses B's east rim (x 50 m) at 9660 at z 40.4 m, so B's stopper ring catches it, lands at 9780 (161 environment damage) and rests on B at (42162, 67331, 36000), 3.4 m from B's centre. At yaw 180 the light drifts 10-15 m south of B. A 3200 ms burn falls short (rest at x 55.2 m, off the pillar); 3400 ms lands 8.2 m from B's centre, still on B (radius 10 m).
- `sn_d`: a light on C's east edge throws a rubber grenade onto pad 1 at 0; burst at 1650, bounce on the pad at 3900, peak 38.3 m at 6660, rest on pillar D from 10510.

## Checks

Exact trace lines (`scene08_expect_trace`):
- `s4`: `agent 0 1 147429 -5246 36000 0 0 39 496 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` (the rest on the roof; only when the rope was cut and the light landed);
- `sn_b`: `event explosion 0 0 grenade 157734 70157 36070` and the rest on B `agent 0 1 42162 67331 36000 0 0 0 339 500 1000 2 disc_launcher_s 3 grenade 0 0 0 0 0 0 0`;
- `sn_d`: `event explosion 0 0 grenade 81604 -69218 2220` and the rest on D (160915, -70000, 36000).

Last-line check: the last `agent 0 ` line of `s4_miss.trace` is `agent 0 1 158000 -70000 36000 0 0 0 500 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` (one shot spent, still standing on D).

`GRAPPLE_CHECKS_ONLY=1`, `NOTES_CHECKS_ONLY=1` and `CODA_CHECKS_ONLY=1` each exited 0 with all lines.

## Captures and raw lengths

Config `config`. Expected raw lengths are computed from the speed keys (each 100 ms ramp at its average speed); measured raw lengths are from the orchestrator's shoot.

| name | scene | track | rec ms | HUD | size | expected raw (computed) | measured raw | key moments (raw ms, computed) |
|---|---|---|---|---|---|---|---|---|
| `c4_pov` | `s4` | `pov` | 0-3000 | `keys` | 1536x1080 | 3000 | 3017 | F badge lit 190-1990; sweep 390-1690; cast 2000, attach 2510; ends 2 m into the swing |
| `c4_tp` | `s4` | `s4_tp` | 1500-7000 | `no` | 1536x1080 | 4534 | 4550 | cast at 500, landing 4014 |
| `cn_b` | `sn_b` | `sn_b` | 0-10200 | `no` | 1920x1080 | 5617 | 5633 | burst 620; landing 5402 |
| `cn_d` | `sn_d` | `sn_d` | 0-10200 | `no` | 1920x1080 | 5617 | 5633 | burst about 1340; bounce 2467 |

## Speed spans (recording ms, computed; ramps at their average speed)

| capture | recording | speed |
|---|---|---|
| `c4_pov` | 0-3000 | 100 % |
| `c4_tp` | 2600-2700 | ramp to 200 % |
| | 2700-4500 | 200 % (raw 2667-3567) |
| | 4500-4600 | ramp to 100 % |
| `cn_b`, `cn_d` | 1000-1100 | ramp to 200 % |
| | 1100-end | 200 % (raw from 1067) |

## F badge

`c4_pov`'s F badge rectangle is `1324,1038,22,20`, as for points 1 and 3; lit from raw 190 to 1990.

## Stills

Verdicts from the orchestrator's shoot and the art critic. The plan's fallback eye `-2500,-2500,2500` for `cn_d` was not used: its target-to-eye line is still clipped (see "Cameras"). No aim help fallback was needed for `c4_pov`.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c4_pov` | 300 | the aim line ending in a red X, the roof and its E ahead, the F badge lit | holds |
| `c4_pov` | 1200 | the view half way up, still the X | holds |
| `c4_pov` | 1850 | the aim line ending in the orb | holds (the X turns to the dot at raw about 1600-1670) |
| `c4_pov` | 2900 | the rope on the orb, the view starting to swing | holds weakly (the swing has barely begun) |
| `cn_b` | 300 | the close-up, the light on pillar A over its throw | to be retaken (the first eye cropped helmet and arm) |
| `cn_b` | 5402 | the light at pillar B's ring | holds |
| `cn_b` | 5600 | the light standing on B | holds |
| `cn_d` | 300 | the close-up of the throw toward pad 1 | to be retaken (the first eye was clipped below the deck) |
| `cn_d` | 2462 | the light on the pad (far camera) | holds |

## Cameras of `cn_b` and `cn_d`

A follow eye is (right, forward, up) in the light's view-yaw frame (yaw 176 in `sn_b`, 0 in `sn_d`), clipped against the map. Both tracks open on a close-up key and cut to the far follow key at rec 1000, with no blend.
- `sn_b.track.ubd`: close-up eye `-4500,-2000,2500` (4.5 m on the light's left, 2 m behind, 2.5 m up) at `0,500,600` (0.5 m ahead, chest height); far eye `-30000,0,20000` (30 m south of the westbound light, 20 m above its feet) at `0,15000,-10000`. A's stopper ring is closed to the north, east and west and open to the south, so both eyes stay on the open side. The first close-up (`-3500,-1500,1200` at `0,1000,0`) cropped the helmet and arm and lost the grenade through the top edge.
- `sn_d.track.ubd`: close-up eye `-1500,-3000,2500` (1.5 m behind, 3 m north, 2.5 m up) at `2000,0,500`; far eye `-20000,-10000,10000` at `0,0,900`. C's and D's rings are closed to the south; the eyes stay north of them.

Clip arithmetic for the `sn_d` close-up (the light on C's cap at x 48 m, rim x 50 m, slab z 35-36 m, feet at z 36 m; offsets are relative to the feet): the target is (50, -70, 36.5) and the eye (46.5, -67, 38.5). The target-to-eye line runs from x 50 to 46.5, so it stays inside the rim, and from z 36.5 to 38.5, so it stays above the slab's top at 36 m by at least 0.5 m. The first key's target `0,8000,-4000` sat at (56, -70, 32), 6 m past the rim and 4 m below the deck, so its line crossed x 50 at z about 35.2 inside the slab and pulled the eye outside the rim below deck level until the jump lifted the anchor. The plan's fallback eye `-2500,-2500,2500` with that target crosses at z about 35.7, still inside the slab. For `sn_b` the same reasoning: target (157.5, 70, 36.6), eye 4.5 m south and 2 m behind at z 38.5, so the line stays above the deck, on the open south side.

The close-up eyes were checked by the arithmetic above, not against the map's boxes; the retaken stills decide.

# Coda: the grapple tows the thrown flag

`coda.sh` runs one scene in `ctf` on `dangerous_crossing_t1`, checks it and writes two captures to `generated/advent/08/`. `CODA_CHECKS_ONLY=1 tools/capture/advent/08/coda.sh` stops after the checks. The time rule of point 1 holds: trace tick = scene ms + 3010, recording ms = scene ms - 10, raw = scene - 310.

## Scene

- `s_coda`: a team-2 light (ego, grapple on the arm) stands on top of the team-1 flag building at (-168375, -163277, 151500), facing yaw 125. Agent 1, a team-2 light named `thrower` carrying the team-1 flag in the +axis upper door, taps the arm key at 300 and throws the flag at 860 (it would rest at (-188190, -125507, 106810)). The ego jumps at 500 with forward, jet and lift, presses the arm key at 740, turns its view down at the flag with `scene08_sweep` from 850 to 1150 (to `138.08,-74.16`, eased), casts at 1240 and hooks the flag in the air at 1410, 14.3 m away. From 1500 to 2300 a second sweep turns the view up to `125,-15`, about 18 degrees below the horizon toward the landing site. A 2 s jet with lift burns from 1700. The rope tows the flag; the ego lands on the slope at 4340 (30 environment damage, 65 without the burst). At the last tick the flag is 36.7 m from its untowed rest.

## Checks

Exact trace lines (`scene08_expect_trace`, otherwise `coda: scene s_coda: expected '<line>'`):

| line | meaning |
|---|---|
| `event flag thrown 1 1 2` | agent 1 (team 2) throws the team-1 flag |
| `event damage 0 0 30 environment` | the ego's softer landing on the slope |
| `agent 0 2 -216224 -88733 134818 48 4 14 470 500 1000 2 disc_launcher_s 2 grapple 0 0 0 0 0 0 0` | the ego at the last tick |
| `flag 0 1 dropped 0 -217965 -103967 140334` | the towed flag at the last tick |

The last two lines occur once, at the final tick. `CODA_CHECKS_ONLY=1 coda.sh` exited 0 with all four lines.

## Captures and raw lengths

Config `config`, HUD `no`, 1920x1080, recording 300-5300.

| name | scene | track | expected raw | measured raw |
|---|---|---|---|---|
| `c_coda_pov` | `s_coda` | `pov` | 5000 | 5017 |
| `c_coda_tp` | `s_coda` | `s_coda_tp` | 5000 | 5017 |

Key moments (raw ms, computed from the scene ms): 190 the jump; 550 the flag leaves the door; 540-840 the down-sweep; 930 the cast; 1100 the hook on the flag; 1190-1990 the up-sweep; 1390-3390 the jet burst; 4030 the ego hits the slope.

The `s_coda_tp` rig follows the ego's longer flight; its distances above were measured on the earlier flight and are not re-checked.

`s_coda_tp.track.ubd`: `look_at @0 0 eye -148600,-111000,150000 fov 70`, a fixed eye 45-55 m right of the flight line and about 46 m over the ground below it, aimed at the ego's centre; the ego stays 48.4-64.4 m from the eye and the flag within 17 degrees of the view axis.

## Stills

Verdicts from the orchestrator's shoot.

| capture | raw ms | should show | verdict |
|---|---|---|---|
| `c_coda_pov` | 900 | the view turning down toward the flag | holds |
| `c_coda_pov` | 2500 | the view raised toward the slope ahead, below the horizon | holds; the first-person grapple launcher (ISSUE 26-09-28-03 (a)) fills the top-right quarter from raw 1400 to the end, accepted for this video |
| `c_coda_tp` | 1800 | thruster flames while the rope pulls the flag | not readable: faint pale streaks, the ego about 25 px; accepted |

Fallback for `c_coda_tp`, not applied: raise the eye to z 165000 if terrain or the building hides the ego.

## Lesson

`lesson.json` holds the title card, 18 segments (the splits and the design card), the summary and a one-entry coda; no outro.

- Expected length: 85798 ms (88797 before point 3: `c3a_pov` dropped, −2399; `c3b_pov` out_ms 8300 to 7700 with its in 100 kept, −600; 90080 after points 1 and 2 - 1283: `c4_pov` out_ms 4983 to 3000, design card 4800 to 5500). Computed from the segment spans; `lesson.py 08 --dry-run` prints no `total_ms`, so the render measures it.
- Render, from the main checkout after the six 08 scripts have run:

```sh
python3 tools/capture/advent/lesson.py 08
```

- The last full render, before the point 4, design-card and coda rework (90080 ms after points 1 and 2), used the real captures; the 94146 ms render before them: `lesson: wrote generated/advent/final/08.mp4 (94146 ms)`; ffprobe reports 94.150 s. The final ffmpeg run peaked at about 3.2 GB resident (sampled every 5 s).

Stills extracted with `ffmpeg -ss` from the render:

| still | render ms | what it showed |
|---|---|---|
| `render_title.png` | 2500 | the title card: "today we learn about / the arm slot / in unbound" in green |
| `render_seg1.png` | 5100 | segment 1: green outline around the lit F badge, "1 / 4", "throw & place", the three body lines and "minimum windup on tap" |
| `render_seg5.png` | 17600 | segment 5 during its mark: `x2` at the top right, "1 / 4", the note "can be held indefinitely" |
| `render_seg10.png` | 31600 | segment 10: the `x0.5` mark, and the arrow at the weapons element's bottom row with "flag replaces equipped" |
| `render_seg15.png` | 48664 | segment 15 during a mark: `x2`, "3 / 4", "weapon arm", the note "with ballistic guidance" |
| `render_seg16.png` | 56164 | segment 16: the arrow at the arm row with "slugs refill like grenades" |
| `render_seg18a.png` | 61730 | segment 18 at raw 600: the aim line ends beside the orb with a red X; the green box around the F badge |
| `render_seg18b.png` | 62630 | segment 18 at raw 1500: the aim line ends in the orb in a magenta dot |
| `render_design.png` | 72246 | the design card: heading and three lines on top, `cn_b` left and `cn_d` right |
| `render_summary.png` | 81000 | the summary: "the arm slot in Unbound", four rows inside the margins |
| `render_coda.png` | 88000 | the coda card: "no grapple cap" with the green "... except shenanigans", `c_coda_pov` left and `c_coda_tp` right |

Stills and verdicts of that render (not repeated for the reworked clips): all shown as intended. The rail still (segment 16) shows the arm row dim, as issue 26-12-13-08 records.
