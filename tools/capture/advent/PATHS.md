# Path lines

Ski paths drawn as lines over a capture taken from a fixed camera.
`tools/path_project` projects a scene trace's feet positions through the shot's camera track, exactly as the renderer does, and `path_overlay.py` draws each chosen agent's path, growing frame by frame, over the captured mp4.

## Command lines

```sh
bazel build //tools/scene_replay:scene_replay //tools/path_project:path_project //src/unbound/app:main
bazel-bin/tools/scene_replay/scene_replay --out RUN.replay.ubd --trace RUN.trace ...
./play --replay RUN.replay.ubd --capture CAP --capture-hud no --capture-size WxH \
       --capture-track SHOT.track.ubd --capture-from F --capture-to T
python3 tools/capture/mux.py CAP CAP.mp4
bazel-bin/tools/path_project/path_project --trace RUN.trace --track SHOT.track.ubd --size WxH > POINTS
python3 tools/capture/advent/path_overlay.py CAP.mp4 POINTS OUT.mp4 --from F \
        --line ID:#RRGGBB [--line ID:#RRGGBB ...] [--width PX]
```

- `--size` of `path_project` equals the capture's `--capture-size`; `--from` of `path_overlay.py` equals its `--capture-from`.
- `--line` takes an agent id and a colour (hex digits in any case); lines are drawn in the given order, a later one on top.
- `--width` is the stroke width in pixels, 1 to 64, default 6.
- `tools/path_project/examples/roof_top.track.ubd` is a path shot 40 m above katabatic_t2's north roof.

## Path-shot limits

- The track is exactly one `pose` key at `@0` with `fov`, and no speed keys; `path_project` refuses any other track. The camera never moves, so every point projects the same in every frame.
- The capture runs at 60 fps and 100 % speed; `path_overlay.py` refuses a capture whose size differs from the points' or whose rate is not 60/1.
- A camera straight above its `at` point is tilted 1 degree from vertical (the camera's pitch limit), so `at` itself projects slightly below the frame centre; the projection still matches the rendered frame.

## Point format

`path_project` prints, and `path_overlay.py` reads:

```
size <W> <H>
p <recording_ms> <agent_id> <x_px> <y_px> <front>
```

- One `size` line first, then one `p` line per trace sample, block by block, agents in trace order within a block.
- Trace block k (the k-th `tick` line, from 0) is recording time k × 10 ms; the `tick` value itself is not used.
- x and y are pixels of the W × H capture (top-left origin, y down), printed with two decimals.
- `front` is 1 when the feet are in front of the camera, else 0.

## Frame time

Frame f of a capture taken with `--capture-from F` at 60 fps and 100 % shows recording time `t(f) = F × 1e6 + floor(f × 1e9 / 60)` ns.
At frame f an agent's path is its points with `recording_ms × 1e6 <= t(f)`, plus a head interpolated between the last of them and the next point, so the line's end moves smoothly between ticks.
A `front` 0 point breaks the line; a single-point piece is drawn as a dot.
