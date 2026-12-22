# PLAN-RUNWAY-spectating: role-based spectator information, spectator delay and the spectator HUD, the series

Status: runway (not implementable; no coder reads this as a task)
Branch: `feature/spectating`, worktree `.claude/worktrees/spectating`
Concept rows: guidance/unbound - spectating.csv rows "format: three kinds of specating: in-game, out-of-game, overview", "in-game: connect with usual client, get server data like usual client, just fly around as \"ghost\"; e.g. for admins", "out-of-game: use demo player to access server-side stream, has certain delay, cannot interact with players ; e.g. for casters", "overview: like above but just show minimap version of game-play, for mobile-clients or as second overview for casters etc."; guidance/unbound - hud.csv row "minimap: freely scaleble, same view as spectator top-view but ofc. only known objects are shown."; guidance/unbound - core features.csv row "...being a spectator \"e-sport\": implies good observer/replay support". No `guidance/deviation-*.md` or `under-playtest-*.md` touches these rows.
Source: docs/backlog/improve-spectating.md (human-owned; quoted per piece). It absorbs the untracked draft `PLAN-spectator-delay.md` in `main`'s checkout (never committed; the developer deletes that copy).
Owner: planner + developer for the goal, decisions, facts and pieces; the orchestrator keeps the state sections current (marked "orchestrator").

The branch, its worktree and this file are the whole state of the series (docs/ORCHESTRATION.md, "Feature branches").
A planner or orchestrator that picks the series up starts cold from the usual cold start plus this file, read on the branch; nothing that matters may live only in a session or in `.handover/`.

## Goal of the series

When the branch merges into `main`:

1. **Three watcher roles, each with its own information.**
   - *Team watcher*: a bodiless player on a numbered team that gets a spectator camera (dead and waiting for a respawn, a shootout player waiting for a turn, `ui::BodilessKind::k_waiting_turn`). The funnel's map screen after the team step is already filtered by the team's knowledge today (no playback, `knowledgeSideFor` gives the side) and is not changed. It follows only its own team, and in every camera (follow first and third person, free look, free fly, top view) it sees an enemy body, round, explosion, minimap dot or sound only when its team knows of it (rules in D3 to D6).
   - *Delayed spectator*: on `k_spectator_team`, not an authenticated admin, not the listen host's ego, not a queue entrant. It sees everything, `spectator_delay_s` late, from a server-side delayed stream (D1, D2). It cannot vote or command.
   - *Live full spectator*: an authenticated admin, the listen host's ego, or a queue entrant (duel ladder, slice-wars queue). Live and unfiltered, as every spectator is today.
   - The browser watch view (`POST /overview`, `k_overview`) answers with the world `spectator_delay_s` late.
2. **The spectator HUD** as the draft describes: margins and shared elements as in the player layout; O/D voice timers per team under each team list; a half-size status and weapons stack under the followed player's team side; chat mirrored to the other side; the speed bar between the stack and the timeline. In POV (first- and third-person follow) the player layout gains the followed team's list left of the right speed bar and a short timeline, transport and speed dial between the right speed bar and the weapons box.

What must not change: the sim (kernel hash `k_kernel_identity_hash` and `k_ski_lock_identity_hash` stay as `main` has them), the player's own HUD and knowledge while it has a body, the kill-cam and highlights (see-all, D7), and live spectating with `spectator_delay_s = 0` (the default), which works as today apart from the HUD.

## Decisions that bind

All taken by the developer on 2026-12-21 in the planning session; no probe yet.

