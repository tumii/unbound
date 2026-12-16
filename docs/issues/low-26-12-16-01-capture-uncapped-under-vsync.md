# Capture mode runs uncapped when the config has vsync on

Area: presentation
Where: `src/unbound/app/main.cpp`, the `frameRateCap` call in the main loop

`--capture` forces the renderer's vsync off but `frameRateCap` is called with `config.vsync`, so with the default `vsync = true` a capture run has no frame cap and the hidden-window loop spins as fast as it can; with `vsync = false` it runs at `max_render_fps`. `CaptureRun` drives a virtual clock, so output is unaffected; the cost is CPU and the dependence on a setting capture otherwise overrides. Done when the cap during capture no longer depends on `config.vsync` (pass the vsync actually in effect).
