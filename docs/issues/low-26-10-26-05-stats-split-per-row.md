# k_stats is one message for all rows

Area: net
Where: `src/unbound/net/messages.hpp` `MessageType::k_stats`

`k_stats` carries every agent's scoreboard row in one unreliable message; at 64 players it fragments and a single lost fragment loses the whole scoreboard update.

Done when stats travel per row (or in batches that fit one datagram).
