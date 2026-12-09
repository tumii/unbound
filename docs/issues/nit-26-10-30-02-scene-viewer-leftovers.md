# Scene viewer leftovers

Area: tools
Where: `tools/scene_viewer/`, `src/unbound/app/BUILD.bazel` `offscreen_renderer`

Small edges, each to fix or accept.

- [ ] (b) In a `backend=2d` build `offscreen_renderer` links no backend, so `--backend 2d` exits 3 there. Decided: document that `scene_viewer` is 3D-only and exit with a clear error.
- [ ] (d) `sceneInputsForTick` assumes a pending `select_slot` happens: if `slotSwitchGate` refuses a switch away from the large carrier, `--laser` presses the laser on it and flips the dumb-fire latch. Not reproduced.
- [ ] (f) A failed trace write in `scene_viewer` returns 5 and masks a skipped free-camera shot's 2. Decided: the lower-numbered (first) failure's code wins.
- [ ] (g) The Profile window's first line is cut at "over budg" with a horizontal scrollbar (`--debug-panel --debug-tab timing --profile-fixture`).
- [ ] (i) `grapple_e_pole_wrap` has no close shot at 3800 ms and the suit hides behind the pole at 4400 ms.
