# Render geometry helper docs and named constants

Area: build/hygiene
Where: pointOnFacePlaneAndInside; projectedPatchFraction, detail::clipConvexPolygon, convexPolygonArea; armSegmentDrawnLengthsMm, armMeshDraws

Done when each item below is fixed.

- [ ] (a) Two float guards (`1e-9` degenerate edge, `-1e-6` polygon side) are literals in `pointOnFacePlaneAndInside`. Name them.
- [ ] (b) `projectedPatchFraction` allocates (metric/test only, say so); `detail::clipConvexPolygon`/`convexPolygonArea` lack `\pre`; arm-slot weapon parts are drawn with spin 0; no stepWorld smoke for 'cast origin == grappleMuzzlePoint' because the cast's aim derivation is undocumented in a public header.
- [ ] (c) 'within' vs 'closer than' at exactly 0.5 mm disagree between header, code (<=) and test (>=) for `armSegmentDrawnLengthsMm`, likewise the 1e-6 zero-length skip; '(large arm only)' is ambiguous (the code takes the full cross product); `armMeshDraws` does not say `flags` is unused for `k_large`; mesh containment holds only up to the 0.5 mm match tolerance.
