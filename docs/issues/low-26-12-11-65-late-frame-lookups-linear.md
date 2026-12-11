# A late round's frame lookups are linear in frames times agents

Area: physics
Where: `src/unbound/physics/late_judge.cpp` `frameAgent`, `src/unbound/physics/world_step.cpp` (the judged catch-up's `judgedAgentsAt`)

`frameAgent` scans the frame for the tick and every later frame before `now` for the agent's id, and the judged catch-up calls it once per live agent per framed catch-up step. Each such step also copies every judged agent and runs `resolveProjectileCollisions` against the copies. The server hands in up to `k_server_history_capacity` frames every tick (`GameServer::tick`). At 16v16 the worst case is about 22k id compares and 32 agent copies per catch-up step, about 450k compares and 640 copies per late round of 20 steps, multiplied by a shotgun's pellets. This is an estimate, not measured. It costs nothing in a tick with no late round. No caller-side fix helps: the caller cannot see a round's path.

Done when the kernel looks agents up per frame by id (an index built once per call) or skips frames the round cannot reach (a broad phase), with a bench of a 32-agent server tick holding several late chaingun and shotgun rounds whose time stays under a stated share of the 10 ms tick budget.
