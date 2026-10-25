# Heavy suit: the arm launcher clips the shoulder weapon, a white line runs forward

Area: render/arms
Where: src/unbound/animation/arm_pose.hpp `armWeaponBoxPose` (heavy layout); the white line's source is unknown

Seen on the heavy with the grapple arm, also on the merge base. The raised launcher passes through the green shoulder weapon block (`generated/sv/grapple-rope/hud_heavy_1080/s/1200.png`). A white line runs from the right hand forward to the screen edge, through the HUD Speed gauge at 1920x1080 and over the rope (`hud_heavy_1080/s/700.png`, `r3/heavy_box/s/950.png`); it is not the grapple. Done when the launcher clears the shoulder weapon in every arm pose and the line is identified and either removed or documented.
