# A delayed-stream key can be too big to send on a large server

Area: server
Where: `src/unbound/server/delay_ring.hpp` (`DelayRing::observe`), `src/unbound/net/delay_stream.hpp` (`k_max_delay_batch_bytes`)

The ring never cuts a batch's world or a key's convergent messages. Alone they can pass `k_max_delay_batch_bytes`, and such a datagram cannot be sent; the next key is likely too big as well, so a delayed spectator would have no picture. At 32 players the measured largest batch (14.7 KB) plus full stats, roster and markers is about 45 of 75.8 KB. At `k_max_players_limit` (128) a rough upper estimate is 98 KB. Stats rows of players who left stay until the map changes, so their number does not follow the player count (at most 255). Every shipped config has `max_players = 32`.
Done when it is measured at 128 players and, if needed, an oversized key goes out in several payloads or the group leaves out rows of departed players.
