# Melee and grenade usable as equip slot or direct-use

Area: weapons
Where: current_slot, input binding (E/F keys), arm slot

Both melee and grenade slots should be usable as equipment slots (press the slot button, weapon is on hand, fire triggers the attack) or as direct-use (press means attack without unequipping the current main), differentiated by button. Today: slot 0 + fire swings; E swings directly; F throws directly; the arm is equippable (`InventorySlot::k_arm`) only when it holds a weapon (`ArmItem::k_weapon`), never with a grenade. Needs the arm slot equippable for the grenade too with direct-use keys E/F unchanged; which buttons and the HUD reading are the developer's to specify.

Decided (plan-sized): E and F stay direct-use; the slot key equips the melee or grenade, and the HUD frames the arm row like a held weapon. Needs a plan.
