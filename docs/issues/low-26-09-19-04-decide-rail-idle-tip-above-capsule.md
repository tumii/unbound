# Decide: idle railgun tip sits above the capsule top; texts say it should not

Area: arms/animation
Where: idleArmWeaponTopZ, arm_e_railgun_back_idle.sh, arm_j_railgun_idle_side.sh

The cap is the held pose's top z as the design says, which leaves the idle railgun tip about 0.1 m (light), 0.3 m (medium), 0.38 m (heavy) above the capsule top, while the playtest text and the scene scripts `arm_e_railgun_back_idle.sh` / `arm_j_railgun_idle_side.sh` call a tip above the helmet wrong. Retune `idleArmWeaponTopZ` per suit or correct the three texts; a world-z cap also reads higher in the third-person view because the weapon is nearer the camera.
