# PLAN-shootout-6-waiting-view: a shootout player waiting for its turn watches the round

Status: ready (blocked by PLAN-shootout-5-round-gates: start only after it has landed on `main`; it uses `//unbound/game:round_roster`)
Pair: normal. The shell's death and funnel state machine is intricate (ISSUE 26-09-30-35, 26-10-17-15 sit in it), so the coder needs judgement beyond literal steps; no sim, wire or threading change.
Backlog source: none. The developer's draft (quoted in full in `docs/plans/PLAN-shootout-1-rules.md`):
> If a player dies during a round, he stays dead until the next round and is in spectator view until the next round, where he spawns in a fresh body in spawn hold. Note that the player can use the screen to change loadout and spawn position while in this "waiting for next round" state.

Decisions D1–D12 are in that plan; this one applies D9: waiting players watch in spectator view, following their team's fighter, and may change loadout and spot on the spawn screen.

Concept sources: `guidance/unbound - gametypes.csv` row `shootout (team-duel-mode)`. No deviation or under-playtest file touches it.

## Goal

On `main` after shootout-5, a shootout player without a body during a running round is treated like a player who owes the join funnel:
- the death lands on the spawn screen;
- a bodiless player in play is pushed back onto it every frame;
- a held re-spawn is published (and silently refused by the server), showing the K/M death prompt.

Who is waiting:
- a dead fighter;
- a teammate whose turn has not come;
- a mid-round joiner, who after shootout-2 has an id but no body.

This plan gives that player a state of its own. While a shootout round runs and it has no body, it watches the round through the spectator cameras, auto-following its team's fighter. M still opens the spawn screen: a pick there is sent as an ordinary spawn request, which the host records as the player's last request (used when its turn comes) without building a body.

## Scope

In:
- `ui::BodilessKind::k_waiting_turn`; `ui::usesSpectatorCameras` true for it.
- `sessionBodilessKind` (session), used by the client, host and local session threads.
- Shell death module, while the view is waiting for its turn:
  - the death edge publishes no held re-spawn;
  - a death lands in play, not on the spawn screen;
  - the spawn screen is not forced open;
  - `awaiting_respawn`, `automatic_respawn_in_flight` and `spawn_release_latched` are held false.
- New pure ui leaf `ui/waiting_follow.hpp` (`stepWaitingFollow`). The camera module flies to the team's fighter when waiting begins and when the followed fighter dies, and hands control back the moment the player moves the camera.

