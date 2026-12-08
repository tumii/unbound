# no_slice listen host swap failure demotes every joiner

Area: server/modes
Where: leave_mouselook(); GameHost::setConstraint

no_slice listen host swap failure. Done when the item below is recorded as a decision.

- [ ] (a) Decide: no_slice host GPU failure demotes every joiner: On a no_slice listen host whose forced 2D->3D swap fails, `leave_mouselook()` re-clamps the whole served session to the host's slice via `GameHost::setConstraint`, so one host's GPU failure demotes every joiner to the clamped slice view (logged). The developer decides whether this is acceptable.
