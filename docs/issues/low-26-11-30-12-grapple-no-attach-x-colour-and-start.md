# Grapple aim: fixed red X, line enters from the top right in first person

Severity: low. Area: render-3d.

Seen by the art critic (stills `generated/sv/grapple-aim-legibility/`):
- The "will not attach" X (`render/grapple_aim_mark.hpp`, drawn by `drawGrappleNoAttachMark3d`) is always red with no colour setting; with the planned colour override (every enemy painted red) and MERC crimson, a fixed red mark near the crosshair collides with enemy colours. It should follow the player's overlay colour handling once that exists.
- In first person the aim line now starts at the launcher front, but the launcher is drawn as a slab on the helmet crown at the top right, so the line comes down diagonally from the top-right corner (at pitch 30 it enters from the top edge) instead of rising from the lower right as the plan assumed. The fix belongs to the launcher's first-person placement (ISSUE 26-09-28-03 (a), ISSUE 26-10-18-09 (a)/(c)), not to the line.
