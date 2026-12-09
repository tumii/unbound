# Join funnel: spawner id, spawn refusal and duel entry pick

Area: netcode
Where: GameHost join funnel; src/unbound/server/game_host.cpp k_spawn_request handler; duel promotion (selectSpawn, promoteFromQueue)

Join funnel: spawner id, spawn refusal and duel entry pick. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Never-spawned joiner cannot become a server-side spectator: A joining client has no agent id until its first spawn request, so F8 before that is local only (free-fly camera; the host holds no spectator record) and the host's spectator list misses a player who never spawned. Mint the id at connect rather than at first spawn.
- [ ] (b) Spectator spawn request is answered by a Welcome that looks like success: The `k_spawn_request` handler sends `encodeWelcome(...)` unconditionally, so a request that `resetAgent` no-ops (sender still on `k_spectator_team`) is answered like one that built a body; the client cannot tell refused from accepted. Add a typed refusal when the message set is next touched.
- [ ] (c) Duel entrant with no spawn pick on record stays bodiless: A promotion replays the entrant's last pick through `selectSpawn`. An entrant with NO pick on record is left bodiless, so a duelist must pick a spawn once during warmup to enter the round. Make the join funnel guarantee that pick. Decided: the server auto-selects a default spawn in the entrant's team zone.
