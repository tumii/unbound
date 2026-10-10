# Look rig limits, eye margins, tests

Area: arms/animation
Where: look rig limits (neck 49, bend 25); light eye point; armLayoutAim; lookHeadFrontMm, look_rig_test; torso_pitch

Done when fixed or pinned.
- [ ] (a) Below -74 degrees the eyes still swivel up to 15 degrees inside the head: Below -74 degrees pitch the eyes still swivel up to 15 degrees inside the head, given the neck (49) and bend (25) limits. Raise the limits or move the viewport with pitch.
- [ ] (b) Light's eye-forward margin to its capsule is only 15 mm: The light's forward eye offset leaves a margin of only 15 mm to its capsule (285 vs 300). Widen or document.
- [ ] (c) armLayoutAim measures from the old on-axis eye: `armLayoutAim` still measures from the old on-axis eye; the non-throw gun mounts are laid out from the capsule-axis eye height (documented). Re-base on the moved eye point.
- [ ] (d) Look rig: unpinned helmet bound, tester's own continuity bound: The `lookHeadFrontMm` helmet bound is untestable/loose, and the continuity bound in `look_rig_test` (< 2 mm per 0.01 degree) is the tester's own, not a promise.
- [ ] (e) Driven torso_pitch is never negative; -13 degree end unused: Driven `torso_pitch` is never negative, so the -13 degree end of its range is unused. Trim the range or use it.
