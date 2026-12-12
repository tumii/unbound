# Receiver loadout cache untestable, and reconnect loadouts may meet a stale reliable mark

Area: net
Where: `tests/stress/stress_client.hpp` (`m_agent_loadouts`), `tests/stress/stress_client.cpp` and `src/unbound/session/client_session.cpp` (the same cache rule copied in both, `restore_loadouts`), the session's reconnect reset of the reliable receiver in the Welcome case

Done when each item holds.

- [ ] (a) The receivers' loadout cache (a cached agent's loadout applied to a rebuilt client after a Welcome that lacks it; the Welcome's own loadout winning when it holds the agent) has no test: `StressClient` exposes only `metrics()`, and the session cache is a local of `runClientThread`. A small public client-side type (for example `AgentLoadoutCache` with `record(rows)`, `adopt(GameClient&, WorldState const&)`, `clear()`) used by both receivers would remove the copy and let a tester pin the rule with a real `GameClient`.
- [ ] (c) The stress client has no state accessor, so net-21's two receiver cases (remotes held after a same-generation respawn Welcome; only the own agent after a map-change Welcome until the first snapshot) are untested; the session's same-session merge and reliable restart have no public seam either. The seam in (a) would cover the merge as well.
