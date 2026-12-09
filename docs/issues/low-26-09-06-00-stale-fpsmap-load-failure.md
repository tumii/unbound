# Stale .map.ubd files fail with bad_alloc / read error

Area: maps/world
Where: src/unbound/world loadMap, .map.ubd format

Loading a stale or foreign `.map.ubd` must fail with a clear version-mismatch message; done when loading a stale file reports it instead of `std::bad_alloc` / "read error".

- [ ] (a) An old `maps/*.map.ubd` from before the layer-style format change makes `loadMap` read garbage counts and throw `std::bad_alloc`, and the message then says to run `gen_rolling_hills`. Add a format magic/version word (plus layout hash) at the head of `.map.ubd` and fail with a clear message: 'rebake: `bazel build //maps:all && cp -f bazel-bin/maps/*.map.ubd maps/`', with the same text in the load-failure hint. Done when loading a stale file reports a version mismatch instead of bad_alloc. Decided: a hand-bumped uint32 format version right after the magic; a mismatch fails with the rebake message; the comment calling the format unversioned is replaced.
