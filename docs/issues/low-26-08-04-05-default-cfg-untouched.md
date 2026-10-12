# Keep checked-in default.*.cfg unmodified by play

Area: config/front-end
Where: configs/default.player.cfg; configs/default.loadouts.cfg; loadout screen / config save; default.player.cfg; player_uid mint

Make in-game saves and an explicit `--play` on a fresh dir leave the committed `configs/default.*.cfg` unchanged (mint `player_uid` and personal saves into non-default files); done when a playtest leaves them untouched.

- [ ] (b) `configs/default.loadouts.cfg` keeps turning up modified on main after playtests. Most likely the loadout screen / config save writes back to the active name, which is `default` on a fresh checkout (save-as defaults to the selected config's name). Either the first in-game save mints a personal name, or `default.*.cfg` becomes read-only from the game's side. Done when a playtest leaves the committed defaults unchanged.
- [ ] (c) The first-launch `player_uid` mint still modifies `default.player.cfg` on a fresh checkout. Write the minted uid to a non-default file. A player save-as from default also copies default's `player_uid` (decide whether it should mint a fresh one).
