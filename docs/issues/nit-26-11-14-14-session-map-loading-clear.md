# Session map loading: clear on a throwing command, double map read

Area: session, shell
Where: `src/unbound/session/host_session.cpp` and `src/unbound/session/local_session.cpp` (`setMapLoading` around a `ChangeMapCommand`)

- (a) `setMapLoading(std::nullopt)` runs only when `executeHostCommand` / `execute_local_command` returns; if either can throw out of the command loop, the box would stay up. Not checked whether they can throw (they report failure through `HostCommandOutcome`).
- (b) Both hunks hold `std::get_if`'s result in a raw `ChangeMapCommand const*`; GUIDELINES prefer references or `std::optional`.
- (c) A map change reads the map file twice (session thread and main thread); handing the session's loaded map to the render side would halve the freeze. Local play has no 3 s map-switch hold.

Done when (a) is checked or guarded, and (b) and (c) are fixed or dropped.
