# The grapple aim help is not drawn in replay captures

Area: render-3d, replay, capture
Where: `src/unbound/app/preview_overlays.hpp` (`buildPreviewOverlays`, `grapple_aim`: built only for the ego with a body while it charges a grapple)

In the video 08 point-4 capture (`c4_pov` on ubd_tutorial, a light winding up the grapple arm while followed in first person from a replay) no aim line, no red X beside the orb and no orb marker show while the arm key is held: zero red pixels above the HUD at raw 300, 600, 1100, 1500 and 1990. A followed agent in a replay is not the ego, so the overlay is never built. The lesson's "with visual guidance" beat and the beside-versus-on contrast have nothing on screen.
Done when a replay following an agent in first person who charges a grapple draws the same aim help as live play, judged on `c4_pov` at raw 600 (X beside the orb) and 1500 (line ends in the orb).
