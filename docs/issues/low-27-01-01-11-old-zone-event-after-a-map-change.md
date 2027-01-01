# A resent event can name a zone of the old map after a map change

Area: session
Where: `src/unbound/session/client_session.cpp` (`adopt_session_info`, the `k_match_event` case)

`GameHost::changeMap` sends the session info once as a plain datagram and once on the reliable stream. A side base event of the old map that was lost and is resent can arrive after the plain one has emptied the event ring. It is pushed with the old map's zone index, and the reliable session info then names the map already announced, so nothing drops it. The line names a zone of the new map until it expires (up to 15 s).

Near it, in the host and in local play: two `/map` commands in one poll publish the old events and owners once under the first new map's name, for the length of the second load (`host_session.cpp`, `local_session.cpp`, where `world_rebuilt` is handled).

Done when no event of the old map's stream reaches the match view after the map change, with a test that delays one.
