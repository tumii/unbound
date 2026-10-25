# LoopbackLink has no MTU or fragment loss

Area: net, testing
Where: `src/unbound/net/loopback_link.hpp` `LoopbackLink`

Only `UdpChannel` fragments; the headless session tests run over `LoopbackLink`, which delivers payloads of any size whole, so they never see fragmentation or the loss of one fragment.

Done when `LoopbackLink` can enforce a datagram size and drop individual fragments, and a session test runs through it.