Out:
- A reserve-only publish path for waiting picks. An ordinary spawn request already records the pick; the server refuses the body (`GameServer::resetAgent`'s shootout gate, shootout-2).
- The spawn screen's exit rule (`ui::spawnScreenExit`) is unchanged.
- Any HUD text for waiting ("waiting for your turn"); the strip and the LINE column of shootout-4 already show the order.
- The live spool for watchers (`session/live_spool.cpp` keys on `k_watching` only and stays so).
- 2D backend specifics; local-play shootout (D8).

## Current state

Read on `main` after shootout-4; shootout-5 adds `unbound/game/round_roster.hpp` (`shootoutRoundRunning(ModeKind, MatchPhase)`, `usesLadder`).

Bodiless kind:
- `src/unbound/ui/bodiless_kind.hpp` `BodilessKind{k_owed, k_watching}` (`//src/unbound/ui:bodiless_kind`, 89 rdeps). Only `==` comparisons read it, no switch: `ui/join_flow.hpp:268` `usesSpectatorCameras(has_body, kind)` (`!has_body && kind == k_watching`), `shell/cameras.cpp:444`, `shell/frame_assembly.cpp:123`, `session/live_spool.cpp:49`.
- Producers, each a `current_bodiless_kind` lambda, `k_watching` iff the session team is `k_spectator_team` and `watching_by_choice`, else `k_owed`:
  - `session/client_session.cpp:384`, published at line 1216; the local id is `joiner_link.local_id`, `k_unspawned_agent_id` until the first Welcome with an id;
  - `session/host_session.cpp:209`, at lines 231 and 437;
  - `session/local_session.cpp:238`, at lines 305, 320 and 664.
- Each publishes through `session_view.setWorld(world, id, offset, kind, team)`. The match state each thread holds:
  - client: the sticky announced `MatchStateData`, used at `client_session.cpp:1018` and 1224;
  - host: `match_state` at `host_session.cpp:417–420`;
  - local: `match_state` at `local_session.cpp:692–698`.

Shell death (`src/unbound/shell/death.cpp`, contract at `death.hpp:160–212`):
- `landAfterDeath` (line 31) opens the spawn screen when there is no body and `app::afterDeathView(death_respawn_published)` is `k_spawn_screen`; otherwise it enters play.
- The death edge (lines 200–220) publishes the held re-spawn after a real spawn with a remembered spot, and sets `automatic_respawn_in_flight` and `death_respawn_published`.
- Lines 260–272: a live body clears `awaiting_respawn` and `automatic_respawn_in_flight` and leaves a spawn screen for play unless in map-edit mode or held. Otherwise, in play, with nothing awaited, not watching, no kill-cam, grace, zoom or crater zoom, `openSpawnScreen`.
- `shell.cpp:743–757`: the K/M death prompt shows while a kill-cam, a death zoom, a held body or `automatic_respawn_in_flight` is on. `shell.cpp:793` `spawning_in_flight` = `awaiting_respawn && !automatic_respawn_in_flight && !has_body`.

M and the spawn screen:
- `routing.cpp:499` M in play gives `MapKey`. `funnel.cpp:211` handles it with `openSpawnScreen` and `map_edit_mode = mapKeyReopen(alive).preserve_body`, which is false without a body.
- A spot pick calls `confirmRespawn` → `publishRespawn` (`shell/funnel_state.cpp:52`): an ordinary `RespawnRequest`, `noteRespawnPublished`, then play.
- On the host, a joiner's `k_spawn_request` is stored as `last_spawn_request` before any gate (`game_host.cpp`), and the ego's `respawnLocal` stores `m_local_last_spawn_request`. `resetAgent` then refuses silently, and the joiner gets a Welcome.
- Leaving the spawn screen with M or Esc runs `ui::spawnScreenExit`: dead, with a spot and no held body, that is `k_confirm`, which publishes the remembered spot with the pending loadout. So a loadout change alone reaches the server when the screen is left.

Cameras (`src/unbound/shell/cameras.cpp:434` `updateWatching`):
- `server_watching = usesSpectatorCameras(...) || killcam_on || death_zoom_active || highlight_active`. A change resets the spectator camera to free fly.
- `ui::SpectatorCamera` (`ui/spectator_camera.hpp:174`):
  - `flyToAgent(id, view)`;
  - `target()`, the agent followed, flown to or awaited;
  - `awaiting()`, true when the followed agent is no longer spectatable (died or left): the camera keeps the target and flies to the top view.
- `FollowView{k_first, k_third, k_freelook}`.

Line data: `MatchViewState::shootout_lines` (shootout-3), per team id, front first. In live the front is the team's fighter; in an intermission it is the next round's opener.

## Design

Modules: ui (`bodiless_kind.hpp`, `join_flow.hpp`, new `waiting_follow.hpp|.cpp`, `BUILD.bazel`); session (`session_agent.hpp|.cpp`, three session threads, `BUILD.bazel`); shell (`death.hpp|.cpp`, `cameras.hpp|.cpp`, `BUILD.bazel`). About 15 files, 3 modules. Over the dozen-file guideline, but each session-thread and BUILD edit is one or two lines; the logic sits in `death.cpp`, `cameras.cpp` and the new leaf.

New edges: `session:session_agent` → `//unbound/game:round_roster`; `shell:cameras` → `//src/unbound/ui:waiting_follow`. Both package edges exist (`session -> game`, `shell -> ui`).

Numbers: none. The follow view is `k_third`, an engineering choice: it shows the fighter in its surroundings, which the first-person view of a kill-cam does not.

### The waiting state

"Waiting for its turn" means `!local.has_body && local.bodiless_kind == k_waiting_turn`. The session thread decides it, and the shell reads it from the view: one source.

1. **Session.** `sessionBodilessKind` replaces the three lambdas. Each publish passes the `has_body` of the world it publishes (`worldHasAgent(world, local id)`) and whether the local player has an id:
   - client: `joiner_link.local_id != k_unspawned_agent_id`;
   - host and local: always.
2. **Cameras.** `usesSpectatorCameras` is true for `k_waiting_turn`, so the spectator cameras and the spectator HUD layout (`frame_assembly.cpp:123`) apply with no change at those call sites.
3. **Death**, with `waiting_turn` computed at the top of `updateDeath` from the view:
   - **Death edge:** no held re-spawn is published while waiting, so `automatic_respawn_in_flight` and `death_respawn_published` stay false. The kill-cam, its grace and the zoom-out run as today.
   - **Landing:** `landAfterDeath` enters play while waiting, whatever `afterDeathView` says. The `applyDeathCommand` "land" definition in `death.hpp` says so too.
   - **No forced spawn screen:** while waiting, the `openSpawnScreen` branch of lines 267–271 is not taken. Instead `awaiting_respawn`, `automatic_respawn_in_flight` and `spawn_release_latched` are set false that frame. So neither the death prompt nor "spawning" shows.
   - **Body arrival** is today's rule: a live body leaves the spawn screen for play unless in map-edit mode or held. A waiting player's M never sets map-edit mode, since it has no body. So when its turn comes, the spawn screen, if open, closes into play in the fresh body.
4. **Picks while waiting** need no new code. M opens the spawn screen; a spot pick publishes an ordinary request, which the host records and refuses; leaving the screen confirms the remembered spot with the pending loadout. The next frame's waiting rule clears the `awaiting_respawn` that `noteRespawnPublished` set.
5. **Auto-follow.** `updateWatching`, after its kill-cam enter and leave handling, calls `stepWaitingFollow` with:
   - `waiting_turn`;
   - `camera_busy` = kill-cam on, death zoom active, or highlight active;
   - the match phase;
   - the team front: `view.match.shootout_lines[local_team].front()` when `view.match.local_team` is 1 or 2 and that line is non-empty;
   - whether an agent with that id is in `*view.others`;
   - `spectator_camera.target()` and `spectator_camera.awaiting()`.

   A returned id calls `spectator_camera.flyToAgent(id, ui::FollowView::k_third)`. The state lives in a new `CameraState::waiting_follow` member.

### Public API sketch

`src/unbound/ui/bodiless_kind.hpp`:

```cpp
enum class BodilessKind : std::uint8_t {
    k_owed,          ///< the join funnel is not yet walked -- belongs on the map screen
    k_watching,      ///< asked to watch (F8) -- gets the spectator cameras
    k_waiting_turn,  ///< a shootout player on team 1 or 2 without a body while a shootout round
                     ///< runs (game/round_roster.hpp shootoutRoundRunning): out of the round or
                     ///< not yet up -- gets the spectator cameras; the spawn screen only on M
};
```

`src/unbound/ui/join_flow.hpp`:

```cpp
/// \brief Which camera set a bodiless session gets: the spectator follow/fly cameras (F6/F7) for a
///   deliberate watch (k_watching) and for a shootout player waiting for its turn
///   (k_waiting_turn); never for a funnel step still owed (k_owed), which belongs on the map
///   screen. False with a body. Pure.
[[nodiscard]] constexpr bool usesSpectatorCameras(bool has_body, BodilessKind kind);
```

`src/unbound/session/session_agent.hpp`:

```cpp
/// \brief The bodiless kind a session thread publishes for its local player.
/// \detail In order:
///   - k_watching when local_team == k_spectator_team and watching_by_choice;
///   - k_waiting_turn when has_id, !has_body, local_team is 1 or 2 and
///     shootoutRoundRunning(state.mode, state.phase);
///   - otherwise k_owed (also whenever has_body, where no consumer reads it).
///   `has_id` is whether the server has minted the local player an agent id: a joiner before its
///   first Welcome with an id has none and walks the join funnel (k_owed). Pure.
[[nodiscard]] ui::BodilessKind sessionBodilessKind(MatchStateData const& state,
                                                   std::uint8_t local_team, bool has_id,
                                                   bool has_body, bool watching_by_choice);
```

`src/unbound/ui/waiting_follow.hpp` (new, `//src/unbound/ui:waiting_follow`, deps `//unbound/game:match_phase`):

```cpp
/// \brief The auto-follow's memory across frames.
struct WaitingFollowState {
    bool was_waiting = false;                 ///< last frame's waiting_turn
    bool armed = false;                       ///< fly to the team's fighter when it can be shown
    std::optional<std::uint64_t> followed;    ///< the agent the auto-follow put the camera on
    [[nodiscard]] bool operator==(WaitingFollowState const&) const = default;
};

/// \brief One frame's facts for the auto-follow.
struct WaitingFollowInputs {
    bool waiting_turn = false;   ///< the view's local player waits for its turn
    bool camera_busy = false;    ///< a kill-cam, death zoom or highlight owns the camera
    MatchPhase phase = MatchPhase::k_warmup;
    std::optional<std::uint64_t> team_front;  ///< front of the local team's announced line
    bool front_has_body = false;              ///< team_front is among the shown agents
    std::optional<std::uint64_t> camera_target;  ///< SpectatorCamera::target()
    bool camera_awaiting = false;                ///< SpectatorCamera::awaiting()
};

/// \brief Advances the auto-follow one frame; returns the agent to fly the spectator camera to
///   this frame (in the third-person view), or nullopt.
/// \detail In order:
///   1. !waiting_turn: the state resets to WaitingFollowState{} and the result is nullopt.
///   2. waiting_turn && !was_waiting (waiting begins): armed = true, followed = nullopt.
///      was_waiting = true.
///   3. followed set: when camera_target != followed, the player moved the camera (or it left
///      the agent): followed = nullopt, armed stays as it is. Else when camera_awaiting, the
///      followed fighter died or left: armed = true.
///   4. armed, !camera_busy, phase == k_live, team_front set, front_has_body and
///      team_front != followed: armed = false, followed = team_front, result team_front.
///   5. Otherwise nullopt.
///   So the camera goes to the team's fighter when waiting begins (once the kill-cam or zoom is
///   over) and to each next fighter while the player leaves it there; free-flying or picking
///   someone else (F6/F7, a click) ends that until waiting begins again. Pure.
[[nodiscard]] std::optional<std::uint64_t> stepWaitingFollow(WaitingFollowState& state,
                                                             WaitingFollowInputs const& in);
```

`src/unbound/shell/cameras.hpp`: `CameraState` gains `ui::WaitingFollowState waiting_follow;  ///< the shootout auto-follow (ui/waiting_follow.hpp)`. `updateWatching`'s doc gains a sentence for the call above.

`src/unbound/shell/death.hpp`, `updateDeath`'s `\detail` gains:

> "Waiting" for its turn is `!view.local.has_body && view.local.bodiless_kind == k_waiting_turn`. While waiting, the death edge publishes no held re-spawn; a landing enters play; and instead of the spawn screen opening, awaiting_respawn, automatic_respawn_in_flight and spawn_release_latched are cleared.

`applyDeathCommand`'s "Land" sentence gains "… and the view is not waiting for its turn".

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `src/unbound/ui/bodiless_kind.hpp` | `//src/unbound/ui:bodiless_kind` | 89 |
| `src/unbound/ui/join_flow.hpp` | `//src/unbound/ui:join_flow` | 30 |
| `src/unbound/shell/cameras.hpp` | `//src/unbound/shell:cameras` | 16 |
| `src/unbound/shell/death.hpp` | `//src/unbound/shell:death` | 12 (doc only) |
| `src/unbound/session/session_agent.hpp` | `//src/unbound/session:session_agent` | 11 |
| `src/unbound/ui/waiting_follow.hpp` | new | 0 |

The enum value is step 1 alone. Expected size: about 15 files, 3 modules, 70–100 coder turns.

### Derived data

None. No snapshot, wire, replay, layout files or baked data. The spectator HUD layout (`configs/*spectator*.hud.cfg`) is used as is.

## Acceptance criteria

1. `usesSpectatorCameras` is true for (no body, k_watching) and (no body, k_waiting_turn), and false for (no body, k_owed) and with a body for every kind.
2. `sessionBodilessKind` follows its `\detail` for every combination of: spectator vs team 1 vs team 0; watching_by_choice; has_id; has_body; shootout live, intermission and warmup; duel intermission; tdm live.
3. Every session thread publishes `sessionBodilessKind` of the state it holds (no `current_bodiless_kind` lambda remains in `session/`).
4. With a view waiting for its turn (death module tests through `updateDeath`):
   - a death edge publishes no `RespawnRequest`, and `automatic_respawn_in_flight` stays false;
   - with no kill-cam possible the death lands in `k_playing`;
   - a later frame in play does not open the spawn screen;
   - `awaiting_respawn` set by a spot pick is false again the next frame.
5. With a view waiting for its turn that is on the spawn screen (opened by M), a body arriving with armor > 0 returns `app_mode` to `k_playing`.
6. Outside a running shootout round, every existing death and funnel test passes unchanged.
7. `stepWaitingFollow` follows its numbered rules. In a camera-module test, waiting starting during live with the team's fighter among `others` puts `spectator_camera.target()` on that fighter.
8. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

Do not pin: camera poses, flight speeds, ImGui output, prompt texts.

`usesSpectatorCameras`: the 2 × 3 grid of criterion 1.

`sessionBodilessKind`: the grid of criterion 2. Key cases:
- a joiner with no id on team 1 in shootout live → k_owed;
- a host ego on team 2 without a body in shootout intermission → k_waiting_turn;
- the same in shootout warmup → k_owed;
- a spectator watching by choice in shootout live → k_watching.

`stepWaitingFollow`, one test per rule:
- (1) a waiting → not-waiting transition resets the state;
- (2) the rising edge arms;
- (3a) a camera target different from `followed` clears `followed` and returns nullopt;
- (3b) `camera_awaiting` on `followed` re-arms;
- (4):
  - engages only with !camera_busy, phase live, a front with a body and a front ≠ `followed`;
  - each failing condition alone gives nullopt and keeps `armed`;
- after engaging, a second call with the same inputs (camera now targeting the front) returns nullopt;
- the sequence "fighter A followed, A dies (awaiting), front becomes B without a body, then B with a body" returns B only on the last frame;
- the player free-flies (target nullopt), then the fighter dies: nullopt.

Death module (`death_test.cc` style: `SessionView` with `local.has_body`, `local.bodiless_kind`, `FrameInputs`, `FunnelState` with a remembered spot and `had_real_spawn`): criteria 4 and 5. The same setups with `k_owed` keep today's results (held re-spawn published, spawn screen opened).

Camera module (`cameras_test.cc` style): criterion 7. Also a kill-cam on during the rising edge: no flight until it is off.

Smoke: a shell-level test (`shell_smoke_test.cc` style, `stepShell`) over frames:
1. body;
2. no body with `k_waiting_turn`, a teammate's body in `others` and the lines naming it first in live;
3. a few frames on.

Expect no `RespawnRequest`, `app_mode` k_playing, the spectator camera targeting the teammate, and no death prompt in the frame output.

## Playtest steps

**P-MOD-65** (next free after shootout-5's P-MOD-64). Waiting for your turn.

Setup: 3D. `./play --host` on `drop`, server config `game_mode = shootout`. Three joiners, two per team. All `/ready`. Watch on a player who is not a fighter at round 1.

Steps:
1. Round start.
   - Correct: the waiting player sees the round from a third-person camera behind its team's fighter. No spawn screen, no K/M prompt, no SPAWN NOW, no "spawning" text.
2. Move the spectator camera (free fly, or F7 to the enemy).
   - Correct: it stays where you put it, also when your fighter dies.
3. Let your team's fighter die while the camera is still on it.
   - Correct: after the top-view flight, the camera flies to the next fighter (possibly you: then you are simply in your fresh body, in its spawn orb).
4. While waiting, press M, pick another loadout and another spot, and leave with M.
   - Correct: back in the spectator view. When your turn comes you spawn at the new spot with the new loadout.
5. Get killed as the fighter while teammates are still waiting.
   - Correct: the kill-cam (if enabled) plays, then the spectator view follows your team's next fighter. No spawn screen opens by itself.
6. Over-corrected:
   - spectator view in warmup;
   - spectator view in tdm or duel deaths;
   - the camera snapping back to the fighter after you moved it;
   - M not opening the spawn screen.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green.

1. **The enum value, alone.** `BodilessKind::k_waiting_turn` in `ui/bodiless_kind.hpp`; nothing produces it yet.
2. **Pure ui.** `usesSpectatorCameras` in `ui/join_flow.hpp`; new `ui/waiting_follow.hpp|.cpp` and its target.
3. **Session.** `sessionBodilessKind` in `session/session_agent.hpp|.cpp` (dep `//unbound/game:round_roster`). The three session threads use it; their `current_bodiless_kind` lambdas go. From here on waiting players get the spectator cameras, while the shell may still push them to the spawn screen.
4. **Shell death.** The waiting rules in `shell/death.cpp`, with docs in `death.hpp`.
5. **Shell cameras.** `CameraState::waiting_follow` and the `stepWaitingFollow` call in `updateWatching` (`shell/BUILD.bazel`: `:cameras` gains `//src/unbound/ui:waiting_follow`).

Runs after PLAN-shootout-5-round-gates. Conflicts with any plan touching `shell/death.*`, `shell/cameras.*`, `shell/funnel*` or the session thread mains.

## Out of scope / follow-ups

- A "waiting for your turn — #n in line" HUD line, if playtests ask for one.
- Local-play shootout (D8): the local session would need the host's fighter spawning.
- Bots in shootout lines (D7, ISSUE 26-11-03-18).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`; none has a real precondition.
- [x] No numbers (the follow view `k_third` is a stated choice).
- [x] Current state cited from code read on `main` after shootout-4 (file:line).
- [x] No geometry; derived data none.
- [x] P-MOD-65 free; no scene shots (the scene viewer cannot stage a shootout round, series log D5); no "with tests" in steps.
- [x] No new package edge; no cycle (`ui:waiting_follow` depends on game only).
- [x] Blast radius filled in; the 89-rdep enum edit is step 1 alone.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
