# 2026-09-26 playtest-fix series (nine minor plans), attended

Result: all nine merged (last `e9f1157`, main 214/214). One plan used the high pair by its own request (projectile-pair-contacts); no tie-breaker, no third round. New playtest sections §DU-§EC (655-701).

Next: D13, O2

Order, two lanes, at most two coders at once (from the plans' own conflict notes):
- sim lane: projectile-pair-contacts (high pair) -> dash-gravity-loss -> flag-hit-volume-and-mass -> projectile-map-edge
- client/UI lane: hud-findings -> loadout-weapon-cards -> server-view-policy -> client-session-fixes -> tracer-visibility (D8) (last: shares renderers with hud-findings and projectile-map-edge step 3)

## Decisions (D)

- D1: the architecture-debt planning (non-physics extraction) was handed to the idle interactive session unbound-d1 as the planner, with the dependency audit of the 2026-09-25 report as input; its plans are asked to sequence after these nine.
- D2: dash-gravity-loss's worktree was branched from hud-findings' head (I spawned it while standing in that worktree); no rewrite: it merges only after hud-findings, when those commits are already on main.
- D3: hud-findings: the bar value label moves out of the bar body onto the caption row, right-aligned, for every bar, so the new dash markers are never covered (reviewer and art critic blocker; also resolves ISSUES "Status-bar numbers inside the fill"). A visible change to every bar; overrule if you want the numbers back inside.
- D4 (amended in round 2): projectile-pair-contacts: a pair where neither round triggers now stops at its contact point with its new velocity (round 1 also advanced it for the rest of the tick, which reviewer_high found unchecked against the map) (reviewer_high: with end-of-tick positions kept, fast grenades and balls passed through each other, against the plan's Goal and playtest step 4); a pair overlapping at tick start is still never rewound (no freeze). The plan's AC3 ("never assigned from a hit_t interpolation") is narrowed accordingly.
- D5: hud-findings round 2 (vertical bars without markers keep their value inside the bar, above the unit; the vertical energy bar puts it below): I judged the one reshoot myself (`/tmp/unbound_sv/hud4/`) instead of a third critic pass.
- D6: projectile-pair-contacts: the ground sink under a falling round (first contact bit-for-bit main's behaviour) was not made a third fix round; its test was reduced to the plan's promise (never freeze, recover the surface within a few ticks) and a grenade-under-mortar variant added, which passes; the sink is filed in ISSUES.
- D7: flag-hit-volume-and-mass: in a pair with a flying flag where neither round triggers, the partner bounces with its own restitution (not the lesser, which is the flag's 0), as it does off a planted flag; otherwise a grenade stops dead against the cloth and drifts through it (reviewer, contradicting the plan's own "a bouncing partner separates through its own velocity").
- D8: client/UI lane order changed: server-view-policy runs before client-session-fixes (both touch main.cpp; server-view-policy does not touch the loadout screen that loadout-weapon-cards is still being tested on).
- D9: loadout-weapon-cards merged without a second reviewer pass: the reviewer's only must-fix was missing stat tests (now in, catching a rounding defect fixed in round 1); I judged the art round's reshoot myself (`/tmp/unbound_sv/loadout2/`).
- D10: projectile-map-edge: a round that crosses the map edge this tick still gets the direct-hit agent sweep over its whole segment (the plan said stamped rounds skip every pass); literal reading made agents near the edge immune to fast outgoing rounds and broke four SliceWars tests. Rounds stamped on earlier ticks skip everything. Proximity, pair and planted-flag passes stay skipped on the crossing tick (filed).
- D11: client-session-fixes merged without an art critic: its only visible change is the loadout window's title text, and the Escape and cursor behaviour cannot be driven in the scene viewer (menus take no input there); PLAYTEST 692-694 carry it.
- D12: tracer-visibility: on a joining client the round ledger must not take remote rounds from the predicted world (they fly on past a server-side hit until the next full snapshot, so trails overshoot the target); remote rounds come from what the renderer draws (the reconstructor), or, if that is not cheap, a joiner ledgers only its own rounds and a remote point-blank pellet stays undrawn for joiners (filed). The plan assumed the predicted world carries remote rounds as the renderer sees them.

## Open points (O)

- O1: D3 changes the look of every HUD bar (value moves to the caption row).

## Plans
### PLAN-hud-findings

Announcer and score-bar flag lines now read "the flag ..." with "flag" tinted by team, grapple pips wear the grapple colour, the rail slug moved to blue-green, the minimap shows a fading view wedge, the energy bar shows one marker per affordable dash and the empty Match strip is gone. Review and the art critic both caught the value label hiding the dash markers; round 1 moved every bar's value to the caption row (D3) and darkened the wedge for real terrain, round 2 put the speed value back next to its unit (D5).

MERGED `5fd677c`, 208/208 tests. Two fix rounds, counted; reviewer "mergeable"; art critic "mergeable".
- STATUS: unchanged: the plan's changes are presentation; PLAYTEST and ISSUES carry them.
- ISSUES: touched: new "HUD-findings leftovers"; closes "Status-bar numbers inside the fill" and "CTF HUD leftovers" (a).
- PLAYTEST: touched: §DU 655-662.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved (`hud_common_test.cc` is a test).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept until removal works.
- journals: unchanged: none.

### PLAN-dash-gravity-loss

An upward dash now pays the gravity loss of its burn (`dashImpulse(suit, up)`), level and downward dashes are unchanged bit for bit, and the decide and late/apply paths share the one site. No fix round; one contract-gap round (the dash direction's definition in `step()`'s doc), not counted.

MERGED `1f388b8`, 208/208 tests. Reviewer "mergeable after the doc sentence". No art critic: feel only.
- STATUS: touched: new "Upward dashes pay their gravity loss" bullet before the dash-energy one.
- ISSUES: touched: "Dash-energy leftovers" (b) closed, (c) pointed at PLAYTEST 665.
- PLAYTEST: touched: §DV 663-665.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-projectile-pair-contacts (high pair)

Round-round contacts now end triggering rounds at the contact, push continuing ones inelastically, and let two bouncing rounds rebound without ever rewinding to their tick start, so balls under protector fire and mortars hit by bolts no longer freeze mid-air. Review found fast bouncing pairs passing through each other (D4), then the fix's unchecked advance into terrain (D4 amended); a pre-existing ground sink stays filed (D6).

MERGED `69913b5`, 209/209 tests. Two fix rounds, counted; reviewer_high "merge after reducing the sink test", done.
- STATUS: touched: new "Projectile pair contacts" bullet.
- ISSUES: touched: new "Projectile-pair-contacts leftovers"; closes "Weapon-behavior-everywhere leftovers" (f).
- PLAYTEST: touched: §DW 666-669.
- KEYS: unchanged: no bindings.
- MAP: unchanged: `triggersOnProjectileContact` lives in `projectile.hpp`, already listed.
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-flag-hit-volume-and-mass

The flag weighs 10 kg, every push on it is scaled to a tenth, and it has a real pole-plus-cloth hit volume, so discs explode on its cloth, blasts nudge it and grenades bounce off a planted flag. Review found rounds freezing beside a planted flag after a rebound and grenades drifting through a flying flag; round 1 fixed both (D7).

MERGED `07181d0`, 210/210 tests. One fix round, counted; reviewer "mergeable as is". No art critic: behaviour only.
- STATUS: touched: new "Flag hit volume and mass" bullet.
- ISSUES: touched: new "Flag-hit-volume-and-mass leftovers" (rail tunnelling, obstacle pass order).
- PLAYTEST: touched: §DX 670-676.
- KEYS: unchanged: no bindings.
- MAP: touched: physics `flag_hit_volume.hpp` (name-status: header added).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-loadout-weapon-cards

The loadout screen's right column now shows a card per occupied slot, and hovering an option previews it with signed, coloured deltas. The tester's full stat check caught a rounding defect (562.5 printed as 563), fixed in round 1; the art critic's focus-frame and scroll-into-view items were fixed too.

MERGED `f23b625`, 210/210 tests. One fix round, counted, plus a contract-gap round; reviewer "mergeable after tests"; art critic "mergeable"; merged without re-review (D9).
- STATUS: touched: new "Loadout weapon cards" bullet.
- ISSUES: touched: new "Loadout-weapon-cards leftovers"; the old "melee weapon block blank" note updated.
- PLAYTEST: touched: §DY 677-680.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved.
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

## Points of attention
- SendMessage to a pinned coder fails while the session stands in that coder's worktree ("pin-is-protected-checkout"): ExitWorktree first, every time. Leaving a worktree while its own tester or reviewer runs was avoided by running one plan's tester/reviewer/critic at a time.
- Testers and reviewers cannot show that a new regression test fails on the pre-fix code (read-only guard, no throwaway worktree). Twice this left "would it have caught the bug?" open (map-edge roll tests; the client-session smoke tests, which the reviewer showed could not). Consider letting the tester or reviewer check out the pre-fix `.cpp` in a scratch worktree, or asking the coder for a failing-first commit.
- Plans carried facts that had drifted: the snapshot format version (44 vs 47), ImGui closing popups on Escape (needs keyboard nav, which is off), `arm_weapon` vs `arm.weapon`, the predicted world as a joiner's source of remote rounds. The coders' Step 0 mapping caught the names; the behavioural assumptions surfaced only in review. A planner check "every library behaviour the design relies on is cited from source" would have caught two.
- Scene viewer friction cost the most orchestrator time: no `--help`; `--weapons` needs melee first and a fitting suit; the side camera ignores `--distance`; `rolling_hills`' origin sits at the foot of a slope, so level shots hit it (`--spawn air` works); a single `fire` with the chaingun produces nothing (spin-up); the viewer fills no round ledger, so rounds that end between frames cannot be shown. Worth a backlog item alongside `improve-scene-viewer-reach`.
- Two parallel plans appending tests to the same file (`session_test.cc`) conflicted at merge; the coder merged main into its branch (no rewrite). Plans' conflict notes list source files but not test files.
- The worktrees of all nine plans are still on disk and their branches kept (removal blocked by the sandbox, root cause deferred by the developer).

- A tester or reviewer spawned without isolation follows the orchestrator session's current worktree, and a coder spawned with isolation branches from it: switching into a second worktree cut off a running tester, and a coder spawned from inside a worktree branched from that branch. Spawn coders only from main; run one plan's tester/reviewer at a time.

### PLAN-server-view-policy

`server_clamp = no_slice` now forbids the slice view: the flag travels in `SessionInfoData`, a client in such a session is forced into 3D mouselook and X is inert. Review found a 2D-only no_slice host that could not honour the rule and a clamped session announcing a forbidden slice view; round 1 made the 2D host clamp and every clamped session announce "allowed".

MERGED `4563c69`, 211/211 tests. One fix round, counted; reviewer "mergeable". No art critic: the change is to view mode, not how anything is drawn; PLAYTEST 681-683 cover it.
- STATUS: touched: "Session info announcement" clamp values plus a new "Server view policy" bullet.
- ISSUES: touched: new "Server-view-policy leftovers".
- PLAYTEST: touched: §DZ 681-683.
- KEYS: touched: X row notes no_slice.
- MAP: touched: app `view_policy` (name-status: header added).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-projectile-map-edge

Rounds other than the flag now fly past the map edge and fade out over one second instead of exploding on it; the flag still stays in. Review found a round resting or rolling at the edge frozen there until its fuse (round 1 lets it cross) and accepted the coder's crossing-tick agent sweep (D10); the art critic's third batch showed the fade reading as "leaving" from the player's eye.

MERGED `58069d1`, 212/212 tests. One fix round, counted; reviewer "mergeable as is"; art critic "mergeable as is" (three batches, `/tmp/unbound_sv/mapedge*/`).
- STATUS: touched: new "Projectile map edge" bullet.
- ISSUES: touched: new "Projectile-map-edge leftovers".
- PLAYTEST: touched: §EA 684-690.
- KEYS: unchanged: no bindings.
- MAP: unchanged: no header added or moved (`projectile_map_edge_test.cc` is a test).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-client-session-fixes

A joiner now spawns with the arm item it picked, the mouse capture follows whichever screen owns the mouse (so the cursor is back on the spawn screen after a map change), and Escape closes the loadout screen. Review found Escape doing nothing with a combo open, because ImGui ignores it without keyboard nav (a wrong plan assumption), and the client-thread wiring untested; round 1 fixed both.

MERGED `f0f87f1`, 213/213 tests. One fix round, counted; reviewer "mergeable as is"; no art critic (D11).
- STATUS: touched: new "Client session fixes" bullet.
- ISSUES: touched: new "Client-session-fixes leftovers".
- PLAYTEST: touched: §EB 691-694.
- KEYS: touched: Escape closes the loadout screen.
- MAP: touched: app `mouse_mode` (name-status: header added).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.

### PLAN-tracer-visibility

Every shot is now drawn, including rounds that end between frames (a round ledger feeds their muzzle and end into the trails), bullet trails keep a 3 px on-screen floor at range in both backends, and the tutorial boss keeps its shotgun for a target behind it. Review found old trails reappearing after a local respawn and a joiner's streaks overshooting the target (D12); round 1 fixed both, and main was merged into the branch to resolve a test-file conflict.

MERGED `e9f1157`, 214/214 tests. One fix round, counted; reviewer "mergeable"; art critic "mergeable as is" (four batches, `/tmp/unbound_sv/tracer/`).
- STATUS: touched: new "Tracer visibility" bullet.
- ISSUES: touched: new "Tracer-visibility leftovers".
- PLAYTEST: touched: §EC 695-701.
- KEYS: unchanged: no bindings.
- MAP: touched: app `round_ledger`, render `:ended_round` (name-status: two headers added).
- plan file: deleted.
- worktree and branch: worktree left (sandbox), branch kept.
- journals: unchanged: none.
