# Chaingun spin trails prediction after a late first-held datagram

Area: netcode
Where: LatchedInputBuffer; server input handling for chaingun spin (control tagging); net_session_test

Done when the item below is fixed, or recorded as a decision.

- [ ] Late first-held datagram makes server spin trail client prediction: The server drops controls tagged for an already-produced tick and coasts the last ones. If the datagram carrying a press's first held tick is late, the server's spin trails the client's prediction by a tick and the client's first in-time `k_fire` is refused (`k_gate_closed`); the same after feathering. The net test needs a priming ramp for this reason. Either tolerate one tick of lag in the gate or carry the spin on the authored action. Decided (plan-sized): carry the chaingun spin state on the authored action (netcode plan).
