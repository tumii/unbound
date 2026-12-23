# A round sliding along one solid can be led into another it touches

Area: physics
Where: `src/unbound/physics/touched_solids.cpp` `touchedSolids`

`motion_mm` heeds only `slides`, the faces the motion leads into. A face the motion only runs along is in `rests`: sliding along another face can lead the round into it, and the sweep leaves that solid out. Agents heed both lists (`body_contacts.cpp`). By reading, not reproduced.
Done when a round in a corner of a wall and a sloped ceiling stays out of both, as a test, or a trial shows that it cannot happen.
