# PLAN-kill-cam: replay your death from your killer's eyes while your respawn holds (R7, after the replay series)

Status: ready
High pair: yes (simulation rule and wire change, three thread mains, the death-to-spawn flow in main.cpp)
Backlog source: docs/backlog/add-replay-capabilities.md (series follow-up, asked by the developer in the planning session of 2026-09-29, not in the draft file):
> Evaluate how much more work it would be to enable kill-cams once this stack is in. (Meaning if you were shot, replay the last 2 seconds from your killers perspective (assuming respawn time of at least 2s) -- we could even let the player spool/slow that moment, right?
> Skippable w/ any key; set default respawn timer to 3s; if not interacted with, killcam automatically changes to spawn screen, if the player spools back and forth it stays up, but once possible, a button with "SPAWN NOW" appears prominently
> [respawn timer:] As option 2 [the spawn hold becomes 3 s], but with timer until you leave the spawn hold (i.e. the player that watches the replay stays on spawn hold until he clicks spawn, or selects a new spawning position/loadout, which starts the 3s timer again)

Concept sources: `csvs/unbound - core features.csv` "...being a spectator "e-sport"": "implies good observer/replay support".
Depends on: **R6 PLAN-live-spooling** (the live buffer, the live/spool state machine, `SpoolPublisher`), **R3** (follow in first person with the followed player's look), **R4** (the spectator HUD's playback elements), **R2** (keys, clock).
Owner of the plan: planner + developer.

## Goal

When another player kills you, you see the last 2 seconds before your death from their eyes. Meanwhile your new body already waits, held and invulnerable, at your remembered spawn.
- You can slow the moment down, pause it or play it backwards with the replay controls.
- Any other key skips to the spawn screen.
- Left alone, it ends on its own and shows the spawn screen.
- Once the 3 s hold has run, a prominent **SPAWN NOW** button releases you into play.

## Decisions (developer 2026-09-29; planner where marked)

- `respawn_delay_s` (the spawn hold, the orb) defaults to **3 s** (was 1 s).
- **A respawn after a death holds until released.** On death the client immediately re-requests its remembered spawn and loadout with `hold_until_release`. The body stays held after the 3 s until the player presses SPAWN NOW. Picking another spot or loadout on the spawn screen re-spawns there held, and the 3 s start again.
- **SPAWN NOW** appears, prominently, once the hold has run out. It shows in the kill-cam, on the spawn screen and in play while held. Clicking it, or its key, releases the hold.
- **Kill-cam:**
  - 2 s before the death until 0.5 s after it (planner: a short tail so the moment reads), from the killer's first person;
  - when not interacted with, it switches to the spawn screen at its end;
  - playback keys, camera keys, right-button look and HUD clicks count as interaction and keep it up;
  - **any other key or mouse button skips** to the spawn screen.
- Planner decisions:
  - no kill-cam for a suicide or an environmental or collision death, when the live buffer is off, in local play or in the tutorial;
  - the first spawn of a session (join funnel), bot spawns and tutorial spawns never hold until release;
  - the tutorial keeps its 1 s hold;
  - K (suicide + spawn screen) keeps opening the spawn screen at once, with the held re-spawn applied.

## Evaluation (as asked)

About a fifth of R6's work for the kill-cam itself. The buffer, the reader, the killer's look, the playback controls and the HUD all come from R1–R6. The developer's respawn rule adds a small simulation and wire change (a hold that waits for release), which is most of this plan's risk.

## Scope

- In:
  1. **Sim:** `AgentVitals::hold_until_release`. While set, the hold never counts below one tick (the body stays held). `GameServer::releaseSpawnHold(agent)`. Wire version 53 → 54.
  2. **Net:**
     - `SpawnRequestData::hold_until_release` (one byte appended);
     - new `MessageType::k_spawn_release = 40` (client → server, reliable, no payload);
     - `GameHost` applies it to the sender's agent.
  3. **Config:** `respawn_delay_s` default 3 (field default and `configs/default.server.cfg`); the tutorial passes a fixed 1 s; player setting `kill_cam` (bool, default true); binding `bind_spawn_now` (Enter).
  4. **Threads** (`runClientThread`, `runHostThread`, `runPhysicsThread`):
     - `RespawnRequest::hold_until_release`;
     - a `SpawnReleaseRequest` buffer;
     - `LocalPlayerView::spawn_release_ready`;
     - the kill-cam state in R6's state machine for the client and host threads (`SessionView::killcam`).
  5. **`main.cpp`:**
     - on the local player's death after a real spawn, publish the held re-spawn at the remembered spot;
     - enter kill-cam or the spawn screen;
     - a held body no longer throws the player out of the spawn screen;
     - skip and interaction rules;
     - the KILLCAM label;
     - the SPAWN NOW button and key.
- Out:
  - An exact killer view for joined clients (the server would have to send the killer's own high-fidelity track). The client shows the killer as its snapshots had them.
  - Kill-cams for spectators (they watch live anyway).
  - Highlight reels, multi-kill cams.
  - Changing round-based modes' elimination rules. An eliminated player gets the kill-cam, then the existing queue and spectator flow; the server refuses the re-spawn, so SPAWN NOW never appears.

## Current state

- **Hold in the simulation:**
  - `PlayerState::vitals.spawn_hold_remaining_ns` (`physics/state.hpp:147`); while > 0 the body is held (`physics/physics_world.hpp:191`: `heldInput`, position kept, velocity zeroed, invulnerable at 429/443, ignored by flags, deployables, grapple and projectiles);
  - it decrements one tick per step, floored at 0 ("the tick that brings it to 0 is still a held tick; the next one is live");
  - spawn factories stamp `spawnHoldFromDelay(respawn_delay_s)` (`app/session.cpp:633`).
- **Respawn flow:**
  - `app/main.cpp` ~2432–2445: a bodiless player who is not watching goes to `k_birds_eye_select_spawn`; a body arriving leaves the picker (2432);
  - confirming publishes `RespawnRequest` (`app/session.hpp:65`) → `SpawnRequestData` (`net/messages.hpp:101`) for a client;
  - `remembered_spawn` in `main.cpp` (the no-click confirm reuses it).
- **Kill event:** `MatchEventData` k_kill: subject = victim, other = killer (equal on a suicide), `detail` = `k_kill_detail_environment`/`_collision`/`_melee`/weapon (`world/match_event.hpp`).
- **Config:** `respawn_delay_s` 1.0 (`config/game_config.hpp:170`, field 0..10 at `game_config_fields.cpp:286`, `configs/default.server.cfg:8`); the tutorial director takes `config.respawn_delay_s` (`main.cpp:780`).
- **R6:** live buffer, `nextSpoolState`, `SpoolPublisher`, `PlaybackView{live, at_live}`, playback commands to the client and host threads. **R3:** `SpectatorCamera::followInstant(id, k_first)`. **R4:** spectator layout with timeline, transport and dial.

## Design

### Simulation (the hold that waits)

- `AgentVitals::hold_until_release` (bool, default false), serialized right after `overcharge_remaining_ns` as a byte (0 or 1; any other value is rejected). `k_snapshot_format_version` 54, with its history line.
- **Step rule:** the hold decrement floors at `k_physics_tick_ns` instead of 0 while `prev.vitals.hold_until_release` is true. So the body stays held, with every existing "held" check unchanged. The flag is carried forward unchanged by the step.
- **Release:** `GameServer::releaseSpawnHold(agent_id)` clears the flag between ticks. The next step decrements the remaining tick to 0 (still held), and the one after is live, exactly as today's end of hold.
- **Stamping:** `GameServer`'s spawn paths set the flag from the request (host and local: `RespawnRequest`; joiner: `SpawnRequestData`).
- **Prediction:** the client predicts with the same rule, and the flag reaches it through the snapshot.
- `kernel_identity_test`'s hash changes (a serialization change). Update it in the same commit, naming this plan.

### Net

- `SpawnRequestData` appends `u8 hold_until_release` (0 or 1, other values rejected) after `reserve_only`.
- `k_spawn_release = 40`: payload-free, sent through the reliable stream. `GameHost` calls `releaseSpawnHold` on the sender's agent; an agent that is not held or has no flag is a no-op.
- R1's census: `k_spawn_release` c→s, not recorded (its effect is in the snapshot). Add the row to `PLAN-replay-recording` if R1 has not landed yet; otherwise it goes to STATUS.

### Death flow (`main.cpp`)

When the local player's body disappears (today's bodiless branch), and all of these hold:
- the tutorial is off;
- the session has had a real spawn (join funnel completed);
- a remembered spawn and loadout exist;
- not `awaiting_suicide` from K;

then:
1. Publish `RespawnRequest{remembered spawn, remembered loadout, hold_until_release = true}` at once.
2. If the thread publishes an active `killcam` within `k_killcam_start_grace_ns` (engineering: 300 ms, covering the kill event's arrival after the body's disappearance), stay in `k_playing` under the kill-cam. Otherwise go to the spawn screen as today.
3. **The spawn screen tolerates a held body:** the rule "a body arrived → leave the picker" (2432) does not fire for a body whose `hold_until_release` is set. The picker stays until SPAWN NOW or a new confirm.
4. **A new confirm on the spawn screen** after a death publishes `RespawnRequest{picked, hold_until_release = true}`. The server re-spawns there (restarting the 3 s) and the app returns to `k_playing` with the held body. A confirm with no click is the remembered spot again (a fresh 3 s).
5. **K (suicide):** the same held re-spawn is published, and the spawn screen opens at once (no kill-cam; a suicide has none anyway).

### Kill-cam (client and host threads)

- **Trigger:** a `k_kill` match event with `subject == local agent` and `other != subject`, whose `detail` is neither `k_kill_detail_environment` nor `k_kill_detail_collision`. It requires the live buffer to be present and the player setting `kill_cam` on.
- **Entering:** R6's state machine goes to a new `k_killcam` state at `death_time − k_killcam_lead_ns`, playing at 100 %, where `death_time` is the recording time the kill event entered the buffer. The published `SessionView::killcam = {active, killer_id, killer_name, death_time_ns, end_ns = death_time + k_killcam_tail_ns, interacted}`, together with R6's `PlaybackView` (`live = true`, `at_live = false`).
- **In the kill-cam:**
  - **Picture:** the spooled world is published with no local agent, so your past self is drawn as an ordinary player and you see yourself die. `main.cpp` puts the spectator camera on `followInstant(killer, k_first)` on entry and restores its previous state on exit.
  - **Interaction:** playback commands, R3 camera keys, right-button look and R4 HUD clicks set `interacted` and act as in R6's spooled state. Forward play stops (pauses) at the buffer head instead of going live.
  - **End without interaction:** when not interacted and the position reaches `end_ns`, the state becomes live and `main.cpp` shows the spawn screen.
  - **Skip:** any other key press or mouse button (Escape included; it does not open the menu here) skips: live, then the spawn screen.
  - **SPAWN NOW** (button or `bind_spawn_now`) while ready: release, then live and `k_playing` with your body.
  - **Losing the body:** if the held body is refused or lost (round-based elimination, a map change), the kill-cam still plays and ends as above, and the flow after it is today's.
- **Killer absent from the buffer:** a killer that joined after the buffer started or has no body in it gives a kill-cam from their last known pose, which R3 handles; one that is not in the buffer at all gives no kill-cam and the spawn screen.

### SPAWN NOW

- `LocalPlayerView::spawn_release_ready` = the live local body exists, `hold_until_release` is set and `spawn_hold_remaining_ns <= k_physics_tick_ns`. The client and host threads compute it from the live world, even while spooled; local play from its own world.
- **Button:** drawn centred at 60 % of the screen height, 320 × 64 px at 1080p (scaled by height/1080, minimum 200 × 40), label "SPAWN NOW" at 2× the HUD font, in the local team's hue on a dark fill. Shown while `spawn_release_ready` in the kill-cam, on the spawn screen and in play while held. Below it, the key name of `bind_spawn_now` in small text.
- **Before ready,** the same place shows "spawning in 2.4 s" (one decimal), counting the hold down.
- **Press:** publishes `SpawnReleaseRequest` (request id). The client sends `k_spawn_release`; host and local call `releaseSpawnHold(k_ego_agent_id)`. The app leaves kill-cam or the picker for `k_playing` at once.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `respawn_delay_s` default | 3 s | `game_config.hpp`, `configs/default.server.cfg` | developer |
| tutorial hold | 1 s | `main.cpp` `k_tutorial_spawn_hold_s` | planner: keeps the tutorial's pacing (it was built on 1 s) |
| `k_killcam_lead_ns` | 2 s | `app/killcam.hpp` | developer: "the last 2 seconds" |
| `k_killcam_tail_ns` | 0.5 s | `app/killcam.hpp` | engineering: the death needs a moment on screen |
| `k_killcam_start_grace_ns` | 300 ms | `app/killcam.hpp` | engineering: the kill event rides the reliable stream and may trail the snapshot by a few ticks |
| button size | 320 × 64 px at 1080p | `main.cpp` | engineering: "prominently" |

### Public API sketch

```cpp
// src/unbound/physics/state.hpp  AgentVitals gains:
    /// \brief While true, the spawn hold never counts below one tick: the body stays held until
    ///   `GameServer::releaseSpawnHold` clears this (see stepWorld's held-body rule).
    bool hold_until_release = false;
// physics_world.hpp step \detail gains: "the hold decrements by one tick, floored at 0 -- or at
//   k_physics_tick_ns while prev.vitals.hold_until_release; the flag is carried unchanged."

// src/unbound/server/game_server.hpp
/// \brief Clears `agent_id`'s hold_until_release, so its hold runs out on the following ticks.
/// \detail No-op for an unknown agent, a body without the flag, or between ticks of a round that
///   removed it. Returns whether a flag was cleared.
/// \pre Between ticks.
bool releaseSpawnHold(std::uint64_t agent_id);

// src/unbound/net/messages.hpp
// MessageType gains k_spawn_release = 40 (client -> server, reliable, no payload).
// SpawnRequestData gains: bool hold_until_release = false;  (encoded as u8 after reserve_only;
//   decode throws on any other byte than 0/1)
std::vector<std::byte> encodeSpawnRelease();
// messageType() accepts it; decodeSpawnRequest's \detail gains the byte rule.

// src/unbound/app/session.hpp
// RespawnRequest gains: bool hold_until_release = false;
/// \brief One SPAWN NOW press; a thread acts once per new request_id (0 = none).
struct SpawnReleaseRequest { std::uint64_t request_id = 0; };
// LocalPlayerView gains: bool spawn_release_ready = false; NanosecondI64 spawn_hold_left{};

// src/unbound/app/killcam.hpp  (//src/unbound/app:killcam, pure)
inline constexpr std::int64_t k_killcam_lead_ns = 2'000'000'000;
inline constexpr std::int64_t k_killcam_tail_ns = 500'000'000;
inline constexpr std::int64_t k_killcam_start_grace_ns = 300'000'000;
/// \brief Whether `event` starts a kill-cam for `local_agent`: k_kill, subject == local_agent,
///   other != subject, detail neither k_kill_detail_environment nor k_kill_detail_collision.
[[nodiscard]] bool startsKillCam(MatchEventData const& event, std::uint64_t local_agent);
/// \brief What a key or mouse event does during a kill-cam.
enum class KillCamInput : std::uint8_t { k_interact, k_skip, k_spawn_now, k_ignore };
/// \brief Classifies one input: the bindings of the playback keys (R2), the spectator camera keys
///   (R3), a right-button press, and a left click that `spectatorHudHit` resolves -> k_interact;
///   `bind_spawn_now` or a click on the SPAWN NOW rect -> k_spawn_now when `spawn_ready`, else
///   k_ignore; key releases, mouse motion, screenshot and window-mode keys -> k_ignore; any other
///   key press or mouse button -> k_skip.
[[nodiscard]] KillCamInput classifyKillCamInput(KillCamInputEvent const& event,
                                                KillCamBindings const& bindings, bool spawn_ready,
                                                bool over_hud_action, bool over_spawn_button);
/// \brief "KILLCAM · <killer name>" (the name as the roster shows it). Pure.
[[nodiscard]] std::string killCamLabel(std::string_view killer_name);
/// \brief "spawning in <s.s> s" for a positive remaining hold, "SPAWN NOW" when ready. Pure.
[[nodiscard]] std::string spawnButtonText(NanosecondI64 hold_left, bool ready);
// KillCamInputEvent is { kind (key down/up, mouse down/up, motion), scancode, mouse button };
// KillCamBindings the resolved scancode sets of the named bindings.

// app/session_feed.hpp (R6's) -- nextSpoolState gains the k_killcam state:
//   entered by `startKillCam(death_time)`; commands act as in spooled and set `interacted`;
//   reaching `end` without interaction -> live (+ `ended` flag for main); forward play at the head
//   pauses; `skip()` and `release()` -> live.
// SessionView gains: KillCamView killcam; struct KillCamView { bool active=false;
//   std::uint64_t killer_id=0; std::string killer_name; std::int64_t death_time_ns=0, end_ns=0;
//   bool interacted=false; std::uint32_t ends=0; } (`ends` rises by one each time a kill-cam
//   ends on its own, so main.cpp knows to open the spawn screen).
```

## Acceptance criteria

1. Build, tests, `unused_deps.py --check`, `dependency-graph.sh --check` green; `kernel_identity_test`'s hash updated once, in the commit that bumps the snapshot version.
2. **Hold:** with `hold_until_release` the body stays held (invulnerable, immobile) for any time past the hold, and becomes live exactly two ticks after `releaseSpawnHold`, as today's end of hold. Without the flag nothing changes.
3. **Defaults:** `respawn_delay_s` is 3 s; the tutorial still holds 1 s.
4. **Killed by another player** (joined client and listen host, every suit): the kill-cam shows the 2 s before your death from the killer's first person (their look), with your past self visible. Left alone it ends 0.5 s after the death and the spawn screen opens.
5. **Interaction:** playback keys, camera keys, right-button look and HUD clicks keep it up; spooling back and forth works; at the buffer head it pauses rather than going live. Any other key or button skips to the spawn screen.
6. **SPAWN NOW:** it appears exactly once the hold has run (a countdown before), prominently, in the kill-cam, on the spawn screen and in play while held. Pressing it puts you into play at the remembered spot within two ticks.
7. **New pick:** a new spot or loadout on the spawn screen re-spawns you there held, and the 3 s restart.
8. **No kill-cam** for suicide, environment and collision deaths, with `kill_cam = false`, with the live buffer off, in local play and in the tutorial; those go to the spawn screen with the held re-spawn.
9. **Other players:** first spawns (join funnel), bots and tutorial spawns are never held until release.
10. **Round-based modes:** an eliminated player sees the kill-cam, then today's flow, and never a SPAWN NOW.
11. **Layout:** the KILLCAM label and the SPAWN NOW button are legible and overlap nothing at 1280×720 and 1920×1080.

## Test contract

- **Sim** (`physics_world_test`):
  - a held body with the flag stays held for (hold + N) ticks, with the remaining hold at one tick from the moment it would have reached 0, while every held rule still applies;
  - clearing the flag makes it live on the second following step;
  - without the flag the existing behaviour is unchanged (the existing tests stay green).
- **Serialization:** the flag round-trips; a byte other than 0/1 is rejected; `k_snapshot_format_version` is compared by name.
- **`GameServer::releaseSpawnHold`:** clears the flag and returns true; false for an unknown agent and for no flag; the spawn paths stamp the flag from the request.
- **Net:**
  - `SpawnRequestData` round-trips with the flag, and a bad byte throws;
  - `encodeSpawnRelease`/`messageType`;
  - `GameHost` releases the sender's own agent only (another joiner's held body is unaffected), and a release from a peer without an agent does nothing.
