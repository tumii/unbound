/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <stop_token>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/session/hosting.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {

// The listen host's session thread: plays the local ego on a GameHost and serves joiners over UDP.

/// \brief Listen-server host: play locally (ego = k_ego_agent_id) AND serve joiners over
///   UDP; renders the authoritative world directly (zero self-latency).
/// \detail `constraint_buffer` is the live movement-mode switch (the host owns its clamp,
///   exactly like local play); the change is announced to the joiner. `respawn_delay_s` and
///   `spawn_reservation_distance_m` are captured once (like `mode_rules`) and announced to the
///   joiner alongside the constraint (k_session_info) -- the host's OWN respawn scheduling
///   reads GameConfig::respawn_delay_s directly (app/main.cpp), same as local play.
///   The hit-marker seam (HitConfirmation) is a `SessionViewBuilder` field, published on
///   `session_view_buffer` like everything else this thread publishes. `identity_buffer` is the
///   live name/color update channel (IdentityRequest, shell/session_datums.hpp): re-applied via
///   GameHost::setLocalIdentity, which re-broadcasts the roster to the joiner. Every
///   `RespawnRequest` updates the host's own promotion-replay memory (what a later duel
///   promotion respawns the ego at), `reserve_only` included, so a promotion landing right
///   after an M-while-alive re-pick spawns the ego at the LATEST pick, never a stale pre-re-pick
///   one. Unlike `GameHost::respawnLocal`'s own `m_local_last_spawn_request` and a joiner's
///   `Joiner::last_spawn_request` (`game_host.cpp`'s `k_spawn_request` handler), which a request
///   for a lost spot (spawnSpotLost) clears, it keeps such a pick, and a promotion does not replay
///   it while its spot is lost (pickStillUsable, session/session_agent.hpp); the host's default
///   pick (GameHost, promotion) places the ego instead. The body handed to
///   `GameHost::respawnLocal` carries `RespawnRequest::hold_until_release`; the
///   remembered promotion state does not. Every loop iteration publishes
///   `GameHost::localRespawnRefusals()` as `LocalPlayerView::respawn_refusals`
///   (SessionViewBuilder::setRespawnRefusals). The session info
///   (`serve_settings.map_name`) is published via `SessionViewBuilder::setSession` at start and
///   again on every `/map` command this session's chat accepts, alongside
///   `GameHost::changeMap` -- the same view a joining client learns the served map from. Every
///   command that rebuilds the world (HostCommandOutcome::world_rebuilt) drops the events that name
///   a zone from the match view (dropZoneEvents, session/session_feed.hpp).
///   The out-of-band overview queries (live match and terrain) are answered through an
///   OverviewLog (session/overview_log.hpp) of serve_settings.spectator_delay_s: while
///   GameHost::matchDelayed() (a delay above 0 outside the ladder modes) the answer is as the
///   match was that long ago, and an empty frame until a kept frame is that old.
///   `resolveAdminPassword(serve_settings.admin_password, <random seed>)` goes to
///   GameHost::setAdminPassword before the first poll, and `adminPasswordLine` of it is printed
///   right after the hosting banner (prefix "[net] ").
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
///   k_watching. Live: the live view is published as usual, with an active PlaybackView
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
///   recordStepTiming), `session.record` (the recording session's server tick), `session.profile`
///   (the live-profile refresh), `session.publish` (from there through the view publish). Its
///   live(k_live_window_ns, k_live_history_frames) goes to SessionView::session_profile after the
///   first frame and then whenever k_live_publish_period_ns of wall time have passed since the last
///   publish. Null: no profiling, session_profile stays null. `voice_buffer` (nullable: no voice
///   requests) carries the player's VoiceRequests; a new request_id is handled once. It goes to
///   GameHost::postLocalVoiceCall; every iteration, each VoiceDelivery of
///   GameHost::takeLocalVoiceLines publishes voiceChatLine through publishChatLine and pushes its
///   voiceLineSound over the host's agents and published scoreboard rows to the live spool's
///   sounds. `poll_buffer` (nullable: no poll actions) carries the player's PollActionRequests; a
///   new request_id is handled once and applied with GameHost::localPollAction. Before each publish
///   the view's poll becomes GameHost::pollStateFor(k_ego_agent_id) stamped with the current time
///   when its standing (samePollStanding) differs from the published one; otherwise the published
///   poll is kept, so `received_at_ns` marks when `idle_remaining_ms` was read.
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
                   SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr,
                   SnapshotBuffer<PollActionRequest> const* poll_buffer = nullptr);

}  // namespace unbound
