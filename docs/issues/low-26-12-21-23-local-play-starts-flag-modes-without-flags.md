# Local play starts a flag mode on a map without the flags it needs

Area: app
Where: `src/unbound/app/main.cpp` (the `mode_rules` choice at start)

`--host` and `--serve` refuse a map that lacks the flags of the configured mode (`hostedMapRefusal`), and the in-game `/map` and `/mode` commands refuse it too (`localFlagModeRefusal`). A plain `./play` checks nothing: with `map_path = ubd_drop` and ctf, which is what a hand-written server file without a `game_mode` line now gives, the match starts and nobody can score, until the clock ends it at 0-0. The shipped server files list every key and are not affected. Done when local play refuses or replaces such a pair at start with the same line the commands print.
