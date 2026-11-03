# The blade's display name is the slot's name

Area: common/weapon
Where: `unbound/common/weapon/weapons.hpp` (`k_melee` row, `display_name = "Melee"`); shown by the loadout combo and card (`Melee: Melee`), the tutorial booth label and the info page

Next to "Shock Lance" and "Speed Lance" the blade reads as a category or a missing name: the loadout card heads its block "Melee: Melee" and the melee booth row reads SPEED LANCE / MELEE / SHOCK LANCE.
A display name of its own (for example "Blade") fixes every list at once; the config token `melee` can stay.

Done when the blade has a weapon name distinct from the slot's.
