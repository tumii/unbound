# buildStructureMesh grows worse than linearly with structure count

Area: render (structure mesh)
Where: `src/unbound/render/structure_mesh.hpp` `buildStructureMesh`; measured by `structure_mesh_test` `StructureMeshShippedMapsTest.EveryShippedMapBuildsInRuleModeWithOneBatchPerStructure`

Per-map build times in rule mode (one run, loaded machine): `ta_drydock` 24312 structures 145.8 s, `arx_novena_ta` 5840 structures 6.5 s, `ta_katabatic` 1935 structures 0.67 s; every other map 26 ms or less. About 4.2 times the structures of `arx_novena_ta` take about 22 times as long, which points at a quadratic step (likely a neighbour or crease search). The whole test case took 131-295 s depending on load, so the test sits in the smoke stage with `timeout = "long"`; map load time for `ta_drydock` in the client may suffer the same way (not measured).
Done when `ta_drydock` builds in a few seconds and `structure_mesh_test` can return to the unit stage at the default timeout.
