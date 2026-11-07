Next: D7, O5

# Buckler series

Plans: `PLAN-buckler-1-wire` .. `PLAN-buckler-4-block` (ready), run strictly in order. `PLAN-buckler-5-visuals` is a draft and is not run.

## Decisions

- D1: The four plans run one at a time in series order: each builds on the one before (plan 1's field feeds plans 3 and 4, plan 2's row and leaf feed 3 and 4, plan 4 needs plan 3's deploy gate), so no second lane.
- D3: The buckler-2 test-contract bullet "none of the four melee colours equals `k_default_weapon_color`" was dropped, not filed: the speed lance's kinetic white already equals the default; the tester pinned sword and buckler only and the reviewer confirmed it as a plan error.
- D4: buckler-1 and buckler-4 ran without an art critic (nothing drawn changes; plan 4 puts block feedback and drawing out of scope); buckler-2 and buckler-3 had one each on scene-viewer batches.
- D5: The developer asked to continue with the step-5 plans; `PLAN-buckler-5-visuals` (superseded stub) was deleted and `PLAN-buckler-5a-pose`, `PLAN-buckler-5b-dome` committed and run in that order (5b reads 5a's header).
- D6: To fix the critic's blocker "the projector does not enclose the fist" inside 5b, the coder moved the projector shell's flat face from the palm's rear face to the wrist joint and grew its radius in 5a's merged `animation/buckler_pose.hpp`, rewriting one 5a test; the view dome became 18 unlit ring-band draws with a linear ramp instead of the plan's four tone bands.
- D2: The leftover probe worktree `worktree-agent-a64e02b4157daf43d` ("not for merge") is left in place for the developer.

## Open points

- O1: Done: the visuals ran as `PLAN-buckler-5a-pose` and `PLAN-buckler-5b-dome`. `PLAN-small-6` and `PLAN-small-7` remain untracked.

- O4: The heavy has four body shields of blocking at 2 energy per hitpoint (P-WPN-69 asks for your judgement); block feedback (a dome flash, a sound, the shooter's hit marker, blocked hitpoints in damage stats) is out of the series and is yours to put in the backlog.
- O2: Worktree directories cannot be removed from inside the sandbox ("Device or resource busy" on sandbox mount points) and auto mode refuses the unsandboxed cleanup: `.claude/worktrees/agent-a3e5dbf8037ff3266` and about 20 stale `.git/worktrees/agent-*` entries from earlier runs remain; a plain `rm -rf` of them outside Claude Code clears them (their branches are deleted or merged, except the probe in D2).
- O3: Resolved by 5a and 5b: the raised buckler is posed and drawn. Blocks themselves still show no feedback (O4).

## Plans

### buckler-1-wire

`AgentMelee` carries `deployed_at`, the tick of the latest hold-to-deploy commit (back-dated for late actions), set by `takeMelee` and carried in both snapshot forms; nothing reads it yet. One round, no fix round; reviewer nits not taken: no test for two late swings admitted on one tick (the last one's tick wins), and the plan's "late plus in-time both admitted" test case is unreachable for any 700 ms melee weapon, since the cooldown is longer than the 20-tick late window.
MERGED 9fc2be8, 616 unit + 2 smoke; snapshot 77, kernel hash `0xbf9f813b819dc36b`.
Checklist: STATUS touched (Current versions); issues unchanged (none filed or closed); PLAYTEST unchanged (nothing reads the field); KEYS unchanged (no binding); MAP unchanged (no header added or moved, one test target); plan deleted; branch deleted, worktree directory left behind (see O2); journals none.

### buckler-2-row

The buckler is the fourth melee row: listed in every loadout list, the browser panel, the info page and a tutorial booth; holding melee deploys it and, until the deploy rules land, locks fire and throws like the lance; it deals and blocks nothing. Its rule leaf `game/buckler.hpp` (setup, block cost, drain) is in. No fix round; reviewer nits not taken: a misplaced test comment in `loadout_stats_test.cc`, a hedged one in `melee_rows_test.cc`. Critic taste items for the visuals plan: the rested grip is unreadable at 720p, and its pale blue reads as a CORE colour on every faction's suit.
MERGED c03b1e3, 617 unit + 2 smoke; snapshot 78, kernel hash `0x81f654da00ceb9ef`.
Checklist: STATUS touched (Current versions, Weapons bullet); issues touched (26-09-30-09 item (d): heavy wrist-laser box gap, pre-existing, from the critic); PLAYTEST touched (P-WPN-67 added, P-WPN-60's combo list); KEYS unchanged (melee key unchanged); MAP touched (`game/buckler.hpp`); plan deleted; branch deleted, worktree directory left behind (O2); journals none.

### buckler-3-deploy

The buckler is raised on a fresh press with energy above 0 and no left-hand reload; while up the gun fires and the arm throws, regen stops, a 20 energy/s drain runs, the wrist laser is off, and it drops at 0 energy or a left-hand reload. The fire gate now refuses a slot whose weapon fires no rounds on every path (closed issue 26-11-05-07; this alone moved the kernel hash). No fix round; reviewer nits not taken: a misplaced BUILD comment in `unbound/kinematics`. Critic: until the visuals plan, a raised buckler shows nothing in first person and reads as a lowered arm from outside (O3).
MERGED cbefad5, 620 unit + 2 smoke; kernel hash `0x36b658b71a91a8c6`, snapshot unchanged (78).
Checklist: STATUS touched (Current versions, Weapons bullet, wrist laser bullet); issues touched (26-11-05-07 closed by the coder, 26-11-07-02 filed for the throw and late-drain test gaps, code link in step()); PLAYTEST touched (P-WPN-68 added, P-WPN-67's interim lock removed); KEYS touched (melee row); MAP touched (`kinematics/buckler.hpp`); plan deleted; branch deleted, worktree directory left behind (O2); journals none.

### buckler-4-block

Once set up, the raised buckler takes every weapon damage instance from the half in front of the view (direct hits, splash, shockwave parts) out of its wielder's energy at 2 per hitpoint; what the pool cannot pay falls through and drops it; push, overcharge and forced flag drops apply as before. One gap-only round (headers and tests, not counted against the budget): the coder stated "absorbed whole raises no `DamageEvent`" in `projectile.hpp` and `shockwave.hpp`, and the tester pinned the direct-hit push, shock overcharge and the flag-drop event under a full block. Planner note: the plan's disc direct-hit smoke was infeasible (a whole small disc breaks a full shield), so the smoke uses a disc splash and the direct hit is covered by pistol tests.
MERGED 7b490cc, 622 unit + 2 smoke; kernel hash and snapshot unchanged.
Checklist: STATUS touched (damage line, Weapons bullet); issues unchanged (none filed or closed); PLAYTEST touched (P-WPN-69); KEYS unchanged (no binding); MAP touched (`kinematics/buckler.hpp` functions, `physics/buckler_block.hpp`); plan deleted; branch deleted, worktree directory left behind (O2); journals none.

### buckler-5a-pose

A raised buckler now holds the left fist straight out along the view, back of the hand up, with the grip closed in it and the gun left in the right hand; `animation/buckler_pose.hpp` adds the setup share and the projector, dome and 2D-slice geometry for 5b. No fix round; reviewer nits not taken: a vague "rotating" sentence in `bucklerProjectorShell`, the right-arm-under-a-switch test only at default pitch. Critic mergeable after one extra batch (the suspected grip through the fist was the hand model's own stub); pre-existing heavy-slot-4 level side arm filed as 26-11-04-04 (e); taste: without the dome the pose reads as pointing, and the arm snaps up in one tick.
MERGED d1b4052, 624 unit + 2 smoke; kernel hash and snapshot unchanged.
Checklist: STATUS touched (Weapons bullet); issues touched (26-11-04-04 item (e)); PLAYTEST touched (P-WPN-70); KEYS unchanged (no binding); MAP touched (`animation/buckler_pose.hpp`); plan deleted; branch deleted, worktree directory left behind (O2); journals none.

### buckler-5b-dome

The raised buckler draws a translucent projector over the left fist (flat face at the wrist) and a dome in front of the body in the owner's effect colour, in 3D for every agent and as half discs in 2D; in first person the dome is a smooth faint tint, clear at the crosshair. One fix round on three critic blockers (projector opaque and clamped, projector not enclosing the mesh fist, hard rings in the view dome) plus the clamped rim, the 2D dome below the ground and a reviewer must-fix (a backspace byte breaking a `\brief`), then one gap-only round (one Doxygen sentence). Critic taste for the developer: faint 2/255 steps may still show in the first-person tint on a dark sky (filed 26-11-07-03 with the unused per-tone path); the ego's projector reads as a disc behind the fist, about a third of the screen wide; the outside dome is subtle at 30 m.
MERGED 9dfbe11, 625 unit + 2 smoke; kernel hash and snapshot unchanged.
Checklist: STATUS touched (Weapons bullet); issues touched (26-11-07-03 filed, code link in `addBucklerViewDome`); PLAYTEST touched (P-WPN-71 added; P-WPN-68, 69, 70 no longer say the buckler is undrawn); KEYS unchanged (no binding); MAP touched (`render:hemisphere_mesh`, the buckler draws in `entity_effects`); plan deleted; branch deleted, worktree directory left behind (O2); journals none.

## Points of attention

- Every tester that added a `stepWorld` smoke target hit the same `unused_deps` allow line it may not write, which cost one coder resume per plan (three of four plans; plan 4's coder brief asked for the line up front but added no test target itself). The tester agent file could let the tester append to `scripts/unused_deps_allow.txt` for its own new test targets, or a shared smoke test target could carry the `:sim` dep once.
- Plan test contracts held three infeasible cases: a late plus in-time melee commit on one tick (cooldown longer than the late window), "no melee colour equals the default" (the lance's white is the default), and a disc direct hit that leaves a full shield standing. The planner's ready checklist could ask for each smoke premise to be checked against the tables.
- Worktree directories cannot be removed from inside the sandbox, and auto mode refuses the unsandboxed `bazel clean`/`rm`; the branch deletes succeed, the directories pile up (O2).
- The scene viewer ran outside the sandbox as `bash <script> <worktree>`, one plain command per batch; the critic needed no extra batch on either visible plan.
- Visual plans whose shells sit on posed geometry (5b's projector on 5a's fist) only show their fit against the mesh suit on screen: the 5a containment test passed on the hand boxes while the drawn mesh fist lay behind the shell's face. A planner check could ask for the drawn mesh's extent, not the box poses, in containment premises.
