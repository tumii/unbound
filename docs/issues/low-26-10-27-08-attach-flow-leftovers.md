# Attach flow leftovers: test strength, attach-key re-arm

Area: input, movement
Where: `src/unbound/input/keymap.cpp` (`setRearmBlock`, toggle path), `src/unbound/physics/ski_step_test.cc`

Done when each item is fixed or decided.

- [ ] (a) **Jump-from-lock tests may pass without the feature**: `ALockedJumpDropsTheVelocityIntoTheFace` may pass with the into-face velocity drop removed (same-tick wall contact or `applySkiEdge` can cancel the extra speed), and `AJumpFromALockActsAsAttachHeldThatTick` weakly so. Make them discriminate (a mutation check), or accept the app-level `attach_flow_test` cells as the guard.
- [ ] (d) **Decide: hold + attach key re-arm**: with `attach_mode = hold`, `attach_with_ski = false` and the attach key held throughout, a lock lost by releasing ski sets the block; re-pressing ski does not lift it (the engage level, the attach key, never rose). The player must re-press the attach key or leave reach. Literal plan rule; developer to judge.
