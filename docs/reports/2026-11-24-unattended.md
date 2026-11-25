# Unattended run 2026-11-24

Next: D5, O3

## Decisions
- D1: The secondary lane runs every ready non-backside plan in order; the backside lane follows planner-11-24's ready plans, pinged after each merge.
- D2: The reviewer's two nits on unstructured-band-mesher (a `std::out_of_range` throw when `lipschitz` is too small, which the header calls undefined; one inline comment in a test) were left unfixed.

- D3: merc-fall's hard cavity clip was judged from a reshoot by the orchestrator, not a second critic run (no visible change).
- D4: merc-fall's flames were not photographed; left to P-REN-125.

## Open points
- O1: An extra tester ran in parallel after the session was cleared, because the handover did not say that one was already running. No harm was done; the handover note should list the running agents.

- O2: The session sat idle about 6 h waiting for a tester's finish notice that never came; it now reads the branch and runs a watcher on every resume.

## Plans
### unstructured-band-mesher
`buildSurfaceNetsBand` gives the dense mesher's triangles while sampling only bricks near the surface; tests check the result matches the dense mesher, the reduced call count, and a stadium-wall smoke case.
MERGED b50b8e0, 824 unit + 14 smoke.
Checklist: STATUS unchanged (no behaviour change for players); issues unchanged; PLAYTEST unchanged; KEYS unchanged; MAP touched: render mesh builders; plan deleted; worktree removed; no journals.

### backside-merc-fall
MERC's pack panel ends below the stow floor in a fall into the back, cut out hard round each chest orb; MERC's main stilts start in it. Closes 26-11-24-20. One fix round (Doxygen symbols, chest orb defined, cavity hard clip); art critic: mergeable, taste notes on a faint second lip and the heavy's crowded stilts.
MERGED 443f0d0, 825 unit + 14 smoke.
Checklist: STATUS touched: presentation pack sentence; issues touched: 26-11-02-14 cut to (d) and link retitled, 26-11-24-20 deleted by the coder; PLAYTEST touched: P-REN-125 added, P-REN-124 MERC line points to it; KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; no journals.
