# A fast round passes ground between two open end points

Area: physics
Where: `src/unbound/physics/projectile.cpp`

Terrain is judged where a tick's path ends and, for a fast round, at points between, so a hilltop, a floor or a ceiling thinner than the stretch between two open points is passed. Of 12,000 rail slugs each started near regions on `ubd_skatepark` and `ubd_cave`, 215 ticks run through rock that the older sweep met or cut short in 201 cases; all 215 enter through a floor, a hilltop or a ceiling, none through a wall. Slugs fly up to 50 m in a tick, bullets 8.3 m. On five maps 326 of the slug ticks and 77 of the bullet ticks hold more than 20 mm of rock (498 and 120 with the older sweep).
Done when a round's path meets terrain exactly, with a slug through a hilltop and a thin floor as tests.
