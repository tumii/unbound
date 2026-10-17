# 2026-10-17 dependency cleanup series

Next: D9, O2

Scope: PLAN-state-datums (phases 1-4, one coder run and merge per phase), then PLAN-unbound-self-contained, then PLAN-shell-orchestrator and PLAN-rules-module in parallel.

## Decisions (taken without the developer)

- D1: PLAN-hold-aim-fire and PLAN-core-tube-arms wait until this series has landed (the state-datums plan forbids them running alongside phases 1 and 3; the developer named this series to run).
- D2: each state-datums phase is its own coder/tester/reviewer loop and its own merge into main (the plan's "phases merge one by one").
- D3: the two follow-up plans are `draft` only because their API sketches wait for the final datum names; after state-datums phases 1-3 landed they were handed to the developer's parallel planner session (developer's instruction), together with a new follow-up plan that removes the series' `//unbound -> //src/unbound` edges.
- D4: state-datums phase 1 keeps `AgentSpawn::loadout` as the weapons-only `AgentLoadout` instead of the sketch's `game::Loadout` (which also holds the suit and would duplicate `suit_type`).
- D5: `AgentIdentity::uid` stays `std::uint64_t` instead of the sketch's `std::string`, so the wire bytes stay unchanged as phase 1 requires.
- D6: structural assertions for `//unbound/kinematics` constrain its libraries only; its tests may use `//src/unbound/testing` like tests elsewhere.
- D7: `deployableSolid` moves to `//unbound/kinematics` with a type-only `kinematics -> world` edge (allowed by the plan), so render keeps calling one box geometry instead of re-deriving it in phase 3; `initialFlags` stays in physics.
- D8: `k_action_late_window_ticks` (a netcode lateness window nothing presentational reads) stays in `//unbound/state/controls.hpp`, and `k_attach_normal_scale` (a state/wire quantum) goes to `//unbound/state`; `k_max_actions_per_message` goes to `net/messages.hpp`.

## Open points (for the developer)

- O1: no `docs/reports/` file records a debt-critic run; one is offered (say the word and it runs alongside the series).

## Plans

### PLAN-state-datums phase 1 (datums)
The datums live in `//unbound/state`, entities are `{spawn, live}`, `WorldState::rules` groups the session rules, and `AgentIdentity` replaces `PlayerTag`/`PlayerInfoData`/`RosterEntryData`, with no behaviour change (same format and hash). Two fix rounds, both BUILD/comment-only (direct `agent_identity` deps; Doxygen damaged by the rename's reflow).
MERGED ddc09bc, 376 tests + smoke green.
Update: STATUS touched (simulation core, netcode identity, arms, teams; trimmed under 45 KB); issues touched (filed nit-26-10-17-01, retitled 26-09-06-04); PLAYTEST unchanged (no behaviour change); KEYS unchanged (no bindings); MAP touched (`//unbound/state` section, dependency line, physics `:types`); plan trimmed (in-progress); worktree and branch removed; no journals.

### PLAN-state-datums phase 2 (kinematics)
Shared geometry, tuning and datum queries moved into `//unbound/kinematics` (assertion 10); physics includes them directly and the old headers forward for outside callers, with no behaviour change. Two fix rounds: the tester's matchers tripped the new assertion (D6), and the constant homes and `deployableSolid` were settled (D7, D8) along with the physics includes that still went through forwarders.
MERGED 44c4edc, 383 tests + smoke green.
Update: STATUS touched (state bullet, wrist laser, aim, look rig paths; at the 45 KB cap); issues touched (filed low-26-10-17-02); PLAYTEST unchanged (no behaviour change); KEYS unchanged; MAP touched (`//unbound/kinematics` section, dependency lines, physics `:types`); plan trimmed; worktree and branch removed; no journals.

### PLAN-state-datums phase 3 (cut)
Render, ui, audio, animation and overview no longer reach physics (assertion 11); all physics forwarders are deleted and about 80 datum-only callers in app, net, sync, replay and preview include state/kinematics directly; 14 tests that step the world moved to app. Two fix rounds, both include/BUILD-only.
MERGED 9dd7fbe, 383 tests + smoke green.
Update: STATUS touched (state bullet, layering constraint); issues touched (13 issue files repointed from deleted physics headers); PLAYTEST unchanged (no behaviour change); KEYS unchanged; MAP touched (dependency diagram, state/kinematics users, overview, replay, input, animation, physics `:types`, tests); plan trimmed; worktree and branch removed; no journals.
