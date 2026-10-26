# Tutorial map: leftovers from review and art critique

Area: maps/tutorial
Where: `maps/tutorial_source/gen_tutorial.py` (`terrain_m`, `valley_blend`, `hill_z`, `smooth_foot_distance`), `src/unbound/tutorial/map_test.cc`

- (a) Terrain steps the generator leaves, which read as sheer walls with stretched grid lines:
  - the start belt's south bank (~19 m over 4 m, x -270..-26);
  - C's mesa where the valley stops at y = -60: up to ~20 m between y -58 and -60 for x 48..62 (x 52: 19.3 m, x 54: 20.5 m) and ~25 m at x 14..22, because `hill_z` jumps its y-weight at |y| = 60 and the valley's east end eases inward from x 44 (a naive south seam blend like the north one made a 22 m step);
  - the East site's north edge, ~7.7 m from y 24 to 26 at x 60..62 (the site override stops at |y| = 24 where the wider B knoll reaches);
  - the belt's east edge, ~3.6-3.9 m from x -26 to -24 at y 10..14, where the smoothed volcano foot ends before the belt;
  - the strip shoulder at x 14..16 steps 12-37 m laterally between y 6 and 8 (the sheer 2D wall meets the eased shoulder in a corner).
  Off the leg C ski line (x ~40). Developer's call: clean region/structure walls, softer banks, or a south seam.
- (c) Stopper segments: bright seams still show between yawed boxes on pillar C (scene viewer `cd_band`); the 0.15 m `STOPPER_OVERLAP` leaves ~3 cm end faces on the outer side and the end segments run 0.15 m past their clock limits.
- (g) Taste (art critic): C's hill is a boxy mesa; the roof rests only on room 4; a 1 m groove between the ceilings of rooms 1 and 2; the volcano's narrow top reads like a chimney and a soft ridge stays on its south-east face; the valley's ends are near-vertical, so it reads as a corridor.

Done when each item is fixed or consciously dropped.
