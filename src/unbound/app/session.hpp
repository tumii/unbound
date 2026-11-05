#pragma once

#include <array>
#include <cstdint>
#include <stop_token>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/session_types.hpp"  // PlayerScore/ChatLineTag/... (SDL-free)
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/tutorial/channels.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

// The session layer: the three per-net-role simulation thread mains, plus the
// tiny types they exchange with the render thread. main.cpp keeps only the
// app shell (SDL/ImGui window, input sampling, the render loop); everything
// here is SDL-free, so a session can eventually be driven headlessly. Session
// tuning constants (k_simulated_ping_ms in session/local_session.cpp, the client lead at the
// top of session.cpp, k_snapshot_hz in session/session_tuning.hpp); folding them into
// GameConfig is tracked in ISSUE 26-07-03-00.

/// \brief The k_spawn_request a joining client sends for `respawn`: `loadout = respawn.loadout`,
///   `x_mm` = the initial state's body x (rounded to mm, as toMillimeters), `y_mm` = 0 when
///   `clamped` else the initial state's body y (likewise), `dir_x_milli`/`dir_y_milli` =
///   `lround(direction * 1000)`, `reserve_only` and `hold_until_release` copied.
/// \detail The arm slot of the result is the picked arm weapon for every arm item (grenade,
///   grapple, protector, weapon), so the server's `armWeapon(loadout)` is the player's choice;
///   `initial_state`'s own (possibly cleared) arm slot is never read. Pure.
[[nodiscard]] SpawnRequestData spawnRequestFor(RespawnRequest const& respawn, bool clamped);

// toRenderVec3i (the render/trail boundary crossing helper) lives in
// common/vec3.hpp, alongside common/units.hpp's other typed->untyped crossings --
// render/suit_render.cpp needs it too, and render must never depend on app.

