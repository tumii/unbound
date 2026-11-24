# Feature serialize unchecked; feature colour, mirror and bend blocks untested

Area: world (map compile)
Where: `src/unbound/world/map_compile_lib.cpp` `featureToJson`; `src/unbound/world/map_compile_feature_test.cc`

(a) `featureToJson` (used by `serializeManifest`) indexes `block_placements[b]` with no check and no `\pre`; a `FeatureSource` whose placements and blocks differ in length is rejected by `bakeMap` but is undefined behaviour in `serializeManifest`.
(b) No test covers a bad feature-level colour or `mirror`, nor a `bend` block; the round-trip test compares angles within 1e-9 rad where the plan's contract said 1e-12.
(c) `parseManifest`'s header does not state that a non-capsule kind's own checks run before the tilt-key check.
Done when (a) is guarded or a `\pre`, (b) has tests, and (c) is stated.
