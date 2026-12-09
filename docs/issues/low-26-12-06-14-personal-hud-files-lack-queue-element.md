# A personal HUD file from before the queue element shows no queue line

Area: hud, config
Where: `config/game_config.hpp` default `spectator_element_14`; a user's `player.hud.cfg` (written before the `queue` element existed, element 14 empty)

The match strip no longer draws "spectating | up next"; the default spectator layout draws it as the `queue` element in `spectator_element_14`. A personal `player.hud.cfg` saved earlier has that slot empty (seen in `generated/advent/02/config/player.hud.cfg` and its `default.hud.cfg` copy), so its owner sees no queue line at all in a replay or the spectator queue. Personal sets such as `tumi.hud.cfg` and `tester.hud.cfg` are not tracked and were not updated.
Done when an existing personal HUD file gains the queue line (a migration of an empty element 14, or the line drawn by default when no layout element carries it), or the developer decides users re-save their layout.

Decided: a one-time migration fills an empty `spectator_element_14` with the default queue element.
