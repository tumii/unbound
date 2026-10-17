# 2026-10-17 dependency cleanup series

Next: D15, O3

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
- D9: state-datums phase 4: a joined client derives other agents' dash, shield block and grapple miss from snapshot-to-snapshot changes and its reconcile replay; a hit it never simulated gets an approximate damage yaw (from the velocity loss) instead of a yaw on the wire, which the plan rules out.
- D10: GUIDELINES' two `core/units.hpp` mentions were repointed to `unbound/common/units.hpp` by the orchestrator at merge, as PLAN-unbound-self-contained assigned (path only, no rule change); issue nit-26-09-27-03 item (c) closed with it.
- D11: on the developer's instruction (host needed for other work) every agent and the orchestrator's own gate runs cap bazel at half the host: `--jobs=8 --local_resources=cpu=8 --local_resources=memory=15000 --local_test_jobs=8` (16 cores, 30 GB), passed through `tools/run_tests.sh`'s arguments; `.bazelrc` unchanged.
- D12: shell phase 4 keeps the trajectory-preview and ballistic-tilt caches in app (their helpers depend on `physics:sim`, which assertion 14 keeps out of shell); they move once that physics edge is gone or with the scene phase.
- D13: the developer decided issues 26-10-17-09 (held toggle keys ignore repeats) and 26-10-17-10 (UI takes precedence over spawn-map clicks); both run as a small routing loop beside shell phase 6, outside any plan.
- D14: the developer allowed, for now, that the shell's death and funnel modules write each other's state (issue 26-10-17-16 (b)) instead of the plan's single-writer design; phase 9 documents it in both headers and drops the item.

## Open points (for the developer)

- O1: no `docs/reports/` file records a debt-critic run; one is offered (say the word and it runs alongside the series).
- O2: for the planner: state-datums phase 4 stamps a late authored dash at the step's tick, not the action tick (the plan's fold sketch says so, but it shifts a lagged joiner's dash flash on the host by the lateness), and keeps the sketch's raw `PresentationSample const*` against GUIDELINES' "references and optional over raw pointers"; the exact damage yaw for unsimulated hits on a joined client would need a wire field (D9).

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

