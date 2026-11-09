# Scene viewer leftovers

Area: tools
Where: `tools/scene_viewer/`, `src/unbound/app/BUILD.bazel` `offscreen_renderer`

Small edges, each to fix or accept.

- [ ] (a) `--death-prompt <ms>` accepts about the last 50 values of its range, where `spawnButtonText`'s rounding overflows `int64`.
- [ ] (b) In a `backend=2d` build `offscreen_renderer` links no backend, so `--backend 2d` exits 3 there.
- [ ] (c) `--loadout N --arm-item grenade` on a saved row with another arm item does not show the grenade on the loadout screen: a bare `--arm-item grenade` cannot be told from the default.
- [ ] (d) `sceneInputsForTick` assumes a pending `select_slot` happens: if `slotSwitchGate` refuses a switch away from the large carrier, `--laser` presses the laser on it and flips the dumb-fire latch. Not reproduced.
- [ ] (e) `--structure` entries are appended after agents are placed, so `spawnOnSurface` does not see them; `--spawn-xy x,y,z` reaches a staged top.
- [ ] (f) A failed trace write in `scene_viewer` returns 5 and masks a skipped free-camera shot's 2.
- [ ] (g) The Profile window's first line is cut at "over budg" with a horizontal scrollbar (`--debug-panel --debug-tab timing --profile-fixture`).
- [ ] (h) Test gaps: the stderr line of a failed `writeSceneTrace("-")`; `--loadout 1` through `scene_trace` on a populated loadouts file.
- [ ] (i) `grapple_e_pole_wrap` has no close shot at 3800 ms and the suit hides behind the pole at 4400 ms; `hud_a_minimap.sh`'s literal 18 repeats the count of seeded hud defaults.
- [ ] (j) `SceneScript::flag_ahead_mm`'s Doxygen says the ego reaches for the flag "within grab radius + 1 m"; the reach starts `k_flag_reach_lead_mm` (3 m) outside the grab radius.
