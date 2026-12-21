# The configure panel can be framed by a foreign page and stalled by a slow client

Area: serve
Where: `src/unbound/serve/config_server.cpp` (`respond`, `readRequest`, `ConfigServer::servePanel`)

Left over after the panel refuses foreign `Host` and `Origin` values, read from the code, not tried in a browser:
- No answer carries a frame header, so a foreign page can show the panel in an iframe and trick the user into clicking a start button; that click carries the panel's own Origin. Quit asks first.
- The accept loop is single-threaded. The 2 s receive timeout applies to each `recv`, not to a request, and `respond` has no send timeout, so an idle, dripping or non-reading client holds the panel. A refused map save is read up to 64 MB before its 403.
- Text answers lack `X-Content-Type-Options: nosniff`.
Done when answers forbid framing by other origins (the panel frames its own info and editor pages) and carry `nosniff`, and one request is bounded in time both ways.