/// \brief Listen-server host: play locally (ego = k_ego_agent_id) AND serve joiners over
///   UDP; renders the authoritative world directly (zero self-latency).
/// \detail `constraint_buffer` is the live movement-mode switch (the host owns its clamp,
///   exactly like local play); the change is announced to the joiner. `respawn_delay_s` and
///   `spawn_reservation_distance_m` are captured once (like `mode_rules`) and announced to the
///   joiner alongside the constraint (k_session_info) -- the host's OWN respawn scheduling
///   reads GameConfig::respawn_delay_s directly (app/main.cpp), same as local play.
///   The hit-marker seam (HitConfirmation) is a `SessionViewBuilder` field, published on
///   `session_view_buffer` like everything else this thread publishes. `identity_buffer` is the
///   live name/color update channel (IdentityRequest above): re-applied via
///   GameHost::setLocalIdentity, which re-broadcasts the roster to the joiner. Every
///   `RespawnRequest` updates the host's own promotion-replay memory (what a later duel
///   promotion respawns the ego at), `reserve_only` included -- matching
///   `GameHost::respawnLocal`'s own `m_local_last_spawn_request` (also unconditional) and a
///   joiner's `Joiner::last_spawn_request` (`game_host.cpp`'s `k_spawn_request` handler,
///   likewise unconditional), so a promotion landing right after an M-while-alive re-pick
///   spawns the ego at the LATEST pick, never a stale pre-re-pick one. The body handed to
///   `GameHost::respawnLocal` carries `RespawnRequest::hold_until_release`; the
///   remembered promotion state does not. The session info
///   (`serve_settings.map_name`) is published via `SessionViewBuilder::setSession` at start and
///   again on every `/map` command this session's chat accepts, alongside
///   `GameHost::changeMap` -- the same view a joining client learns the served map from.
///   Every server command executes here exactly as runDedicatedServer
///   (session/dedicated_server.hpp) describes, over the same roster; a forced `/spec` or `/team` of
///   the host's own ego increments `LocalPlayerView::forced_team_moves`, and `/mode` republishes
///   the new team_count. `upnp_enabled` (GameConfig::upnp) starts a HostPortMapping right after
///   `port` is bound: window close (`stop_token` requested) releases the mapping before this
///   function returns. Replay recording as runDedicatedServer (session/dedicated_server.hpp)
///   describes (log tag "net"), over `serve_settings.replay` including its ring, with
///   k_ego_agent_id as the recorded viewer. Each new `replay_buffer` request (nullable: `nullptr`
///   means no replay keys; request_id 0 and repeats are ignored) toggles recording (stop when
///   recording, else start at the configured fidelity) or saves the ring, the result line
///   ("recording to <name>", "saved <name>", "recording failed: <what>", or the ring's own refusal
///   such as "replay ring is off") going to the host's own chat and the console.
///   `SessionView::replay_status` is published every tick. Live spooling: with `live_buffer` in the
///   replay settings the recording session keeps the whole map as a k_low live buffer. Every
///   iteration that publishes ends by stepping a live/spooled state (`nextSpoolState` over the live
///   reader's start, the buffer's head `liveHead()` and the wall time since the previous step) with
///   the newest `playback_commands` entry (nullable: `nullptr` means no playback keys; request_id 0
///   and repeats are no command), "watching" being the published local view's own bodiless
///   k_watching. Live: the live view is published as before, with an active PlaybackView
///   `{live, at_live, start = reader start, end = position = head, 100 %, not paused}` while
///   watching with a buffer, inactive otherwise. Spooled: the live reception, simulation and
///   recording keep running, but the live view is not published and its loops and the sounds of
///   every iteration that ends spooled (the one entering it included) are dropped; instead a copy
///   of the live view taken on entering is filled by a SpoolPublisher from the live reader at the
///   clock's position (live, not at live), keeps the live forced team moves, mode changes, replay
///   status, ping, connect progress, session profile, session info and team count, and is
///   published. Returning to live republishes the live view the same iteration, plays that
///   iteration's sounds under the new live epoch and resets its rounds (to a round_epoch above the
///   spooled view's). Kill-cam: each new `spawn_release_buffer` request (nullable; request_id 0 and
///   repeats ignored) calls `GameHost::releaseLocalSpawnHold` and leaves a running kill-cam.
///   Every server match event that `app::localDeathCause(event,
///   k_ego_agent_id, <suicide pending>)` classifies counts one more `SessionView::local_death`
///   with that cause (published live and spooled); a suicide request this thread applied
///   (`GameHost::killLocal` returned true) is pending until the next such kill or the ego's next
///   fresh body. With `kill_cam`, such a kill whose `app::killCamViewer` exists and whose lead
///   `app::killCamLead(spawnHoldFromDelay(respawn_delay_s))` is positive starts a kill-cam at the
///   live buffer's head (`liveHead()` after the tick that recorded the kill) on the same
///   iteration's publish, when the buffer exists and has the viewer's body at the kill-cam's start
///   (max(buffer start, death - lead)) or at the death (no kill-cam otherwise). A kill-cam is a
///   spooled state (`startKillCam` with that lead, see nextSpoolState) that ignores "watching";
///   the newest new `killcam_requests` entry (nullable) interacts with it (k_interact) or leaves
///   it for live (k_skip); while it is spooled the published view carries the live local player
///   (`SessionViewBuilder::setLocalPlayer`: body, hold, SPAWN NOW readiness, bodiless kind, team)
///   over the replayed world. `SessionView::killcam` is active exactly while a kill-cam is
///   spooled (with the viewer and the cause), and its `ends` counts the kill-cams that ended on
///   their own.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.requests`
///   (iteration start to the input consume), `session.poll` (`GameHost::poll` and the pending
///   commands), `session.server_tick` (`GameHost::tick`, with the nine `sim.*` children from
///   recordStepTiming), `session.record` (the recording session's server tick), `session.publish`
///   (from there through the view publish). Its live(k_live_window_ns, k_live_history_frames) goes
///   to SessionView::session_profile after the first frame and then whenever
///   k_live_publish_period_ns of wall time have passed since the last publish. Null: no profiling,
///   session_profile stays null.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. It goes to GameHost::postLocalVoiceCall; every iteration, each
///   VoiceDelivery of GameHost::takeLocalVoiceLines publishes voiceChatLine through publishChatLine
///   and pushes its voiceLineSound over the host's agents to the live spool's sounds.
void runHostThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                   SnapshotBuffer<SessionView>* session_view_buffer,
                   SnapshotBuffer<RespawnRequest>* respawn_buffer,
                   SnapshotBuffer<IdentityRequest>* identity_buffer,
                   SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                   SnapshotBuffer<TeamRequest>* team_buffer,
                   SnapshotBuffer<SuicideRequest>* suicide_buffer,
                   SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                   SoundSceneQueue* scene_queue, GameMap const* map, PlayerState initial_state,
                   Slice initial_slice, PlayerIdentity local_identity, ServeSettings serve_settings,
                   std::uint16_t port, MovementConstraint session_constraint, ModeRules mode_rules,
                   std::int32_t ctf_overtime_min, double respawn_delay_s,
                   double spawn_reservation_distance_m, int bots, int bot_team, bool upnp_enabled,
                   SnapshotBuffer<ReplayRequest>* replay_buffer,
                   SnapshotBuffer<PlaybackCommand> const* playback_commands,
                   SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                   SnapshotBuffer<KillCamRequest> const* killcam_requests, bool kill_cam,
                   profile::ThreadProfile* profile = nullptr,
                   SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr);

