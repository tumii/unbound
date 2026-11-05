# A mine-layer's go-live pouch is trimmed by its live warmup deployables

Area: server, rules
Where: `src/unbound/server/game_host.cpp` `GameHost::respawnForLive`; `src/unbound/rules/match.cpp` warmup -> live edge (emits `RefillPouches`, not `ClearDeployables`); `GameServer::resetAgent` trims the new pouch by the owner's live mines and marker turrets

From the reviewer (medium confidence): going live from warmup respawns every body with a fresh pouch, but deployables placed in warmup stay, and `resetAgent` takes them off the new pouch. A player who laid mines or turrets in warmup therefore starts the live phase short of a full arm pouch, and their warmup mines stay on the map into live. Clearing deployables at go-live was left out of scope on purpose.

Decide: clear deployables at go-live (then the pouch is full), or keep warmup deployables and accept the trimmed pouch.
