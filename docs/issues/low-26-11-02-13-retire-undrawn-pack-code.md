# Retire the pack and housing code nothing draws

Area: animation, render-3d
Where: `src/unbound/animation/pack_wings.hpp`, `src/unbound/animation/pack_shell.hpp`, `src/unbound/animation/thruster_housing.hpp`, `src/unbound/render/mount_mesh.hpp`

No drawn user is left for `buildPackShellMesh`, `buildThrusterHousingMesh`, `k_housing_cell_mm` and the housing search in `mount_mesh`; `packShellOutsideMm`, `packWingsOutsideMm`, `packChestHousings` (the whole `animation:pack_wings` target and test); `thrusterHousing`, `thrusterHousingOutsideMm`, `ThrusterHousing`, the `k_housing_*` shares; the `mount_mesh` deps on `:pack_wings` and `:thruster_housing`; the parts of `tests/render_sim/pack_shell_measure_test.cc` and `pack_shell_contract_test.cc` that only serve them. `pack_wings.hpp` still calls itself the drawn shell.

Keep or move first: `exhaustCarveMm` lives in `thruster_housing.hpp` and stays in use; `packBodyOutsideMm` stays; `packBrackets` feeds `packShellBounds`, which centres the ridge's grid, so removing it changes the ridge mesh's sampling; `pack_ridge.hpp` and `buildPackSurfaceMesh` state their guarantees by reference to `buildPackShellMesh`, so that text moves first. Issues resting on this code, to close or move with it: 26-10-20-03, 26-10-20-05, 26-10-21-18, 26-10-20-06 (its body's sub-cell features may carry into the ridge).

Also here: `packBodyOutsideMm` stays a flame obstacle although CORE and DEEP no longer draw most of it; the directions it blocks stay unfirable, harmless, a candidate for removal. The `stow_seat` field comment in `body_proportions.hpp` says stows sit `k_stow_gap` behind it, while `tubeStowKeyWith` seats them behind `backpack_rear`.

Done when the listed code and its tests are gone and the ridge mesh is unchanged. Keep apart from any reshaping of the ridge.
