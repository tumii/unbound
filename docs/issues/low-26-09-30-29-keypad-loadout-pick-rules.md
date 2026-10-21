# Keypad loadout picks: gate lag, unearth test, refusal notice

Area: config/front-end
Where: shell/routing.cpp keypad loadout picks; kernel_identity_test

Cover and complete the keypad loadout pick rules; done when each item below is resolved.

- [ ] (a) The spectator/loadout gates read last frame's `spectating` (one-frame lag after a spawn or F8). `kernel_identity_test` never exercises an unearth under either rule; only `flag_step_test` guards it.
- [ ] (b) A pick that the suit rules reject gives no notice. Add a refusal notice.
