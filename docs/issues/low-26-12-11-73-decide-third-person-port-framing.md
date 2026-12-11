# Decide: Should the third-person ports keep the body in frame looking up and clear of the HUD corner panels?
Area: render-3d, config
Where: `src/unbound/config/game_config.hpp` `third_1_distance_m`, `third_1_height_m`, `third_2_distance_m`, `third_2_height_m`, `third_2_side_m` (port 3 mirrored); `src/unbound/shell/cameras.hpp` `thirdPortRig`

A player in third person who looks up 45 degrees on port 1 loses their own suit off the bottom of the screen; a heavy on a shoulder port (2 or 3) has part of its body under the HUD's corner panels.
Port 1 sits 3.0 m back and 0.6 m above the head with no side offset; port 2 sits 2.5 m back, 0.2 m below the head and 1.0 m to the side, port 3 mirrored. The rig keeps these offsets in the look frame, so a steep look up moves the body out of the frame.
Options: (1) keep the ports as they are; (2) lower the camera as the look rises (or shorten the arm), so the body stays in frame up to 45 degrees; (3) for the heavy, a wider side offset on ports 2 and 3, so its body clears the corner panels. Judged at P-REN-18.
