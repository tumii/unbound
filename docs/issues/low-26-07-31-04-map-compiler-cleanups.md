# Map compiler: layer-0 placement, zone mirror, z rounding, polygon rule

Area: maps/world
Where: map_compile_lib.cpp:placeStructures; maps compiler zone mirroring; serializeManifest; map_compile_lib.hpp; pointInPolygon; pointInOrOnPlanShape

Small map-compiler and manifest fixes; done when each item below is resolved or decided, with a test where stated.

- [ ] (a) `ground_relative` structure placement resolves z against layer 0 only. Latent: no checked-in map combines multi-layer and structures. Resolve against the right layer if one ever does; add a test.
- [ ] (b) Zone mirroring is opt-in and the reflected copy keeps its team binding, so a symmetric two-base map must author both teams' zones by hand. A ctf-shaped map wants a 'reflect and flip the team' convention. Decide with the first ctf map.
- [ ] (c) `serializeManifest` rounds z values (pre-existing, deferred). Make the manifest round trip lossless in z.
- [ ] (d) `pointInPolygon` is half-open (east/north edges outside) for region carving, while zones and spawn zones use the edge-inclusive `pointInOrOnPlanShape`. `map_compile_lib.hpp` claims bake anchors are tested "inside, inclusive" but still route through the half-open test. Make code and comment agree.
