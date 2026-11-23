# Moving tube ends: no bound on how fast the tangent turns off pitch 0

Area: animation
Where: `src/unbound/animation/tube_switch.cpp` (`turnedDirection`, the `moving` ends in `tubeCurves`)

A moving end turns its tangent about the attached end's up axis by the signed angle, snapping to +pi only within 1e-6 rad of exactly opposite. The outgoing right tube's leg turns toward a live, rotating `box.forward` that ends opposite the rest tangent; if that forward crosses the opposite direction mid-move, the turn direction flips and the tangent can jump within one frame. The only bound is `TubeClearance`'s `shape_step_mm <= end_step_mm + 20`, measured at pitch 0 (worst excess 6.4 mm); pitches -60 and +60 are not measured, and that leg is outside the end-speed check.
Done when `tubeCurves` states a per-step turn or shape-step bound for every pitch the matrix runs and a test asserts it, or the header limits the promise to pitch 0.
