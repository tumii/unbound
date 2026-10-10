# Fix trajectory preview beam visibility, seams and test gaps

Area: render-3d
Where: trajectory preview beam; marker beam cache, laser tie; jet effect, nameplate, first-person weapon

Trajectory preview beam. Done when each item below is fixed.

- [ ] (a) [trajectory preview beam] In third person the beam for a target straight ahead is hidden behind the ego's own body (`c_laser_*_third`), and the laser owner's colour tints the lasered target where its tube starts (`r1/c_laser_medium_first_1280x720/500.png`), which fights faction colours and a future "enemies red" override. Developer call.
- [ ] (b) [trajectory preview beam] The beam's width steps at segment joins; faint 1 px seams where tube segments meet; no wrist points the beam (left arm hangs).
- [ ] (c) [marker beam cache, laser tie] The render primitives are untested (need a GPU); the cache's "hidden part survives only within one tick" and the laser's equal-distance tie are not pinned. Pin them with pure-helper tests.
- [ ] (d) [jet effect, nameplate, first-person weapon] A ~3 m backfire dome under a heavy jetting near the ground; the ego's own nameplate over its head in third person; the first-person weapon is a flat blue slab.
