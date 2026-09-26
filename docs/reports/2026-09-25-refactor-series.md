# 2026-09-25 refactor series (weapon housekeeping, suit table, client actions, dependency audit)

Next: D10, O5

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

## Open points (O)

- O1: the 11 red render edges (`hurt_ring`, `overcharge_visual`) still keep `dependency-graph.sh --check` from ever reaching `check_structural_deps.sh`, so the new `//unbound/common` leaf assertion runs only by hand. Debt critic cluster `fix-render-dependency-edges` is still waiting for your accept/dismiss.
- O2: weapon-common-cleanup deleted `k_fired_kinetic_push_cap_vs_disc`: your PLAN-night1 rule "fired kinetic knockback at most 66.6 % of a light disc" is now written nowhere (no header sentence, no static_assert); the test only says "below a disc". Keep it as a documented relation on the table, or drop it? **Answered 2026-09-26: out of scope for this run; balancing rules may move to a test-only state.**
- O3: my write-back commit `2d3f866` staged `docs/` wholesale and so also committed your four untracked backlog drafts `docs/backlog/NEXT--1..4` (content unchanged). Untracking them again (`git rm --cached docs/backlog/NEXT--*.md` + commit) was refused by the auto-mode classifier; your call. I stage explicit paths from now on.
- O4: weapon-behavior-everywhere, art critic should-fix items outside the plan's scope (filed in ISSUES, not fixed): (a) an attached bolt turns with its carrier's walking direction and draws a flight trail, because its pose and trail follow velocity; (b) a sticky grenade on a player is mostly buried in the capsule, red on a red-team suit, with no countdown cue. Pictures: `/tmp/unbound_sv/wbe/`, `/tmp/unbound_sv/wbe_critic/` (`a_top/2800.png`, `c_yaw90/front/3000.png`). The critic calls (a) a blocker if you do not accept a spinning, trailing bolt on a moving player.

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

## Dependency audit

## Points of attention
