# A shockwave part leaving a wall just before a joint meets the next solid's edge

Area: physics
Where: `src/unbound/physics/touched_solids.cpp`

The rule for leaving a face looks ahead by a length that is 0 for a point, so the edge of the next flush solid counts as touched. A part that leaves the wall at more than 0.01 of its path is, by its distance before the joint:
- more than 1 and up to about 1.7 mm: turned back (measured at 1.6 mm: 41 of 41 parts, pipes and boxes; needs a joint at a fractional coordinate);
- exactly 1 mm, also at whole coordinates: thrown off nearly square to the wall (by arithmetic);
- 0.5 mm: deflected by about 50 degrees (by arithmetic).
That is about 0.3 % of the crossings by parts that leave the wall. A look ahead of 2 mm for points is no fix: inside a real step's end face a pipe answers with its bore's normal, and a narrower pipe could be passed.
Done when a point passes a flush joint from 0 to 2 mm before it, and a 50 mm step still stops it, as tests.
