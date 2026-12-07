# Advent 05 gameplay: protect a friend

Two candidate renders for the middle section of video 5, both built by `gameplay.sh`: a scripted scene in which a protector turret shoots down three discs aimed at a team-mate who then kills the shooter, and the only protector scene of the 12-02 playtest.
Both draw the `killfeed` HUD set (the event log with the kill feed only).

| Render | Source | Capture | Raw | `out_ms` | Clip |
|---|---|---|---|---|---|
| `gameplay_scripted.mp4` | scene `gameplay_scene.ubreplay` | 1100 to 7800 | 7033 ms | 7030 | 6930 ms |
| `gameplay_real.mp4`, shot 1 | `20261202-212413-ubd_drop-client-low.ubreplay` | 630200 to 632300 | 3500 ms | 3500 | 3400 ms |
| `gameplay_real.mp4`, shot 2 | same | 641360 to 643960 | 2983 ms | 2980 | 2880 ms |

`gameplay_real.mp4` is the two shots with a hard cut, 6283 ms.
Raw lengths are measured with ffprobe on the muxed `*_raw.mp4`; every edit list keeps from `in_ms` 100 (the first capture frame misses the match strip) to the raw length floored to 10 ms.
The raw captures run about 80 ms (scripted), 80 ms (shot 1) and 17 ms (shot 2) longer than the speed rule gives (6953, 3420, 2966 ms).

## Scripted scene

`scene_replay` on `ubd_drop`, mode tdm, 12000 ms; team 1 is drawn CORE, team 2 DEEP:
- agent 0, "deep light" (team 2, viewer): light suit, sword, pistol and disc launcher S, armour 20, spawned at (78494, 78781), 40 m north of the turret. It aims at the medium and fires discs at 1500, 2400 and 3300.
- agent 1, "core heavy" (team 1): at (78494, 36781), places the protector at 500; it lands at (78494, 38781, 2753).
- agent 2, "core medium" (team 1): at (81494, 30781), 8 m behind the turret and 3 m east; aims at the light and holds chaingun S fire for 5000 ms from 4500.

The turret shoots each disc down about 8.5 m north of itself (1720, 2620, 3520); the light dies at 6050.
`gameplay.sh` stops before any capture unless the digest has the kill at 6050 by "core medium" with chaingun_s and the final armour lines (light 0, heavy 3500, medium 1500), has no `hits source="deep light"` line, and the trace has `deployable 1 1 protector 78494 38781 2753 1500 0`.

`gameplay_scripted.track`: a fixed eye at (100000, 38000, 8000), 21.5 m east of the turret and beside its line of fire, looking west at (81000, 38700, 4000), fov 70, from 1100: the medium left, the heavy and the turret left of centre, the first burst right of centre. Half speed from 1500 (ramp 100) to 1850 (ramp 100 back to full); the medium's first person from 4400. The capture runs to 7800, so the kill feed holds 1.75 s (clip frames 311 to 415).

## Real scene

Replay `20261202-212413-ubd_drop-client-low.ubreplay` from `replays/` of the main checkout; roster imot = 0, tumi = 1, hendrik = 2.
Tumi fires imploder M rounds at 631010, 631160, 631310 and 631460 toward imot past hendrik's turret at (78494, 38781, 2797); the second round bursts on the turret at 631600.
Imot kills tumi with the chaingun M at 642960.
Playback back-fills the late turret rounds when the replay is opened (the client logs `[replay] back-filled 917 rounds (1774 insertions)` for this file).

- `gameplay_real_1.track`: a fixed eye at (98274, 41721, 9797), 20 m east of the turret and square to the salvo's path, looking at the turret (78494, 38781, 3800), fov 60, from 630200; quarter speed from 631300 (ramp 100) to 631800 (ramp 100 back to full).
- `gameplay_real_2.track`: `look_at` imot from an eye at (154863, 76861, 10169), fov 60, from 641360; half speed from 642760 (ramp 100) to 643160 (ramp 100 back to full). The eye is 25 m to imot's left of the imot-to-tumi line at 642900 and 4 m above imot, 173 m from the map centre (the play bounds are a 200 m circle; imot is at 193 m, so the force field stands behind him). This file is tumi's recording, so imot's view moves in 20 Hz steps; `look_at` follows his body, so the steps do not show.

