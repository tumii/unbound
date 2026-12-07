# Advent 04 gameplay: rail a friend

Three candidate renders for the middle section of video 4, from railgun kills of the 12-02 playtest, read from `replays/` of the main checkout.
Each is the killer's first person from 2.5 s before the kill, then a fixed eye 7 m beyond the victim along the shot, 2.5 m to its right and 2.5 m above its feet, looking at the killer, slowed to quarter speed from 200 ms before the kill; the beam stays drawn for 1.3 s, which covers the slowed stretch.
Names are read from the kill feed of each render (drop roster: imot = 0, tumi = 1, hendrik = 2, see `tools/capture/advent/03/GAMEPLAY.md`). The moving render keeps the 2.5 m eye (z 5786) but looks at a point 1.5 m lower (z 7608 instead of 9108, same x,y), because with the look point at the killer's head the victim's legs were cut at the bottom-right edge and the corpse slid out of frame. An eye 1 m above the victim's feet (z 4286) was tried and is underground: the frames came out solid brown.

| Render | Replay | Killer, victim | Kill time | Gap | Speeds (killer, victim) | Capture | Length |
|---|---|---|---|---|---|---|---|
| `gameplay_long.mp4` | `20261202-212413-ubd_drop-client-low.ubreplay` | tumi (1), hendrik (2) | 408870 ms | 62.5 m | 0.0, 20.4 m/s | 406270 to 409970 | 3.483 s |
| `gameplay_moving.mp4` | `20261202-202000-arx_novena_ta-client-low.ubreplay` | imot (0), tumi (1) | 513400 ms | 44.3 m | 18.5, 30.3 m/s | 510800 to 514500 | about 4.0 s (re-measured by the orchestrator) |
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
    --capture-track tools/capture/advent/04/gameplay_moving.track --capture-hud killfeed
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

The raw captures run at 60 fps; frame n is at n / 60 s. Each raw file is 402 frames (0 to 401, 6700 ms). Each edit list drops the first 100 ms (`in_ms` 100: the first capture frame misses the match strip). The camera cuts to the pose eye at frame 162 in all three.

| Render | Kill frame | Ghost | `out_ms` |
|---|---|---|---|
| long | 208 | first drawn at frame 215 | 3580 (ends before the ghost) |
| moving | 208 (beam at 220) | none; the corpse leaves the right edge at about frame 245 | 4100 (frame 246) |
| arx | 208 (corpse at 198) | none | 6460 |

`out_ms` 6460 for arx is inside the raw file (6700 ms); it is not its end. In moving the beam runs past the camera instead of ending on the victim; after the corpse is out of frame only the beam remains, so the edit list ends there.
In arx the thin red streak from frame 171 may not be the rail beam.

## Eye fallbacks

The moving eye's ground, measured as the trace z of a medium spawned without z at the eye's x,y (`scene_replay --until 200 --trace` on arx_novena_ta, unchanged to `--until 1500`): 4902. The eye at z 5786 is 884 mm above it, less than the 1.5 m margin the orchestrator asked for; the first capture with that eye showed the scene, not the ground, so it is kept, but it is the thinnest margin of the three renders and raising it would push the victim lower in frame. If a still at the kill of long or arx shows the victim hidden behind geometry or out of frame, move only that render's eye 1.5 m lower in z. For moving the probe's alternative is (-134977,-142739,7597).

## Picking one

In `tools/capture/advent/series.json`, video `04` uses `"sections": {"gameplay": "gameplay_moving.mp4"}` (the only render with an unmistakable beam in the slowed shot; long shows none). Set it to `"gameplay_long.mp4"` or `"gameplay_arx.mp4"`, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 04
```

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/04/` of the main checkout.
