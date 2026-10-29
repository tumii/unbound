# Remote ski dish, ski lock and attach visuals on a joined client

Area: client, render
Where: `src/unbound/client/game_client.hpp` (`presentation()`)

On a joined client other agents' ski and support values come from neutral-input prediction, so their ski dish, ski lock and attach visuals may not show. Done when a joiner sees a remote's ski dish, wall lock and attach as the host does (check first whether they show at all).
