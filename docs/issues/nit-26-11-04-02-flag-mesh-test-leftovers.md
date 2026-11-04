# Flag mesh contract and test leftovers

Area: render
Where: `src/unbound/render/flag_mesh.hpp`, `src/unbound/render/flag_mesh_test.cc`

From review of the faction flag meshes. Done when each item is fixed or accepted.

- [ ] (a) `DeepFlagMeshTest.EachStandoffOverlapsItsPlateSeenAlongZ` compares bounding boxes; the plate's box includes the open V notch, so a standoff floating 15 mm clear of the plate also passes, and the plate box includes the standoff's own face at z = r + 20. The header's "overlaps the plate's outline seen along z" should say the plate's polygon, and the test should check against the wing quads.
- [ ] (b) `CoreFlagMeshTest.ArmsLeaveThePoleTopInsideItsRadius` is satisfied by the pole's own top ring and does not check the arms' straight root below y = H - R.
- [ ] (c) `k_core_flag_arm_half_width_mm = r/2 - 1` makes the brief "the arms fill |x| = g/2..r" true only for g = 4; `(r - g/2) / 2` would make it true by construction.
- [ ] (d) `MercFlagMeshTest.EveryTriangleIsFlatShaded` accepts either normal sign, looser than "that triangle's flat normal".