- **`startsKillCam`:** kill by another (weapon and melee detail) → true; suicide, environment and collision details → false; another victim → false; other event kinds → false.
- **`classifyKillCamInput`:** every class: each playback binding, each camera binding, RMB, a HUD-hit click → interact; SPAWN NOW key and button when ready → spawn_now, when not ready → ignore; key up, motion, screenshot, window-mode → ignore; a letter key, Escape, a left click on nothing → skip.
- **`nextSpoolState` k_killcam:**
  - entering at death − lead;
  - reaching end without interaction → live with the `ended` signal;
  - with interaction → no auto end, and forward play pauses at the head;
  - `skip()` and `release()` → live;
  - R6's rows unchanged.
- **Labels:** `killCamLabel`; `spawnButtonText` for 2.43 s → "spawning in 2.4 s", 0 and ready → "SPAWN NOW".
- **Smoke (`app/killcam_smoke_test`):** a `GameHost` with a bot and a client-role `RecordingSession` with the live buffer. Script a kill of the local agent by the bot. Drive the state machine and `SpoolPublisher`: the first kill-cam frame is at death − lead with the bot in the published world; the run ends by itself at death + tail. A held re-spawn's `spawn_release_ready` turns true after the hold, and a release makes the body live two ticks later.
- **Do not test:** pixel placement, colours, the exact default config file text.

