# Fix flag banner, patch and wall clipping

Area: render-3d
Where: flag banner mesh, nameplate, viewer suit; flag patch; flag collision body (40 mm pole), flag render

Flag rendering. Done when each item below is fixed.

- [ ] (a) [flag banner mesh, nameplate, viewer suit] (1) The banner is a quad skewered down its middle by the pole, so a stand reads as a road sign. (2) The nameplate is drawn across the banner with no halo. (3) The viewer suit shows four or five hues (mauve body, brown spheres, yellow box, cyan disc, blue plate) with no faction reading, against the three-colour rule in `guidance/unbound - artwork prompt draft.md`, and class silhouette is not legible from behind. (4) The arm-slot bar for 'Flag' is orange under a blue flag.
- [ ] (b) [flag patch] The 5 % patch is reached by clipping at the top edge: it reads as a blue slab, not a flag; the pole and patch do not read as one object; at +30 degrees the patch is 12 % across the centre-right.
- [ ] (c) [flag collision body (40 mm pole), flag render] A flag resting against a wall clips its cloth into the wall because the collision body is the 40 mm pole. Make the cloth collide or lay it out away from the wall.