- D1 **Delay is server-side, as a delayed stream.** The host keeps one shared ring of its record feed (the replay messages `RecordingSession::serverTick` takes: `GameHost::takeRecordFeed` plus the world and input of each tick) covering at least `spectator_delay_s`. It sends each delayed spectator the stream from `now - spectator_delay_s` instead of live snapshots, game events, stats, match state and players' chat. The client appends what it receives to its live buffer and plays it through the existing spool path (`session/live_spool.hpp`, `SpoolPublisher`). Memory is one ring per server, independent of the number of spectators. This matches the "out-of-game" concept row. Client-side-only delay and per-joiner delayed snapshots were rejected: the first leaks to a modified client, the second rewrites every `GameHost` channel.
- D2 **What stays live for a delayed spectator:** chat between spectators, server lines addressed to it, and replies to its own lines. Everything from the match is delayed, including players' all-chat and team chat and voice lines. A delayed spectator **may neither vote nor command**: every chat command, vote line, ballot and `k_poll_action` is refused with one private line, **except `/admin <password>`**, which must work so an admin can log in.
- D3 **Who is delayed:** on `k_spectator_team`, while `spectator_delay_s > 0`, and not one of these: (a) an authenticated admin (held as admin by `GameHost`, `/admin` or `/force admin`), (b) the listen host's own ego (`k_ego_agent_id`), (c) a queue entrant: an id in `GameServer::queue()` while `ladderRounds(match)` (duel, slice wars). Every joiner of a ladder mode is on the ladder from its join until it disconnects (`GameHost` calls `joinQueue` at the id's assignment and `leaveQueue` only at release; `assignSpectator` keeps the place), so in duel and slice wars no spectator is delayed: the delay protects tdm, ctf, shootout and roam. The developer confirmed this consequence on 2026-12-21. Each of these is live and sees everything, as spectators do today. A delayed spectator that turns into a, b or c, or that joins a team, jumps to live at once. A live joiner that becomes a delayed spectator (`/spec`, a forfeit) starts its stream at `now - spectator_delay_s`. The rule is one server predicate; the client never decides it.
- D4 **Team watchers are filtered in every camera:** follow first and third person, free look, free fly and top view. An undetected enemy body, round or explosion is not drawn in 3D or 2D and is not on the minimap. A team watcher's camera follows only its own team (team keys, HUD list clicks, fly-to, the follow after a death). The filter is client-side, like the player's own knowledge today (the server sends every client the whole world; server-side knowledge stays a follow-up, see "Follow-ups").
- D5 **Known enemy, known round.** An enemy is known with at least one information quarter (`infoFor(...).quarters >= 1`, "at least one information bar"). An enemy round becomes known to a side, and stays known until it ends, from the first knowledge update at which either its owner is known, or its position lies within one of the side's detection spheres (the spheres `sphereQuarters` uses: `k_agent_detection` around each living teammate, `k_flag_stand_detection` around each own flag stand). Any other enemy round is unknown. An explosion is known when its round was known or its centre lies within a detection sphere. A beam (rail) round is known when its owner is known or its segment passes through a detection sphere. The new code is pure and lives in `//src/unbound/visibility` (25 dependents), not in `state/knowledge.hpp` or `kinematics/knowledge.hpp`.
- D6 **Team watcher HUD and audio.** The enemy team's `player_list` is not drawn for a team watcher, and neither are the enemy's voice timers (the server sends it none: team lines reach only the own team and `k_spectator_team`). Sounds from an undetected enemy (jets, footsteps, voice at `k_nearby`) and from unknown rounds and explosions are not played for a team watcher; the same knowledge decides as for the picture.
- D7 **Kill-cam and highlights stay see-all** for every role. They replay seconds of the past and show the killer by design.
- D8 **`spectator_delay_s`** is a server-domain config key: default 0 (off), range 0 to 300 s, advanced. A new shipped `configs/competitive.server.cfg` is the competitive preset: ctf on `katabatic_ta`, `spectator_delay_s = 60`, otherwise as `default.server.cfg`. `default.server.cfg` keeps 0. The default match, compiled in (`GameConfig`) and shipped, becomes ctf on `dangerous_crossing_ta`: duel delays no one (D3), so a duel preset would not show the delay. The developer amended this on 2026-12-21; the change reaches `main` with the merge.
- D9 **POV** means both follow views (first and third person), the two that draw the player layout today.
- D10 **HUD grammar grows by keys, not by a third layout set:**
  - `when=follow`: drawn only while the HUD shows a followed agent instead of the local player.
  - `mirror=follow`: flipped left to right (anchor, pivot and x offset) while the followed agent is on team 2.
  - `team=<n>|follow` on `voice_timers` (that team's timers) and `follow` on `player_list` (the followed agent's team).
  The POV additions are `when=follow` lines in the player layout. Existing hud files stay valid.
