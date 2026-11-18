# Buckler emitter bead floats ahead of the knuckles early in the setup

Severity: nit
Area: render-3d

Below about a third of the buckler's setup the emitter lens (`animation/buckler_pose.hpp` `bucklerEmitter`) is a small bead hanging in the crease ahead of the knuckles, touching neither the fingers nor the wrist-laser stud, for about 80 ms (heavy, `tools/scene_viewer/scenes/buckler_b_dome.sh`, profile close-up 120-160 ms; art critic taste). Under 3 px at 4 m; visible only in a close profile or a slowed replay.

- [ ] Seat the bead on the knuckles from its first frame without hiding it from the owner until late in the setup, or accept it.
