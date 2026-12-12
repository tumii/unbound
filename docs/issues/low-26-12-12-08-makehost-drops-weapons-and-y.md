# Test factory `makeHost` drops the loadout's weapons and passes y as z

Severity: low. Area: server tests.
Where: src/unbound/server/game_host_test.cc (`makeHost`)

`makeHost` builds every body with `makeAgent(x, y, 0, loadout.suit)`: it drops the loadout's weapons and passes the spawn's y as `makeAgent`'s z parameter, so y is lost and the body floats at z = y. Any test that checks a body's y position or its weapons through this factory reads a test artefact.

Done when the factory keeps the loadout and places the body at (x, y) (as `GameHostForfeitTest.APromotedEntrantWithNoPickGetsTheDefaultLoadoutInItsTeamsZone` does with its recording factory) and the file's tests pass again.
