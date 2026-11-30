# Map swap test: no per-session state exists before the release

Severity: nit. Area: render, app tests.

`SwappingOntoAMapDrawsExactlyAsAFreshRendererOnIt` (`src/unbound/app/renderer_map_swap_test.cc`) draws one default `FrameScene` on map A before `releaseMap`: no players, rounds, explosions or beams, so no trail, debris piece, motion hold, FOV transition or dolly change exists when the release runs. A `resetMapState` that forgot, say, the jet or beam trails would still pass; only the map-derived state (shadow, sky, zones, map camera) is really checked by the byte equality. The reviewer checked `resetMapState` against the member block by hand (complete). The test also needs a display: it skips in the sandbox, and only a run with `--test_env=DISPLAY --test_env=WAYLAND_DISPLAY --test_env=XDG_RUNTIME_DIR` checks it.

Fix: draw a frame with a jetting player, a round and an explosion on A before the release.
