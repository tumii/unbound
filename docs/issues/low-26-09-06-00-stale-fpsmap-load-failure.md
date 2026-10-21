# Stale .fpsmap files fail with bad_alloc / read error

Area: maps/world
Where: src/unbound/world loadMap, .fpsmap format

Loading a stale or foreign `.fpsmap` must fail with a clear version-mismatch message; done when loading a stale file reports it instead of `std::bad_alloc` / "read error".

- [ ] (a) An old `maps/*.fpsmap` from before the layer-style format change makes `loadMap` read garbage counts and throw `std::bad_alloc`, and the message then says to run `gen_rolling_hills`. Add a format magic/version word (plus layout hash) at the head of `.fpsmap` and fail with a clear message: 'rebake: `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/`', with the same text in the load-failure hint. Done when loading a stale file reports a version mismatch instead of bad_alloc.
