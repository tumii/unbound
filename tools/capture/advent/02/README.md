# Advent video 2: the "Grab a flag" and "Midair a friend" sections

Run the scripts from the repo root. Everything they write goes to `generated/advent/02/` (git-ignored).
Both make 1920x1080, 60 fps mp4s, and both capture with the config directory `generated/advent/02/config`, which they fill with the shipped defaults and `self_view = high`.

## Files

- `feature.sh`: makes `generated/advent/02/feature.mp4` (8.00 s), three route bots shown before their grab and fast-forwarded to their capture.
  It records each route with `scene_replay`, checks the grab and capture times against the edit list, captures, muxes and cuts.
- `feature_edit.json`: the `clip_edit` list of the feature section, two clips per route.
  The first 1.6 s run at normal speed with sound (the grab is at 1.4 s); the run home is sped up to 1.07 s.
- `gameplay.sh`: makes `generated/advent/02/gameplay.mp4` (7.00 s) from the rabbit replay in the main checkout's `replays/`.
  It captures the two midairs with the two tracks, muxes and joins them.
- `gameplay_a.track`: the camera track of clip A, agent 0's first person.
  Agent 0 fires at 504220 and hits agent 1 in the air at 504520, 41.6 m away.
- `gameplay_b.track`: the camera track of clip B, agent 1's first person slowing to 25 %, then riding its disc, then an orbit round agent 0.
  Agent 1 fires at 520120 and hits at 520450, 46.8 m away; the orbit starts at 520390, because a disc ride held until 520440 shows only sky from about 520400 on.
- `gameplay_edit.json`: the `clip_edit` list of the gameplay section, clip A (2100 ms) hard cut to clip B (4900 ms).
  Clip B's length follows from the track's speed keys; when they change, both `out_ms` values change with it.
- `README.md`: this file.
  It lists every capture line of the scripts below.

## Capture lines

Each opens a hidden window and needs a display. `R` is `replays/20261202-203218-ubd_rabbit_hole-client-low.ubreplay` of the main checkout, `C` is `generated/advent/02/config`, `O` is `generated/advent/02`.

```sh
./play --config-dir C --replay O/katabatic_ta.ubreplay --capture O/cap_katabatic_ta --capture-view third --capture-hud video --capture-from 70000 --capture-to 95440
./play --config-dir C --replay O/raindance_t1.ubreplay --capture O/cap_raindance_t1 --capture-view third --capture-hud video --capture-from 23570 --capture-to 44090
./play --config-dir C --replay O/dangerous_crossing_t2.ubreplay --capture O/cap_dangerous_crossing_t2 --capture-view third --capture-hud video --capture-from 38380 --capture-to 65690
./play --config-dir C --replay R --capture O/cap_gameplay_a --capture-from 503420 --capture-to 506000 --capture-track tools/capture/advent/02/gameplay_a.track --capture-hud no
./play --config-dir C --replay R --capture O/cap_gameplay_b --capture-from 518900 --capture-to 521000 --capture-track tools/capture/advent/02/gameplay_b.track --capture-hud no
```

## Stills

```sh
ffmpeg -ss 1.2 -i O/feature.mp4 -frames:v 1 O/stills/feature_1_katabatic_approach.png
ffmpeg -ss 4.0 -i O/feature.mp4 -frames:v 1 O/stills/feature_2_raindance_approach.png
ffmpeg -ss 6.5 -i O/feature.mp4 -frames:v 1 O/stills/feature_3_dangerous_crossing_approach.png
ffmpeg -ss 1.0 -i O/gameplay.mp4 -frames:v 1 O/stills/gameplay_1_clip_a_before_fire.png
ffmpeg -i O/gameplay.mp4 -vf "select=eq(n\,241)" -frames:v 1 O/stills/gameplay_2_clip_b_chase_first.png
ffmpeg -i O/gameplay.mp4 -vf "select=eq(n\,292)" -frames:v 1 O/stills/gameplay_3_clip_b_orbit_first.png
ffmpeg -i O/gameplay.mp4 -vf "select=eq(n\,306)" -frames:v 1 O/stills/gameplay_4_clip_b_orbit_hit.png
```

Frame 241 (4.017 s) is the first frame of the disc ride, frame 292 (4.867 s) the first of the orbit, frame 306 (5.100 s) the disc at the target.
