# Carrier-pair scene scripts do not show the poses they name

Area: tools/scene viewer
Where: tools/scene_viewer/scenes/pairs_a_rest_fold.sh, tools/scene_viewer/scenes/pairs_b_keys.sh

The light starts with slot 1 drawn and the medium with slot 2, so the opening `switch:1@0` / `switch:2@0` does nothing: `pairs_a` "rest" is not every gun stowed (the suit holds its largest gun; light rest and folded frames are byte-identical), and the light hand-over in `pairs_b` is the idle aim pose, not the key.

- [ ] Start every scene from the melee slot (`switch:0@0`, settle, then switch), as the art critic's extra batch did; shoot keys on 10 ms ticks either side of the 75 ms key.
