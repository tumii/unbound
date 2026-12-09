# Config panel page: advanced-key list kept in three places

Area: config/front-end
Where: `src/unbound/config/game_config_fields.hpp` (`FieldDescriptor::advanced`), `src/unbound/config/game_config_fields.cpp` (`k_advanced_keys`), `src/unbound/config/game_config_test.cc` (`ExactlyTheListedKeysAreAdvanced`)

Fix small faults of the config panel page and its contract; done when each item below is resolved.

- [ ] (c) The advanced-key list lives in three places (the `FieldDescriptor::advanced` comment, `k_advanced_keys` in `config/game_config_fields.cpp`, the test) kept in step by hand. The header list is the public contract the test pins; making `k_advanced_keys` the single list means exposing it (or an accessor) in the header and testing against that instead.
