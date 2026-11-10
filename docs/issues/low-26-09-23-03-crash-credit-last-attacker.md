# Death by being knocked into a wall/ground credits nobody ("k-ed out")

Area: server/modes
Where: last-attacker attribution in DeathEvent / GameServer

A death from being knocked into a wall or the ground is a self-kill with `k_kill_detail_crater` (the log still reads "k-ed out"); nobody gets the kill. Add last-attacker credit (re-judge against the momentum damage model).
