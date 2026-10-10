# Fix bounds grid and beam overlay draw/readability issues

Area: render-3d
Where: bounds_grid.frag; renderer3d_impl.cpp bounds pass; render/renderer3d_impl.cpp drawBeamTrail

The bounds grid pass and overlays (bounds_grid.frag, renderer3d_impl bounds pass, drawBeamTrail). Done when each item below is fixed or decided.

- [ ] (a) [bounds_grid.frag] Third person at the edge: the camera sits in the boundary plane 5 m behind the suit, so wall fragments between camera and suit paint yellow over the player's own body; the 1.5 m camera-clear fade does not reach them. Fix by comparing each fragment's camera distance against the focus's camera distance (fade what is nearer than the ego) in `bounds_grid.frag`.
- [ ] (b) [renderer3d_impl.cpp bounds pass] The grid draws over the player's translucent effects (thruster plume, explosions, shield shells) because the bounds pass runs after entities with depth test only. Fix the order or blend in `renderer3d_impl.cpp`.
- [ ] (c) [bounds_grid.frag] The last metre flush against the plane in first person is a few stray lines with no cell structure; nothing marks a corner (the perpendicular face is edge-on, so a corner reads as 'fence left, open void right'); from a steep camera the vertical face projects over the terrain and a bright line appears metres inside the real edge (honest perspective; taste); default yellow is a deep-faction primary and matches the suit's hip panel hue (per-map authorable).
- [ ] (d) [render/renderer3d_impl.cpp drawBeamTrail] The translucent beam loses to the grid overlay: a 1 px gap at every grid line it crosses (12 on the viewer box); unsized on real terrain grid/height lines. Pre-existing draw order in `drawBeamTrail`, newly visible because the beam now lives 1.5 s.
