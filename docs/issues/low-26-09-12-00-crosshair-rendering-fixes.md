# Fix crosshair contrast, rasterisation, placement and gate test

Area: hud/ui
Where: render drawLineElement; crosshair authoring; render drawLineElement; crosshair placement in third person; rail_dot (radius 1, border 2); crosshair ladder in the HUD / render; `crosshair_hud` in each render backend's `drawFrame`

One unit of work: fix crosshair contrast, rasterisation, placement and gate test. Done when every item below is fixed or explicitly decided, and tests cover the changed behaviour where practical.

- [ ] (a) **Crosshair vanishes on yellow grid; no outline**: White at alpha 220 with no dark outline vanishes into the yellow out-of-bounds grid (the vertical arms are only findable numerically). Add a 1 px dark halo or an `outline=` token. The `fps` counter over a grid line is barely readable for the same reason.
- [ ] (b) **Crosshair line thickness does not rasterise crisply**: No thickness rasterises crisply: 1.5 px is one solid row plus a 25 % fringe on one side (centre of mass 1/4 px down-right of the aim point), 2 px is 0.5/1.0/0.5 over three rows. Snap line ends to pixel centres for integer thickness.
- [ ] (c) **Third-person crosshair lands on own visor**: In third person the centred crosshair lands on the own suit's visor and reads as eyes. Offset or restyle it in third person.
- [ ] (d) **Crosshair rail_dot rasterises as a slanted 5x2 dash darker than the line behind**: The crosshair's centre mark (`rail_dot`, radius 1 border 2) rasterises as a 5x2 px slanted dash and is darker than a bright line behind it; the ring was only shot at 720p over dark sky.
- [ ] (e) **Moved crosshair ladder is thin and nothing marks the landing point**: While the ladder is moved by the laser tilt, it is thin white ticks among the stars and white on beige ground; nothing marks the laser's landing point or the screen centre; whether the ladder's drop ticks still mean anything when moved is unclear. Done when the landing point and screen centre are marked and the ladder reads on light ground, with the tick semantics decided and documented.
- [ ] (f) **Crosshair gate lives in drawFrame; first-person follow shows it in kill-cams**: The crosshair gate `crosshair_hud` lives inside each backend's `drawFrame`, so it cannot be unit tested. A first-person follow also shows the crosshair during every kill-cam. Done when the gate is a pure function outside the backends with tests, and the kill-cam case is decided (hide or keep) and pinned.
