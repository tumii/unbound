# 2026-09-25 refactor series (weapon housekeeping, suit table, client actions, dependency audit)

Next: D16, O8

Series order (all serial; the plans share `world_step.cpp`, `sync/serialization.*`, `physics/weapon.hpp` or `projectile.*`): weapon-common-cleanup, projectile-weapon-identity, weapon-behavior-everywhere, flag-as-projectile, arm-item-extensions, suit-common-table, client-actions. Parallel side task: teach `scripts/depgraph.py` about `//unbound/...`.

## Decisions (D)

- D1: The dependency-graph fix for `//unbound/...` runs as a brief-only coder task (no plan file), in parallel with PLAN-weapon-common-cleanup (disjoint: `scripts/` only). It leaves the 11 pre-existing red render edges alone (Debt critic cluster `fix-render-dependency-edges`, still the developer's call).
- D2: arm-item-extensions runs after flag-as-projectile rather than straight after weapon-common-cleanup: its only stated conflict-free window would be alongside weapon-behavior-everywhere, and both touch serialization and the deployable/weapon kernel, so serial is cheaper than a merge conflict.

- D3: depgraph task: the reviewer's two must-fix items were docstring contracts (query flags, `pkgOf` collision rule); ran as a contract-gap round (coder + tester), not counted; merged without a second reviewer pass.
- D4: I edited `docs/GUIDELINES.md` (one example path) because PLAN-weapon-common-cleanup assigns it to the orchestrator; GUIDELINES is not on my usual list.
- D5: projectile-weapon-identity had no art critic: reviewer_high found one visible change, host-session explosions keeping their weapon colour instead of fading white (a fix; joiners already saw colours), which the scene viewer cannot show because it does not go through snapshots; made PLAYTEST 622.
- D6: I lost about five hours overnight: coder_high's round-1 report never arrived as a message and I waited on the completion notice instead of checking the branch. Since then a watchdog alerts me when a coder's transcript goes idle for 20 minutes, and every completion notice without a report sends me to `git log` on the branch.
- D7: weapon-behavior-everywhere: a wire `attach_offset` component above 2^31 mm is rejected (a representational bound, no tuning number); reviewer_high asked who picks it.
- D8: weapon-behavior-everywhere: a detached round with a running countdown is no longer killed by its hard fuse, so the plan's own AC6 ("explodes when its original countdown ends") holds; the plan's `hard_fuse_due` formula alone contradicted it.
- D9: weapon-behavior-everywhere round 2: a loose round (free, countdown running) is exempt from the round-round pair pass and from blast push, like stuck and attached rounds; otherwise several bolts coming off a dead target together froze in mid-air and the next blast launched one ~250 m up (breaking the plan's AC6). The plan text says blasts push every `k_free` round; this narrows it.
- D10: flag-as-projectile: protectors do not target flying flags (the plan gave flag rounds `owner_team` 0, so every protector not owned by the thrower would have shot at them); keeps the pre-plan behaviour. Revisit if turrets should shoot flags.
- D11: flag-as-projectile round 2: I reverted my own round-1 ask (F4, full-rate grapple drag of a landed flag): it kept a flag on a taut rope untouchable and could stall it in the air until its return timer. The drag is back at every other tick with the flag touchable every other tick, closest to main where it was touchable every tick.
- D12: arm-item-extensions: accepted three new allowed edges `render:backend_3d`, `server`, `sync` -> `common` (the plan said "no new edge"; each makes an existing indirect-through-physics dependency direct, which is this series' goal).
- D13: arm-item-extensions merged after its one fix round without a second reviewer pass: the only must-fix was a stale docstring, the rest includes and comments; suite and depgraph check run on main after the merge.
- D14: client-actions brief: the verified addendum (`.handover/client-actions-addendum.md`, re-checked against landed code) is binding where it contradicts the plan; it keeps `arm_weapon` in `AgentArm` riding every snapshot (loadout message carries only the weapons), reversing my pre-series recommendation, because the decoder and flag release need the pair together.
- D15: client-actions: after two fix rounds the only red test was a new lossy map-change case (the map-change Welcome is sent once, unreliably, also on main); you approved a third round (reliable map-change Welcome) on 2026-09-26.

## Open points (O)

- O1: the 11 red render edges (`hurt_ring`, `overcharge_visual`) still keep `dependency-graph.sh --check` from ever reaching `check_structural_deps.sh`, so the new `//unbound/common` leaf assertion runs only by hand. Debt critic cluster `fix-render-dependency-edges` is still waiting for your accept/dismiss.
- O2: weapon-common-cleanup deleted `k_fired_kinetic_push_cap_vs_disc`: your PLAN-night1 rule "fired kinetic knockback at most 66.6 % of a light disc" is now written nowhere (no header sentence, no static_assert); the test only says "below a disc". Keep it as a documented relation on the table, or drop it? **Answered 2026-09-26: out of scope for this run; balancing rules may move to a test-only state.**
- O3: my write-back commit `2d3f866` staged `docs/` wholesale and so also committed your four untracked backlog drafts `docs/backlog/NEXT--1..4` (content unchanged). Untracking them again (`git rm --cached docs/backlog/NEXT--*.md` + commit) was refused by the auto-mode classifier; your call. I stage explicit paths from now on.
- O4: weapon-behavior-everywhere, art critic should-fix items outside the plan's scope (filed in ISSUES, not fixed): (a) an attached bolt turns with its carrier's walking direction and draws a flight trail, because its pose and trail follow velocity; (b) a sticky grenade on a player is mostly buried in the capsule, red on a red-team suit, with no countdown cue. Pictures: `/tmp/unbound_sv/wbe/`, `/tmp/unbound_sv/wbe_critic/` (`a_top/2800.png`, `c_yaw90/front/3000.png`). The critic calls (a) a blocker if you do not accept a spinning, trailing bolt on a moving player.
- O5: flag-as-projectile departed from the plan in four places, all judged justified by reviewer_high (three required for the plan's own ACs): unearth measured at the flag's centre of mass (the plan's point made floor blasts unable to unearth); forced drops run after the blasts, so a carrier killed by a conc hit now conc-drops the flag with its post-blast velocity; a flying flag without its projectile (joined client's lean snapshot) is held, not planted; the grapple can pull flags again. Overrule any of them after the run if you disagree.
- O6: two netcode behaviours need a real two-machine playtest before anything builds on them (PLAYTEST §DT 645-654): late actions within 20 ticks and the reliable map-change Welcome were only exercised in process over `LoopbackLink`.
- O7: `/map` to the map already loaded leaves a joiner on the old world and, since client-actions, silent on events until reconnect (ISSUES "Client-actions leftovers" (a)); the fix is small and named there. Worth doing before the next playtest session that uses `/map`.

## Plans

### depgraph knows `//unbound` (brief-only side task)

`//unbound/common` is now in the graph as the leaf `common` (in-edges core, world, physics); a `//unbound`/`//src/unbound` name collision exits 2; `check_structural_deps.sh` asserts `common` reaches nothing in `//src`. The query changed shape and now shows about 50 real direct edges the old one hid; `--check` still reports exactly the 11 known render edges.

MERGED `3f073db`, 197/197 tests, `depgraph_test.py` 40/40.
- STATUS: unchanged: tooling, no game capability.
- ISSUES: touched: "`check_structural_deps.sh` is red" (masking note), new "Depgraph-unbound leftovers".
- PLAYTEST: unchanged: nothing to play.
- KEYS: unchanged: no bindings.
- MAP: touched: Dependency direction (common leaf, query note), tools/scene_viewer deps.
- plan file: unchanged: none (brief-only).
- worktree and branch: branch deleted; worktree dir removal refused ("Device or resource busy" in the sandbox, outside-sandbox rm denied by the auto-mode classifier): `.claude/worktrees/agent-a86207630fb2d75bc` left for you.
- journals: unchanged: none written.

### PLAN-weapon-common-cleanup

Wrappers, counts, physics-side predicates and `projectile_kind.hpp` are gone; the arm predicates and `weaponFromName` live in `unbound/common/weapon/weapons.hpp`, a blast's push and payload come from its weapon's table row, `k_bullet_heavy` is deleted (format 39). Review found a null dereference in the mine chain for an out-of-set payload (fixed, and the wire now rejects such a payload); 17 targets gained direct `//unbound/common` deps with six new allowed edges.

MERGED `0363c91`, 198/198 tests. One fix round (F1 defect + F2 contract gaps + cheap doc/include items), counted. No art critic: nothing visible changes.
- STATUS: touched: new "Weapon definitions live in //unbound/common/weapon" bullet before "Inventory".
- ISSUES: touched: new "Weapon-common-cleanup leftovers"; closes none.
- PLAYTEST: touched: §DN 618-619.
- KEYS: unchanged: no bindings.
- MAP: touched: new `unbound/common` package entry, physics `projectile_kind.hpp` line, common in-edges (`git diff --name-status` shows `projectile_kind.hpp` deleted, `arm_weapons_test.cc` added).
- plan file: deleted.
- worktree and branch: see below (removal needs you, like the depgraph one).
- journals: unchanged: none written. Also GUIDELINES "Separate data from algorithm" example updated as the plan asked (D4).

### PLAN-projectile-weapon-identity (high pair)

A projectile's `weapon` is now its only identity: kind, chassis and payload are gone from `ProjectileState`, events and `Explosion`; the arm is `PlayerState::arm_weapon`; `grenade.hpp` became `projectile_motion.hpp`. Beyond the plan the wire now rejects bodyless projectile weapons, blast sources without an Explosion row and an `arm_weapon`/`arm_item` pair outside the legal set, and `NetGameEvent` lost its payload byte.

MERGED `4667a24`, 198/198 tests (`grenade_test` deleted, `projectile_identity_test` added). One fix round (wire `arm_weapon` contract, BUILD deps, comments), counted; reviewer_high then "mergeable as is". No art critic (D5).
- STATUS: touched: new "A projectile's weapon is its only identity" bullet.
- ISSUES: touched: new "Projectile-weapon-identity leftovers" (the plan's two follow-ups plus config_server lists, armCarriesMines asymmetry, nits).
- PLAYTEST: touched: §DO 620-622.
- KEYS: unchanged: no bindings.
- MAP: touched: physics projectile line (`projectile_motion.hpp` replaces `grenade.hpp`, helpers, explosion accessors); the name-status diff shows only that pair.
- plan file: deleted.
- worktree and branch: branch left until removal works (see O-list header note); worktree `agent-a59253bd9b82cfc25`.
- journals: unchanged: coder_high's `.handover/PLAN-projectile-weapon-identity.md` lives in its worktree (gitignored), folded here.

### PLAN-weapon-behavior-everywhere (high pair)

Every projectile now follows its weapon's impact behavior and fuse through one `contactRule`; sticky rounds stick to surfaces or ride on players and end by their countdown; joined clients see the attach. Review found and round 1 fixed a sticky round passing through a player standing near a wall; round 2 fixed bolts freezing in mid-air and being launched when several came off a dead player together (D9), and a zero hit velocity.

MERGED `1552ca3`, 199/199 tests. Two fix rounds, both counted; reviewer_high "mergeable as is"; art critic: no blocker, two should-fix outside the plan's scope (O4).
- STATUS: touched: new "Impact behaviors everywhere" bullet.
- ISSUES: touched: new "Weapon-behavior-everywhere leftovers" (art items, the plan's follow-ups, pre-existing pair freeze); "Impaler leftovers" (a) cross-referenced there.
- PLAYTEST: touched: §DP 623-630.
- KEYS: unchanged: no bindings.
- MAP: touched: physics projectile line (`contactRule`, `carryAttachedProjectiles`, `k_attached`); name-status diff adds only `projectile_contact_test.cc`.
- plan file: deleted.
- worktree and branch: worktree `agent-a3ef35e998f6b28f5` left (locked by its agent), branch kept until removal works.
- journals: unchanged: none written.

### PLAN-flag-as-projectile (high pair)

A free flag now flies through the projectile kernel as one 20 kg `k_flag_throw` round that lands and plants, is unearthed by summed blasts and pulled by the grapple. Review accepted all four of coder_high's departures (O5); round 1 stopped flags from destroying mines and drawing protector fire (D10), round 2 reverted my own round-1 grapple ask (D11).

MERGED `e1e1de1`, 199/199 tests. Two fix rounds, both counted; reviewer_high "mergeable as is"; art critic "mergeable as is" after an extra batch (landing, wall slide), one should-fix filed.
- STATUS: touched: new "Flag as projectile" bullet before "Flag physics — the flag as a body".
- ISSUES: touched: new "Flag-as-projectile leftovers"; closes "Flag-physics-2 leftovers" (a).
- PLAYTEST: touched: §DQ 631-638.
- KEYS: unchanged: no bindings.
- MAP: touched: physics `flag_step.hpp`, `flag.hpp` entries; name-status diff shows no added or deleted header.
- plan file: deleted. Its "no caps without asking" rule goes into GUIDELINES only on your word; not written (see points of attention).
- worktree and branch: worktree `agent-a747fe21674613db4` left (locked), branch kept.
- journals: unchanged: coder_high's `.handover/PLAN-flag-as-projectile.md` lives in its worktree; folded here.

### PLAN-arm-item-extensions

Every grapple and protector number now lives in `weapon::Grapple` / `weapon::Protector` extension rows in `//unbound/common`, the turret gun is `Protector::gun`, and `NewtonF64` moved to `unbound/common/units.hpp`; values are bit-identical. Three more targets now depend on `common` directly (D12).

MERGED `fdace24`, 200/200 tests. One fix round (stale `stepProtector` contract, include and BUILD hygiene), counted; merged without re-review (D13). No art critic: nothing visible changes.
- STATUS: touched: new "Grapple and protector numbers in //unbound/common" bullet.
- ISSUES: touched: new "Arm-item-extensions leftovers" (turn-rate question, arm pouch follow-up); closes "Grapple-rope leftovers" (b).
- PLAYTEST: touched: §DR 639.
- KEYS: unchanged: no bindings.
- MAP: touched: `unbound/common` entry (`grapple.hpp`, `protector.hpp`, `NewtonF64`) and common's in-edges (name-status: two headers added).
- plan file: deleted.
- worktree and branch: worktree `agent-a053fe47dce56919e` left, branch kept.
- journals: unchanged: none.

### PLAN-suit-common-table (high pair)

The three suits are rows of `//unbound/common:suit`; the suit CRTP, the physics `SuitType`, the runtime helpers and the four `massForSuitType` copies are gone, and `step` reads `prev.suit_type`. The coder showed the kernel output identical to the old one (replay hash over 8554 signatures, uncommitted), about 125 targets now depend on `common:suit` directly, and four targets dropped physics entirely.

MERGED `b39900b`, 202/202 tests. No fix round; one contract-gap round (preconditions on functions that lost their light fallback, exact parse and decode contracts, spawn-marker suit byte range-checked), not counted. reviewer_high "mergeable as is". No art critic: nothing visible changes.
- STATUS: touched: the "Suits" line in "What works today".
- ISSUES: touched: new "Suit-common-table leftovers"; closes "Physical-damage leftovers" (f).
- PLAYTEST: touched: §DS 640-644.
- KEYS: unchanged: no bindings.
- MAP: touched: `unbound/common` entry (`suit/`), physics `suit.hpp`/`loadout.hpp`/`bot_name.hpp`, invariants line, `input:keymap` and common's in-edges (name-status: `unbound/common/suit/*` added).
- plan file: deleted.
- worktree and branch: worktree `agent-a8b1ce59c313e8d65` left, branch kept.
- journals: unchanged: coder_high's `.handover/PLAN-suit-common-table.md` in its worktree; folded here.

### PLAN-client-actions (high pair)

Clients author their discrete actions with tick and launch basis; the server applies them at that tick, late within 20 ticks with back-dating, rejects the rest, and replies only to the author. `PlayerState` is regrouped into role sub-structs, loadouts left the snapshot, and one reliable stream per joiner now carries actions, verdicts, loadouts and game events. The pre-dispatch addendum (D14) closed ten gaps the parallel-written plan had against the six earlier plans; the tester's lossy smoke test then found in-flight late actions forgotten by the client, fixed in round 1 with a received-seq marker in snapshots.

MERGED `845d09c`, 207/207 tests, wire format 47. Two fix rounds plus a third you approved (D15, the map-change Welcome now survives loss); reviewer_high "mergeable", one pre-existing should-fix filed. No art critic: no visible change beyond timing.
- STATUS: touched: new "Client-authored actions" bullet under Netcode.
- ISSUES: touched: new "Client-actions leftovers"; closes "`GameServer` retains an unread `StateHistory`" and "Netcode simplification pass".
- PLAYTEST: touched: §DT 645-654.
- KEYS: unchanged: no binding changes (slot keys now emit an edge on the press tick; their bindings are the same).
- MAP: touched: physics (`agent_input`, `agent_action`, `player_debug`, `action_gate`), net (`game_events`, message list, `reliable_events` gone). Name-status: those four physics headers and `net/game_events.hpp` added, `net/reliable_events.hpp` deleted.
- plan file: deleted.
- worktree and branch: see points of attention.
- journals: coder_high's `.handover/client-actions.md` lives in its worktree; `.handover/client-actions-addendum.md` and the three `*-rewritten-tests.md` lists are mine, deleted after this log.

## Dependency audit

Measured on `0639c7a` (before) and `845d09c` (after) with `bazel query` and include greps; `scripts/dependency-graph.sh` now sees `//unbound` (first task of this series).

| | before | after |
|---|---|---|
| cc_library targets depending directly on a physics target | 58 | 56 |
| source files outside physics including a physics header | 84 | 80 |
| of those in render / app / ui | 33 / 22 / 7 | 31 / 21 / 6 |
| targets depending directly on `//unbound/common` | 3 | 118 |
| headers in `//unbound/common` / in `src/unbound/physics` | 26 / 48 | 31 / 51 |
| `dependency-graph.sh --check` violations | 11 (render) | the same 11 |

What the series achieved: every weapon, projectile, payload, behavior, fuse, grapple, protector and suit definition now lives in `//unbound/common`, which depends on nothing in `src` (checked structurally); physics lost its suit CRTP, `projectile_kind.hpp`, `grenade.hpp`, the suit/weapon wrappers and every colour; the edges that used to arrive at these definitions through `physics:types` are now explicit `X -> common` edges. What it did not achieve: fewer dependents of physics. Only `render:minimap_layout` and `ui:join_flow` (plus two render tests) dropped physics entirely; consumers still depend on `physics:types` for `PlayerState` and for about fifteen headers that are not physics.

What still does not belong in physics (read-only audit at `a1223f7`, before client-actions, which did not change these): no colour data remains, but `:types` still holds game rules (`flag.hpp`, `deployable.hpp`, `loadout.hpp`, `weapon.hpp`'s arm-item functions, `match_phase.hpp`, `bot_name.hpp`, `shock.hpp`, shield constants in `sim_constants.hpp`, arm/deploy/reload lines in `constants.hpp`), pure definitions (`arm_item.hpp`, `slot.hpp`, `weapon_table.hpp`, `melee_table.hpp`, `projectile_properties.hpp`, `weapon_rating.hpp`) and about 2,000 lines of presentation (`arm_pose.hpp` + `:arm_chain`, `flag_pose.hpp`, `grapple_pose.hpp`, `thruster_layout.hpp`, most of `weapon_pose.hpp`/`weapon_shape.hpp`), plus the UI view model `loadout_stats`. `world` still holds the presentation palettes `projectile_palette.hpp` and `team_palette.hpp`, and `physics:types` keeps a stale dep on `world:projectile_palette`.

Highest-value next moves, in order (each frees named consumers; effort in brackets): (1) drop the stale `physics:types -> world:projectile_palette` dep and `loadout.hpp`'s unused `constants.hpp` include [trivial]; (2) `bot_name.hpp` to common/suit or ui [trivial]; (3) `match_phase.hpp` to common or world [trivial]; (4) `slot`, `weapon_table`, `melee_table`, `projectile_properties`, `weapon_rating` to `common/weapon`: frees render hud_layout/visuals/weapon_pips/melee_trail, audio, app loadout, serve [small]; (5) `arm_item.hpp` plus the arm-item functions and their reload constants as an ArmItem table in common: frees `render/hud.cpp`, `input/keymap.hpp`, serve, app [small/medium]; (6) shield and shock rule constants into common tables [small]; (7) `loadout.hpp` to a common (or new `//unbound/game`) package after 4 and 5: app, serve and scene_viewer then need no physics [medium]; (8) `loadout_stats` to app/ui [small]; (9) presentation poses out to render, splitting `weapon_pose`/`weapon_shape` at the muzzle/throw geometry the sim reads [medium/large]; (10) flag and deployable definitions to common, keeping `FlagState`/`DeployableState` with the world state [medium, now unblocked by client-actions' state split]. Also consider moving the two palettes from `world` next to `common/color.hpp`. What should stay in physics: the kernel (collision, volumes, movement, contacts, grapple and tether, explosion, projectile motion and contact rule, impact damage, the step functions), physical tuning, suit body and motion derivations, and the muzzle/throw geometry the sim reads. Whether game rules belong in common or in a new `//unbound/game` package is a design call for you; the backlog draft `NEXT--1--investigate-architectural-debt` is the natural home.

## Points of attention

- **Stalls.** The run lost about five hours overnight: a coder's report never arrived as a message and I waited on its completion notice (D6). Three more reports went missing later; each time the branch already held the work. A watchdog on worktree file activity plus "a completion notice without a report means read `git log`" kept that to minutes; both belong in ORCHESTRATION.md.
- **Parallel-written plans.** The net plan written alongside the refactor had ten real gaps against the six plans before it (flag as projectile, attach events, the arm-throw timer, spawn ticks, wire layout). A read-only cross-check against landed code right before dispatch, handed to the coder as a binding addendum, is cheap and should be a loop step whenever plans are written in parallel. Planner nits collected on the way: acceptance greps that match unrelated names (`k_protector_tower`, "light/medium/heavy"), "no new package edge" claims that were false for common (three plans), a test contract that forbade byte offsets the header documents, and `hard_fuse_due`/AC6 contradicting each other.
- **Tester reach.** The best defects of the series came from testers driving `stepWorld` or a lossy `LoopbackLink` end to end (sticky pass-through, frozen loose rounds, forgotten late actions, lost map-change Welcome); unit tests alone passed each time. Keep asking for one real-path smoke per plan. Testers could not edit `*.test.cpp` files (guard), so common tests landed in parallel `*_test.cc` targets; worth aligning the guard or the naming.
- **Scene viewer.** My first art-critic scene put a bot on the flat fixture's invisible edge wall, and a flag throw's wind-up shifted every intended frame by 0.4 s; `scene_trace` first and pictures second caught one, the critic caught the other. The fixture's walls and throw wind-ups deserve a line in STATUS "Scene viewer".
- **Worktrees.** All eight worktree branches of this run are deleted (merged). Their directories under `.claude/worktrees/agent-*` and the matching `.git/worktrees/*` entries could not be removed ("Device or resource busy" inside the sandbox; the outside-sandbox `rm` was refused by the auto-mode classifier). `git worktree list` shows only main and `git fsck` is clean. Root cause pending, as you said.
- **Tooling.** `dependency-graph.sh --check` has been red on the same 11 render edges for the whole series, so `check_structural_deps.sh` (including the new "common reaches nothing in src" assertion) never runs through the wrapper, and `depgraph_test.py` is not a Bazel target. `collision_performance_test` failed three times under full-suite load. The pre-commit clang-tidy step cannot find `mp-units/compat_macros.h` for `quantity_matchers.hpp` (non-fatal).
- **Kernel identity.** The suit refactor's bit-identity with the old kernel rests on an uncommitted replay-hash patch; a committed golden hash would make the next refactor of this kind checkable by anyone.
- **My own slips.** I staged `docs/` wholesale once and committed your backlog drafts (O3); since then only explicit paths.

## Points of attention
