# Region index: border-vertex and canyon coverage, membership skip rule

Area: world, tests
Where: `src/unbound/world/region_test.cc`, `src/unbound/world/jet_clearance_test.cc`, `nearestBoundaries` (`src/unbound/world/volume_sample.cpp`)

- Every border vertex must list exactly the bounding-box rule's regions; tests check two border vertices of one synthetic map, not every border vertex of the fixtures and real maps.
- The real-map reference starts sample every floor via `solidIntervals` but do not guarantee a column in skatepark's canyon.
- `PointInSolidColumnTest.AgreesWithSolidIntervalsMembershipOnTheRealMaps` skips z within 1e-6 mm of an interval bound; the documented exception is a z inside a merged gap of at most 1e-6 mm, which that skip does not exclude (harmless in practice).
- `nearestBoundaries` now returns no contacts for regions whose bounding box but not shape reaches the footprint; `boundaryPushOuts` discarded those anyway (kernel hash unchanged), but the raw vector changed and its Doxygen does not say which regions it considers.

Done when the border rule is checked at every border vertex, a canyon start is guaranteed, the skip matches the documented exception, and `nearestBoundaries` states its candidate set.
