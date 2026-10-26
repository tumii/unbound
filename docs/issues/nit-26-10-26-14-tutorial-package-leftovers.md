# Tutorial package: small leftovers after the move to the step table

Area: tutorial
Where: `src/unbound/tutorial/` (director, shell_state, steps, director_test), `src/unbound/render/view_state.hpp`, `src/unbound/app/session.cpp`

Review findings that did not justify a fix round; each is small:
- (a) `tutorial/director_test.cc` still includes `src/unbound/app/session.hpp` and its BUILD target keeps `//src/unbound/app:session`, though nothing from it is used (it existed for `makeSpawnState`, now in `rules`). A test edge from `tutorial` up into `app`, the direction the package forbids.
- (b) The greeting fires on the step after a `k_name_answered` row (`TutorialDirector::queueEntryLines`), but `director.hpp` (`afterTick`, `queueEntryLines`) still says "on k_move_left". Same today; a row inserted after k_name would silently move it. Write the rule into the doc.
- (c) `tutorial/shell_state.hpp` ~L97: broken comment reflow ("latched from" / "/// the" / "///   accepted ..."), and an unneeded re-wrap of `ShellEvents::key_names`.
- (d) `tutorial/steps.hpp` file comment says the director and the shell read every per-phase fact from it; `:shell_state` does not depend on `:steps` (it reads the director's `TutorialView`).
- (e) `render/view_state.hpp` `hide_arm_row` doc says no tutorial phase grants a throwable; k_grenades opens the arm row.
- (f) No test pins the tutor's score row (`team_id == k_spectator_team`, `captures == 0`) built in `app/session.cpp`.

Done when each item is fixed or consciously dropped.
