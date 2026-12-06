# Tutorial pillar ring segments sparkle at their seams

Area: maps/render
Where: `maps/ubd_tutorial_source/gen_tutorial.py` (`pillars()`, the ring stopper segments); `src/unbound/tutorial/map_test.cc`

Dark single-pixel dots run along the vertical seams between the overlapping box segments of pillar A's ring stopper, on its outer face (art critic, generated/sv/tutorial-pillars/a_overview_ne). Likely z-fighting where neighbouring segments overlap; more visible since A's ring is 10 m tall. The ring's facets also stick out a hair past the round pillar's silhouette.

Done when the ring's outer face shows no seam sparkle at 720p from about 20 m.
Also on pillar B's tube: short faint light vertical lines on its outer face at the segment seams, seen from the south (`generated/sv/tutorial-course-tweaks/r1/b_from_south`); the tube is now taller, so more seam shows.
