# The configure panel accepts requests from any web page

Area: serve
Where: `src/unbound/serve/config_server.cpp` (`readRequest`, `ConfigServer::servePanel`)

The panel listens on loopback only, but it checks neither `Host` nor `Origin`. While it runs, a page of another origin that finds its port can send requests that need no preflight: `POST /start` (starts the game or quits the panel), `POST /configs/...` (writes config files) and `POST /editor/api/bake/<n>`. A page whose host name is re-pointed at 127.0.0.1 (DNS rebinding) counts as same-origin and can also read and save map sources, the `gen_*.py` scripts in them included. Found by reading the code, not by an attack from a browser.
Smallest fix: one check in `servePanel` before dispatch that refuses a request whose `Host` is not loopback, or whose `Origin` is present and is not the panel's own. `serve/http_test_client.hpp` sends `Host: 127.0.0.1` without a port. Done when such requests are refused by a test for `/start`, a config save, a map save and a bake, and the "Other origins" paragraph in `map_editor_api.hpp` says so.
