# loadout_config: stale comments and namespace after the move to config

Area: config
Where: `src/unbound/config/loadout_config.hpp` (namespace `unbound::app`, header comment), `src/unbound/config/game_config.hpp` (the loadouts block), `src/unbound/serve/config_server_test.cc` (comment above the loadout-choices fixture)

- [ ] (a) `game_config.hpp` says the loadouts are mapped onto `Loadout` "at the app edge"; the bridge is `config:loadout_config` now.
- [ ] (b) `config_server_test.cc` says `installLoadoutChoices` is unreachable from serve; serve and the test both depend on `config:loadout_config`.
- [ ] (c) `loadout_config.hpp` keeps namespace `unbound::app` inside the config package; move it to `unbound` (or `unbound::config`) with its callers.
