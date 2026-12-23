# A crowd in a pipe or cave can still push an agent through a solid

Area: physics
Where: `src/unbound/physics/body_contacts.cpp`, `resolveBodyContacts`

3 of 91,200 random crowds of 3 to 6 agents carried an agent through a solid in one tick (174 before agents were pushed along surfaces): 209 mm of rock with a 1643 mm jump and 199 mm with a 98 mm jump, both on `ubd_cave`, and 422 mm in a sloped pipe. In another `ubd_cave` crowd an agent swings between two pipe pieces, 76 to 280 mm deep, for ticks after nobody touches him.
Likely, not traced: a move that starts in contact with a pipe is resolved at its end pose and not swept (ISSUE 26-12-16-06), and the pushes of two pipe pieces answer each other.
Drivers: `probes/agents-push-apart-coder` (`agents-push-apart.md`; crowds `ubd_cave` 0/2 iteration 437, 2/0 iteration 749, `slopedpipe` 3/3 iteration 37).
Done when no crowd of that trial crosses a solid.
