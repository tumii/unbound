# Chaingun barrels one flat colour; spin check unfalsifiable

Area: render-3d
Where: weapons_c_chaingun_l.sh; chaingun barrel parts

Barrels are one flat colour with rounded caps; a darker muzzle face or ring and a value break from the body would make them read on lit terrain. The L's two 4-barrel clusters read as one blob. `weapons_c_chaingun_l.sh` samples the 4-barrel ring 90 degrees apart, which is its own image, so the spin check there is unfalsifiable; sample at an angle that distinguishes spin.