- D11 **Queue entrants see everything**, live, like admins (D3c): they have no team, so there is no side to filter by.
- D12 **Enemy deployables follow the round rule** (mines, turrets, boxes): known once seen inside a detection sphere or placed by a known owner, sticky until destroyed; a turret's round is also known while its turret is known. An explosion is known when its linked round or mine is known, its owner is known, or its centre lies inside a detection sphere (`ExplosionEvent::projectile_id` links it).
- D13 **`Explosion` carries `owner` and `projectile_id`** (developer, 2026-12-21). It is filled where the world step and the joiner's remote explosion feed make it, and serialized in the snapshot, so every client path can look a drawn blast up in round knowledge. The developer accepted the consequences: snapshot version 87 → 88, both kernel hashes re-pinned, older replays unreadable (K2a). Rejected: publishing explosion events beside the view (about 10 more files in session and client), and a sphere-only explosion rule.
- D14 **Who is a team watcher in practice** (read from the code on 2026-12-21): a `k_watching` spectator is always on `k_spectator_team` (`session/session_agent.hpp`), so the team watchers are the death cam's watcher (`DeathState::death_cam_posed`) and the shootout `k_waiting_turn` player. Both already have a knowledge side outside any playback; no new side logic is needed.
- D15 **Pairs** (developer, 2026-12-21): no plan of this series runs `art-ultra`; a plan judged by its look runs `high`, because the 5.6 models are preferred to Fable 5.2. The normal art critic still judges the scene batch.
- D16 **Joiners without an agent id** (developer, 2026-12-21; extends D3). A joiner has an id only after its first spawn. One that connected and chose to spectate, or has not chosen a team yet, is delayed too, except in the ladder modes; a team pick makes it live at once. It may log in with `/admin <password>`; its other chat stays unavailable until it has spawned once. Rejected: an id for every spectator (joining, roster, votes and the ladder would change).
- D17 **The stream's encoding** (planner, from probes `spectating-2` and `spectating-3`): the replay's 20 Hz worlds as a record-delta chain (`sync/record_delta`, `k_fields`) with a key every 5 s, plus the recorded messages, over the existing reliable stream. The client joins the records back to the replay's exact world bytes. The replay's own byte delta costs over 3 times a live client and was dropped.
- D18 **The browser overview follows the in-game rule** (developer, 2026-12-21): live in the ladder modes (duel, slice wars), where nobody is delayed; `spectator_delay_s` late in every other mode.
- D19 **The delay is shown** (developer, 2026-12-21): a small "delayed <n> s" label on the spectator HUD while watching delayed; until the first delayed picture exists, the empty map with "match starts in <n> s".
- D20 **Planning while the developer is away** (developer, 2026-12-21):
  - The planner writes the next piece whenever the merged pieces allow it, without asking.
  - Probes may run, one at a time, agreed with the orchestrator first so they do not collide with a build.
  - A small, easily reversed design choice is the planner's: it is recorded here as "planner's choice, to confirm" and the plan goes ready. A choice that changes who sees what, breaks saved files or is hard to undo keeps its plan in draft, with the question under "Open decisions for the developer".
- D21 **Planner's choices, all confirmed** (developer, 2026-12-22):
  - a spectator that has never spawned gets the spectator HUD and rewind on its own client, also with delay 0 (today it gets neither, because the client never learns its team) (L3);
  - "DELAYED 60 s" and the countdown stand where "LIVE" stands today, in the same size (L3);
  - rewinding a delayed match works as rewinding a live one, and "back to now" returns to the delayed now (L3);
  - a client's own replay file has a gap while it watches delayed (L3);
  - the browser overview shows an empty field, without a countdown, until the first late frame exists (L4);
  - a hidden enemy's jet trails and beams go with its body; streaks of its rounds fade out by themselves (K2d, 2026-12-22); the flag it carries is settled by D24;
  - a player without a live body sees on the spawn map only the enemy rounds and blasts its side knows of, and in a teamless mode only the enemies it knows of (numbered teams have that already); a living player's map is unchanged (K2e, 2026-12-22).
