# Weapon geometry, pose and sidearm test/doc nits

Area: weapons
Where: WeaponBoxPose::center; arm_j_railgun_idle_side; suit_geometry.hpp; heldThrowableCenter; DiscDrawRadiusTest; weaponBoxHalfExtents; entity_effects.hpp

Weapon geometry, pose and sidearm test/doc nits. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) WeaponBoxPose::center should be an affine point type: `WeaponBoxPose::center` is `Vec3<Length>` for a world position; `Vec3Point<ExactLength>` would keep the affine discipline.
- [ ] (b) Unexplained arm drop, HUD overlaps: in `arm_j_railgun_idle_side` the idle arm and railgun sit about 12 cm lower than before although the arm geometry was value-preserving (low confidence, unexplained); the larger held pistol runs under the HUD key overlay; the heavy's held railgun muzzle touches the name/health bar in front view.
- [ ] (c) Weapon model doc, test and tuning-placement gaps: (1) The hand-sphere static_assert in `suit_geometry.hpp` checks the trigger's half diagonal (49.5 mm), sufficient but not the exact 45.3 mm bound. (2) `heldThrowableCenter`'s test uses 1 ns before release. (5) `DiscDrawRadiusTest` is split between `animation/weapon_parts_test.cc` and `modelling/weapon/round_size_test.cc`. (6) Protector draw constants and `HoverMineDiscAxes` sit in `entity_effects.hpp` rather than a tuning leaf. (7) `weaponBoxHalfExtents` computes by loops at runtime (a constexpr table would do). (8) The held grenade can grow at release for a distant thrower (no pixel floor in hand).
