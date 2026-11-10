# A tdm joiner spawns only after a team request and a later spawn request (undocumented)

Area: session/net
Where: `session/client_session.hpp` `runClientThread` (the RespawnRequest route); host-side spawn handling in `server/game_host`

Tests that need a joined body in tdm (`session/poll_session_smoke_test.cc`, `session/client_session_test.cc`) only get one after sending a team request and then a spawn request after the connection is up; a spawn request sent with or before the team request does nothing. No header states this order, so the tests depend on observed behaviour. Also untested for the same reason: the client header's promise that a reconnect publishes an empty poll (no public seam forces a reconnect).
Done when the join and spawn order is documented in the session or host header (or the host accepts the earlier request) and a test pins it.
