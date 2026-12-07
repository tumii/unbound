# Advent 05 gameplay: protect a friend

Two candidate renders for the middle section of video 5, both built by `gameplay.sh`: a scripted scene in which a protector turret shoots down three discs aimed at a team-mate who then kills the shooter, and the only protector scene of the 12-02 playtest.
Both draw the `killfeed` HUD set (the event log with the kill feed only).

| Render | Source | Capture | Raw | `out_ms` | Clip |
|---|---|---|---|---|---|
| `gameplay_scripted.mp4` | scene `gameplay_scene.ubreplay` | 1100 to 6600 | 6450 ms | 6450 | 6350 ms |
| `gameplay_real.mp4`, shot 1 | `20261202-212413-ubd_drop-client-low.ubreplay` | 630200 to 632300 | 3500 ms | 3500 | 3400 ms |
| `gameplay_real.mp4`, shot 2 | same | 641360 to 643960 | 2983 ms | 2980 | 2880 ms |

`gameplay_real.mp4` is the two shots with a hard cut, 6283 ms.
Raw lengths are measured with ffprobe on the muxed `*_raw.mp4`; every edit list keeps from `in_ms` 100 (the first capture frame misses the match strip) to the raw length floored to 10 ms.
The raw captures run 80 ms (scripted), 80 ms (shot 1) and 17 ms (shot 2) longer than the speed rule gives (6370, 3420, 2966 ms).

## Scripted scene

`scene_replay` on `ubd_drop`, mode tdm, 12000 ms; team 1 is drawn CORE, team 2 DEEP:
- agent 0, "deep light" (team 2, viewer): light suit, sword, pistol and disc launcher S, armour 20, spawned at (78494, 78781), 40 m north of the turret. It aims at the medium and fires discs at 1500, 2400 and 3300.
- agent 1, "core heavy" (team 1): at (78494, 36781), places the protector at 500; it lands at (78494, 38781, 2753).
- agent 2, "core medium" (team 1): at (81494, 30781), 8 m behind the turret and 3 m east; aims at the light and holds chaingun S fire for 5000 ms from 4500.

The turret shoots each disc down about 8.5 m north of itself (1720, 2620, 3520); the light dies at 6050.
`gameplay.sh` stops before any capture unless the digest has the kill at 6050 by "core medium" with chaingun_s and the final armour lines (light 0, heavy 3500, medium 1500), has no `hits source="deep light"` line, and the trace has `deployable 1 1 protector 78494 38781 2753 1500 0`.

`gameplay_scripted.track`: a fixed eye at (70512, 29317, 8023) looking at the first burst (80460, 46700, 5170), fov 65, from 1100; quarter speed from 1500 (ramp 100) to 1850 (ramp 100 back to full); the medium's first person from 4400.

## Real scene

Replay `20261202-212413-ubd_drop-client-low.ubreplay` from `replays/` of the main checkout; roster imot = 0, tumi = 1, hendrik = 2.
Tumi fires imploder M rounds at 631010, 631160, 631310 and 631460 toward imot past hendrik's turret at (78494, 38781, 2797); the second round bursts on the turret at 631600.
Imot kills tumi with the chaingun M at 642960.
Playback back-fills the late turret rounds when the replay is opened (917 rounds in this file).

- `gameplay_real_1.track`: a fixed eye at (60494, 30781, 10297) looking at (79800, 33000, 3500), fov 70, from 630200; quarter speed from 631300 (ramp 100) to 631800 (ramp 100 back to full).
- `gameplay_real_2.track`: `look_at` imot from an eye at (203768, 76856, 10169), fov 60, from 641360; half speed from 642760 (ramp 100) to 643160 (ramp 100 back to full). The eye is 25 m to imot's right of the imot-to-tumi line at 642900 and 4 m above imot. This file is tumi's recording, so imot's view moves in 20 Hz steps; `look_at` follows his body, so the steps do not show.

## Eye fallbacks applied

Ground under the eyes is not measured; each fallback was taken from a still of a render:
- `gameplay_scripted.track`: the eye at (72494, 32781, 6253) cut the turret at the bottom right edge at the first burst (clip frame 56), so it moved 4 m further from its target along the eye-to-target line, to (70512, 29317, 6523). That eye sat inside the terrain (frames 50 to 95 showed only the ground's underside), so it was raised 1500 mm to (70512, 29317, 8023).
- `gameplay_real_1.track`: the eye at (60494, 30781, 8797) sat behind a terrain rise that hid turret and burst at the turret burst (clip frame 118), so it was raised 1500 mm to (60494, 30781, 10297).

ISSUE 26-12-06-05 (slowed capture draws discs at whole ticks) did not show: the first disc and its blast are drawn throughout the quarter-speed stretch of the scripted render, so both quarter-speed keys stay at 25.

## Stills

Frame = round(t × 60) of the clip time t, with t from the speed rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms), minus the 100 ms `in_ms`:

| Still | Recording ms | Clip time | Frame |
|---|---|---|---|
| scripted, first burst | 1720 | 940 ms | 56 |
| scripted, second burst | 2620 | 2290 ms | 137 |
| scripted, kill | 6050 | 5720 ms | 343 |
| real, turret burst | 631600 | 1960 ms | 118 |
| real, kill | 642960 | 3400 + 1633 = 5033 ms | 302 |

The scripted raw runs 80 ms longer than the rule, so its first burst shows from about frame 60 and the kill feed from about frame 350.

```sh
still() { O=generated/advent/05; mkdir -p "$O/stills"; ffmpeg -v error -y -i "$O/gameplay_$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$O/stills/gameplay_$1_$3.png"; }
still scripted 56 burst1
still scripted 137 burst2
still scripted 343 kill
still real 118 turret
still real 302 kill
```

## Rebuilding

Run from the checkout that should hold the output; it needs a display and the replay in the main checkout's `replays/`:

```sh
tools/capture/advent/05/gameplay.sh
```

## Picking one

In `tools/capture/advent/series.json`, video `05` uses `"sections": {"gameplay": "gameplay_scripted.mp4"}`. Set it to `"gameplay_real.mp4"` for the playtest render, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 05
```

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/05/` of the main checkout.
