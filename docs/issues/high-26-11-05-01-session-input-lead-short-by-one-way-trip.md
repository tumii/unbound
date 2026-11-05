# A joined client's inputs land late above about 50 ms round trip

Area: netcode
Where: `src/unbound/app/session.cpp` (the client lead: `target_ns` set from the Welcome's tick plus `lead_ticks`, advanced one tick per loop, floored at each snapshot's tick plus `lead_ticks`), the lead rule (`ceil(rtt/2) + margin`), `GameServer::queueControls` (drops controls tagged at or before its current tick)

From code reading, not measured (medium-high confidence): the client stamps inputs from the newest snapshot's tick, which is already one downlink trip old when it arrives, plus a lead of half the round trip plus 2 ticks; the input then needs one uplink trip. So an input is on time only while the lead exceeds the whole round trip. Above roughly 40 to 50 ms round trip most inputs are dropped as late, and above about 80 to 100 ms a real client's agent may not respond at all (the server's held controls hide it while some inputs land). LAN play is unaffected. The stress client had exactly this failure (agents frozen at 100 ms) and now stamps from the estimated server present (snapshot tick plus half the smoothed round trip plus the lead); the session still uses the old rule. Related but distinct: 26-07-06-00 item (b), steering the lead by the late counter.

Done when a joined client behind a 100 ms round trip (`k_simulated_ping_ms` or OS netem) shows the server's late-controls counter near zero, by a corrected rule shared with the stress client, or when a measurement shows the shortfall does not occur.
