# Speed lance rings are hard to read

Area: render-3d
Where: `src/unbound/animation/speed_lance_pose.hpp` (ring placement and sizes), `src/unbound/render/entity_effects.cpp` (`addSpeedLance`, ring colour from `eyeOrbColor`)

The rings tell wielder and target which suit a hit would one-shot; in the scene viewer they fail at the distances that matter.

- [ ] (a) At 20 m the shaft is a 1 px grey line and a lit band 2-3 cyan pixels; one lit band and two are hard to tell apart and unlit bands vanish. At 40 m the shaft breaks into dashes (sub-pixel aliasing, pops in motion) and the bands are a dot or gone; the name label is larger than the lance.
- [ ] (b) The lit colour scales the player colour like the eye orb, which glows not at all for black, so a very dark player colour or enemy override never visibly lights the bands.
- [ ] (c) In first person the three unlit bands merge into one dark collar behind the taper; whether one lit band reads apart from two is judged in P-WPN-51.
- [ ] (d) Unlit bands render near-black (10,10,10) rather than a dark shade of the player colour (taste).

Done when each item is fixed or accepted.
