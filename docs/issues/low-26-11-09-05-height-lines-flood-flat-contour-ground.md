# Height lines flood a flat surface that lies exactly on a contour level

Area: render
Where: `src/unbound/render/shaders/terrain.frag` (`contour_mask` from `lineMask(v_world_pos.z, ...)`)

Height lines are drawn every `k_contour_spacing_mm` (2 m) of world z by a screen-space line mask on z. On a flat surface whose height is exactly a contour level, every fragment counts as "on the line", so the whole surface fills with the height-line colour; the fill's edge is stair-stepped where triangles with any vertex off that level drop out. Seen on a 124 x 72 m apron at z = 0 (a brown racetrack around a hill); a player's height-line colour override would flood the same area. Maps work around it by keeping large flat areas off even metres.

Done when a flat surface at a contour level draws no more height-line colour than a gentle slope does (for example by fading the mask with the z gradient), with a scene viewer shot of a flat area at z = 0.
