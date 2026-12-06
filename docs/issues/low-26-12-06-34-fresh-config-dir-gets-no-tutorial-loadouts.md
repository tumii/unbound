# A config dir not copied from configs/ gives newcomers the schema loadouts with the pistol

Area: config
Where: `src/unbound/config/game_config.hpp` `ensureConfigDir`; `freshPlayerConfig` in `config/player_set.hpp`

`ensureConfigDir` returns at once when the dir exists and otherwise seeds only schema `default.*` files, never `tutorial.loadouts.cfg`. In such a dir (for example `UNBOUND_CONFIG_DIR=$(mktemp -d)`) both a newcomer and a veteran get the schema loadouts ("Light" … with the pistol), not the tutorial set nor the shipped defaults.
Done when every config dir the game writes player sets into holds the shipped `tutorial.loadouts.cfg` (or `freshPlayerConfig` falls back to the shipped file), and a newcomer in an empty dir gets the revolver set.
