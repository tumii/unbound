# Role scoring doc leftovers

Severity: nit
Area: rules/net

- [ ] (d) The Tab score drops the role points between a map summary and the next `resetWorld` (the map table is emptied, `stats()` is not): `GameServer::scoreboardScore` reads `matchStats().map.rows`. Decided: empty the map table at `resetWorld` instead of at summary time, if nothing relies on the early clear.
