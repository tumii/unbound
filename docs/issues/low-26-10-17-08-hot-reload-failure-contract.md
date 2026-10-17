# Hot reload's failure cases are undocumented

Area: shell / config
Where: src/unbound/shell/hot_reload.hpp; src/unbound/config/game_config.hpp (hud domain comment)

Behaviour is unchanged from before the module existed, but its header does not state it:
- [ ] (a) A hud file that can be stat'ed but not opened, or is empty, parses as `GameConfig{}` and returns a `hud_domain` with the default hud lines, which the app then copies over its config.
- [ ] (b) A crosshair file deleted between polls keeps the old set; one that can be stat'ed but not read clears it (`crosshair_set` documents only the second).
- [ ] (c) A layout with no crosshair element retargets the watch to `<dir>/.crosshair.cfg`, logs "cannot read" and empties the set.
- [ ] (d) `game_config.hpp`'s hud domain comment says main.cpp reparses the layout and "the last good layout is kept"; the parse lives in `shell:hot_reload` and a broken line contributes an error and no element.
- [ ] (e) `hot_reload_test`: `EditedCrosshairFileReloadsOnThePoll` asserts element counts as literals instead of comparing with `parseCrosshairFile`; `ChangedSpectatorLinesSetTheFlagOnce` relies on the default `spectator_element_1` parsing to one element.
