# Unimplemented game modes and open CTF/flag features

Area: server/modes
Where: src/unbound/world/game_mode.hpp; physics/flag_step.cpp

Unimplemented game modes and open CTF/flag features. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Several declared game modes have no logic: Modes `shootout`, `arena`, `tdm`, `control`, `ctf`, `roughball` have presets in `world/game_mode.hpp`; each is a scoring rule plus map-side objects. `tdm` is playable (2 teams + kills scoring); `ctf` needs the `objective` list (baked and validated, empty on every map) plus flag carry/capture rules (flag physics already exists, verify what is left). Implement the remaining modes.
- [ ] (b) Flag follow-up features not built: Out of scope of the flag work and still open: slow return without the normal arm, grapple-to-flag, ctf overtime and base protection, and forced drop on emp hit (emp has no payload yet).
