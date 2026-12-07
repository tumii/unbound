# Advent 04 gameplay: rail a friend

Three candidate renders for the middle section of video 4, from railgun kills of the 12-02 playtest, read from `replays/` of the main checkout.
Each is the killer's first person from 2.5 s before the kill, then a fixed eye 7 m beyond the victim along the shot, 2.5 m to its right and 2.5 m above its feet, looking at the killer, slowed to quarter speed from 200 ms before the kill; the beam stays drawn for 1.3 s, which covers the slowed stretch.
Names in the replays are not recorded here; the kill feed in each render shows them (drop roster: imot = 0, tumi = 1, hendrik = 2, see `tools/capture/advent/03/GAMEPLAY.md`).

| Render | Replay | Killer, victim | Kill time | Gap | Speeds (killer, victim) | Capture | Length |
|---|---|---|---|---|---|---|---|
| `gameplay_long.mp4` | `20261202-212413-ubd_drop-client-low.ubreplay` | tumi (1), hendrik (2) | 408870 ms | 62.5 m | 0.0, 20.4 m/s | 406270 to 409970 | not yet measured |
| `gameplay_moving.mp4` | `20261202-202000-arx_novena_ta-client-low.ubreplay` | agent 0, agent 1 (names not yet read) | 513400 ms | 44.3 m | 18.5, 30.3 m/s | 510800 to 514500 | not yet measured |
| `gameplay_arx.mp4` | `20261202-202000-arx_novena_ta-client-low.ubreplay` | agent 1, agent 0 (names not yet read) | 256890 ms | 58.3 m | 8.3, 12.9 m/s | 254290 to 257990 | not yet measured |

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

The raw captures run at 60 fps; frame n is at n / 60 s. Each edit list drops the first 100 ms (`in_ms` 100: the first capture frame misses the match strip) and ends at `out_ms` 6460, the expected end of the raw file (100 ms plus the 6360 ms the speed changes give).
The raw frame count, the kill frame and the frame where the victim is drawn away from its body (the respawn ghost) are not yet measured for any render: the first capture has to be inspected, and `out_ms` lowered to the last frame before the ghost where it appears.

## Eye fallbacks

Not applied. If a still at the kill shows the victim hidden behind geometry or out of frame, move only that render's eye: for long and arx to 1.5 m lower in z (2.5 m above the victim's feet becomes 1 m), for moving to the eye (-134977,-142739,7597).

## Picking one

In `tools/capture/advent/series.json`, video `04` uses `"sections": {"gameplay": "gameplay_long.mp4"}`. Set it to `"gameplay_moving.mp4"` or `"gameplay_arx.mp4"`, then run from the main checkout:

```sh
python3 tools/capture/advent/assemble.py 04
```

It needs `feature.mp4` and `shenanigans.mp4` in `generated/advent/04/` of the main checkout.
