# Unattended run 2026-11-24

Next: D3, O2

## Decisions
- D1: The secondary lane runs every ready non-backside plan in order; the backside lane follows planner-11-24's ready plans, pinged after each merge.
- D2: The reviewer's two nits on unstructured-band-mesher (a `std::out_of_range` throw when `lipschitz` is too small, which the header calls undefined; one inline comment in a test) were left unfixed.

## Open points
- O1: An extra tester ran in parallel after the session was cleared, because the handover did not say that one was already running. No harm was done; the handover note should list the running agents.

## Plans
### unstructured-band-mesher
`buildSurfaceNetsBand` gives the dense mesher's triangles while sampling only bricks near the surface; tests check the result matches the dense mesher, the reduced call count, and a stadium-wall smoke case.
MERGED b50b8e0, 824 unit + 14 smoke.
Checklist: STATUS unchanged (no behaviour change for players); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP touched: render mesh builders; plan deleted; worktree removed; no journals.
