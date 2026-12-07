# Advent 04 gameplay: rail a friend

Three candidate renders for the middle section of video 4, from railgun kills of the 12-02 playtest, read from `replays/` of the main checkout.
Long and arx are the killer's first person from 2.5 s before the kill, then a fixed eye 7 m beyond the victim along the shot, 2.5 m to its right and 2.5 m above its feet, looking at the killer, slowed to quarter speed from 200 ms before the kill; the beam stays drawn for 1.3 s, which covers the slowed stretch.
Moving stays in the killer's first person with the ego HUD throughout (`gameplay_moving.track`: `pov @510800 0`, `speed @513100 15 ramp 200`, `speed @513900 100 ramp 300`), slowed to 15 % from 300 ms before the kill to 500 ms after it.
Names are read from the kill feed of each render (drop roster: imot = 0, tumi = 1, hendrik = 2, see `tools/capture/advent/03/GAMEPLAY.md`).

| Render | Replay | Killer, victim | Kill time | Gap | Speeds (killer, victim) | Capture | Length |
|---|---|---|---|---|---|---|---|
| `gameplay_long.mp4` | `20261202-212413-ubd_drop-client-low.ubreplay` | tumi (1), hendrik (2) | 408870 ms | 62.5 m | 0.0, 20.4 m/s | 406270 to 409970 | 3.483 s |
| `gameplay_moving.mp4` | `20261202-202000-arx_novena_ta-client-low.ubreplay` | imot (0), tumi (1) | 513400 ms | 44.3 m | 18.5, 30.3 m/s | 510800 to 514500 | 6.580 s (raw 7.883 s measured) |
| `gameplay_arx.mp4` | `20261202-202000-arx_novena_ta-client-low.ubreplay` | tumi (1), imot (0) | 256890 ms | 58.3 m | 8.3, 12.9 m/s | 254290 to 257990 | 6.367 s |

## Rebuilding

Run from the checkout that should hold the output; it needs a display and the replays in the main checkout's `replays/`:

```sh
tools/capture/advent/04/gameplay.sh
```

The capture lines, as `gameplay.sh` runs them (`$config` is `generated/advent/04/config`):

```sh
./play --config-dir "$config" --replay "$replays/20261202-212413-ubd_drop-client-low.ubreplay" \
    --capture generated/advent/04/cap_gameplay_long --capture-from 406270 --capture-to 409970 \
    --capture-track tools/capture/advent/04/gameplay_long.track --capture-hud killfeed
./play --config-dir "$config" --replay "$replays/20261202-202000-arx_novena_ta-client-low.ubreplay" \
    --capture generated/advent/04/cap_gameplay_moving --capture-from 510800 --capture-to 514500 \
    --capture-track tools/capture/advent/04/gameplay_moving.track --capture-hud ego
./play --config-dir "$config" --replay "$replays/20261202-202000-arx_novena_ta-client-low.ubreplay" \
    --capture generated/advent/04/cap_gameplay_arx --capture-from 254290 --capture-to 257990 \
    --capture-track tools/capture/advent/04/gameplay_arx.track --capture-hud killfeed
python3 tools/capture/mux.py generated/advent/04/cap_gameplay_long generated/advent/04/gameplay_long_raw.mp4
python3 tools/capture/mux.py generated/advent/04/cap_gameplay_moving generated/advent/04/gameplay_moving_raw.mp4
python3 tools/capture/mux.py generated/advent/04/cap_gameplay_arx generated/advent/04/gameplay_arx_raw.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/04/gameplay_long_edit.json generated/advent/04/gameplay_long.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/04/gameplay_moving_edit.json generated/advent/04/gameplay_moving.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/04/gameplay_arx_edit.json generated/advent/04/gameplay_arx.mp4
```

## Removed frames

The raw captures run at 60 fps; frame n is at n / 60 s. The long and arx raw files are 402 frames (0 to 401, 6700 ms); their edit lists drop the first 100 ms (`in_ms` 100: the first capture frame misses the match strip), and the camera cuts to the pose eye at frame 162.

Moving, by the speed rule of `SHENANIGANS.md` (a ramp averages its two speeds): 2300 ms at 100 %, 200 ms at 57.5 % (348 ms), 600 ms at 15 % (4000 ms), 300 ms at 57.5 % (522 ms), 300 ms at 100 %: 7470 ms raw by the rule; the render measures 7883 ms, so the rule is about 410 ms short somewhere and the frame numbers below are by the rule, not measured. The kill (513400) falls at raw 3315 ms (frame 199); the still 100 ms recording after it (513500) at raw 3982 ms (frame 239), to show the beam on the victim. The edit list keeps 1300 to the measured raw length (`ffprobe` 7.883333 s, floored to 10 ms: `out_ms` 7880), 6.58 s. The kill and still frame numbers are not measured.

| Render | Kill frame | Ghost | `out_ms` |
|---|---|---|---|
| long | 208 | first drawn at frame 215 | 3580 (ends before the ghost) |
| arx | 208 (corpse at 198) | none | 6460 |

`out_ms` 6460 for arx is inside the raw file (6700 ms); it is not its end. In arx the thin red streak from frame 171 may not be the rail beam.

## Eye fallbacks

Ground heights are measured as the trace z of a medium spawned without z at the eye's x,y (`scene_replay --until 200 --trace`). If a still at the kill of long or arx shows the victim hidden behind geometry or out of frame, move only that render's eye 1.5 m lower in z.

## Picking one

In `tools/capture/advent/series.json`, video `04` uses `"sections": {"gameplay": "gameplay_moving.mp4"}` (the only render with an unmistakable beam in the slowed shot; long shows none). Set it to `"gameplay_long.mp4"` or `"gameplay_arx.mp4"`, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 04
```

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/04/` of the main checkout.