## Playtest steps

1. Host with bots (`./play --host`, `bots = 4`), get killed by a bot. Expect: the 2 s before your death from the bot's eyes, you visible; "KILLCAM · bot_…" label. Left alone it switches to the spawn screen 0.5 s after the death; "spawning in …" counts down, then SPAWN NOW.
2. Die again; this time press Keypad − during the kill-cam: slow motion, reverse, Left to rewind. It stays up. SPAWN NOW appears after 3 s; click it: you are in play at your last spawn at once.
3. Die again; press any letter key: straight to the spawn screen; pick a different spot: you are held there, the countdown starts again from 3 s; press Enter (SPAWN NOW) once ready.
4. Jump off the map or into a mine of your own (environment or suicide): no kill-cam, spawn screen with the countdown.
5. Joined client (second instance): the same, with the killer's aim as your client saw it. Is the smoothing noticeable? (Decides whether the exact server-side killer track is worth a follow-up.)
6. Duel (round-based): get eliminated; the kill-cam plays, then the usual queue/spectator view; no SPAWN NOW.
7. Tutorial: deaths still respawn after 1 s, no kill-cam.
8. `kill_cam = false`: no kill-cam, spawn screen with countdown and SPAWN NOW.
9. 720p and 1080p: the label and button are clear of the HUD.

