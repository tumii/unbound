# Dumb-fire latch edge cases on respawn and same-tick switch

Area: weapons
Where: V-latch handling in the input mapper / session

Holding V through a respawn onto the large slot latches it off. A V press on the same tick as a weapon switch in toggle mode both toggles the small laser and flips the latch. Done when each case has defined behaviour and a test.

Decided: (1) the latch flips only on a fresh press; (2) a press applies only to the slot that is current after the switch.