### PLAN-state-datums phase 4 (presentation)
Presentation (`AgentPresentation`/`FlagPresentation`) left the state and the network snapshot: `stepWorld` emits samples that every viewer folds, a joined client derives other agents' dash, shield block and grapple miss from snapshot-to-snapshot changes (D9), and replays record the folded presentation; snapshot format 62, replay format 2, kernel hash re-pinned. All 55 scene-viewer shots are byte-identical to main; the art critic found nothing introduced. Round 1 fixed the joined-client gap and restored the shield-block contract; round 2 was header wording plus one contract test (contract pinning only).
MERGED ac92a62, 385 tests + smoke green.
Update: STATUS touched (snapshot/replay format, kernel hash, state bullet, shield block, chaingun spin; trimmed to the cap); issues touched (filed low-26-10-17-03 remote spin flicker, low-26-10-17-04 remote dash flash at high lead, links in game_client.cpp; art critic's pre-existing items all match open issues); PLAYTEST touched (P-NET-11, P-REP-14); KEYS unchanged (no bindings); MAP touched (`agent_presentation.hpp`, `presentation_fold.hpp`); plan deleted (all phases on main); worktree and branch removed; no journals.

### PLAN-unbound-self-contained
`src/unbound/core` moved into `//unbound/common`, the three structure-data headers into `//unbound/structure` and the quantity matchers into `//unbound/test_support`; no `//unbound` target reaches `//src` any more (assertion 13), with no behaviour, format or hash change. No fix round on defects; one comment-only round (stale `core` mentions, a false depgraph docstring example).
MERGED fe3e07f, 385 tests + smoke green.
Update: STATUS touched (render interpolation and untyped-render paths, layering line); issues touched (26-10-17-02 closed by the coder, nit-26-09-27-03 (c) closed, two "Where:" lines repointed by the coder); PLAYTEST unchanged (no behaviour change); KEYS unchanged; MAP touched (dependency diagram, leaves, `//unbound/structure` and `//unbound/test_support` sections, `common` headers, `core` section removed, world/state/kinematics/keymap/animation/preview/render/replay/overview/scene_viewer deps); GUIDELINES paths (D10); plan deleted; worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 0 (frame)
`//src/unbound/shell` exists with the SDL-free key vocabulary, `ShellBindings`, the session datums and `FrameInputs`; main pumps SDL once per frame through `app/frame_pump` and its handlers read shell events, with key behaviour unchanged (assertion 14 keeps shell free of SDL and ImGui). One fix round: `matchesButton` got a defined result above button 32, the dead `app::matchesBinding` was deleted, plus doc nits; the reviewer accepted the coder's three departures from contradictory plan wording, which went to the planner.
MERGED f3eb928, 387 tests + smoke green.
Update: STATUS touched (main.cpp bullet); issues unchanged (nothing deferred); PLAYTEST touched (new SHELL area, P-SHELL-01..04, repeated after each phase); KEYS unchanged (no binding changed); MAP touched (`shell` section and diagram line, app, input `bindings`, replay `status`); plan untrimmed (the planner's uncommitted wording fixes sit in it); worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 1 (requests)
Every request main sends the session threads is issued through `shell::issue` into one per-frame `ShellRequests` and published at frame end; `playback_command` and `time_scale` moved into shell with it. No fix round; the reviewer found that requests of one frame now apply in the session's fixed read order (filed low-26-10-17-05).
MERGED d7e15b7, 388 tests + smoke green.
Update: STATUS touched (main.cpp bullet; trimmed to the cap); issues touched (filed low-26-10-17-05, link in main.cpp); PLAYTEST unchanged (P-SHELL-01..04 repeat); KEYS unchanged; MAP touched (shell `requests`, `playback_command`, `time_scale`; removed from app); plan trimmed (phases 0-1 on main); worktree and branch removed; no journals.

### PLAN-rules-module
The match is a pure `MatchState` datum in `//unbound/state` stepped by `rules/match.hpp` (`stepMatch`, `applyMatchAction`), stats fold in `rules/stats.hpp`, overtime/slice wars/spawn select moved from server, `game_mode`/`match_event` moved to `//unbound/game`, and `WorldState` lost its phase, with `GameServer` reduced to a facade. One fix round: the unbuildable defaulted equality on deployables and match steps was removed, two replay comments and three `match.hpp` contract sentences fixed, main merged in; the round-1 reviewer could not run gates (its sandbox was pinned to another worktree), so round 2 ran with a fresh reviewer started from the branch's worktree.
MERGED 5b91ca5, 391 tests + smoke green.
Update: STATUS touched (game modes section: match datum, paths, banking in every phase; trimmed to the cap); issues touched (filed low-26-10-17-06 warmup scores carry into live, nit-26-10-17-07 move leftovers, links in rules/match.cpp and match_test.cc; repointed 26-08-04-10 and 26-09-03-08); PLAYTEST touched (P-MOD-13 duel cycle, P-MOD-06 to repeat); KEYS unchanged; MAP touched (`rules` section and diagram line, `//unbound/game` leaves, `//unbound/state` match/stats, server, world leaves); plan deleted; worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 2 (hot reload)
The HUD layouts and crosshair set live in `shell:hot_reload` (`updateHotReload` polls once a second, an on-disk edit still shows in the same frame) and `hud_state` moved to shell; main merged in after rules-module with no conflict. No fix round; the reviewer confirmed timing, order and outputs identical to the old block and found the failure cases undocumented (filed).
MERGED 77af933, 392 tests + smoke green.
Update: STATUS touched (HUD bullet); issues touched (filed low-26-10-17-08, link in shell/hot_reload.hpp); PLAYTEST unchanged (P-SHELL-03 covers the reload); KEYS unchanged; MAP touched (shell `hot_reload`, `hud_state`; removed from app); plan trimmed (phases 0-2 on main); worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 3 (routing)
`shell::routeEventStep` classifies each event into `ShellCommand`s and main performs them, handler by handler with the context rebuilt from live state, so key behaviour is unchanged (ImGui, walkthrough and binding capture now sit behind the first route); `killcam` moved to shell. One fix round (an unused-deps failure in the new test, plus gate and field Doxygen); its diff was documentation and one include, verified by the orchestrator instead of a second review, and the tester then covered the cases the reviewer listed. The plan's "repeats never toggle" and "ImGui blocks map presses" misdescribed today's code: today's behaviour was kept and both went to the developer as `Decide:` issues.
MERGED e5a3ab4, 393 tests + smoke green.
Update: STATUS touched (main.cpp bullet); issues touched (filed low-26-10-17-09 and -10 as Decide, -11 routeEvents frozen context for phase 9, links in shell/routing.cpp); PLAYTEST unchanged (P-SHELL-01..04 repeat, P-SHELL-01/02 most at risk); KEYS unchanged; MAP touched (shell `routing`, `killcam`; removed from app); plan trimmed (phases 0-3 on main); worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 4 (controls)
`shell::updateControls` turns action levels and the ego context into the player's input (modal gate, FOV, hold/toggle keys, tutorial gates), with five helpers moved from app; camera and funnel values arrive in a `ControlsContext` until their modules exist, and the preview caches stay in app (D12). No fix round; the reviewer found behaviour identical to the old block and only clean-ups (filed).
MERGED 89c034d, 394 tests + smoke green.
Update: STATUS unchanged (no behaviour change; the main.cpp bullet already names the shell); issues touched (filed nit-26-10-17-12, link in shell/controls.hpp; repointed 26-09-02-06); PLAYTEST unchanged (P-SHELL-01 covers FOV and C/V); KEYS unchanged; MAP touched (shell `controls` and helpers; removed from app); plan trimmed (phases 0-4 on main); worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 5 (cameras)
`shell::CameraState` owns every camera local of main (views, mouselook, kill-cam save/restore, watching, spectator, listener) and its updates run at their old points in the frame as several entry points; view helpers moved from app. One fix round (unused-deps failure in the new test, header gaps), verified by diff. Its first commit is not green on its own (fixed two commits later; history not rewritten). The relative mouse is now read once per frame; the reviewer found that invisible, P-SHELL-01/04 cover the feel.
MERGED 02f615f, 395 tests + smoke green.
Update: STATUS unchanged (no behaviour change); issues touched (filed low-26-10-17-13 single updateCameras owed, link in shell/cameras.hpp); PLAYTEST unchanged (P-SHELL-01..04); KEYS unchanged; MAP touched (shell `cameras` and helpers; removed from app); plan trimmed (phases 0-5 on main); worktree and branch removed; no journals.

### Routing decisions (D13, outside the plans)
Held toggle keys (N, F3, F5, Z, X, view keys, tutorial K) and the team, spectate and loadout keys act once per press, and a spawn-map press that ImGui takes starts no pick or pan (releases still end a started one). One fix round: the first version let F3/F5 repeats fall through to the funnel keys, which would have put a watcher holding F3 on team 3; the funnel keys now ignore repeats too. A pre-existing overlap of F3's two meanings while watching was filed.
MERGED bea616b, 395 tests + smoke green.
Update: STATUS unchanged (no bullet describes held keys); issues touched (closed 26-10-17-09 and -10 by the coder, filed low-26-10-17-14 with its link in shell/routing.cpp); PLAYTEST touched (P-HUD-13); KEYS touched (LMB/RMB over panels, held keys act once); MAP unchanged; no plan; worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 6 (death)
`shell::DeathState` owns the death edge, grace, held respawn and release latch, and turns them into the cameras' kill-cam and zoom requests; `ScreenState` came forward from phase 7; main merged in after the routing fix without conflict. One fix round, Doxygen only (fields behind five phrases, the cameras-before-death hand-off), verified by diff; the `std::function` respawn hook and the other interim hand-offs to main are tracked for the funnel phase.
MERGED ed9758c, 396 tests + smoke green.
Update: STATUS unchanged (no behaviour change); issues touched (filed low-26-10-17-15 with its link in shell/death.hpp, rewrote 26-10-17-13's death-zoom text, trimmed 26-10-03-07 item (e)); PLAYTEST unchanged (P-SHELL-01 K/M, P-SHELL-02 kill-cam); KEYS unchanged; MAP touched (shell `death`, `screen_state`); plan trimmed (phases 0-6 on main); worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 7 (funnel)
`shell::FunnelState` owns the join funnel (team, loadout and spawn picks, remembered spot, map screen, watching, spawn-screen exit, RespawnKey/MapKey), panel clicks reach it the next frame, and death writes it directly, which retired the death module's publisher hook and effect struct (one spawn-body function pointer remains, because the body factory needs physics). No fix round; the reviewer found the move faithful and the developer-decided routing intact, and asked for its deferred design points to be filed, among them a decision on death and funnel writing each other's state.
MERGED 0be8641, 397 tests + smoke green.
Update: STATUS touched (panel clicks next frame; trimmed to the cap); issues touched (filed low-26-10-17-16 with its link in shell/funnel.hpp, -15 trimmed by the coder and linked at `SpawnBodyFactory`); PLAYTEST unchanged (P-SHELL-01 funnel and spawn steps); KEYS unchanged; MAP touched (shell funnel, funnel_state, loadout_notice; rules <- shell); plan trimmed (phases 0-7 on main); worktree and branch removed; no journals.

### PLAN-shell-orchestrator phase 8 (HUD and scene)
`shell::frame_assembly` builds the HUD inputs and the scene (layout choice, HUD pointer and drags, sub-tick, names, replay label, death-zoom pose); `frame_scene` and `replay_label` moved to shell. Ten scene-viewer shots (player HUD at 720p and 1080p, spectator HUD, third and side cameras, two menus) are byte-identical to main; the art critic found nothing introduced and listed pre-existing HUD overlaps (filed). One fix round: two missing preconditions in the header and a vacuous fps test.
MERGED 901419d, 398 tests + smoke green.
Update: STATUS unchanged (no behaviour change); issues touched (filed low-26-10-17-17 HUD overlaps and -18 assembly interim shape, links in shell/frame_assembly.hpp); PLAYTEST unchanged (P-SHELL-01..04; timeline scrub, Tab scoreboard, REC/SAVED, refused-exit blink and checkpoint are unphotographed and covered there and by P-REP); KEYS unchanged; MAP touched (shell frame_assembly, frame_scene, replay_label; removed from app); plan trimmed (phases 0-8 on main); worktree and branch removed; no journals.
