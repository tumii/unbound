# Respawn flow smoke test: tautological second half

Area: build/hygiene
Where: session/killcam_smoke_test.cc KillCamSmokeTest.ASkipKeyIsIgnoredUntilTheGateThenSkipsAndTheHeldRespawnLandsInPlay

The smoke case's second half re-tests the server's held spawn and asserts `afterDeathView(true)` (a tautology). Make it exercise something the first half and the unit tests do not, or drop it.
