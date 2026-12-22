# A join can hang when the Welcome comes before a session info of another map

Area: network
Where: `src/unbound/session/client_session.cpp` (the handshake loop)

By reading, not reproduced, and older than the spectator delay. When the handshake takes the Welcome before a session info that names another map, in one batch (datagrams out of order, or a map change just then), `adopt_session_info` drops the client and the loop goes on. It repeats its Hello with the same nonce, which now equals the stream epoch, so `welcomeRestartsStream` rejects every further Welcome and the client never connects.
Done when a client-thread test with that order connects.
