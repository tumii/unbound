# Config panel page: boolean fields, 404s, advanced selector

Area: config/front-end
Where: serve/config_server.cpp field kinds; config panel server; serve/config_server GET /

Fix small faults of the config panel page and its contract; done when each item below is resolved.

- [ ] (a) In the input web editor some true/false flags render as free text; they are booleans and belong in a dropdown. Fix the field kinds in the config server.
- [ ] (b) Pre-existing: the panel 404s on `/favicon.ico` and `/crosshairs/default` when the config dir has no crosshair file.
- [ ] (c) The `GET /` page contract does not name the CSS selector that hides advanced rows, so the page test checks the class reference loosely (it stays green if only the JS still names `.advanced`). Name the selector and tighten the test. The advanced-key list also lives in three places (header Doxygen, `k_advanced_keys` in `config/game_config_fields.cpp`, test) kept in step by hand; `net_port = 7778` in a round-trip test relies on a descriptor range the header does not state.
