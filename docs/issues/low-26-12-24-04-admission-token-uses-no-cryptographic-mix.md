# The admission token is mixed with SplitMix64, not with a cryptographic hash

Area: net
Where: `src/unbound/net/udp_channel.cpp` (`tokenForAddress`)

The token of an address is a function of the host's 64-bit session secret and that address, built from SplitMix64's finaliser, which was not made to hide its key.
Every player gets the token of their own address, so somebody could try to work out the secret offline.
Whoever has it can compute the token and the host tag of any address: admission, server queries and the proof of origin on host datagrams all rest on it.
No attack was tried; the weakness is known by reading.
Done when `tokenForAddress` is a keyed hash made for this (SipHash-2-4 with a random 128-bit secret), with its published test vectors as a test. The token keeps its 8 bytes on the wire.
