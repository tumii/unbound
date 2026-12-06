# A new player set can overwrite a non-player config file at the 99th name

Area: config
Where: `src/unbound/serve/first_start.hpp` `createPlayerSet`

`uniqueConfigName` treats a name as taken when any of its domain files exists, but `createPlayerSet` refuses only when `<slug>.player.cfg` exists. With `<base>` and `<base>-2`..`<base>-99` all taken and `<base>-99` held only by a non-player file (a HUD preset, say), `createPlayerSet` installs over that file. The Doxygen uses "taken" in both senses.
Done when `createPlayerSet` refuses whenever the chosen slug has any domain file, and its Doxygen says so.
