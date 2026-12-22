# Map changes in quick succession leave replay files without a world

Area: network, replay
Where: `src/unbound/session/client_session.cpp` (`begin_replay_map`)

On the live path a new map name begins a recording file at once, before a world of that map exists. Two map changes in one tick left a joined recording client with three files that `ReplayReader` refuses ("replay has no world"); measured with a spectator delay of 0. The same happens when a second change falls between the end of a delay and the Welcome. The delayed path begins its file with the first world (`owed_replay_map`).
Done when the live path does the same and a test with two changes in one tick finds only readable files.
