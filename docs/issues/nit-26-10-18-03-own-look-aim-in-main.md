# Debug spectate aim: eye ray versus the chase camera's crosshair

Area: app
Where: `src/unbound/app/own_look_aim.hpp` `ownLookAim`, called from the frame pump in `src/unbound/app/main.cpp`

The body's aim in debug spectate (following another agent, full route) comes from `ownLookAim`, the player's own first-person eye ray picked against the heightfield.

- [ ] (b) In a third-person follow the aim runs along the eye ray, while normal third-person play aims at the chase camera's crosshair point: a small parallax difference. Decide whether debug spectate should match play exactly.