## Eyes changed from the plan

Ground under the eyes is not measured; each change was taken from a still of a render.
- `gameplay_scripted.track`, plan eye (72494, 32781, 6253) at the first burst, fov 65:
  - it cut the turret at the bottom right edge (clip frame 56), so it moved 4 m back along the eye-to-target line to (70512, 29317, 6523);
  - that eye sat inside the terrain (frames 50 to 95 showed only the ground's underside), so it was raised 1500 mm to (70512, 29317, 8023);
  - from there the eye sat nearly behind the turret on its line of fire: the tracer ran along the view axis or behind the blast, and the protected medium was never in frame. The eye moved to the east side of the turret-to-disc line, (100000, 38000, 8000) looking at (81000, 38700, 4000), fov 70, so barrel, disc and burst stand apart and the medium is in frame.
- `gameplay_scripted.track`, slowed key: at quarter speed the turret's tracer appeared only after the blast opened, so the slow key became 50 % (the ISSUE 26-12-06-05 fallback). At 50 % the tracer still first shows after the blast opens (raw frames 70 to 72, the blast from about 60): barrel, tracer and blast meet on screen in clip frames 60 to 62, the disc alone in flight before that.
- `gameplay.sh`: the scripted capture ends at 7800 instead of 6600, so the kill feed holds 1.75 s instead of about 0.5 s.
- `gameplay_real_1.track`, plan eye (60494, 30781, 8797) at (79800, 33000, 3500), fov 70:
  - a terrain rise hid turret and burst at the turret burst (clip frame 118), so it was raised 1500 mm to (60494, 30781, 10297);
  - from there the turret stayed about 70 px and never visibly met the round; the eye moved 20 m east of the turret, square to the salvo's path, to (98274, 41721, 6797) looking at the turret, fov 60;
  - that eye sat inside the terrain (frames 90 to 170), so it was raised by 3000 mm to (98274, 41721, 9797).
  The round bursts about a turret's height to the right of it in frame 118 and the turret's tracer is short (frame 130); this is the closest the replay allows from one fixed eye.
- `gameplay_real_2.track`, plan eye (203768, 76856, 10169) lay 211 m from the map centre, outside the 200 m play bounds, so the force-field grid covered the whole frame. The eye moved to the mirror point on imot's left, (154863, 76861, 10169), inside the bounds.

## Stills

Frame = round(t × 60) of the clip time t, with t from the speed rule (a ramp from a to b over d ms of recording takes d / ((a + b) / 2) ms), minus the 100 ms `in_ms`:

| Still | Recording ms | Clip time by the rule | Frame |
|---|---|---|---|
| scripted, intercept (barrel, tracer, burst, medium) | about 1720 | read from the render | 61 |
| scripted, second burst | 2620 | 1736 ms | 104 |
| scripted, kill feed | 6050 | 5166 ms | 320 (feed from 311) |
| scripted, end of kill feed | | | 415 |
| real, turret burst | 631600 | 1960 ms | 118 |
| real, turret tracer | | | 130 |
| real, kill | 642960 | 3400 + 1633 = 5033 ms | 302 |

The raw captures of the scripted render and of real shot 1 run about 80 ms longer than the rule, so a still computed by the rule lands about 5 frames before its event. ISSUE 26-12-08-03 the advent still-frame speed rule underestimates slowed captures.

```sh
still() { O=generated/advent/05; mkdir -p "$O/stills"; ffmpeg -v error -y -i "$O/gameplay_$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "$O/stills/gameplay_$1_$3.png"; }
still scripted 61 intercept
still scripted 104 burst2
still scripted 320 kill
still scripted 415 killfeed_end
still real 118 turret
still real 130 turret_tracer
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
