# Protector turret chaingun damage and arm_only small-category check

Area: weapons
Where: unbound/common/weapon/protector.hpp k_protector_spec; unbound/game/loadout.hpp fitsArmSlot

Protector turret chaingun damage and arm_only small-category check. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Protector turret chaingun lost 2 hp: The protector turret's chaingun-S rounds lost 2 hp per round with the chaingun retune (developer call: re-tune the turret or accept).
- [ ] (b) arm_only small-category check untestable with one arm_only weapon: The arm slot's restored small-category check for `arm_only` rows is untestable today (the railgun is the only such row and it is small). Pin it when a second `arm_only` weapon appears.
