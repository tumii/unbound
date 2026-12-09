# no_slice listen host swap failure demotes every joiner

Area: server/modes
Where: leave_mouselook(); GameHost::setConstraint

no_slice listen host swap failure. Done when the item below is recorded as a decision.

- [ ] (a) Decide: no_slice host GPU failure demotes every joiner: On a no_slice listen host whose forced 2D->3D swap fails, `leave_mouselook()` re-clamps the whole served session to the host's slice via `GameHost::setConstraint`, so one host's GPU failure demotes every joiner to the clamped slice view (logged). The developer decides whether this is acceptable. The host itself is affected too: its own SessionInfo reports `slice_view_allowed` whenever the live constraint is clamped (as its joiners receive it), while its view policy takes `session_clamped` from the static `host_session_unclamped`. After the failed swap re-clamps the session, `forcesMouselook` turns false on the next frame, `mouselook_swap_failed` is reset, and the host may toggle views and retry mouselook; each retry can print the `[view] no 3D backend` line again. Untested and without a playtest step; the decision covers this host-side path as well. Decided: refuse to host `no_slice` without a working 3D backend.
