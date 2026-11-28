# Medium side arm: the right arm fills the first-person view looking down

Area: animation
Where: `unbound/modelling/suit/hold_table.hpp` (medium `k_side_arm` keys -45 and -60: key -60 grip.right 252 mm, forward 582 mm)

- [ ] (a) Looking down at -45 and -60 with a side arm (pistol, revolver, wrist crossbow), the medium's right arm fills about a fifth of the lower right of the first-person view; the gun shows top-down about 260 px right of the crosshair at 720p with its grip upright, so it does not read as pointing where the player aims. The light at the same pitches shows a small gun in the bottom-right corner and almost no arm. From the third-person front the gun swings about 220 mm out to the hip between -30 and -60. Scene viewer: `--suit medium --suit-model mesh --weapons sword,pistol --slot 1 --do look:0,-60@0 --camera first --at 600` (art critic, should-fix; the rows follow the plan).
Done when the medium's low-look side-arm view reads like the light's (small gun low on the right edge, forearm mostly off-screen) without breaking the hold rules.
