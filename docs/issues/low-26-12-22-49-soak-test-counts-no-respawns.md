# The soak test fails: it never sees a player without a body

Area: tests
Where: `tests/loopback/soak_test.cc`

`//tests/loopback:soak_test` (manual) fails in all three link conditions with 0 respawns against 6 expected; its checks of smoothness, freezes and tick rate pass. The host gives a dead player a new, held body in the tick of its death (status/network.md), so `respawn_if_gone` never finds `has_body` false and never asks for a spawn. By reading; the smoothness numbers therefore come from players who may stand in the spawn hold for much of the run.
Done when the soak releases the held body after each suicide and passes in all three conditions.
