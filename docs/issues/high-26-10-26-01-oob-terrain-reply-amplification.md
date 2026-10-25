# Out-of-band terrain query is a reflection amplifier

Area: net, server
Where: `src/unbound/app/session.cpp` (the out-of-band responders built from `encodeOverviewTerrain`, host and dedicated server); `UdpChannel` query responders

A 1-byte, spoofable `k_overview_terrain_request` makes the server send about 16 KB (now as fragments) to the claimed source address, without any token round trip: a reflection/amplification vector once v0 is reachable from the open Internet.

Done when out-of-band queries are answered only after a token round trip with the source address, or the reply to an unverified source is capped near the request size.
