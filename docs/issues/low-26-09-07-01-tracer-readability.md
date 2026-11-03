# Fix tracer readability (thickness, contrast, defects)

Area: render-3d
Where: hitscan tracer width; k_chaingun_round_draw_radius_mm; drawTracer; addTranslucentOrientedCone; disc trail colour; fast-round streaks; first-person weapon models; tracer render

Hitscan/chaingun/pellet tracer rendering (drawTracer, addTranslucentOrientedCone). Done when each item below is fixed.

- [ ] (a) [hitscan tracer width] A shot fired dead away from the chase camera is edge-on and invisible - a hitscan tracer wants a minimum screen width or a small lateral muzzle offset.
- [ ] (b) [k_chaingun_round_draw_radius_mm; drawTracer; addTranslucentOrientedCone] The tracer cone's world radius is 8 mm (`k_chaingun_round_draw_radius_mm`), about 0.6 px at 15 m, so at distance the stream is a 1 px dotted hairline `(92,84,32)` that disappears over bright surfaces; in first person at 1080p it is the continuous tapered line intended. The shotgun volley reads as a fan of faint dashes, not the pellets as needles (same cause). Needs a screen-space minimum thickness (2-3 px) and more contrast.
- [ ] (c) [disc trail colour; fast-round streaks; first-person weapon models] The disc trail is dark navy on the night sky and barely visible; fast-round streaks break into beads; large solid shapes (held weapon or arm models) cover the top corners of the first-person view in the scene viewer (check in game).
- [ ] (d) [tracer render] Side-on shotgun pellets at the 3 px floor merge into one hatched band (720p worst); the olive semi-transparent tracer is nearly invisible over light grey structures (relates to colour-override work); a dim notch behind the bright tracer head makes the head read as a detached dot; 2-3 px specks stay at pellet impact points (check they are intended); the near end of the first-person pellet bundle is a 13 px rounded rod starting beside the gun model, not at its barrels; a held chaingun reads as one continuous laser.
