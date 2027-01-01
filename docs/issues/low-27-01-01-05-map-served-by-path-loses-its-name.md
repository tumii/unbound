# A map served from a path outside maps/ gets a name its clients cannot open

Area: network
Where: `src/unbound/server/game_host.cpp` (`GameHost::changeMap`), `src/unbound/session/host_session.cpp` (`local_map_name`), `src/unbound/net/messages.cpp` (`k_max_map_name_bytes`)

Only a server config whose `map_path` is a path ending in `.map.ubd` gets there; a stem always gives `maps/<stem>.map.ubd` on both sides.
- A rebuild on the same map (`/mode`, `/restart`) announces `maps/<stem>.map.ubd` instead of the path. Seen with a throwaway harness test: the client, which has the file, leaves with "cannot load the server's map". If `maps/` holds another file of that stem, the client loads that one without a word (by reading).
- A name over 64 bytes is cut on the wire. Seen the same way: the client leaves at the join, and the box names a cut-off path.

Done when a rebuild on the same map keeps the announced name, on the host's own window too, and a host with a name over the wire limit refuses to start or warns.
