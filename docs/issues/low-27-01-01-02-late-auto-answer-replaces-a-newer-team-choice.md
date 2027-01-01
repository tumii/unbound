# A late answer to an auto pick replaces a newer team choice in the client's memory

Area: network
Where: `src/unbound/session/team_memory.cpp` (`noteTeamAssigned`), called in `src/unbound/session/client_session.cpp`

By reading, not reproduced. A player picks auto-join and, before the host's `k_team_assigned` arrives (about one round trip), chooses to spectate or picks a team by name. The late answer then replaces the newer choice in `TeamMemory`, and the host sends nothing that corrects it. Play goes on as chosen, but a later rejoin repeats the auto team: a watcher is put on a team and takes a player place.
An answer to an auto pick and a move by the server use the same message, so the client cannot tell them apart today.

Done when a choice made after an auto pick is the one a rejoin repeats, with a test on `TeamMemory` or the client thread.
