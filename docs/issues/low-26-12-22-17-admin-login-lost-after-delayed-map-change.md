# `/admin` may be lost when the map changed during the delay

Area: network
Where: `src/unbound/session/client_session.cpp` (the re-Hello while `awaiting_map_welcome`)

By reading, not reproduced: when the map changed while a watcher was delayed, turning live drops the client until the Welcome comes. `last_hello` still holds the time of the first handshake, so the re-Hello goes out at once if the Welcome is not in the same receive batch, for example after a lost packet. The host answers that Hello by restarting the stream and clears `is_admin`, so an admin without an agent id is delayed again and must log in again.
Done when the first re-Hello of a map wait comes 500 ms after the wait began, with a test that holds the Welcome back.
