# The panel's loadouts selector can pick and overwrite the shipped tutorial set

Area: config, ui-panel
Where: `src/unbound/config/player_set.hpp` `k_tutorial_loadouts_name`; the panel's set list from `discoverConfigNames(dir, k_loadouts)`

"tutorial" now shows in the loadouts domain's set list, and saving there overwrites the newcomer file every new player set copies its loadouts from. Not traced through the panel's selector code.
Done when no writer that takes a hand-picked name can write the tutorial loadouts set.
