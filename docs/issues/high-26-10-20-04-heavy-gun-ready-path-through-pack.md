# Heavy guns 18/21 ready path passes through the pack body

Area: animation, render-3d
Where: `src/unbound/animation/pack_shell.hpp` `packBodyOutsideMm`; `tests/render_sim/pack_shell_measure_test.cc`

On the heavy, side -1, the ready paths of arm guns 18 and 21 passed through the pack body (an earlier shell measured -18.4 mm). A gun visibly passing through the spine is the "Wrong" case of the weapon-switch playtest.
The measure test now marks a body value that sits on `packBodyOutsideMm`'s floor (`-k_pack_shell_mm`) as "floored". Its current log has no floored value, and the heavy arms guns 18 and 21 on side +1 only, with ready-path gun body clearances of 385.00 mm and 250.28 mm.
Done when the heavy's ready paths are asserted to clear the pack body, judged against the weapon-switch playtest.
