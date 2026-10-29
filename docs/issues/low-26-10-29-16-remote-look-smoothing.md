# Remote look steps at the snapshot rate on a joined client

Area: client, render
Where: `src/unbound/client/game_client.cpp` (`applyCarriedRemotes`)

A joined client carries each remote's look from the newest snapshot (20 Hz), so a fast flick of another player's view reads as a few steps of head, gun and laser. Done when the remote look is smoothed between snapshots, or the steps are accepted after playtest.
