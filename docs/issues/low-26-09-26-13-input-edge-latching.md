# Latch melee/reload edges; chaingun spin first-held tick

Area: netcode
Where: LatchedInputBuffer; server input handling for chaingun spin (control tagging); net_session_test

Latch melee/reload edges; chaingun spin first-held tick. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) melee_pressed and reload_pressed not latched in LatchedInputBuffer: `melee_pressed` and `reload_pressed` are not latched in `LatchedInputBuffer`, so a press between sampled ticks can be lost. Latch them like the other edges.
- [ ] (b) Late first-held datagram makes server spin trail client prediction: The server drops controls tagged for an already-produced tick and coasts the last ones. If the datagram carrying a press's first held tick is late, the server's spin trails the client's prediction by a tick and the client's first in-time `k_fire` is refused (`k_gate_closed`); the same after feathering. The net test needs a priming ramp for this reason. Either tolerate one tick of lag in the gate or carry the spin on the authored action.
