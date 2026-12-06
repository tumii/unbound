# Advent video 2: the "Grab a flag" and "Midair a friend" sections

Run the scripts from the repo root. Everything they write goes to `generated/advent/02/` (git-ignored) of the checkout they run in.
Both make 1920x1080, 60 fps mp4s, and both capture with the config directory `generated/advent/02/config`, which they fill with the shipped defaults and `self_view = high`.

## Files

- `feature.sh`: makes `generated/advent/02/feature.mp4` (8.00 s), three route bots shown through their grab, fast-forwarded home and shown through their capture.
  It records each route with `scene_replay`, checks the grab and capture times against the edit list, captures with the route's track, muxes and cuts.
- `feature_katabatic_ta.track`, `feature_raindance_t1.track`, `feature_dangerous_crossing_t2.track`: the camera of each route capture.
  A shot that keeps the bot and the flag in frame at the grab, a raised follow shot with the carried flag beside the path for the run home, and the normal third-person replay camera inside bases and at the capture.
- `feature_edit.json`: the `clip_edit` list of the feature section, three clips per route.
  About 1 s through the grab with sound, the run home sped up to about 0.7 s, and about 1 s at normal speed with sound through the capture; dangerous crossing skips the 0.6 s before its capture clip, where the replay camera loses the bot.
- `gameplay.sh`: makes `generated/advent/02/gameplay.mp4` (7.00 s) from the rabbit replay in the main checkout's `replays/`.
  It captures the two midairs with the three tracks, muxes and joins them.
- `gameplay_a.track`: the camera track of clip A, agent 0's first person.
  Agent 0 fires at 504220 and hits agent 1 in the air at 504520, 41.6 m away.
- `gameplay_b_lead.track`: the lead-in of clip B, agent 1's first person up to its shot.
  Agent 1 fires at 520120; the last 180 ms ease to half speed.
- `gameplay_b.track`: clip B, the ride on agent 1's disc from 520180 and, from 520390, an orbit round agent 0, whom the disc hits at 520450, 46.8 m from the shot.
  It is captured at 30 fps and 30 % speed (one frame per 10 ms tick), because the disc is drawn at whole-tick positions and stays steady in front of the riding camera only then; from about 520400 until shortly before the hit the disc is not drawn in any shot, so the ride ends at 520390.
- `gameplay_edit.json`: the `clip_edit` list of the gameplay section: clip A (1750 ms), the lead-in (4284 ms) and clip B (966 ms), hard cuts.
  The lead-in's and clip B's lengths follow from the tracks' speed keys; when those change, the `in_ms` and `out_ms` values change with them.
- `README.md`: this file.
  It lists every capture line of the scripts below.

## Capture lines

Each opens a hidden window and needs a display. `R` is `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` of the main checkout, `C` is `generated/advent/02/config`, `O` is `generated/advent/02`, `H` is `tools/capture/advent/02`.

```sh
./play --config-dir C --replay O/katabatic_ta.ubreplay --capture O/cap_katabatic_ta --capture-view third --capture-hud video --capture-track H/feature_katabatic_ta.track --capture-from 70000 --capture-to 95440
./play --config-dir C --replay O/raindance_t1.ubreplay --capture O/cap_raindance_t1 --capture-view third --capture-hud video --capture-track H/feature_raindance_t1.track --capture-from 23570 --capture-to 44090
./play --config-dir C --replay O/dangerous_crossing_t2.ubreplay --capture O/cap_dangerous_crossing_t2 --capture-view third --capture-hud video --capture-track H/feature_dangerous_crossing_t2.track --capture-from 38380 --capture-to 65690
./play --config-dir C --replay R --capture O/cap_gameplay_a --capture-from 503200 --capture-to 505100 --capture-track H/gameplay_a.track --capture-hud no
./play --config-dir C --replay R --capture O/cap_gameplay_b_lead --capture-from 515700 --capture-to 520180 --capture-track H/gameplay_b_lead.track --capture-hud no
./play --config-dir C --replay R --capture O/cap_gameplay_b --capture-fps 30 --capture-from 520185 --capture-to 520485 --capture-track H/gameplay_b.track --capture-hud no
```

## Stills

Frame numbers are 0-based frames of the finished mp4s.

```sh
mkdir -p O/stills
still() { ffmpeg -v error -y -i "O/$1.mp4" -vf "select=eq(n\,$2)" -frames:v 1 "O/stills/$3.png"; }
still feature 15 feature_1_katabatic_approach
still feature 40 feature_2_katabatic_grab
still feature 135 feature_3_katabatic_capture
still feature 185 feature_4_raindance_approach
still feature 206 feature_5_raindance_grab
still feature 296 feature_6_raindance_capture
still feature 345 feature_7_dangerous_crossing_approach
still feature 372 feature_8_dangerous_crossing_grab
still feature 468 feature_9_dangerous_crossing_capture
still gameplay 50 gameplay_1_clip_a_before_fire
still gameplay 355 gameplay_2_clip_b_lead_fire
still gameplay 362 gameplay_3_clip_b_ride_first
still gameplay 404 gameplay_4_clip_b_orbit_first
still gameplay 416 gameplay_5_clip_b_orbit_hit
```

In `feature.mp4` each route takes 160 frames: the grab clip (54, 60 and 60 frames), the fast-forward (46, 46 and 40 frames) and the capture clip (60, 54 and 60 frames).
In `gameplay.mp4` clip A is frames 0 to 104, the lead-in 105 to 361, the disc ride 362 to 403 and the orbit 404 to 419.
