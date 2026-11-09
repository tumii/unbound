* HUD update: fit minimap to map size, a shorter size shall not lead to unused space within the border -> border should be shrunk on the smaller side

* default hud update:
  * health and weapons fields shall have same width
  * fps+ping may go to the very top left corner
  * event log can now span up to the right corner (with the common margins) and reaches down only to the upper end of the right speed bar
  * event log messages shorter/smaller -> go through them and give guidance.

Map Skatepark update:
- x/y scale down to half size
- z scale down by a third 
- canyon: let it span the whole width (no walkable surface left/right)
- flying vertical walls shall not be scaled down but be fewer in numbers 
- pipes keep their radii but lose length

- The terrain-paint backlog draft is yours to write.
- The tutorial's tunnel-exit workaround could be simplified once the pinch fix lands.


  * add flag-kill modifier for free4all/tdm (tuple, multiplier if hasFlag() and if !hasFlag()  to allow also rabbit mode)
  * minor: linux distributable (assumptions on new-ish distribution)
  * major: meshing: adaptive? (issue with head brings the question: do we always draw all vertices at all distances? if so, then we need to adapt this...)

* go through all menus and reorder/hide etc.
