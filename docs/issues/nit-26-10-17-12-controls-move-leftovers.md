# Leftovers of the controls move

Area: shell / build hygiene
Where: src/unbound/shell/controls.hpp; src/unbound/app/BUILD.bazel; src/unbound/render/fov.hpp; scripts/unused_deps_allow.txt

- [ ] (a) `app/BUILD.bazel` keeps the comment block of the removed `fov_input` target with no target under it.
- [ ] (b) `render/fov.hpp` still says `app/fov_input_test.cc` pins the values; the test is `shell/fov_input_test.cc`.
- [ ] (c) `scripts/unused_deps_allow.txt` still lists `//src/unbound/app:sim_input_gate_test` and `//src/unbound/app:tutorial_input_test`, which no longer exist.
- [ ] (d) `updateControls` \detail: the weapon-select drop "while app_mode is not k_playing" is unreachable (the input gate already zeroes every level off k_playing), and "the FOV commands above still see them" promises nothing observable.
- [ ] (e) `updateControls` does not say that the context's wheel FOV steps apply even while input is not live (they are gated in routing instead).
- [ ] (f) `ControlsContext::wheel_fov_step_in/out` "away / toward" does not say which narrows the view; the large-carrier laser sentence ("with the large carrier's current") is garbled and the large-carrier path has no test through `updateControls`.
- [ ] (g) `controls_test` derives some FOV expectations from the default range (exact 100, room either side of 90) instead of from the test config.
