# Advent 04 gameplay: rail a friend

Three candidate renders for the middle section of video 4, from railgun kills of the 12-02 playtest, read from `replays/` of the main checkout.
Long and arx are the killer's first person from 2.5 s before the kill, then a fixed eye 7 m beyond the victim along the shot, 2.5 m to its right and 2.5 m above its feet, looking at the killer, slowed to quarter speed from 200 ms before the kill; the beam stays drawn for 1.3 s, which covers the slowed stretch.
Pov stays in the killer's first person with the ego HUD throughout (`gameplay_pov.track.ubd`: `pov @254290 1`, `speed @256590 15 ramp 200`, `speed @257390 100 ramp 300`), slowed to 15 % from 300 ms before the kill to 500 ms after it.
Names are read from the kill feed of each render (drop roster: imot = 0, tumi = 1, hendrik = 2, see `tools/capture/advent/03/GAMEPLAY.md`).

| Render | Replay | Killer, victim | Kill time | Gap | Speeds (killer, victim) | Capture | Length |
|---|---|---|---|---|---|---|---|
| `gameplay_long.mp4` | `20261202-212413-ubd_drop-client-low.replay.ubd` | tumi (1), hendrik (2) | 408870 ms | 62.5 m | 0.0, 20.4 m/s | 406270 to 409970 | 3.483 s |
| `gameplay_pov.mp4` | `20261202-202000-arx_novena_ta-client-low.replay.ubd` | tumi (1), imot (0) | 256890 ms | 58.3 m | 8.3, 12.9 m/s | 254290 to 257990 | 6.58 s |
| `gameplay_arx.mp4` | `20261202-202000-arx_novena_ta-client-low.replay.ubd` | tumi (1), imot (0) | 256890 ms | 58.3 m | 8.3, 12.9 m/s | 254290 to 257990 | 6.367 s |

## Rebuilding

Run from the checkout that should hold the output; it needs a display and the replays in the main checkout's `replays/`:

```sh
tools/capture/advent/04/gameplay.sh
```

The capture lines, as `gameplay.sh` runs them (`$config` is `generated/advent/04/config`):

```sh
./play --config-dir "$config" --replay "$replays/20261202-212413-ubd_drop-client-low.replay.ubd" \
    --capture generated/advent/04/cap_gameplay_long --capture-from 406270 --capture-to 409970 \
    --capture-track tools/capture/advent/04/gameplay_long.track.ubd --capture-hud killfeed
./play --config-dir "$config" --replay "$replays/20261202-202000-arx_novena_ta-client-low.replay.ubd" \
    --capture generated/advent/04/cap_gameplay_pov --capture-from 254290 --capture-to 257990 \
    --capture-track tools/capture/advent/04/gameplay_pov.track.ubd --capture-hud ego
./play --config-dir "$config" --replay "$replays/20261202-202000-arx_novena_ta-client-low.replay.ubd" \
    --capture generated/advent/04/cap_gameplay_arx --capture-from 254290 --capture-to 257990 \
    --capture-track tools/capture/advent/04/gameplay_arx.track.ubd --capture-hud killfeed
python3 tools/capture/mux.py generated/advent/04/cap_gameplay_long generated/advent/04/gameplay_long_raw.mp4
python3 tools/capture/mux.py generated/advent/04/cap_gameplay_pov generated/advent/04/gameplay_pov_raw.mp4
python3 tools/capture/mux.py generated/advent/04/cap_gameplay_arx generated/advent/04/gameplay_arx_raw.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/04/gameplay_long_edit.json generated/advent/04/gameplay_long.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/04/gameplay_pov_edit.json generated/advent/04/gameplay_pov.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/04/gameplay_arx_edit.json generated/advent/04/gameplay_arx.mp4
```

## Removed frames

The raw captures run at 60 fps; frame n is at n / 60 s. The long and arx raw files are 402 frames (0 to 401, 6700 ms); their edit lists drop the first 100 ms (`in_ms` 100: the first capture frame misses the match strip), and the camera cuts to the pose eye at frame 162.

Pov: raw 473 frames, 7.883 s (probe advent-rail-4). The beam is drawn from raw frame 180, the kill feed from frame 208; the edit keeps 1300 to 7880 ms (frames 78 to 472).

| Render | Kill frame | Ghost | `out_ms` |
|---|---|---|---|
| long | 208 | first drawn at frame 215 | 3580 (ends before the ghost) |
| arx | 208 (corpse at 198) | none | 6460 |

`out_ms` 6460 for arx is inside the raw file (6700 ms); it is not its end. In arx the thin red streak from frame 171 may not be the rail beam.

## Eye fallbacks

Ground heights are measured as the trace z of a medium spawned without z at the eye's x,y (`scene_replay --until 200 --trace`). If a still at the kill of long or arx shows the victim hidden behind geometry or out of frame, move only that render's eye 1.5 m lower in z.

## Picking one

In `tools/capture/advent/series.json`, video `04` uses `"sections": {"gameplay": "gameplay_pov.mp4"}` (the only render whose beam runs from the shooter's arm to the victim). Set it to `"gameplay_long.mp4"` or `"gameplay_arx.mp4"`, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 04
```

imot's shot on tumi (513400, the former moving render) is not used: this file is tumi's recording, so imot's aim moves in 20 Hz steps and sits off the target; the host's server replay of the match has smooth aim but no game events, hence no beam.

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/04/` of the main checkout.
