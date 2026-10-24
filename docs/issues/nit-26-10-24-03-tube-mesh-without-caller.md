# buildTubeMesh has no production caller

Area: render-3d
Where: `src/unbound/render/mount_mesh.hpp` (`buildTubeMesh`), `src/unbound/render/mount_mesh_test.cc`

No suit draws a stalk tube any more; only `mount_mesh_test` calls `buildTubeMesh`. Done when it is deleted with its tests, or a caller needs it.
