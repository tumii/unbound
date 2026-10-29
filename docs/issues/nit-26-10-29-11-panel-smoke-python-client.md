# Panel quit smoke test talks HTTP through host python3

Area: app, tests
Where: `src/unbound/app/panel_quit_smoke_test.cc` (`post`)

The smoke test sends its POSTs through `platform::runAndWait("/usr/bin/env", {"python3", ...})`, because `app` cannot see `platform:socket_os`. It depends on the host's python3, skips silently where python3 is missing, and `urllib` honours `http_proxy`, so a run with proxy variables set sends the loopback request to the proxy. The inherited-socket regression is also guarded hermetically by `platform` `socket_test`. Done when `config_server_test.cc`'s `httpRequest` is a `testonly` target in `serve` that `app` can see, the smoke test uses it, and the skip is gone.