- D22 **A team without a body** (developer, 2026-12-22: "60s is fine; its an edge case anyway"; limits D16): a player on a team may be live without a body for 60 s in total. Only time in which the server would give it a body counts; a body fills it up again; a new pick, spectating or a new Hello does not. After that it keeps its team and sees the match delayed until its next body (L5). Leaving the server and joining again starts a new 60 s.
- D23 **An admin watching live is not announced** (developer, 2026-12-22: "no extra message needed, but the scoreboard could get an spectators team (that is minimized by default and only shows the number until you click it"). The scoreboard part is a follow-up, see "Follow-ups".
- D24 **A flag's carrier is always fully known** (developer, 2026-12-22: "in ffa you cannot follow, that is fine; if there is a flag, however, the person holding it is always fully spotted, so you would follow the rabbit / flag holder"; "it will not float, the flag detects its carrier always"). It is one knowledge rule for every side, so living players see the carrier's nameplate and minimap dot too (confirmed the same day: "Everyone, always"). In a teamless mode a dead player's side is itself alone: it can follow only the carriers, and its list shows itself and them. Numbered teams still follow only their own (D4). (Piece C)
- D25 **A living player sees every beam and trail** (developer, 2026-12-22: "make sure only a dead player cannot do extra spotting, a live player sees beams and trails of undetected players, that is a key "manual" detection mechanic!"). Hiding is for team watchers only. It holds in the code at e3bc60b2e: `assembleFrame` filters and withholds only with `watcher`, which needs a death cam, a watching player without a body, or the spawn map without a live body; `assembleOverlays` drops beams only with `watcher`. `WithoutATeamWatcherTheSceneListsEqualTheViews` and the first frame of `team_watcher_withheld_smoke_test` pin it. The orchestrator states the rule in `docs/status/presentation.md` at the "Team watcher" entry.
- The draft `docs/backlog/improve-spectating.md` was never committed and is no longer on disk. Its HUD bullets are quoted in H2, its role and delay bullets are carried by D1 to D6.

## Measured facts

