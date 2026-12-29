# Map changes in quick succession leave replay files without a world

Area: network, replay
Where: `src/unbound/session/client_session.cpp` (`begin_replay_map`)

On the live path a new map name begins a recording file at once, before a world of that map exists. Two map changes in one tick left a joined recording client with three files that `ReplayReader` refuses ("replay has no world"); measured with a spectator delay of 0. The same happens when a second change falls between the end of a delay and the Welcome. A late Welcome of the old world, adopted after the new map's session info, does it too: it closes the new map's file before a world is in it and begins a second file of the old map, and the new world's Welcome begins a second one of the new map. When the Welcome comes before its session info, the new map's file opens with the old map's session info until the new one arrives (by reading, not reproduced); the replay takes its map from the file header, so it draws the right one. The delayed path begins its file with the first world (`owed_replay_map`).
Done when the live path does the same and a test with two changes in one tick finds only readable files.
