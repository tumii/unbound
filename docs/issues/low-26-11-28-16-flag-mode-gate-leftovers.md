# Flag mode gate: untested branch, stale contracts, announce-then-refuse

Area: modes
Where: `src/unbound/session/host_commands.cpp` and `local_commands.cpp` (ChangeMap refusal without a mode), `unbound/state/world.hpp` (`WorldState::flags`), `unbound/state/flag.hpp`, `src/unbound/session/chat_commands` (parser reply)

- [ ] (a) A `/map X` without a mode is checked against the running rules under the running preset's name (rabbit running, `/map raindance_ta` should give "rabbit needs a one-flag map; raindance_ta is not one"); both executor headers promise it, no test exercises it.
- [ ] (b) `WorldState::flags` and the flag state doc still say one entry per flag stand, seeded by `initialFlags`; under duel or tdm a map with stands now holds none.
- [ ] (c) The chat parser announces "changing mode to ctf" before the executor refuses, and a vote can pass before the refusal arrives; refusing at parse time was the plan's follow-up.
- [ ] (d) No catalogue-level test of the tutorial seeding teams 1 and 2, raindance_ta seeding none under tdm/duel/ffa, or ubd_rabbit_hole under ftdm; the rule tests cover the logic.
- [ ] (e) Small: `ALiveFlagCarrierKeepsItsFlagPouchAcrossARoundEnd` runs slice_wars as a duel stand-in without saying why; local play computes the candidate rules twice (`localFlagModeRefusal` and `changeLocalMode`).
