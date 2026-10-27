# Tutorial loadout step: leftovers from review

Area: tutorial/shell
Where: `src/unbound/shell/funnel.cpp` (`chooseLoadout`), `src/unbound/app/main.cpp` (settings menu loadout button), `src/unbound/tutorial/shell_state.{hpp,cpp}`

- (a) `chooseLoadout`'s "a refused pick does not count" holds by construction but cannot be tested while `ui::suitAllowedForTeam` allows every suit for every team.
- (b) The settings menu's "Open loadout screen" button is inert in the tutorial until the loadout gate opens; the rule lives in `main.cpp` (ImGui) and has no test.
- (c) The M-pick hand-off of the whole pending loadout (`session.cpp` passes `respawn.loadout` to `notePick`) is tested only at the director level.
- (d) "Kept on anchor moves" for screen picks is unobservable on today's course (nothing after the loadout step moves the anchor); see issue 26-10-26-23 (a).

Done when each item is fixed or consciously dropped.
