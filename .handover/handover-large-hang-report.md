# Round 1 fixes: commit 63dee93

All three round-1 items are fixed in one commit, 63dee93, on branch worktree-agent-ae092c2af0c6d2b02 (worktree /ai/unbound/.claude/worktrees/agent-ae092c2af0c6d2b02). Only comments and scene scripts changed.
tools/run_tests.sh --config=quiet exited 0: unit stage 841 of 841 tests pass, smoke 15 of 15 pass. check_docs_refs.py --check exits 0.

1. unbound/modelling/suit/tube_arms.hpp (k_tube_rows doc): "measured, not promised" now reads "measured, and promised only where those headers say so (the heavy's stowed_gun_mm >= 0, the right-arm clearance)". Before writing that, I checked that the measureTubeRightArm doc does state an asserted promise on the shipped rows.
2. tools/scene_viewer/scenes/rig_a_idle_heavy.sh: both shots move from 300 to 600 ms. The header says "600ms, once the hang has settled" and is rewrapped to 100 characters.
3. tools/scene_viewer/scenes/rig_d_large_heavy.sh: the timing is rewritten so the mortar can settle before the first shot.
   - The switch to the mortar moves from 300 to 800 ms; shots move from 250, 340, 370, 450 to 700, 840, 870, 950. 700 is the rest shot, the other three cover the draw.
   - Output folders: the existing side camera (suit's right) writes to $out/right, a new left view to $out/left.
   - Left view: body-frame free camera at (-3200, -400, 1500), looking at (0, -400, 1400). The axis order (right, forward, up) comes from scene_script.hpp, so a negative x puts the camera on the suit's left.
   - The header describes both views and the new times, wrapped to 100 characters.

Not checked (no display here): whether the hang has settled by 600 ms (rig_a) and 700 ms (rig_d), and whether the left camera frames the large arm well. Both need checking in the orchestrator's shots.

Open question: P-ARM-71 in the plan names the old rig_d shot times (250, 340, 370, 450). PLAYTEST should use 700, 840, 870, 950.
