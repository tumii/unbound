# Unimplemented game modes and open CTF/flag features

Area: server/modes
Where: unbound/game/game_mode.hpp; physics/flag_step.cpp

Unimplemented game modes and open CTF/flag features. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Several declared game modes have no logic: Modes `ffa`, `control`, `roughball` have presets in `rulesFor` (`unbound/game/game_mode.hpp`) but lack their own rules: arena's map items, control points, roughball's shared mid flag. Implement the remaining modes.
- [ ] (b) Flag follow-up features not built: Still open: slow return without the normal arm, ctf base protection, and forced drop on emp hit (emp has no payload yet).
