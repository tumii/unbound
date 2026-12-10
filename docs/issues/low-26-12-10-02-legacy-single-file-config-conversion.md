# Start still converts an old single-file unbound.cfg into a config directory

Severity: low
Where: src/unbound/config/game_config.cpp `ensureConfigDir`, its callers in src/unbound/app/main.cpp and src/unbound/app/server_main.cpp

When the config directory does not exist and an `unbound.cfg` does, `ensureConfigDir` reads it through `loadGameConfig` / `parseGameConfig`, writes `migrated.<domain>.cfg` files, selects them in `active.cfg` and renames the old file to `unbound.cfg.migrated-backup`.
`parseGameConfig` has no aliases for the old loadout keys, so such a conversion drops old loadouts.
The decided rule is no migration code for old configs, so the conversion is a candidate for removal: `ensureConfigDir` would only seed defaults, and its legacy parameter and tests would go.
Done when the developer confirms removal and the conversion branch, its parameter, its tests and its docs are gone, or decides to keep it and documents why.
