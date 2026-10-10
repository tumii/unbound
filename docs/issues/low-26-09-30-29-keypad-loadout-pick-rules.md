# Keypad loadout picks: inert rule test and refusal notice

Area: config/front-end
Where: main.cpp keypad loadout picks

Cover and complete the keypad loadout pick rules in `main.cpp`; done when each item below is resolved.

- [ ] (a) The inert rule (all nine Keypad picks are inert while spectating) and the notice's trigger points live only in main.cpp and a field comment; untested. The spectator/loadout gates read last frame's `spectating` (one-frame lag after a spawn or F8). `kernel_identity_test` never exercises an unearth under either rule; only `flag_step_test` guards it.
- [ ] (b) A pick that the suit rules reject gives no notice. Add a refusal notice.
