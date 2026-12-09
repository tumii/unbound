# Protector turret chaingun damage and arm_only small-category check

Area: weapons
Where: unbound/common/weapon/protector.hpp k_protector_spec; unbound/game/loadout.hpp fitsArmSlot

Protector turret chaingun damage and arm_only small-category check. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (b) arm_only small-category check untestable with one arm_only weapon: The arm slot's restored small-category check for `arm_only` rows is untestable today (the railgun is the only such row and it is small). Pin it when a second `arm_only` weapon appears.
