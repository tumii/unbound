# A server can overflow the client's arithmetic with a pong stamp or a world tick

Area: net, session
Where: `src/unbound/session/client_session.cpp` (`k_pong` case; `k_welcome` case, `target_ns`; `target_ns` after the handshake), `src/unbound/client/input_lead.cpp` (`anchoredLeadTargetNs`), `src/unbound/net/messages.cpp` (`decodePong`, `decodeWelcomeWorld`, `readSnapshotPartHeader`)

`decodePong` returns any 64-bit value, and the client subtracts it from its own clock.
The tick of a Welcome's world and the tick of a snapshot have no upper bound, and the client adds its lead to them.
A server that sends extreme values causes a signed overflow, which is undefined behaviour; an honest one never does.
Found by reading; not reproduced.
`decodeGameEvents` and `decodeRoundListing` show the check: a time outside [0, 2^62] ns throws, and the client drops the datagram.
Done when a pong stamp and the ticks of a Welcome and of a snapshot part outside that range are refused, with decoder tests at the bounds.
