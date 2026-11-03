# Ready paths graze the shoulder brackets on medium and heavy

Area: animation, render-3d
Where: `src/unbound/animation/pack_shell.hpp` `packBrackets`; `src/unbound/animation/pack_wings.hpp` `packWingsOutsideMm` (the wings built on the brackets); `tests/render_sim/pack_shell_measure_test.cc`

Measured, not asserted (`packWingsOutsideMm - segment_radius`, the ready-path lines of `pack_shell_measure_test`, ready paths at pitch 0): heavy utility arm side +1 -7.8 mm; medium guns 16/19 -14.9; heavy guns 16/19 -1.44, 17/20 -3.77, 18/21 -3.83. Hanging guns and tube rest ends clear.
Done when every ready path clears the brackets by `k_pack_clear_mm`, asserted.
