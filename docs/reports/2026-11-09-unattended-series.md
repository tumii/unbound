# Unattended series 2026-11-09

Next: D6, O1

Major chain: loop-resample, layer-pair-bounded, layer-bounded-manifest. Minor: py-init-warning, maps-housekeeping, view-cull, scene-viewer-match-modes, sky-stars, sky-sun, update-skatepark. PLAN-stress-host-profile is parked (draft) and not run.

## Decisions taken without the developer

- D1: Order of the minor lane: maps-housekeeping before sky-stars before sky-sun (their plans demand it); py-init-warning and maps-housekeeping first because they are `Pair: low` and independent of the major chain.
- D2: The developer's untracked plans are committed on main one by one, right before their coder starts.
- D3: Plans that change no public header and no code (py-init-warning, maps-housekeeping) skip the tester and go straight to reviewer_low.
- D4: Playtest IDs a plan drafts that already exist in PLAYTEST.md are renumbered on landing (maps-housekeeping's P-MAP-37 became P-MAP-39).
- D5: view-cull ran no art critic: the plan's two scene scripts plus four edge shots (bodies cut by the frame at 720p and 1080p, a body overflowing a close camera, first person) are pixel-identical to main, which answers its "shows every part main shows" criterion directly.

## Open points for the developer

## Plans

### loop-resample
Region boundary loops of `k_layer_gap` and `k_layer_offset` regions get a vertex at every terrain triangle edge, and the terrain clip puts a vertex at every loop vertex on a drawn edge; the skatepark canyon slit is gone in the critic's shots and rabbit_hole is pixel-identical apart from the shaft outline. One round, which only closed contract gaps in the Doxygen (reviewer not rerun; tester re-pinned).
MERGED 8067d47, 653 unit + 2 smoke.
Update checklist: STATUS touched (Maps bullet); issues touched (26-08-03-04 trimmed to item a, new 26-11-09-12, 26-07-19-01 d extended with the critic's moire and lip dashes); PLAYTEST touched (P-REN-65 reworded, P-MAP-37 Known removed, P-MAP-38 added); KEYS unchanged (no binding); MAP unchanged (no header added or moved); plan deleted; worktree removed.

### py-init-warning
`.bazelrc` sets `--incompatible_default_to_explicit_init_py`; the implicit `__init__.py` warning is gone on Linux.
MERGED 5eddce7, 653 unit + 2 smoke.
Update checklist: PLAYTEST touched (P-WIN-07); STATUS, KEYS, MAP, issues unchanged (build flag only); plan deleted; worktree removed.

### maps-housekeeping
`pipe_park` is an internal map, and the map README states that `ground_relative` defaults to false; issue 26-11-09-07 is closed.
MERGED 2d6992e, 653 unit + 2 smoke.
Update checklist: PLAYTEST touched (P-MAP-39); STATUS unchanged (lists no internal map by name); KEYS, MAP unchanged; issues: 26-11-09-07 deleted by the coder, no dangling link; plan deleted; worktree removed.

### view-cull
Rigid mesh draws whose placed bounding sphere lies outside the view volume are skipped (`render/view_cull.hpp`, used by `EntityRenderer::addRigidDraw`). The plan wrongly said no dependency rule changes; the coder added three render-internal edges, which the reviewer accepted. Two comment nits filed rather than run as a round.
MERGED 5fa3769, 654 unit + 2 smoke.
Update checklist: STATUS touched (Rendering 3D conventions); MAP touched (render: `view_cull`); PLAYTEST touched (P-REN-66, P-PERF-09); KEYS unchanged; issues: new nit 26-11-09-13; plan deleted; worktree removed.
