# A join can hang when the map changes during the handshake

Area: network
Where: `src/unbound/session/client_session.cpp` (the handshake loop)

By reading, not reproduced, and older than the spectator delay. When the handshake takes a Welcome and, after it in the same batch, the session info of a map change, `adopt_session_info` drops the client and the loop goes on. It repeats its Hello with the same nonce, which now equals the stream epoch, so `welcomeRestartsStream` rejects every further Welcome and the client never connects.
Done when a client-thread test with a map change in that batch connects.
