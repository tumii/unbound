# Session map change reads the map file twice

Area: session, shell
Where: `src/unbound/session/host_session.cpp` and `src/unbound/session/local_session.cpp` (the `ChangeMapCommand` branch of the pending-command loop)

- (c) A map change reads the map file twice (session thread and main thread); handing the session's loaded map to the render side would halve the freeze. Local play has no 3 s map-switch hold. Developer call: do the cross-thread handoff (a plan), or drop the item.

Done when (c) is fixed or dropped.
