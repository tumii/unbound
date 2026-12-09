# Advent 03 gameplay: lance a friend

Two candidates for the middle section of video 3, both from `replays/20261202-212413-ubd_drop-client-low.replay.ubd` of the main checkout (roster: imot = 0, tumi = 1, hendrik = 2).
Each is the killer's first person up to the strike, then a fixed eye 6 m beside and 1 m above the victim, looking level, for the lance hit at quarter speed.
The fast capture uses the `ego` HUD set (the player layout in the first person, the event log alone at the fixed eye); the standing one uses `killfeed`.
The series uses `gameplay_fast.mp4`.

| Render | Killer | Victim | Kill time | Closing speed | Capture | Length |
|---|---|---|---|---|---|---|
| `gameplay_fast.mp4` | imot (0), skiing at 63.9 m/s | tumi (1), hovering | 1283330 ms | 63.6 m/s | 1280330 to 1284330 | 5.65 s |
| `gameplay_standing.mp4` | tumi (1), diving from about 18 m up | hendrik (2), standing | 1163700 ms | 29.2 m/s | 1160500 to 1164700 | 6.60 s |

## Rebuilding

Run from the checkout that should hold the output; it needs a display and the replay in the main checkout's `replays/`:

```sh
tools/capture/advent/03/gameplay.sh
```

The capture lines, as `gameplay.sh` runs them (`$config` is `generated/advent/03/config`):

```sh
./play --config-dir "$config" --replay "$replays/20261202-212413-ubd_drop-client-low.replay.ubd" \
    --capture generated/advent/03/cap_gameplay_fast --capture-from 1280330 --capture-to 1284330 \
    --capture-track tools/capture/advent/03/gameplay_fast.track.ubd --capture-hud ego
./play --config-dir "$config" --replay "$replays/20261202-212413-ubd_drop-client-low.replay.ubd" \
    --capture generated/advent/03/cap_gameplay_standing --capture-from 1160500 --capture-to 1164700 \
    --capture-track tools/capture/advent/03/gameplay_standing.track.ubd --capture-hud killfeed
python3 tools/capture/mux.py generated/advent/03/cap_gameplay_fast generated/advent/03/gameplay_fast_raw.mp4
python3 tools/capture/mux.py generated/advent/03/cap_gameplay_standing generated/advent/03/gameplay_standing_raw.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/03/gameplay_fast_edit.json generated/advent/03/gameplay_fast.mp4
python3 tools/clip_edit/edit.py tools/capture/advent/03/gameplay_standing_edit.json generated/advent/03/gameplay_standing.mp4
```

## Removed frames

The raw captures run at 60 fps; frame n is at n / 60 s.

- Fast: the raw file is 6.40 s (384 frames). The kill is at frame 249. The edit list keeps 0 to 5650 ms: by the track's speed keys (a ramp runs at the mean of its two speeds) that ends near recording 1283850, 520 ms after the kill, about 1.57 s of quarter-speed crumple with the corpse pieces on the ground.
- Standing: none removed. The victim crumples in place after the strike and no second figure appears.

## Picking one

In `tools/capture/advent/series.json`, video `03` uses `"sections": {"gameplay": "gameplay_fast.mp4"}`; `gameplay_standing.mp4` is still built but not used. To switch, set the value, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 03
```

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/03/` of the main checkout.
