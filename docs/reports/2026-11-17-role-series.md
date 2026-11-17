# Spotting and roles series (2026-11-17)

Next: D2, O5

Lane: the spotting-and-roles plans, run one after another; runs alongside the visual-fidelity lane (docs/reports/2026-11-17-visual-fidelity-series-3.md).

## Decisions (taken without the developer)

- D1: PLAN-role-pick-server's plan file is left on main undeleted after its merge, because it carries your uncommitted edit (scope moved between the funnel and scoreboard plans); delete it or let me once you have committed that wording where it belongs.

## Open points (for the developer)

- O4: ISSUE 26-11-17-10 Decide: carrier-kill points still pay within 5 s after the carrier died and respawned (plan wording allows it).

- O3: pressing your own team's F key on the spawn screen clears the picked role and shows the role step again (plan's API sketch wording; the Design sentence only named the reopened panel). Confirm intended.

- O2: ISSUE 26-11-17-07 Decide: a refused team switch still sets the requested role on the old team (keep, or apply only on success). Best settled before PLAN-role-pick-funnel.

- O1: README lists the nine default callout names north-first while `k_default_callout_names` is south-first (index 0 South West), as the plan asked; tell the planner if index order should read in the README.

## Plans

### PLAN-map-callouts
Callouts are map data (manifest key, `.fpsmap`, orientation, export) with `calloutAt` falling back to nine compass cells; nothing in game reads them yet. Reviewer nit (loadMap Doxygen says "name count" for name length) left as is.
MERGED 5a5f833, 734 unit + 2 smoke.
Update: STATUS touched (maps bullet); issues unchanged (none filed or closed); PLAYTEST unchanged (no visible change); KEYS unchanged; MAP touched (world: map_callout, callout_area); plan deleted; worktree removed; journals none.

### PLAN-player-role-type
`PlayerRole` is a five-value leaf in `game/player_role.hpp` (CTF only); the summary decoder accepts its range and the role cell shows its abbreviation; `roleOf` still decides the role. Wire role bytes renumbered (offense 1->2, defense 2->3), accepted by the plan. Reviewer nits: transitive include filed as ISSUE 26-11-17-06; the string table `k_player_role_texts` is public beyond the plan's API sketch (left as is).
MERGED 325d9ea, 735 unit + 2 smoke.
Update: STATUS touched (match summary bullet); issues touched (26-11-17-06 filed, code link in messages.cpp); PLAYTEST unchanged (cell text only for roles roleOf never yields); KEYS unchanged; MAP touched (game: player_role); plan deleted; worktree removed; journals none.

### PLAN-role-pick-server
The server records each player's chosen CTF role (reset on team change, removal or mode-kind change, kept across maps), the role rides team requests and stats rows, and the summary shows it; `roleOf` is gone. One header-only round closed a confirmed contract gap (setModeRules keeps teams), not counted against the budget; also closed ISSUE 26-11-17-06.
MERGED bd7d4a9, 735 unit + 2 smoke.
Update: STATUS touched (match summary bullet, roles); issues touched (26-11-17-06 closed by the coder, 26-11-17-07 Decide filed with code link); PLAYTEST unchanged (no client sends a role yet); KEYS unchanged; MAP touched (rules: awards no longer has roleOf); plan left (D1); worktree removed; journals none.

### PLAN-role-pick-funnel
In CTF the spawn funnel has a role step after the team, in the SELECT TEAM rectangle; the picked role rides the team request (not yet forwarded by the sessions). Round 1 fixed a --connect map change clearing the role. Unphotographed (the scene viewer cannot reach the role step): P-FUNNEL-18. Reviewer nits left: `JoinFunnel::roles` Doxygen still says "the announced mode" (now the last announced one); one test comment covers only half its test; the scene viewer was a second `funnelColumnLayout` caller the plan missed.
MERGED d8fe13f, 735 unit + 2 smoke.
Update: STATUS touched (join funnel bullet); issues unchanged; PLAYTEST touched (P-FUNNEL-18); KEYS unchanged (mouse-only buttons); MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-role-scoreboard
The funnel's picked role now reaches the server in local play, on a listen host and from a joining client, and every CTF scoreboard row tags the player cell ("DEF  name"); no new column. Unphotographed (scene rows carry no role): P-HUD-46. Reviewer nits: the CTF host test fixture now exists twice (server and session tests), "CAP" literal from the plan, one `///` among `//` comments in `PlayerScore`.
MERGED 6dd3436, 736 unit + 2 smoke.
Update: STATUS touched (roles and join funnel bullets); issues unchanged; PLAYTEST touched (P-HUD-46, P-FUNNEL-18 note); KEYS unchanged; MAP unchanged (no new header); plan deleted; worktree removed; journals none.

### PLAN-spot-callout-chat
A newly spotted enemy (wrist laser or owned marker turret) posts a generated team chat line with speed, damage, suit, role (CTF) and map area, with per-target and per-spotter cooldowns, in team modes only. One comment-only round fixed a false `isEnemy` Doxygen (spectators are 255, not team 0), tester re-pinned it. Unphotographed: P-MOD-72. Reviewer notes: spots fire in every match phase (warmup too); the laser-aim test helper now exists in four test files.
MERGED faee23e, 743 unit + 2 smoke.
Update: STATUS touched (spot callouts bullet); issues unchanged; PLAYTEST touched (P-MOD-72); KEYS unchanged; MAP touched (rules: enemy, speed_class, spot_report, spotting); plan deleted; worktree removed; journals none.

### PLAN-role-scoring
CTF scores now credit role and base points (grab speed, near-flag damage and kills, role-target kills, carrier and capture assists, kill windows around grabs, spots) with 100/60/30 shares by picked role; other modes unchanged. Reviewer mergeable; the carrier window surviving a respawn went to a Decide issue, doc leftovers to a nit issue. Older replay summaries no longer decode (no back-compat reader, as the plan says).
MERGED df48e5c, 747 unit + 2 smoke.
Update: STATUS touched (match summary bullet: role points); issues touched (26-11-17-10 Decide, 26-11-17-11 nit, code links); PLAYTEST touched (P-MOD-73); KEYS unchanged; MAP touched (rules: role_points); plan deleted; worktree removed; journals none.

## Points of attention

- Plans that touch a scene the viewer cannot reach (funnel role step, scoreboard tags, chat lines) ran without an art critic; a viewer flag for score-row roles and for funnel stages would let the next role-facing plan get pictures.
- Plans should name every caller of a changed signature (the funnel plan missed the scene viewer) and every frame path that rewrites a value they set.
- `joint_limits_rigor_test` shard flake (ISSUE 26-09-19-08) cost several coders a rerun each; worth fixing before the next long series.
- Bazel in the main checkout died once during a gate run ("Socket closed"); a retry passed. Running Bazel in the main checkout while the orchestrator gates can cause it.
