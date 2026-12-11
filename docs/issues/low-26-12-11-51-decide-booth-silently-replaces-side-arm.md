# Decide: Should a small-weapon booth warn before it replaces a side arm?
Area: tutorial
Where: the tutorial armory's booth grant (`src/unbound/tutorial/`), `sanitizeLoadout`

A medium-suit player in the tutorial armory whose loadout holds a side arm in position 2 steps on a small-weapon booth: the booth's weapon replaces that side arm with no refusal and no message, so the side arm is gone without the player noticing.
The booth grant puts the booth's weapon into the matching slot and keeps the loadout within the suit's capacity; a side arm in position 2 is the slot it takes. P-MOD-40 checks the shotgun case.
Options: (1) keep the silent replace; (2) show a line naming the replaced weapon; (3) refuse the booth while a side arm sits in that position.
