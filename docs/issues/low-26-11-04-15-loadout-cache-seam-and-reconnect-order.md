# Receiver loadout cache untestable, and reconnect loadouts may meet a stale reliable mark

Area: net
Where: `tests/stress/stress_client.hpp` (`m_agent_loadouts`), `tests/stress/stress_client.cpp` and `src/unbound/app/session.cpp` (the same cache rule copied in both, `restore_loadouts`), the session's reconnect reset of the reliable receiver in the Welcome case

Done when each item holds.

- [ ] (a) The receivers' loadout cache (a cached agent's loadout applied to a rebuilt client after a Welcome that lacks it; the Welcome's own loadout winning when it holds the agent) has no test: `StressClient` exposes only `metrics()`, and the session cache is a local of `runClientThread`. A small public client-side type (for example `AgentLoadoutCache` with `record(rows)`, `adopt(GameClient&, WorldState const&)`, `clear()`) used by both receivers would remove the copy and let a tester pin the rule with a real `GameClient`.
- [ ] (b) On a reconnect the session resets its reliable receiver only when it processes the Welcome. Reliable loadout messages that arrive before that Welcome meet the old delivered mark; if they are acked as duplicates the host does not resend them. Masked today because the reliable drain trails the plain Welcome and the Welcome still carries every loadout; once the Welcome no longer carries remote loadouts, a lost or late reconnect Welcome could lose remote loadouts until the next change. Check whether `ReliableStream` acks rejected duplicates before the Welcome shrinks.
