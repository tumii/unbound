# Thruster orbs, layout search and arm-ready nits

Area: build/hygiene
Where: k_glow_peak_thruster_dish_idle, k_thruster_dish_idle_scale, pack top face; FailWhenTheShouldersOuterEdgeMovesByMoreThanTheRadius, searchThrusterLayout, BodyProportions; searchArmReady, layout_search_test

Done when each item below is fixed.

- [ ] (a) The pack top face sits 1 mm below `yoke_bottom_up` on odd heights (truncated half height); `k_glow_peak_thruster_dish_idle` is a raw float, not a `GlowLevel`; `k_thruster_dish_idle_scale` is described by a plain comment; the idle dish is nearly invisible on white bots at 8 m and an idle orb shows no glow from the side or front (art taste); the c_pack script passes the melee slot because the viewer rejects an all-empty loadout.
- [ ] (b) `FailWhenTheShouldersOuterEdgeMovesByMoreThanTheRadius` skips its inward case silently if the balls are not disjoint (use EXPECT instead of if); the test guard helpers restate the predicate's clauses; `searchThrusterLayout`'s 'every visited state satisfies the relations' is not observable; `BodyProportions` has no `operator==` (the test uses memcmp); the jet-up glow dome tints side views in the scene scripts, the a_fields top camera cuts the suit off and the lean scripts show no lean.
- [ ] (c) `searchArmReady` has no reproducibility clause of its own (rows == output held on the pre-body-proportions body; the reproduction tests were dropped); `layout_search_test` now takes about 240 s; the light and medium rows carry an unread `large_via_hint`; plan-asked literals without header promise (smoke step bound 3*S/N + 1 mm, looping-via and mirrored-via scenarios, `AViaFarOffThePathScoresHigher`).
