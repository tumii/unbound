# The replay timeline's hover label is clamped horizontally only

Area: render-hud, replay
Where: `src/unbound/render/hud.cpp` `drawTimelineMarkers` (label bottom 4 px above the timeline rect, x clamped to the display); `src/unbound/render/hud.hpp` the timeline element's doc ("clamped inside the display", which reads as both directions)

The hovered marker's label sits above the timeline rect and is clamped only along x. A HUD layout that puts the timeline element at the top of the screen gives a label with a negative y, cut off at the top edge, while the doc reads as if the label stays inside the display in both directions. The default layout anchors the timeline at the bottom, so it does not show today.
Done when the label stays inside the display in both directions (below the rect when there is no room above), or the doc says horizontal only.
