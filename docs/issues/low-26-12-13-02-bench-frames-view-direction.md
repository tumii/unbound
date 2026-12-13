# scene_viewer bench frames draw a zero view yaw and pitch, not the script's view

Area: tools
Where: `tools/scene_viewer/scene_viewer.cpp` (the `--bench-frames` loop)

- **Symptom:** bench frames call `render_tick(last_tick, PlayerInputState{}, ...)`, so `look_heading_yaw` and `look_view_pitch` are 0. With `--camera first` or `third` the renderer builds the camera from those two fields, so a scene whose script turns the ego's view is timed from another direction than its last PNG shows.
- **Why it matters:** GPU perf-gate scenarios assume the bench draws what the shot shows.
- **Fix direction:** pass the last tick's scripted ego input to the bench frames.

Done when a bench of a scene with a scripted view turn draws the same view as its last shot.