## Sequencing

1. Sim: `hold_until_release`, step rule, serialization (version 54 + history line), kernel hash, tests.
2. `GameServer::releaseSpawnHold`, spawn stamping from requests; `RespawnRequest`/`SpawnRequestData` flag, `k_spawn_release`, `GameHost` handling, tests.
3. Config default 3 s (field and `configs/default.server.cfg`), tutorial's fixed 1 s, `kill_cam` setting, `bind_spawn_now`, `docs/KEYS.md`.
4. `app:killcam` pure functions + tests; `nextSpoolState` k_killcam + tests.
5. Threads: `SpawnReleaseRequest`, `spawn_release_ready`, `KillCamView`, kill-cam entry from the kill event; smoke test.
6. `main.cpp`: death flow (held re-spawn, picker tolerance, new confirm), kill-cam camera and input rules, label, SPAWN NOW button and key.

It touches `physics/`, `sync/serialization.*`, `net/messages.*`, `server/`, `app/session.*` and `app/main.cpp`, so it must run alone.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where real.
- [x] Every number has a source.
- [x] No new dependency edge (`app:killcam` is app-internal); no cycle.
- [x] Simulation invariants: the new rule is deterministic and fixed-point (a floor on an integer ns countdown); no clock in the sim; the flag is state, serialized.
- [x] Acceptance and test contract cover every In line.
- [x] Open questions empty.
