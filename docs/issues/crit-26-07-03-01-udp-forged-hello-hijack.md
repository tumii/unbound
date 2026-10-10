# Forged Hello can still displace the served UDP peer

Area: netcode
Where: src/unbound/net/udp_channel.cpp `UdpChannel::setLatchFilter`, game_host.cpp

Only a Hello-typed datagram can latch the served peer (`setLatchFilter` with `MessageType::k_hello`), but a forged Hello from any address still displaces the real peer, so a network attacker can take over a session. The full fix is a per-session token carried in every datagram and checked server-side. Done when a datagram without the valid token cannot latch or displace the peer, with a regression test next to `StrangerDatagramsCannotStealTheSession`.
