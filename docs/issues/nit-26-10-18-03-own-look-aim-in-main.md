# Debug spectate aim helper lives untested in main.cpp

Area: app
Where: `src/unbound/app/main.cpp` `ownLookAim` and its gate in the frame pump

The body's aim in debug spectate (following another agent, full route) comes from `ownLookAim`, a heightfield ray pick that restates `crosshairPick`'s pick-or-far-point rule inside `main.cpp`, which is minimal orchestration by intent; it brought `render:camera3d`, `render:heightfield_pick` and `kinematics:weapon_pose` into `app:main` and has no test. Done when the pick lives beside `crosshairPick` (one rule, tested) and `main.cpp` only calls it.

- [ ] (a) Move and test the pick; drop the three deps from `app:main` if nothing else needs them.
- [ ] (b) In a third-person follow the aim runs along the eye ray, while normal third-person play aims at the chase camera's crosshair point: a small parallax difference. Decide whether debug spectate should match play exactly.
- [ ] (c) `main.cpp` restates `debug_spectate && mode != k_follow` for the `aimWorldPosition` fly flag instead of reading the frame's flag.
