# Config server sends each response with one unchecked send()

Area: serve
Where: `src/unbound/serve/config_server.cpp` `respond`

`respond()` writes header and body with a single `send()` and ignores its return value. On a blocking Linux loopback socket this normally queues everything, but a signal or a Windows partial send would cut a large body short: the page HTML and now the model viewer's PNG. Done when `respond` loops until every byte is sent or the socket fails.
