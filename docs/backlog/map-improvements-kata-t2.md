improve katabatic_t2:
* screenshot_20261130_140828 base outlines are voxelated rather than using diagonals, simplify. If there is a base plate, use the bevelled down version as on the other maps.
* screenshot_20261130_140832 side base: use half circles as balconies
* screenshot_20261130_141006 central villages, simplify extra blocks, plain block houses with plain deck bridges.
* screenshot_20261130_141009 simplify baseplate by removing noise (the angled connector stays, but is in addition to the plain cross; this removes the artifact holes (left of gun) that happen via over-modelling)
* screenshot_20261130_141035 simplify pillar's base blocks (not details, just a block)
* screenshot_20261130_141053 structures were extracted differently (left and right pillar), use one simpl pillar: the wedge goes from upper deck to pillar base box, no extra corner angled piece; this may raise the base boxs' upper coordinate a bit, but that is fine.
*screenshot_20261130_141100 this is the deck from below => we see the artifacts from not modelling as one cross plus triangular connectors; also, the amount of extra boxes everywhere is seen, simplify the pillars and the elements that are not explicitly design elements (like the voxelation artifacts right of the RMB/LMB hud key grid)
* screenshot_20261130_141124 roofs, same story as always: they are not extracted symmetrical; should be one frustum, the inside corner details may stay as three boxes (lowest flat, middle taller, chimney-like upper)
* screenshot_20261130_141146 example for superfluous outer assymetric (as in: the other village's houses don't have it) detail
* screenshot_20261130_141223 vehicle pad shall get one one-piece ramp; outer ridge can stay with some small details (like the three teeth), but not all voxelization.
* screenshot_20261130_141241 main base fence shall have uniform thickness
* screenshot_20261130_141249 inner base modelling shall be minimized/re-imagined: one room on the lower floor with one tunnel below the flag stand (ramp down, straight across, ramp up to other room, ramp hole is in the center of the room)
* screenshot_20261130_141726 upper base has an entry on the more sloped part; one room inside with square hole to drop down to lower room central near the wall furthest away from the flag
* screenshot_20261130_141751 across the entry, there is a "window", height shall be such that l/m/h suits can shoot straight out, even back-mounted weapons (heavy weapon slot, utility arm as weapon slot). but not be tall enough to fly in/out.
* here is a reference screenshot: screenshots/kata_t2.png (note that the sloped window is too small for an entry in the original and that the internal rooms are different in the original, but this is a re-imagination, not a faithful rebuild)