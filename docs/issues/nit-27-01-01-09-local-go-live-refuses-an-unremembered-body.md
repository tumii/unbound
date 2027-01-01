# Local play refuses a held body at go-live where the host moves it

Area: session
Where: `src/unbound/session/local_session.cpp` (the go-live branch that calls `withdrawHeldBody`)

When warmup ends, a held body in a zone that turned neutral and without a remembered request is taken out in local play, and the player picks again. The host moves such a body to its team's nearest zone. It needs a map with two flag zones.

Done when local play moves the body as the host does, or the difference is accepted.
