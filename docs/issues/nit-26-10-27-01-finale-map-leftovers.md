# Tunnel and crater shaft: leftovers from review and art critique

Area: maps/tutorial
Where: `maps/tutorial_source/gen_tutorial.py` (`crater_wall`, `bend_strip_edges`, `half_pipe`, `layer_m`), `src/unbound/tutorial/map_test.cc`

- (a) The rim's outer edge draws jagged from above: a round disc, a light octagonal plateau with dents at its corners and a stepped sawtooth band of facets with V notches where the ring sectors' tops meet the heightmap rim (scene viewer `rim_above`, `flank_band`); from the belt only a slightly bumpy outline. The flat rim is now ~9 m wide (to `R_FLANK` 24 m) where main had 4 m.
- (b) Sawtooth along the groove lip at the S-bend walkways (strip corners showing; `s_from_above`).
- (c) The groove ends dead against 2 m faces at both tunnel ends (the end sill and cap); the plan asked for it, but skiing north drives a suit into the cap.
- (d) Taste: alternating light and dark sunburst stripes on the 24 shaft-wall sectors seen from below; no contact cue where a ledge meets the wall; a darker arched band where the mouth piece's underside lies in the tunnel ceiling's plane at 6 m (possible flicker in motion); the end sill reads as a light threshold strip on the armory floor.
- (e) Tests sample the end strips 0.1 m short of the cell edges; `TheTunnelFloorIsClosedAcrossItsWidth` samples y every 2 m across the S.

Done when each item is fixed or consciously dropped.
