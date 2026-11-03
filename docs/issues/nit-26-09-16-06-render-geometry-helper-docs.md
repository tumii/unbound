# Render geometry helper docs

Area: build/hygiene
Where: `src/unbound/animation/flag_pose.hpp` (projectedPatchFraction, detail::clipConvexPolygon, convexPolygonArea); `src/unbound/render/arm_mesh.hpp` (armSegmentDrawnLengthsMm), `src/unbound/render/entity_effects.hpp` (armMeshDraws)

Done when each item below is fixed.

- [ ] (a) `projectedPatchFraction` allocates (metric/test only, say so); `detail::clipConvexPolygon`/`convexPolygonArea` lack `\pre`; arm-slot weapon parts are drawn with spin 0; no stepWorld smoke for 'cast origin == grappleMuzzlePoint' because the cast's aim derivation is undocumented in a public header.
- [ ] (b) 'within' vs 'closer than' at exactly 0.5 mm disagree between header, code (<=) and test (>=) for `armSegmentDrawnLengthsMm`, likewise the 1e-6 zero-length skip; '(large arm only)' is ambiguous (the code takes the full cross product); `armMeshDraws` does not say `flags` is unused for `k_large`; mesh containment holds only up to the 0.5 mm match tolerance.
