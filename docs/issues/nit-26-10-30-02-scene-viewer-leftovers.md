# Scene viewer leftovers

Area: tools
Where: `tools/scene_viewer/`

Small edges, each to fix or accept.

- [ ] (d) `sceneInputsForTick` assumes a pending `select_slot` happens: if `slotSwitchGate` refuses a switch away from the large carrier, `--laser` presses the laser on it and flips the dumb-fire latch. Not reproduced.
- [ ] (g) The Profile window's first line is cut at "over budg" with a horizontal scrollbar (`--debug-panel --debug-tab timing --profile-fixture`).
- [ ] (i) `grapple_e_pole_wrap` has no close shot at 3800 ms and the suit hides behind the pole at 4400 ms.
