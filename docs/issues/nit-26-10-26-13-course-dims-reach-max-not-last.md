# course_dims flyFromPlatform reports the largest x, not the last x above the platform

Area: tools/course_dims
Where: `tools/course_dims/maneuvers.cpp` `flyFromPlatform` reach loop

`maneuvers.hpp` defines `reach_mm` as the x of the last flight sample at or above the platform top; the loop takes the maximum x over those samples. Both agree while x only grows along +x; they differ if a disc knock or a land-back moves the agent backwards.

Done when code and header agree (either wording or loop changed).
