# Remote rounds meet the old map's walls when a map change's Welcome overtakes its session info

Area: session, netcode
Where: `src/unbound/session/client_session.cpp` (the `world_goes_on` branch of the `k_welcome` case)

The plain copy of a new map's Welcome can be adopted before the session info that names the map.
Until that arrives, the reconstructor steps the new world's remote rounds against the old map.
A round that hits or bounces off old geometry in that time is missing or flies a wrong path until its end event; the second Welcome keeps it.
It needs a lost or reordered packet at a map change. Found by reading; not reproduced.
Done when no remote round is stepped against a map other than its own.
