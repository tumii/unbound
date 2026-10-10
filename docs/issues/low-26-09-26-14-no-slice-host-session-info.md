# no_slice listen host swap failure and SessionInfo

Area: server/modes
Where: leave_mouselook(); GameHost::setConstraint; runHostThread setSession

no_slice listen host swap failure and SessionInfo. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) Decide: no_slice host GPU failure demotes every joiner: On a no_slice listen host whose forced 2D->3D swap fails, `leave_mouselook()` re-clamps the whole served session to the host's slice via `GameHost::setConstraint`, so one host's GPU failure demotes every joiner to the clamped slice view (logged). The developer decides whether this is acceptable.
- [ ] (b) Clamped 2D-only no_slice host's local SessionInfo disagrees with the host stampi: A 2D-only no_slice listen host's own local `SessionInfo` (`runHostThread` `setSession`) carries `slice_view_allowed = false` while its session is clamped, whereas the host stamps true. Harmless because `forcesMouselook` needs an unclamped session; make it consistent.
