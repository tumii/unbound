# UPnP error hint and port-mapping release on exit

Area: netcode
Where: src/unbound/net/port_mapping.cpp; src/unbound/session/host_port_mapping.cpp, hpp

UPnP error hint and port-mapping release on exit. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) strupnperror has no text for 403; player reads "403 UnknownError": `strupnperror` has no text for 403, so the player reads "403 UnknownError"; add a one-line hint for 403/606 ("the router does not let this device open ports").
- [ ] (b) Ctrl-C on --serve does not release the UPnP mapping; renewal failures are silent: Ctrl-C on `--serve` does not release the mapping (no signal handler anywhere in the repo); the lease (3600 s) ends it. A failed renewal retries silently every 30 min with no console line.
