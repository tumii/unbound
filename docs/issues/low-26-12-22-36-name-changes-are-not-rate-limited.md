# A joiner can make the host send to everybody by changing its name every tick

Area: server
Where: `src/unbound/server/game_host.cpp` (the `k_player_info` case of `handleDatagram`)

`k_player_info` has no rate limit. A client that alternates its name changes the roster, or the spectator list when it never spawned, on every tick, and each change sends the whole list (up to about 1 KB) to every live joiner, into the recording and into the delay ring. By reading.
Done when a joiner's identity is taken at most once in a short while, with a test, or lists go out at a bounded rate.
