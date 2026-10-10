# Rating Doxygen, arm_only check and lance-vs-blade test

Area: weapons
Where: nominalShotDamage (unbound/game/damage.hpp), protector turret; arm slot small-category check for arm_only rows; weapon_pose_test

Rating Doxygen, arm_only check and lance-vs-blade test. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Protector turret chaingun lost 2 hp; nominalShotDamage is continuous: The protector turret's chaingun-S rounds lost 2 hp per round with the chaingun retune (decide whether to re-tune). `nominalShotDamage` is a continuous approximation (no `max(1, llround)`), fine for rating; say so in its Doxygen.
- [ ] (b) arm_only small-category check untestable with one arm_only weapon: The arm slot's restored small-category check for `arm_only` rows is untestable today (the railgun is the only such row and it is small). Pin it when a second `arm_only` weapon appears.
- [ ] (c) weapon_pose_test cannot tell lance from blade: `weapon_pose_test` cannot tell lance from blade while their rows share range and box. Add a discriminating assertion.