- Dependents (`bazel query 'rdeps(//..., <target>)' | wc -l` on `main` at 7881554c1, 2069 targets in `//...`): `//unbound/kinematics:knowledge` 483, `//src/unbound/overview:overview` 476, `//src/unbound/render:hud_layout` 328, `//src/unbound/config:config` 146, `//src/unbound/server:record_feed` 94, `//src/unbound/server:game_host` 92, `//src/unbound/visibility:knowledge` 25, `//src/unbound/session:client_session` 20, `//src/unbound/shell:voice_timers` 17. So new knowledge code goes into `visibility`, the scene filter goes into `shell`, and the `hud_layout` change is its own small, additive piece.
- Current behaviour, read from the code at 7881554c1:
  - `app/local_knowledge.hpp` `updateLocalKnowledge`: a live playback (`replay_playback.active && live`: a bodiless spectator's live view, a kill-cam or a highlight) has no side, so a watcher sees everything. Outside playback `knowledgeSideFor(has_body, id, server_team)` (`unbound/kinematics/knowledge.hpp`) already gives a numbered team its side whatever `has_body`.
  - Knowledge gates only nameplates, knowledge markers, the overview (minimap) agents and the preview overlays (`shell/frame_scene.cpp`, `render/renderer3d_impl.cpp`, `app/world_overlays.cpp`, `app/preview_overlays.cpp`). Bodies, rounds, explosions and beams are always drawn (`overview/overview.hpp`: "Knowledge does not filter beams"; shots and blasts are never filtered).
  - `GameServer::voiceReaches` and `chatVisibleTo`: team lines reach the speaker's team and every spectator.
  - `shell/voice_timers.hpp` `VoiceTimerState` holds one offense list and one defense list, without a team.
  - `GameHost::setRecordFeed` and `takeRecordFeed` (`server/game_host.hpp`) feed `RecordingSession::serverTick` on the listen host (`session/host_session.cpp`) and the dedicated server (`session/dedicated_server.cpp`).
  - `spectator_rewind_buffer` (`config/game_config.hpp`): a live buffer of about 2 MB per minute.
- Probe `probes/spectating-1/` (BASE 54295134d): H2's lines, resolved for no followed team, team 1 and team 2 at four logical sizes, give 0 overlaps and keep the 8 px border.
- Probes `probes/spectating-2/` and `probes/spectating-3/` (BASE 2bfd44427; `tests/stress:stress_harness`, 32 clients, ctf, 120 s each on `katabatic_ta` / `dangerous_crossing_ta`; all sanity lines passed), KB/s per spectator:
  - live client 48.2 / 40.1; replay records as they are 170.8 / 129.5; record-delta stream 77.7 / 59.0 (messages 17.6 / 17.8 of it);
  - largest 5-tick batch 14.7 / 11.3 KB (13 / 10 reliable seqs of 1024); encoding 0.04 ms per tick; 300 s of ring about 23 MB.
- Probe `probes/spectating-4/` (BASE 86b274232): a stream without outside round-trip samples resends for good at every round trip of 60 ms and more; taking a sample from a resent seq after 16 acks without one ends that at all round trips up to 990 ms and after a rise, and gives a stream with outside samples the same copies and lateness as before. Under loss, delayed joiners' batches then come as late as live joiners' (99th percentile 253 ms at 5 % loss and 120 ms round trip), so the delayed picture's buffer is 500 ms (L2c, L3).

## Branch rules

- Merges from `main`: allowed whenever the orchestrator likes. After K2a the branch's snapshot version is 88. A merge that brings a `main` bump takes the higher number plus one and re-pins both kernel hashes on the branch.
- Kernel hash: must stay as on `main` (no sim change), except in K2a (D13). Snapshot format: may change only in K2a (D13), and then the version, kernel hash and replays move together (STATUS "Non-obvious constraints"); the delay stream needs no change (D17). The wire may gain messages (`net/messages.hpp`); that needs no version bump beyond the game version cut at the merge.
- Playtest step IDs on the branch: area `SPEC`, `P-SPEC-01` upward (`main` has no `P-SPEC` steps). Issue IDs filed on the branch use NN from 50 upward on their date.
- Smoke: deferred (`.smoke-deferred` on the branch, commit 1d7826cf7) until "Branch end".

## Pieces

Three tracks that do not depend on each other (knowledge, delay, HUD). Inside a track, the order holds.

| # | Plan | Pair (recommended) | Depends on | State |
|---|---|---|---|---|
| K1 | `PLAN-spectating-round-knowledge.md`: the pure known-round, known-deployable and known-explosion rule (D5, D12) and its update in `visibility` | normal | none | merged |
| K2a | `PLAN-spectating-explosion-ids.md`: `Explosion` gains `owner` and `projectile_id`; snapshot 88, kernel hashes re-pinned (D13) | normal | none | merged |
| K2b | `PLAN-spectating-local-round-knowledge.md`: `app::updateLocalRoundKnowledge`, round knowledge stepped per frame from the published view | low | K1, K2a | merged |
| K2c | `PLAN-spectating-team-watcher.md`: team-watcher predicate; scene and minimap filter of bodies, rounds, trails, deployables and explosions; own-team spectator targets; enemy list hidden (D4, D6 picture, D14) | normal | H1b, K2b; after H1c (shared files) | **merged** |
| K2d | `PLAN-spectating-watcher-withheld.md`: no debris, jet trail or beam of what K2c's filter hides; a flag a hidden enemy carries stays drawn (D4) | normal | K2c | **merged** |
| K2e | `PLAN-spectating-watcher-gaps.md`: round and deployable knowledge survives the kill-cam and a joiner's respawn (`SessionView::world_epoch`, D12); a dead teamless player follows nobody and lists only itself; the first death-cam frame and the spawn map without a live body are filtered; `FrameAssembly::watcher` | normal | K2d (shared `frame_assembly.cpp`); not beside L3 (`client_session.cpp`, `session_datums.hpp`) | **merged** |
| K3 | `PLAN-spectating-watcher-audio.md`: the sound filter for team watchers (D6 audio): `SoundEvent::object_id`, `audio/sound_knowledge`, `app/watcher_sounds`, applied in the sound thread | normal | K2e; not beside L3 (`main.cpp`, `client_session.cpp`) | **merged** |
| L1 | `PLAN-spectating-delay-role.md`: the server predicate "delayed" (D3, `GameHost::setSpectatorDelay`, `spectatorDelayed`, `GameServer::isQueueEntrant`); delayed spectators' commands, votes and poll actions refused except `/admin` (D2). `server` only | low | none | merged |
| L1b | `PLAN-spectating-delay-config.md`: `spectator_delay_s` and `competitive.server.cfg` (D8), carried through `ServeSettings` into both hosting sessions' `setSpectatorDelay`; default match ctf on `dangerous_crossing_ta` | low | L1 | merged |
| L1c | `PLAN-spectating-delay-idless.md`: the delay rule per joiner (`joinerDelayed`), so joiners without an agent id are delayed; `/admin` for them (D16) | low | L1 | **merged** |
| L1d | `PLAN-spectating-delay-picks.md`: a team pick the mode has not got is refused for a joiner without an id too, so it no longer ends the delay (`teamPlayable`) | low | L1c; before L2b (shared `game_host.cpp`) | **merged** |
| L2a | `PLAN-spectating-delay-ring.md`: `k_delay_batch`, `k_delay_state`, `net/delay_stream` (codecs, `DelayWorldDecoder`), `server/delay_ring` (`DelayRing`); pure, nothing sends yet (D17) | normal | none | **merged** |
| L2b | `PLAN-spectating-delay-stream.md`: `GameHost` withholds the live match from delayed joiners, sends them due batches, and switches joiners both ways (D1 to D3, D16) | high | L1c, L1d, L2a | **merged** |
| L2c | `PLAN-spectating-delay-resend.md`: after 16 acks without a round-trip sample the host's reliable stream takes one from a resent seq (`resent_sample_after_acks`, host only), so a delayed joiner's batches go out once and not several times; replaces the `hold_backoff` design parked at 759c1b498; closes ISSUE 26-12-12-06 | normal | L2b (shared `game_host.cpp`); may run beside L3 | **merged** |
| L3 | `PLAN-spectating-delay-client.md`: `session/delayed_spool` plays the batches through the replay publisher; `client_session` switches at `k_delay_state`; label and countdown (D19) | high | L2b; not beside H1c or K2c (`main.cpp`, `session_datums.hpp`) | **merged** |
| L4 | `PLAN-spectating-delay-overview.md`: `session/overview_log` answers the browser overview late, live in the ladder modes (D18) | low | L1b, L1c | **merged** |
| L5 | `PLAN-spectating-delay-bodiless.md`: a player on a team is live without a body for 60 s in total, then delayed until it spawns (D22); it keeps its team on its own client and gets no team chat from the stream | normal | L2b, L3 | **merged** |
| H1 | `PLAN-spectating-hud-grammar.md`: `when=follow`, `mirror=follow`, `team=` on `voice_timers` and `player_list` (D10) in `render/hud_layout` only (parse, serialize, `resolveFollowElement`), API-additive (328 dependents) | normal | none | merged |
| H1b | `PLAN-spectating-hud-follow-draw.md`: the shell resolves the active layout for the followed team (`shell::resolveFollowLayout`, cached drawn layout); drawing, hit-tests, chat and voice menu read it; spectator rows and presses also in the follow views | normal | H1 | merged |
| H1c | `PLAN-spectating-hud-team-timers.md`: voice timers keep the speaker's team (eviction per team); `HudState` per-team rows; `voice_timers team=1..4` draws that team's rows in its colours; the box also draws in the free-flying spectator layout | normal | H1, after H1b (shared `shell.cpp`, `main.cpp`) | merged |
| H2a | `PLAN-spectating-hud-scale.md`: `font=` scales `bar` and `weapons` rows (text never below 10 px); the scene viewer resolves the follow keys, `--pov-hud`, per-team timers | normal | H1b, H1c | **merged** |
| H2 | `PLAN-spectating-hud-layout.md`: the shipped spectator layout and the POV additions in `default.hud.cfg` and `GameConfig` defaults, overlap-free at 1280x720 and 1920x1080 | high | H2a | **merged** |
| F | `PLAN-spectating-last-fixes.md`: closes ISSUES 26-12-22-02, -07, -11, -13, -17 (death-cam click, hidden beam, reused deployable id, silent blast, lost admin login) | normal | K2e, K3, L3; may run beside L5 | **merged** |
| C | `PLAN-spectating-flag-carrier.md`: a flag's carrier is fully known to every enemy; a dead teamless player can follow it (D24) | low | K2e; may run beside L5 | **merged** |
| Z | `PLAN-spectating-cleanup.md`: advent capture HUD sets without the follow elements, comments, `weaponsBackdropRect`, test gaps | low | all, L5, F and C included | **merged** |

Suggested order when one lane runs: K1, L1, H1, then L1b, H1b, H1c, K2a, K2b, K2c, K2d, K2e, K3, H2a, H2, L1c, L1d, L2a, L2b, L2c, L3, L4, L5, F, C, Z. Do not merge the branch into `main` before L5: until then the delay can be walked around. Do not ship K2c without K2d: hidden enemies would shatter into debris on the first death-cam frame. Do not ship a server with a delay set between L2b and L3: delayed joiners have no picture then. L1c, L2a and L2b touch only `net` and `server` (plus one case label in `client_session.cpp`), so they may run beside any HUD piece and beside K2b and K2c. K2a and K2b touch no file of H1b or H1c and may run beside them; K2c comes after H1c (`frame_assembly.cpp`, `shell.cpp`, `main.cpp`). H2a shares no file with K2a, K2b or K2c and may run beside them after H1c (it shares `hud.cpp` with H1c). K2c hides the enemy `player_list` that H2 positions, and lands independently of H2's numbers. H1b and H1c both edit `shell/shell.cpp` and `app/main.cpp`: run them one after the other.

## Branch state (orchestrator)

- Forked from `main` at 404c2d4b9; `main` last merged in at a57930038 (the map editor, its questions, the licence notices).
- Every piece is merged. Snapshot version 88, both kernel hashes re-pinned, game version 2652B cut on the branch.
- Open issue files the branch filed: low 26-12-21-23, low 26-12-22-06, -08 to -10, -12, -14 to -16, -18, -23, nit -24, low -25, -27 to -30, -33.

## In flight (orchestrator)

Nothing. The first design of L2c (`worktree-agent-a4e2d889753657352`, 759c1b498) is dropped: do not merge that branch.

## Resume here (orchestrator)

The developer's word is given (2026-12-22): merge once the cloud gate is green, by its log and not only its tick. Left: the cloud gate on this branch (`gate.yml`), the merge into `main`, then the docs commit there: the held steps below into `PLAYTEST.md`, this runway trimmed to its follow-ups, the worktree and the branch removed. When `main` has moved in code, merge it in here and run the gate again first. Next free issue number: 26-12-22-34 (-31 and -32 are on `feature/physics-exact`).

## Leftovers (orchestrator)

The nits the cleanup did not take are recorded in git's history of this file; none needs a fix. A joiner's Hello every 25 ticks restarts its batches (about 10 times the normal rate, as planned).

## Held playtest steps (orchestrator)

- P-SPEC-01 Death cam. `./play --host` with `game_mode = ctf` on `dangerous_crossing_ta`, `bots = 4`, `bot_team = 2`, yourself on team 1. Die near the enemy base and watch the death cam rise to the top view.
  - Correct: an enemy body shows only inside the own flag stand's range or while it still carries an information bar; enemy discs and their blasts far from the own base are not drawn; your own rounds of the life just lost stay drawn; no body pops in or out while it stands still inside the own base's range; an enemy that carries your flag is always drawn, with the flag.
  - Wrong: every enemy visible from the top view; your own rounds missing; suits falling to pieces where nobody died; jet trails or laser beams that start at nothing.
- P-SPEC-04 Watching delayed. `./play --serve` with `configs/competitive.server.cfg` changed to `spectator_delay_s = 15`, `bots = 6`, `bot_team = 2` and an admin password. Two clients `./play --connect 127.0.0.1`, 1280x720: A plays on team 1, B presses 8 (spectate) without spawning. Start both within 10 s of the server.
  - Do: on B wait for the picture, follow A in first person, rewind 5 s and return; type a chat line on A; then `/admin <password>` on B.
  - Correct: B counts down on the empty map, then the match appears with "DELAYED 15 s"; motion is as smooth as live spectating, and shots, jets and voice lines are heard with the picture; A's line appears on B 15 s after A typed it; after `/admin` the label changes to "LIVE" within a second and A's movements show at once.
  - Wrong: the picture stutters every few seconds; sounds come before their picture; a live player shows for a moment while B is delayed; B's screen stays empty after `/admin`.
- P-SPEC-05 Joining and a map change with the delay on (P-SPEC-04's setup). Connect a third client C, look at the team screen for 20 s, join team 1 and spawn. Then vote or force a map change on A while B watches.
  - Correct: C's team screen works and C spawns as without a delay; B goes on watching the old map for 15 s, then the new map loads and the match continues.
  - Wrong: C has to pick its team twice without a map change in between; B jumps to the new map at once, or reconnects.
- P-SPEC-06 The browser overview, late (with P-SPEC-04's server). `./play --configure`, play tab, the server's address, "watch". Compare the overview with a playing client's minimap while that player flies across the map.
  - Correct: the dot follows the same path 15 s later.
  - Wrong: it moves at the same moment, or the overview stays empty after 20 s.
- P-SPEC-02 Shootout wait. Two clients: `./play --host` with `game_mode = shootout`, and a second `./play --connect 127.0.0.1`; host on team 1, joiner on team 2. Let the joiner kill the host in a round, then on the host press the team step keys and click the joiner's body in free fly.
  - Correct: the host's camera never follows the joiner, the team-2 list is not on screen, and the joiner's body is drawn only while it carries an information bar.
  - Wrong: a team step or a click lands on the joiner, or the team-2 list shows.
- P-SPEC-07 Sound of the death cam (the setup of P-SPEC-01; play them together). Die near the enemy base and listen until the camera stands in the top view.
  - Correct: you hear only enemies and blasts that you also see; an enemy that becomes visible is heard within a moment; the flag cues still play.
  - Wrong: jets, shots or blasts from places where nothing is drawn; loops that stutter or click while an enemy stays visible.
- P-SPEC-08 Following the rabbit. `respawn_delay_s = 20` in a copy of `configs/rabbit.server.cfg` named `rabbit_slow.server.cfg`, `server = rabbit_slow` in `configs/active.cfg`, `./play --host` and a second client `./play --connect 127.0.0.1`, 3D, 1280x720. The client takes the flag and moves away behind cover; die on the host (kill bind or a fall) and, under the death cam, press the next-player key.
  - Correct: the camera goes to the carrier and shows it with its flag; the list shows you and the carrier; when the carrier throws the flag, the camera rises to the top view. While alive, the host sees the carrier's nameplate and minimap dot at any distance.
  - Wrong: the key does nothing while a flag is carried; the flag moves without a body for longer than a blink.
  - Over-corrected: players without the flag can be followed or are listed.
- P-SPEC-03 The spectator HUD in motion. `./play --host` with a fresh `configs/` (the default hud file), `game_mode = ctf` on `dangerous_crossing_ta`, `spectator_rewind_buffer = true`, 1280x720 windowed, then 1920x1080. A second client `./play --connect 127.0.0.1` plays, first on team 1, then on team 2; the host spectates (8 on the spawn screen).
  - Do: follow the second client in free look, then first person, then free fly. Type a chat line in each. Let the second client call a grab route by voice, change weapons and ski.
  - Correct: in free look health, weapons and speed sit under the followed player's own team list and the chat window is on the other side, lines and input field readable; the route call counts down only under the caller's team; in first person the player HUD plus team list, short timeline, buttons and speed dial at the right; clicking a name follows that player and clicking the timeline jumps, in both views; weapon names and health values readable at 1280x720 from a normal seating distance.
  - Wrong: a panel covers another; the chat covers the stats; the call shows under the wrong team; a click in first person does nothing; after your own death the kill-cam shows a team list or playback buttons, or your own team's timers are gone.
  - Over-corrected: the middle of the picture is crowded, so the followed fight is hard to watch.

## Branch end

The steps of docs/ORCHESTRATION.md "Feature branches", plus: the game version cut (new wire messages); the advent capture HUD sets (`tools/capture/advent/config.sh`, and `18/scenes.sh`) re-checked: the sets built from `default.hud.cfg` need `player_list`, `timeline`, `transport` and `speed_dial` blanked, or the player layout's follow lines show in the footage; also against the new spectator layout; the developer's word before the merge into `main`, because the series changes what every spectator sees.

## Follow-ups (not in this series)

- Server-side knowledge (`visibility` is "shaped to run on the server later", MAP): today any client, a team watcher included, receives the whole world; a modified client ignores D4. It must still send living players the beams and trails of undetected enemies (D25). ISSUE 26-12-22-30.
- `low-26-09-30-06-spectator-hud-fixes.md` (list polish) and `nit-26-12-11-59-decide-spectator-weapon-badge-icons.md` stay open; H2 must not make them worse.
- **Spectators on the scoreboard** (developer, 2026-12-22, D23): a spectators group beside the teams, minimized by default to its number, opened by a click. For `main` after the merge. To settle in its plan: a joiner that never spawned has no agent id and is on no roster row today, so the count needs a wire field; whether such joiners are listed by name.
- **The large scoreboard during the game** (developer, 2026-12-22, D23): the match-end scoreboard also available in play with a key of its own; the spectators group shows there too. For `main` after the merge, with or after the point above.

## Open decisions for the developer

None. Everything is answered (D21 to D25), except the word for the merge into `main` at the branch end.
