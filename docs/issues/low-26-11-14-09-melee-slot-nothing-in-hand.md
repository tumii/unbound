# Melee slot selected: nothing in hand in first person

Area: render
Where: first-person weapon drawing with the melee slot current (sword, speed lance, buckler)

With the melee slot selected and no swing, first person draws no weapon and no arm; with the crosshair now empty for melee, the screen has no aim cue at all. Seen by the art critic in scene-viewer shots (medium suit, flat map, `--slot 0`). The swung sword reads as a flat untextured grey bar with no hand.

Done when a selected melee weapon is visible in first person, or the bare view is accepted.
