# Unattended series 2026-11-09

Next: D8, O4

Major chain: loop-resample, layer-pair-bounded, layer-bounded-manifest. Minor: py-init-warning, maps-housekeeping, view-cull, scene-viewer-match-modes, sky-stars, sky-sun, update-skatepark. PLAN-stress-host-profile is parked (draft) and not run.

## Decisions taken without the developer

- D1: Order of the minor lane: maps-housekeeping before sky-stars before sky-sun (their plans demand it); py-init-warning and maps-housekeeping first because they are `Pair: low` and independent of the major chain.
- D2: The developer's untracked plans are committed on main one by one, right before their coder starts.
- D3: Plans that change no public header and no code (py-init-warning, maps-housekeeping) skip the tester and go straight to reviewer_low.
- D4: Playtest IDs a plan drafts that already exist in PLAYTEST.md are renumbered on landing (maps-housekeeping's P-MAP-37 became P-MAP-39).
- D5: view-cull ran no art critic: the plan's two scene scripts plus four edge shots (bodies cut by the frame at 720p and 1080p, a body overflowing a close camera, first person) are pixel-identical to main, which answers its "shows every part main shows" criterion directly.
- D6: update-skatepark merged without holding for the canyon-end look: the plan already hands that decision to the developer's playtest, and the critic agreed after a second batch. The stub is filed as low 26-11-09-14 and the plan's P-MAP-39 became P-MAP-40.
- D7: scene-viewer-match-modes merged on my own look at the reshot strip (b_r1) instead of a second critic run: the critic's blocker named the exact corrected picture (the strip at `--at 0`), and the reshot frame shows it; the critic's other findings were pre-existing and are filed as low 26-11-10-01 and nit 26-11-10-02.

## Open points for the developer

- O1: Skatepark canyon end (P-MAP-40, ISSUE 26-11-09-14): beyond each border the canyon's cut faces form an 8 m three-sided stub with no floor or top, closed by a level end wall; from the lower floor the canyon reads as walled shut. Accept the look, or have the renderer stop region walls at the extent. Shots: `generated/sv/update-skatepark/extra2/stub_from_above/100.png`, `map_b/rim_border/100.png`.
- O2: A coder ran `/tmp/claude-1000/step3.py`, a leftover from an earlier session (3 Nov) at a fixed shared path, which edited four render files in its worktree; it reverted them before committing (diff kept in that worktree's `.handover/foreign-render-edits.patch`). Nothing was lost, but agent scratch files at fixed names under `/tmp/claude-1000/` can collide across sessions; the coder contract could require `$TMPDIR` or a per-run directory.
- O3: Sun size (P-REN-68): the three shipped suns use the true 0.53 degrees, about 6 px at 720p and 10 px at 1080p. The critic reads that as a point, not a sun: it competes with real targets in the sky and nearly vanishes on the hazy photo skies of katabatic_ta and drydock_ta. It recommends `"diameter_deg": 1.5` on all three maps (one manifest line each, no plan needed). Shots: `generated/sv/sky-sun/extra/katabatic_ta/500.png`, `extra/rabbit_hole_1080/500.png`.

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

### update-skatepark
Skatepark rebuilt at 536 m x 664 m with lower relief and a canyon from border to border; the generator reproduces the checked-in outputs byte for byte. One round of comment and docstring fixes (the canyon's maximum extent and the way-wall clearance now in the map contract; script e re-traced); critic mergeable after a second batch.
MERGED 3c7b02a, 654 unit + 2 smoke.
Update checklist: PLAYTEST touched (P-MOV-14, P-MOV-21, P-MOV-20, P-MAP-20, P-MAP-21, P-REN-20 coordinates; new P-MAP-40); issues touched (nit 26-10-11-16 trimmed, low 26-10-31-07 spawn updated, low 26-10-21-11 and 26-10-28-04 marked old-map numbers, new low 26-11-09-14 with its link in `gen_skatepark.py`); STATUS unchanged (names no skatepark layout); KEYS, MAP unchanged; plan deleted; worktree removed.

### layer-pair-bounded
A ceiling layer flagged `pair_bounded` makes its slab exist only inside its `k_solid` `k_layer_gap` footprint regions; one byte per layer in `.fpsmap`, kernel hash unchanged. Two rounds: round 1 fixed a hole the plan's own sketch carried (the flag was honoured on layer 0 and even layers) and added two header sentences; round 2 corrected one of those sentences (outside the extent, footprints come from the nearest border cell and the unclamped point is tested against them).
MERGED ecd9b42, 656 unit + 2 smoke.
Update checklist: STATUS touched (Simulation core: bounded pair); STATUS version block unchanged (`.fpsmap` stays "rebake all"); issues: new nit 26-11-10-00; PLAYTEST, KEYS unchanged (no visible or bound change); MAP unchanged (no header added or moved); plan deleted; worktree removed.

### scene-viewer-match-modes
The match HUD derivation moved from `main.cpp` into `app::matchHudViewFrom` statement for statement, and the scene viewer stages mode, phase, banner and named agents through it; three canned shootout scenes. One round: a warm-up frame for `--match` (the intermission strip was hidden on the first frame) and a split BUILD comment. The smoke's PNG half was run outside the sandbox and passes.
MERGED 69e7e45, 657 unit + 2 smoke.
Update checklist: STATUS touched (scene viewer bullet); MAP touched (app: `match_hud_view`; scene_viewer deps and fixtures); issues: new low 26-11-10-01 (HUD overlaps with long names, banner colours) and nit 26-11-10-02 (viewer fixture chatter); PLAYTEST unchanged (plan adds none; P-MOD-55 and P-MOD-62 stay); KEYS unchanged; plan deleted; worktree removed.

### layer-bounded-manifest
A manifest sets a bounded pair with `"bounded": true` on a ceiling layer; the bake rejects it on layers the sim ignores and without a footprint, checks layer order only where it matters to the pair (which also rejects inverted samples inside a footprint), and serialise, export and the map editor keep the key. No round; reviewer mergeable with nits. The planner revised the plan after the coder started; the coder got the changes as notes. The editor checkbox is unphotographed (browser tool): P-MAP-41.
MERGED a97c05a, 658 unit + 2 smoke.
Update checklist: STATUS touched (Simulation core: manifest key and two-cell rule); PLAYTEST touched (P-MAP-41); issues unchanged (no leftovers worth a file: the reviewer's nits are an unreachable early return and test distance wording); KEYS unchanged; MAP unchanged (no header added or moved); plan deleted; worktree removed.

### sky-stars
A map's skybox has a `stars` switch (manifest `skybox.stars`, last byte of `.fpsmap`, editor checkbox); the eleven day and overcast maps turn it off. No round; reviewer and critic mergeable (critic checked the night map's 348 star pixels against the day skies: none left). The plan's P-REN-66 and P-MAP-38 were taken and became P-REN-67 and P-MAP-42.
MERGED f5252a3, 658 unit + 2 smoke.
Update checklist: MAP touched (render `sky.hpp`); PLAYTEST touched (P-REN-67, P-MAP-42; P-MAP-35's known "stars over the day sky" removed); STATUS unchanged (no bullet names the sky; `.fpsmap` stays "rebake all"); KEYS unchanged; issues unchanged; plan deleted; worktree removed.

### sky-sun
A map's skybox can carry a sun (`skybox.sun`: azimuth, elevation, optional diameter), oriented with the map at bake and drawn per fragment by the skybox shader; rabbit_hole, katabatic_ta and drydock_ta ship one at the true 0.53 degrees. One round: a header sentence on error messages and a layout comment; the tester had opened the map compiler's visibility to the render package for its smoke, which the reviewer rejected (json/stb would have been linkable into the game) and the tester moved the smoke into world. Critic: disc round and on its predicted pixel within half a pixel on all three maps; size left to the developer (O3).
MERGED b987047, 658 unit + 2 smoke.
Update checklist: MAP touched (render `sky.hpp`: `sunDisc`); PLAYTEST touched (P-REN-68, renumbered from the plan's P-REN-67); issues: new low 26-11-10-03 (white triangle in the sky, no code locus yet); STATUS unchanged (no bullet names the sky; `.fpsmap` stays "rebake all"); KEYS unchanged; plan deleted; worktree removed.

## Points of attention

- Playtest IDs collided four times: plans written in parallel each took the next free ID at writing time (P-MAP-37, P-MAP-39, P-REN-66/67, P-MAP-38). Renumbering on landing worked, but planners running side by side need a shared reservation, or should leave the ID to the orchestrator.
- Two plan sketches carried defects the pair caught: layer-pair-bounded's `isPairFootprint` ignored the layer rule the same plan's header text stated, and view-cull claimed no dependency rule would change although every new target needs one. A planner check "every new target has its dependency-rule line" and "the sketch honours each header sentence" would have caught both.
- A tester changed production BUILD visibility to place a smoke test (sky-sun); the reviewer caught it. The tester's file could say that visibility and production deps are never its to change; a smoke that needs two packages stays in the lower one and asserts the inputs.
- A planner edited a plan after "ready" while its coder ran; the change reached the coder only through the orchestrator. Planners should message the orchestrator instead.
- STATUS sat at its 45 KB cap all series; every plan's line cost a trim elsewhere (about 3 KB cut in total, mostly in the match, weapon and netcode bullets). A decision on what moves out of STATUS would end the churn.
- The scene viewer hid ImGui auto-resize windows on the first frame for `--match`; any new HUD flag needs the warm-up frame too. The critics' pixel-measured placement and star counts were the most useful evidence of the series.
