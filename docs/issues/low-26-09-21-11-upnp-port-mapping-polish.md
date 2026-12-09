# UPnP port-mapping release on exit

Area: netcode
Where: src/unbound/session/host_port_mapping.cpp, hpp; the `--serve` entry point

Done when the item below is fixed, or recorded as a decision where it says developer call.

- [ ] (b) Ctrl-C on `--serve` does not release the UPnP mapping (no signal handler anywhere in the repo); the lease (3600 s) ends it. Developer call: add a SIGINT/SIGTERM (and Windows console-ctrl) handler that stops the server cleanly so `HostPortMapping` releases the mapping, or accept the lease expiry. Recommendation: the handler, in a small plan, since there is no signal handling anywhere yet. Decided: add the SIGINT/SIGTERM (and Windows console-ctrl) handler for a clean stop that releases the mapping.
