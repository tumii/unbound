# After a lost session a player cannot pick its old team again

Area: netcode, join funnel
Where: `src/unbound/shell/funnel.cpp` (`pickTeam`), `src/unbound/session/client_session.cpp` (`runClientThread`, the adopted Welcome of a reconnect), `src/unbound/server/game_host.cpp` (`placeSpawnRequest`), `src/unbound/net/host_tag_session_test.cc`

By reading, not reproduced. A host that restarts on its port, a client whose address changes, and an outage longer than `k_client_timeout_ticks` (5 s) all end in a new joiner on the host: no agent id and no team pick. The client reconnects by itself, but it does not repeat its team pick, and on the same map and mode its funnel still holds the old team.
In a mode with teams the host then answers every spawn request with "pick a team first" and builds no body. Picking the same team again does not help in a mode without roles (tdm): `pickTeam` returns before it sends a request when the funnel already holds that team. The player has to pick the other team or Auto first. In a mode with roles the role pick sends the team again, so there the way back is to pick the team and the role once more.
No test covers this: `AClientFollowsAHostThatRestartsOnItsPort` and `AClientWhoseAddressChangesGetsItsHostBack` end once the client takes new snapshots, and no header says how a player gets its body back.
Done when a player who reconnects as a new joiner in a mode with teams gets a body with its old team (the client repeats the pick, or the funnel returns to the team step), the header says which, and a test on the real client thread sees the client's own body again after a host restart and after an address change.
