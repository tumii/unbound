# A forged session info opens the re-handshake window to a forged refusal

Area: network (joined client)
Code: `src/unbound/session/client_session.cpp`, `adopt_session_info` in `runClientThread`

An admitted client ignores a raw `k_join_refused` and token challenges unless it is re-handshaking (`acceptsUnauthenticatedControl`: `connection_lost` or `map_wait_hello_sent`). `k_session_info` itself is a raw, unauthenticated datagram: a forged one naming another map drops the client into the map wait, about 500 ms later its re-Hello sets `map_wait_hello_sent`, and from then on a second forged datagram (a raw refusal or a challenge) is honoured. An off-path attacker who knows the client's address and port can still end a running session, with two timed datagrams instead of one.

Closing it needs authenticated server control datagrams (for example a session nonce from the Welcome echoed by every raw control datagram), which the server-hardening plans left out of scope.
