# Local play does not run shootout

Area: modes
Where: `src/unbound/session/local_session.cpp` (the respawn request branch: only `respawnLocalEgo`, no fighter call-ups); the hosted path is `GameHost` with `GameServer::skipFighter` and the fighter spawns at round start and as replacements

Shootout runs fully only on a hosted game (listen host and dedicated server), by the developer's decision when the mode was planned. A local `GameServer` without `GameHost` never spawns the called-up fighters at a round start or as a replacement, so a shootout started in local play stalls after its first fighter dies. Bots never respawn and never join a shootout line, so local play has nobody to fight in this mode anyway until bots can.

Done when local play either runs shootout (the host's fighter spawning in the local session, tested like the hosted path) or does not offer it.

Decided: local play does not offer shootout until bots can join a shootout line.