/// \brief Remote client: join a host over UDP, spawn via the bird's-eye picker
///   (server-authoritative), then predict locally + reconcile against snapshots.
/// \detail The hit-marker seam: a client has no per-hit damage events of its own, so the host
///   sends a k_hit_confirm one-shot when the client's shot lands, published as a
///   `SessionViewBuilder::setHit` HitConfirmation on receipt, and played as
///   hitConfirmSoundEvent(decodeHitConfirm(...)): the ka-tching for a midair the host decided,
///   the pling otherwise.
///   Every predicted tick's controls are stamped with the tick they produce, and the predicted
///   tick leads the newest applied snapshot's tick by `stampTicksAfterSnapshot(<the smoothed
///   round trip of the 500 ms pings>)` (client/input_lead.hpp), set at each adopted Welcome and
///   floored at each applied snapshot. So behind a link that adds half the round trip in each
///   direction, the host applies each tick's controls at that tick (`GameHost::lastAppliedInput`
///   carries them with `controls.tick` equal to the tick produced) once the first round-trip
///   sample has arrived and the predicted tick has caught up (at most 4 predicted steps per
///   iteration).
///   `identity_buffer` is the live
///   name/color update channel (IdentityRequest above): a change re-sends k_player_info to the
///   host, which re-broadcasts the roster. `SessionView::team_count` is the mode's team_count as
///   the server announces it (k_match_state) -- a pure client has no ModeRules of its own, so
///   this is what the team picker must offer from instead of guessing off local config.
///   Each new `RespawnRequest` (a request_id not seen before) is sent to the
///   host as the k_spawn_request `spawnRequestFor(respawn, clamped)` with `clamped` = no
///   session constraint announced yet, or the announced one is clamped: the loadout, arm slot
///   included, comes from `respawn.loadout`, never from `respawn.initial_state`, so the
///   joiner's agent on the host carries the picked arm weapon. Every `RespawnRequest` updates this
///   client's own promotion-replay memory unconditionally, `reserve_only` included -- matching
///   `GameHost::respawnLocal`'s `m_local_last_spawn_request` and a joiner's
///   `Joiner::last_spawn_request` (both themselves unconditional), so a promotion landing right
///   after an M-while-alive re-pick replays the LATEST pick, never a stale pre-re-pick one; the
///   replayed request never asks for `hold_until_release`. A
///   server-administered map change (`/map`) announces a new
///   SessionInfo::map_name: the predicting client is dropped (a bodiless LocalPlayerView
///   republished immediately) and rebuilt from the fresh k_welcome the host sends the same tick, on
///   the newly reloaded map -- k_welcome may thus arrive more than once per connection (see
///   net/messages.hpp). If that k_session_info/ k_welcome pair is lost outright, this thread
///   re-Hellos on the same 500ms cadence the initial handshake uses until one lands --
///   GameHost::onHello answers an already-admitted peer with a fresh Welcome for its KEPT agent id
///   (never a new one), so recovery never re-joins from scratch. A k_welcome whose map generation
///   differs from the one this client holds is adopted as a map change even when
///   SessionInfo::map_name did not change (`/restart`, `/mode`, `/map` of the current map): it
///   bypasses the staleness guard and rebuilds the reconstructor, explosion feed and mine edges
///   as a map change does. A `k_team_assigned` with `forced` set updates the published team and
///   increments `LocalPlayerView::forced_team_moves`; a `k_join_refused` prints "kicked by the
///   server" for k_kicked ("the server is full" otherwise) and ends the session.
///   Replay recording: a client-role replay::RecordingSession over
///   `replay_settings`. Every main-loop iteration starts with `clientTick()` (the handshake loop
///   does not tick, so everything received while connecting is recorded at recording time 0);
///   every datagram received (the main loop: every unwrapped one) goes to `clientMessage` before
///   it is dispatched; the handshake's Welcome and every adopted main-loop k_welcome set the
///   viewer to its agent id (`clientViewer`), or clear it (`clearClientViewer`) when the id is
///   k_unspawned_agent_id; after the predict
///   steps, `clientOwnTick(<their controls>, <their actions>)` (empty while the connection is
///   lost); the presented world (predicted agents, reconstructed remote projectiles, own predicted
///   shots, the explosion feed) goes to `clientWorld` just before it is published, so an
///   iteration without a client (awaiting a map Welcome) records no world. A k_session_info whose
///   map_name differs from the last one begins a map (`beginMap(stemOfMapPath(map_name))`; the
///   first announced map begins the first). Each new `replay_buffer` request (nullable, as for
///   runHostThread) acts as on the host, its line printed as "[replay] <line>" ("[replay] no map
///   announced yet" before any map). `SessionView::replay_status` is published every iteration
///   that publishes a world. After the remote reconstructor's last step of the iteration, the
///   iteration's own predicted bounces (`PredictedTick::bounces`, in predict order) then the
///   `RemoteProjectileReconstructor::bounces()` of every `step` call of the iteration (in step
///   order) go to `clientMessage` as record-only k_bounce k_game_events datagrams
///   (`bounceNetEvents`, at most k_max_game_events_per_message each, stamped with the adopted map
///   generation); none when both are empty; nothing is sent to the host; recorded while spooled
///   as well. The live buffer (below) is cleared (`clearLive`) by the k_welcome
///   that ends a declared connection loss (a reconnect), and by a new map stem (beginMap).
///   Live spooling: with `live_buffer` in the replay settings the recording
///   session keeps the whole map as a k_low live buffer. Every iteration that publishes ends by
///   stepping a live/spooled state (`nextSpoolState` over the live reader's start, the buffer's
///   head `liveHead()` and the wall time since the previous step) with the newest
///   `playback_commands` entry (nullable: `nullptr` means no playback keys; request_id 0 and
///   repeats are no command), "watching" being the published local view's own bodiless
///   k_watching. Live: the live view is published as before, with an active PlaybackView
///   `{live, at_live, start = reader start, end = position = head, 100 %, not paused}` while
///   watching with a buffer, inactive otherwise. Spooled: the live reception, simulation and
///   recording keep running, but the live view is not published and its loops and the sounds of
///   every iteration that ends spooled (the one entering it included) are dropped; instead a copy
///   of the live view taken on entering is filled by a SpoolPublisher from the live reader at the
///   clock's position (live, not at live), keeps the live forced team moves, mode changes, replay
///   status, ping, connect progress, session profile, session info and team count, and is
///   published. Returning to live republishes the live view the same iteration and resets its
///   rounds (to a round_epoch above the spooled view's). A k_session_info received while spooled
///   updates the live view without publishing it. Kill-cam as on the host, with these differences:
///   a new `spawn_release_buffer` request (while the connection is not lost) sends k_spawn_release
///   through the reliable stream; the deaths are counted and the kill-cam triggered by a received
///   k_match_event that `app::localDeathCause(event, <this client's agent id>, <suicide pending>)`
///   classifies (never while the id is k_unspawned_agent_id), the lead from the session's announced
///   `SessionInfo::respawn_delay_s`, starting at the buffer's head when it arrives; a suicide is
///   pending from the moment its k_suicide_request is sent; the viewer is shown as this client's
///   snapshots had it.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.receive`
///   (the receive loop with its snapshot applies), `session.client_predict` (the predict step),
///   `session.publish` (from there through the view publish). Its live(k_live_window_ns,
///   k_live_history_frames) goes to SessionView::session_profile after the first frame and then
///   whenever k_live_publish_period_ns of wall time have passed since the last publish. Null: no
///   profiling, session_profile stays null.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. It is sent as a reliable k_voice_call; each received k_voice_line
///   publishes voiceChatLine through publishChatLine and pushes its voiceLineSound over the
///   client's current world agents to the live spool's sounds.
void runClientThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<RespawnRequest>* respawn_buffer,
                     SnapshotBuffer<IdentityRequest>* identity_buffer,
                     SnapshotBuffer<TeamRequest>* team_buffer,
                     SnapshotBuffer<SuicideRequest>* suicide_buffer,
                     SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                     SoundSceneQueue* scene_queue, GameMap const* map, std::string initial_map_name,
                     std::string host_address, std::uint16_t port, PlayerIdentity local_identity,
                     SnapshotBuffer<ReplayRequest>* replay_buffer, replay::Settings replay_settings,
                     SnapshotBuffer<PlaybackCommand> const* playback_commands,
                     SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer,
                     SnapshotBuffer<KillCamRequest> const* killcam_requests, bool kill_cam,
                     profile::ThreadProfile* profile = nullptr,
                     SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr);

}  // namespace unbound
