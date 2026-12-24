# A client that waits for a new map ignores the snapshots of a restarted host

Area: session, netcode
Where: `src/unbound/session/client_session.cpp` (the `k_welcome` case, where `snapshot_intake` is cleared)

The intake is cleared only when the Welcome ends a declared outage or carries another map generation.
If the host restarts while the client waits for a new map, and the new host's generation equals the one the client held, neither holds.
The intake then keeps the old host's newest tick and drops every snapshot below it, so remote players stand still until the new host's clock has passed the old one.
Found by reading; not reproduced.
The likely fix is to clear it whenever the adopted Welcome brought a new stream epoch.
Done when a client takes the snapshots of a restarted host in this case, with a test.
