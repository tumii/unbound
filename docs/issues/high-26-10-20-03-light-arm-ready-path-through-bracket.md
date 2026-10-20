# Light utility arm's ready path passes through its shoulder bracket

Area: animation, render-3d
Where: `src/unbound/animation/pack_shell.hpp` `packBrackets`; `tests/render_sim/pack_shell_measure_test.cc` (ready-path log)

The light's utility arm, readying an arm-slot gun (`tau` 0..1 at pitch 0), passes 53.4 mm into the shoulder L-bracket (`packBracketsOutsideMm - segment_radius` = -53.4, logged `[measured]`, not asserted). The arm sweeps through the whole bracket in third person.
Done when the light's ready path clears the bracket by `k_pack_clear_mm` (bracket route or ready path changed by rule) and the clearance is asserted.
