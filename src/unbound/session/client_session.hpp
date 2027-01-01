/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <stop_token>
#include <string>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/profile/thread_profile.hpp"

namespace unbound {

// The joining client's session thread: the k_spawn_request it sends for a pick, and its thread
// main. The session tuning constants (the client lead in runClientThread, client_session.cpp,
// k_snapshot_hz in session/session_tuning.hpp) are compile-time; local play's simulated ping is
// GameConfig::simulated_ping_ms.

/// \brief The k_spawn_request a joining client sends for `respawn`: `loadout = respawn.loadout`,
///   `x_mm` = the initial state's body x (rounded to mm, as toMillimeters), `y_mm` = 0 when
///   `clamped` else the initial state's body y (likewise), `dir_x_milli`/`dir_y_milli` =
///   `lround(direction * 1000)`, `reserve_only` and `hold_until_release` copied.
/// \detail The arm slot of the result is the picked arm weapon for every arm item (grenade,
///   grapple, protector, weapon), so the server's `armWeapon(loadout)` is the player's choice;
///   `initial_state`'s own (possibly cleared) arm slot is never read. Pure.
[[nodiscard]] SpawnRequestData spawnRequestFor(RespawnRequest const& respawn, bool clamped);

/// \todo ISSUE 27-01-01-03 Rejoin leftovers: an untested map-wait case, two texts about recorded
/// batches
/// \todo ISSUE 26-11-11-02 A client reconnect publishing an empty poll is untested
/// \brief Remote client: join a host over UDP, spawn via the bird's-eye picker
///   (server-authoritative), then predict locally + reconcile against snapshots.
/// \detail The hit-marker seam: a client has no per-hit damage events of its own, so the host
///   sends a k_hit_confirm one-shot when the client's shot lands, published as the confirmed stage
///   of the HitConfirmation (`SessionViewBuilder::setConfirmedHit`) on receipt. The predicted stage
///   (`SessionViewBuilder::setPredictedHit`) is published on each predicted step with
///   `PredictedTick::local_hit`, at the time of that step's k_hit_local cue. The confirm is played
///   as hitConfirmSoundEvent(decodeHitConfirm(...)): the ka-tching for a midair the host decided,
///   the pling otherwise.
///   Acks: every k_inputs carries both acks (UplinkAcks, net/messages.hpp), the reliable stream's
///   ReliableStream::takeAck and, as the snapshot tick, SnapshotIntake::newestRemembered. An
///   iteration that sends a k_inputs therefore sends no k_reliable without entries; own payloads
///   and their copies still leave as bundles behind it. An iteration without one (no client while a
///   map change awaits its Welcome, or no predicted tick to send yet) acks no snapshot; an owed
///   reliable ack goes with the bundles of its own payloads, and only when none is due as a
///   k_reliable without entries. While awaitsReliableRestart (session/joiner_link.hpp) holds, so
///   after the first re-Hello of a map wait and in a declared outage, it sends neither k_inputs nor
///   k_reliable, and so no ack, until a Welcome is adopted. An outage is declared after 3 s without
///   a datagram for which provesHostAlive holds (session/joiner_link.hpp) while there is a client.
///   The snapshot intake holds the map generation of the handshake's Welcome from the start, and
///   that of each main-loop Welcome once adopted, so a client that has not spawned yet also
///   remembers and acks the snapshots of a host that changed its map before. An adopted Welcome of
///   another stream epoch than the held one (a reconnect, or one that answers a Hello of a map
///   wait) makes the intake forget every held part, every baseline and the newest remembered tick,
///   also when the map generation is the same: the lower ticks of a restarted host are then taken,
///   and no snapshot is acked until the first complete one after that Welcome.
///   After each predicted step every own round for which isBeamHit holds (net/beam_hit.hpp) is sent
///   to the host as a reliable k_beam_hit, for the host's beam count alone.
///   Every predicted tick's controls are stamped with the tick they produce, and the predicted
///   tick leads the newest applied snapshot's tick by `stampTicksAfterSnapshot(<the round trip
///   of the 500 ms pings, nextRoundTripNs>)` (client/input_lead.hpp), set at each adopted Welcome
///   and anchored at each applied snapshot (anchoredLeadTargetNs). So behind a link that adds half
///   the round trip in each direction, the host applies each tick's controls at that tick
///   (`GameHost::lastAppliedInput` carries them with `controls.tick` equal to the tick produced)
///   once the first round-trip sample has arrived and the predicted tick has caught up (at most 4
///   predicted steps per iteration). `identity_buffer` is the live name/color update channel
///   (IdentityRequest, shell/session_datums.hpp): a change re-sends k_player_info to the host,
///   which re-broadcasts the roster. `SessionView::team_count` is the mode's team_count as the
///   server announces it (k_match_state) -- a pure client has no ModeRules of its own, so this is
///   what the team picker must offer from instead of guessing off local config. Each new
///   `RespawnRequest` (a request_id not seen before) is sent to the host as the k_spawn_request
///   `spawnRequestFor(respawn, clamped)` with `clamped` = no session constraint announced yet, or
///   the announced one is clamped: the loadout, arm slot included, comes from `respawn.loadout`,
///   never from `respawn.initial_state`, so the joiner's agent on the host carries the picked arm
///   weapon. Every `RespawnRequest` updates this client's own promotion-replay memory
///   unconditionally, `reserve_only` included, so a promotion landing right after an
///   M-while-alive re-pick replays the LATEST pick, never a stale pre-re-pick one. Unlike
///   `GameHost::respawnLocal`'s `m_local_last_spawn_request` and a joiner's
///   `Joiner::last_spawn_request`, which a request for a lost spot (spawnSpotLost) clears, it
///   keeps such a pick, and a promotion does not replay it while its spot is lost
///   (pickStillUsable, session/session_agent.hpp, over the last k_match_state). The host then
///   places its own default pick (GameHost, promotion). The replayed request never asks for
///   `hold_until_release`.
///   A non-reserve k_spawn_request arms the spawn retry (session/spawn_retry.hpp), which re-sends
///   it while no k_welcome answered it; a death sends no k_spawn_request (the host answers it on
///   its own). A k_respawn_refused is decoded (its reason is not published), adds one to the
///   published `LocalPlayerView::respawn_refusals` (SessionViewBuilder::setRespawnRefusals) and
///   clears an armed spawn retry.
///   A joiner without an agent id takes its published team from its own request, a repeated one
///   ("Rejoin" below) included: a spectate request makes it k_spectator_team, so its bodiless kind
///   is k_watching from that iteration on (the spectator cameras and the rewind), a join or auto
///   request makes it 0 until the server's k_team_assigned.
///   Join order in a mode with teams: the host builds no body before a team pick (GameHost's "No
///   body before a team" rule), so a k_spawn_request that reaches the host before this client's
///   k_team_request is answered with k_pick_team_first_line and an unspawned Welcome, is only
///   remembered for a promotion, and is not replayed by the team pick; the body comes with the
///   first RespawnRequest sent after the team pick has reached the host.
///   Rejoin: the thread remembers its last team choice (TeamMemory, session/team_memory.hpp); a
///   team a k_team_assigned names, a move by the server included, is remembered like a choice. An
///   adopted main-loop k_welcome of another stream epoch that carries k_unspawned_agent_id (a
///   restarted host, a changed address, an outage past the host's timeout, or the answer to a
///   re-Hello of a map wait) makes it send the held choice, if there is one, again on the new
///   stream, before any later spawn request. So when a team is held, the host's mode has that team
///   and a player place is free, the first RespawnRequest after the reconnect gets a body on that
///   team without a new TeamRequest. The host ignores a team its mode lacks, and answers a request
///   without a free player place by making the client a spectator. No body is asked for by itself,
///   and a k_welcome with an agent id repeats nothing.
///   Mode changes: the first k_match_state sets the baseline, and the published `mode_changes` is
///   how far the host's count has advanced past it; it never falls. A k_match_state received while
///   the client awaits the k_welcome of its newest Hello (awaitsHelloAnswer: an outage, a re-Hello
///   of a map wait) is shown but not counted. After an adopted main-loop k_welcome of another
///   stream epoch with k_unspawned_agent_id the next k_match_state sets the baseline anew, since a
///   restarted host counts from 0: the published `mode_changes` stays, or rises by one when the
///   mode differs from the mode of the last counted k_match_state, which is then a mode change
///   like any other. So a `/mode` to the same mode during that wait goes unnoticed, and so does a
///   mode that changes and changes back. A k_welcome with an agent id asks for no renewal and ends
///   none: one still due waits for the next counted k_match_state.
///   Map change: every k_welcome names the map of its world (decodeWelcomeMapName); an adopted one,
///   the handshake's included, loads that map when it is not the loaded one and builds the client
///   on it, whatever k_session_info came before. So while there is a client the loaded map is the
///   one its Welcome named. An empty name changes no map.
///   A map that does not load, named by a k_session_info or a k_welcome, in the handshake or later,
///   ends the thread: it sends the k_leave copies as for a requested stop, publishes
///   ConnectProgress with refusal k_map_missing and the map's name, and returns. It never plays on
///   another map than the one its Welcome named. While delayed only a k_welcome ends it so; a
///   k_session_info then loads nothing. Such a k_welcome does nothing else: it builds no client,
///   begins no recording file and repeats no team choice.
///   A k_welcome whose world, action seq floor or map name does not
///   decode is dropped and changes nothing: the reliable stream, the kept k_game_events (below) and
///   a pending restart of the stream stay as they are.
///   A k_session_info that names a map other than the loaded one (a server-administered `/map`,
///   sent just before the new world's k_welcome) drops the predicting
///   client (a bodiless LocalPlayerView republished immediately), loads the map it names and waits
///   for the next k_welcome -- k_welcome may thus arrive more than once per connection (see
///   net/messages.hpp). One that comes after its map's k_welcome names the loaded map and keeps
///   the predicting client; until it arrives SessionView::session still names the old map. While
///   not delayed, one that names another map than the last k_session_info also empties the
///   published match view's zone_owners (the authored owners, until the next k_match_state) and
///   drops the events that name a zone from it (dropZoneEvents, session/session_feed.hpp); the
///   other events stay. If the k_session_info/ k_welcome pair is lost outright, this thread
///   re-Hellos on the same 500ms cadence the initial handshake uses until one lands --
///   GameHost::onHello answers an already-admitted peer with a fresh Welcome for its KEPT agent id
///   (never a new one), so recovery never re-joins from scratch. The first Hello of that wait goes
///   out 500 ms after the new map is loaded, the next ones every 500 ms. Every Hello carries the
///   nonce of its Hello episode (session/joiner_link.hpp: one episode at the handshake, one when an
///   outage is declared, one at the first re-Hello of a map wait; the nonces seeded once per thread
///   from std::random_device). The handshake builds the client only from a Welcome for which
///   welcomeRestartsStream holds. That Welcome ends the handshake: every datagram received in one
///   batch behind it goes, in order and ahead of newer ones, to the first main-loop iteration,
///   which handles it like any other. So a k_match_state, k_roster_batch, k_spectators or
///   k_spawn_markers_batch there counts at once, a k_session_info of another map starts a map
///   wait, and a raw k_join_refused is ignored, as in every admitted session. A main-loop Welcome
///   is adopted by adoptWelcome's epoch and tick rules, and resets the reliable stream (to the
///   Welcome's epoch) only when welcomeRestartsStream holds. When the thread ends because
///   `stop_token` was requested (after the main loop, or in the handshake once a Hello went out),
///   or because a map did not load ("Map change" above), it sends k_leave_repeats copies of
///   encodeLeave(e) for every e of leaveEpochs, in that order; a k_join_refused ends it without
///   one. A k_welcome whose map generation differs from the one this client holds is adopted as a
///   map change even when SessionInfo::map_name did not change (`/restart`, `/mode`,
///   `/map` of the current map): it bypasses the staleness guard and rebuilds the reconstructor,
///   explosion feed and mine edges as a map change does. A k_game_events batch may arrive before
///   the Welcome of its world: one of a newer map generation than the held one, or one of the held
///   generation that arrives while delayed, is kept (HeldGameEvents, session/held_game_events.hpp)
///   and handled, in arrival order, right after the next k_welcome of its generation dispatched
///   while not delayed, adopted or not; a restart of the reliable stream drops the kept ones. A
///   batch of an older generation is dropped. A Welcome of the held map generation and stream
///   epoch that is no reconnect keeps every remote round, remote blast and led blast and every
///   remote end event whose k_fire has not arrived, also when it brings the first real agent id
///   (RemoteProjectileReconstructor::setLocalAgent) and when an announced map change was waiting
///   for it; every other adopted one forgets them all. A k_round_listing of the held generation
///   goes to RemoteProjectileReconstructor::adoptListing, and every round that ends there ends in
///   the prediction too (GameClient::endRound at the listing's tick); one of another generation is
///   dropped, and none is recorded. A `k_team_assigned` with `forced` set
///   updates the published team and increments `LocalPlayerView::forced_team_moves`; a
///   `k_join_refused` prints "kicked by the server" for k_kicked ("the server is full" otherwise)
///   and ends the session. Replay recording: a client-role replay::RecordingSession over
///   `replay_settings`. Every main-loop iteration starts with `clientTick()` (the handshake loop
///   does not tick, so everything received up to the handshake's Welcome is recorded at recording
///   time 0, and what came in one batch behind it in the first main-loop iteration);
///   every datagram received (the main loop: every unwrapped one) goes to `clientMessage` before
///   it is dispatched, a k_game_events batch that waits for its Welcome (above) only when it is
///   released; the handshake's Welcome and every adopted main-loop k_welcome set the
///   viewer to its agent id (`clientViewer`), or clear it (`clearClientViewer`) when the id is
///   k_unspawned_agent_id; after the predict
///   steps, `clientOwnActions(<their actions>)` (empty while the connection is lost); the presented
///   world (predicted agents, the reconstructor's true remote projectiles
///   (RemoteProjectileReconstructor::projectiles), own predicted shots, the explosion feed's true
///   stamps, RemoteExplosionFeed::explosions) goes to `clientWorld` just before it is published,
///   so an iteration without a client (awaiting a map Welcome) records no world; the published
///   view, the round ledger and the sound scene get the drawn remote rounds
///   (RemoteProjectileReconstructor::presentedProjectiles, late rounds warped from the muzzle)
///   and RemoteExplosionFeed::presented with the reconstructor's clocks (late blasts on the
///   catch-up clock) instead. A k_session_info whose map_name differs from the
///   last begun one begins a map once that map is loaded (`beginMap(stemOfMapPath(map_name))`; the
///   first named map begins the first; one that does not load begins none), and so does the map
///   name of the handshake's Welcome and of every k_welcome adopted while not delayed; an empty
///   name begins none. An adopted main-loop k_welcome restarts the recording
///   (`RecordingSession::restartMap` under the stem of the last begun map name: a new file when
///   recording, an empty ring and live buffer) when it is a map change (a new map generation), no
///   map was begun since the previous Welcome (handshake or main loop), and a map name was begun
///   before. So a rebuild under an unchanged map name restarts once, and a new name begins once,
///   whichever of the k_session_info and the k_welcome names it first. Each new `replay_buffer`
///   request (nullable, as for runHostThread, session/host_session.hpp) is answered by
///   `clientReplayKeyLine` (acting as on the host once a map was announced, "no map announced yet"
///   before), its line printed as
///   "[replay] <line>" and published to the chat overlay through publishChatLine.
///   `SessionView::replay_status` is published every iteration that publishes a world. After
///   the remote reconstructor's last step of the iteration, the iteration's own predicted
///   bounces (`PredictedTick::bounces`, in predict order) then the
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
///   k_watching. Live: the live view is published as usual, with an active PlaybackView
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
///   Delayed (net/delay_stream.hpp): each k_delay_state{delayed = true} starts the delay anew, also
///   while already delayed. In that iteration everything of the live match goes: the client's world
///   becomes an empty one of the same tick and rules, remote rounds, blasts, held snapshots,
///   loadouts, unacknowledged actions, stats, the spectator list, spawn markers, summaries, match
///   banners and the poll are forgotten, the live buffer is cleared, a running kill-cam or rewind
///   and the iteration's sounds are dropped, and the published match state keeps only mode, ladder,
///   team count, mode changes, suit caps and population. A client with an agent id, or one watching
///   by its own choice, is then on k_spectator_team, until a k_team_assigned names its team; the
///   host answers its team requests with one too. On a team it is k_owed, in a shootout as well: it
///   is not told whether a round runs. While delayed, k_delay_batch datagrams go to a DelayedSpool
///   (session/delayed_spool.hpp); a malformed one is dropped, and outside a delay every one is
///   ignored. A k_snapshot_part, k_stats_batch, k_spawn_markers_batch or k_spectators still in
///   flight is dropped. A k_session_info gives only its constraint and the map name the recording
///   owes when the delay ends and the Welcome names none: it neither drops the client nor changes
///   the published session info, since the delayed stream's own names the map to show.
///   `clientWorld` is not called, so the recording has no worlds of that time. Once the spool has a
///   picture each iteration ends with DelayedSpool::publish in place of the live view, with the
///   newest `playback_commands` entry; live sounds are dropped and kill-cam and highlight requests
///   used up. Before that the live view, an empty world, is published as usual, and kill-cam and
///   highlight requests made then start nothing either. `SessionView::delay` is {true, delay_s,
///   <receive time> + starts_in_s} until the first picture and {true, delay_s, empty} from then on.
///   A mode change ends watching by choice when the published `mode_changes` shows it: with a
///   delayed picture one delay after the server's, else at once. k_delay_state{delayed = false}
///   ends a delay: the spool, the live buffer and the held snapshots are cleared, and the
///   k_session_info and k_welcome after it are adopted as usual. Outside a delay it only updates
///   `delay.delay_s`. A Welcome that ends a declared connection loss makes `SessionView::delay` the
///   default, `delay_s` included, and so ends a delay too (the host states it again after its
///   answer). When a delay ends, either way, the published session info is at once the last
///   k_session_info received during it, so no view goes back to an earlier map. A Welcome adopted
///   while delayed never begins a file on its own: when it changes the map or its generation, the
///   recording begins the map it names (the last announced one when it names none) with the next
///   world it records, once the client is live, so no file without a world is left behind.
///   Epochs: `SessionView::world_epoch` and `round_epoch` both change, to values never published
///   before, when a delay starts or ends, at the first delayed picture and at every new map in the
///   delayed stream; a rewind and a jump of the delayed picture change `round_epoch` alone.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.receive`
///   (the receive loop with its snapshot applies), `session.client_reconcile` (each snapshot's
///   reconcile, inside `session.receive`), `session.client_predict` (the predict step),
///   `session.profile` (the live-profile refresh), `session.publish` (from there through the view
///   publish). Its live(k_live_window_ns,
///   k_live_history_frames) goes to SessionView::session_profile after the first frame and then
///   whenever k_live_publish_period_ns of wall time have passed since the last publish. Null: no
///   profiling, session_profile stays null.
///   Own cues: each forward predict step pushes ownStepCues of its PredictedTick at the pass's
///   start time plus the step's offset (10 ms per step), leads each newly led blast in the sound
///   lead and in RemoteExplosionFeed::lead stamped at its predicted tick, and plays k_hit_local on
///   PredictedTick::local_hit. Every delivered k_explosion, of any owner, is held in the client's
///   OwnBlastLeads.
///   Remote rounds: the reconstructor hides a round where it meets an agent as the client predicts
///   it (its round trip set from the smoothed RTT), every detonation it reports is led as a sound
///   at once, unless the server's k_explosion of that round has already arrived (it sounded then),
///   and the detonations of never-hidden rounds (leadableDetonations) are led into
///   RemoteExplosionFeed::lead stamped at their tick. Every Explosion led into
///   RemoteExplosionFeed::lead, own or remote, carries the `owner` and `projectile_id` of its
///   ExplosionEvent.
///   Remote rounds in prediction: the client predicts with RemoteRoundSource::k_feed; after every
///   predict step the rounds it ended on or near an agent (PredictedTick::fed_round_contacts,
///   k_near ones noted as untouched) are noted with the reconstructor before it steps, which
///   hides them there; after every reconstructor
///   step at the client's tick newRounds() goes to addRemoteRounds; a rebuilt client gets every
///   tracked round again (relist); and every k_explosion/k_despawn of its own or of another
///   agent's agent-minted id ends that round in the prediction (endRound), as does a
///   k_round_listing that lacks it (above).
///   The consumed input's edges reach the first step of a pass only, and a pass with no step due
///   consumes nothing.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. It is sent as a reliable k_voice_call; each received k_voice_line
///   that is voiceDeliveryShown publishes voiceChatLine through publishChatLine and pushes its
///   voiceLineSound over the client's current world agents and published scoreboard rows to the
///   live spool's sounds; any other is dropped (no chat line, no sound). `poll_buffer` (nullable:
///   no poll actions) carries the player's PollActionRequests; a new request_id is handled once and
///   sent to the server as a reliable k_poll_action. Each received k_poll_state is published as
///   `SessionView::poll` with the receive time. The handshake Welcome, a k_session_info that
///   drops the client, and a main-loop Welcome that is a reconnect or a map change
///   (WelcomeAdoption::was_reconnect / was_map_change) publish an empty poll until the next
///   k_poll_state arrives; any other Welcome (a spawn or respawn) keeps the published poll and its
///   receive time.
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
                     SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr,
                     SnapshotBuffer<PollActionRequest> const* poll_buffer = nullptr);

}  // namespace unbound
