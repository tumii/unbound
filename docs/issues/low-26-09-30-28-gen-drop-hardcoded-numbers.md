# gen_drop.py hard-codes derived numbers; stale comments after rescale

Area: maps/world
Where: maps/ `gen_drop.py`, `drop_map_test.cc`, `maps/BUILD.bazel`, `k_bounds_circle_segments`

`gen_drop.py` hard-codes derived numbers (`CORNER_OFFSET_M = 140.714`, `SPAWN_DIAGONAL_M`, `SMALL_SPHERE_CRESTS`) that must be edited by hand on a rescale; derive them from the radius. `drop_map_test.cc`'s header comment still describes the old rest level and plan numbers. `k_bounds_circle_segments = 256`'s rationale assumes a 100 m radius (at 200 m the wall chords sit up to ~15 mm inside the physics circle). `maps/BUILD.bazel` and the generator docstring say "200 m play area", which reads as a diameter (it is a radius). Done when the derived numbers are computed, and the comments and rationale are correct.
