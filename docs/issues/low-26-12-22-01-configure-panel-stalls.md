# The configure panel can be stalled by a slow client

Area: serve
Where: `src/unbound/serve/config_server.cpp` (`respond`, `readRequest`, `ConfigServer::servePanel`)

Left over after the panel refuses foreign `Host` and `Origin` values, read from the code, not tried in a browser:
- The accept loop is single-threaded. The 2 s receive timeout applies to each `recv`, not to a request, and `respond` has no send timeout, so an idle, dripping or non-reading client holds the panel. A refused map save is read up to 64 MB before its 403.
Done when one request is bounded in time both ways.
