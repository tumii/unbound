# Heavy guns 18/21 ready path passes through the pack body

Area: animation, render-3d
Where: `src/unbound/animation/pack_shell.hpp` `packBodyOutsideMm`; `tests/render_sim/pack_shell_measure_test.cc`

On the heavy, side -1, the ready paths of arm guns 18 and 21 pass through the pack body; the log reads -8.00, which is the body value's floor (-t), so the true depth is unresolved (an earlier shell measured -18.4 mm). A gun visibly passing through the spine is the "Wrong" case of the weapon-switch playtest.
Done when the measure test resolves depths past the floor (march to the zero set, or print "floored") and the heavy's ready paths clear the pack body, asserted.
