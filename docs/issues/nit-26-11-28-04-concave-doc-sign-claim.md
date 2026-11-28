# outlineSurfacesMeetConcave Doxygen overstates what the signs decide

Area: render
Where: `src/unbound/render/structure_outline.hpp` (`outlineSurfacesMeetConcave` `\detail`, last sentence)

- [ ] (a) The sentence says a surface in front of another has "one of each sign". A near-horizontal top seen against a farther camera-facing surface rising above that top's plane (a ledge before a set-back wall) has both signs positive; only the distance-reach clause excludes it, and only when the gap exceeds the reach. With a small set-back or a grazing top it counts as concave and the line moves to the farther surface. Probably harmless on screen; the sentence misleads a test writer.
Done when the sentence says what the code decides.
