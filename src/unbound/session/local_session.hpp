/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <stop_token>
#include <string>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/render/session_types.hpp"  // PlayerScore/ChatLineTag/... (SDL-free)
#include "src/unbound/replay/settings.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/sync/latched_input_buffer.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/tutorial/channels.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"

// Local play's thread main: the in-process authoritative GameServer, optionally rendered
// through a predicting GameClient over a simulated-ping LoopbackLink. SDL-free.
namespace unbound {

/// \brief Local single-player (with the simulated-ping client path, see local_session.cpp):
///   hosts the authoritative GameServer in-process and renders either it (ping 0) or a
///   predicting GameClient reconciling over a LoopbackLink.
/// \detail `simulated_ping_ms` (GameConfig::simulated_ping_ms) is the LoopbackLink's round-trip:
///   0 or less renders the server directly and publishes `SessionView::ping` as unavailable
///   (the HUD's "local"); above 0 runs the predicting client over a link of half that one-way
///   latency and publishes `{true, simulated_ping_ms}` as the ping. Read once at thread start.
///   On that path every predicted tick sends one k_inputs carrying its controls and its authored
///   actions; the link delays but never drops, so every action the ego authors reaches the
///   server's queueActions exactly once.
///   `constraint_buffer` is the movement-mode switch channel (ConstraintRequest,
///   shell/session_datums.hpp)
///   -- local play only; the host/client threads don't have one. The hit-marker seam
///   (HitConfirmation) and the ping/timing/roster/stats/chat/match/session-info values are
///   `SessionViewBuilder` fields, published together on
///   `session_view_buffer`. `identity_buffer` is the live name/color
///   update channel (IdentityRequest, shell/session_datums.hpp). `bots`/`bot_team`
///   (GameConfig::bots/bot_team, NOT a ModeRules option) are resolved against mode_rules.team_count
///   here and plumbed to makeWorld/spawnBots, each stamped with
///   `spawnHoldFromDelay(respawn_delay_s)` -- `initial_state`/a respawn's own
///   `RespawnRequest::initial_state` already carry the ego's own hold (main.cpp stamped it), so
///   `respawn_delay_s` here is only what bots need. A `RespawnRequest::reserve_only` request is
///   swallowed exactly like a spectator's (local play has nobody else to reserve against, and no
///   separate reservation state to update). A respawn re-bodies only the ego in place
///   (app::respawnLocalEgo): the match, the clock and every other agent go on unchanged, a refusal
///   prints its line, and GameServer::resetAgent carries the ego's arm pouch, so dying does not
///   refill it. A served request's ego carries `RespawnRequest::hold_until_release` as its
///   `spawn.hold_until_release`, a death respawn's ego always carries true; the state a duel
///   promotion replays carries false. Death respawn: in the death's own tick, right after each
///   `server.tick()` call (both the simulated-ping and the direct branch) and before anything
///   else reads that tick, a tick whose deaths name the ego while it has no body is answered
///   by re-serving the last RespawnRequest served to app::respawnLocalEgo with
///   `hold_until_release` forced true. The remembered request is kept unchanged (also across
///   `/map` and `/restart`) until its spot is lost (spawnSpotLost); app::respawnLocalEgo's
///   selectSpawn decides where the body goes: at the pick it carries the hold of the request's
///   `initial_state` (the shell stamps it with the session hold; a pick with hold 0 gives a live
///   body), at any other point a fresh state with the session hold. It is skipped while a tutorial
///   runs and while the ego is on k_spectator_team.
///   Lost spot: right after each `server.tick()` call, before the death respawn, and never while a
///   tutorial runs, app::localSpawnLoss judges the ego by the tick's zone owners:
///   - k_none: nothing.
///   - k_request: the remembered request is forgotten and k_spawn_spot_lost_line posted; a body
///     stays as it is.
///   - k_held_body on a tick that went from k_warmup to k_live, with a remembered request: that
///     request is served again with the body's own `hold_until_release`, which places the ego held
///     in the nearest zone that serves its team; then the request is forgotten and the line
///     posted. The lost spot counts no refusal. When serving it is refused (suit full), the held
///     body leaves the world in the same tick, with the refusal's own line, the lost-spot line and
///     the one refusal counted for the refused serve.
///   - k_held_body otherwise: the body leaves the world (GameServer::withdrawHeldBody, no death),
///     the request is forgotten, the line posted and one refusal counted.
///   A taken RespawnRequest (no tutorial, no spectator, not reserve_only) whose point is
///   spawnSpotLost is not served: the remembered request is forgotten, the line posted and one
///   refusal counted; the ego's body and the state a duel promotion replays stay as they are. A
///   promotion replays that state only while pickStillUsable (session/session_agent.hpp) holds for
///   its point; else the ego picks on the spawn screen.
///   With the request forgotten, the next death counts a refusal with no line, like a death before
///   any request, and a round end is skipped.
///   Round-end respawn: right after the death respawn of the same tick, when
///   roundEndRespawnIds(server) names the ego and a request is remembered, that request is
///   re-served with `hold_until_release` forced true. The skips (tutorial, k_spectator_team) and
///   the refusal counting are the death respawn's. With no remembered request it is skipped, with
///   no count. An ego the death respawn already re-bodied has a body and is not named.
///   Refusals, each adding one to the published `LocalPlayerView::respawn_refusals`
///   (SessionViewBuilder::setRespawnRefusals), for a served request, a death respawn and a
///   round-end respawn alike: a SpawnRefusal posts its refusal line; a request served without a
///   refusal that leaves the ego without a body posts k_respawn_round_line; a lost spot posts
///   k_spawn_spot_lost_line (see "Lost spot", which names the cases that count); a death with no
///   remembered request counts with no line. The release of a held body follows the shell's
///   SpawnReleaseRequest; this thread states no bound of its own on when the released body is live.
///   `tutorial` (default `{}`, i.e. no tutorial): when `tutorial.director` is non-null, every loop
///   iteration calls its `beforeTick` (after the constraint/team/suicide requests, before the ego
///   input is applied) and, once `server.tick()` has run, its `afterTick` followed by
///   `SessionViewBuilder::setTutorial(tutorial.director->view())` -- so the published
///   `SessionView::tutorial` is how the render thread learns the director's view; there is no
///   separate buffer for it. `RespawnRequest` is otherwise unchanged (main.cpp never
///   publishes one while a tutorial runs). `map_name` (the catalogue-relative path, e.g.
///   "maps/ubd_cave.map.ubd") is published via `SessionViewBuilder::setSession` at start and again
///   on every
///   `/map` command this session's chat accepts: the map/world are
///   reloaded/rebuilt in place (GameServer::resetWorld) and every OTHER `map` argument above is
///   used only to build the FIRST world -- from then on this thread reads its own freshly
///   loaded copy. Every rebuild (LocalCommandOutcome::world_rebuilt) drops the events that name a
///   zone from the match view (dropZoneEvents, session/session_feed.hpp).
///   Server commands run here too, against the in-process
///   GameServer: the bot roster (seeded from `bots`/`bot_team`) is what every makeWorld/spawnBots
///   call places, `/restart` and `/mode` rebuild the bots-only world on the active map through
///   GameServer::resetWorld (`/mode` also applies rulesFor(kind) with the configured
///   friendly_fire/flag_return_s, overtime_min = `ctf_overtime_min` for ctf, and moves the ego to
///   spectators), `/bot spawn` adds bots (capped at k_max_bots as runDedicatedServer
///   (session/dedicated_server.hpp) describes),
///   `/kick` removes a bot, `/spec` and `/team` move the ego (a forced move: a private "you were
///   moved ..." line and `forced_team_moves` incremented) or replace a bot with a same-suit bot on
///   the new team. `replay_buffer` (nullable: no replay keys) carries F9/F10 presses
///   (ReplayRequest; a new request_id is handled once). `replay_settings` (nullopt: this session
///   does not record, no file is touched) records the session as replay::Role::k_server with
///   k_ego_agent_id as the server viewer: a file per world, begun before the first publish
///   (beginReplayMap with the stem of the map path) and on every world rebuild (`/map`,
///   `/restart`, `/mode`: restartReplayMap), `record_on_start` and `ring` honoured. Each tick,
///   after the server tick, RecordingSession::serverTick gets the server's world, its newest
///   applied input, the LocalRecordFeed messages (roster = the published roster tags, session
///   info with the server's constraint, `respawn_delay_s` and the loaded map name, the `/mode`
///   count; chat = this iteration's posted chat line and every GameServer::spotLines entry) and
///   the server's presentation; on the simulated-ping path too, so the recording is always the
///   server's authoritative world. A replay key press is answered as a k_server_chat_agent_id
///   line: runReplayRequest's line with settings, "local play does not record" without. A
///   `/record` line runChatCommand accepts (`start` or `stop`, yielding a RecordCommand) runs
///   runRecordCommand with settings (its non-empty line shown as a server line), and without them
///   is answered with the single line "local play does not record" and nothing is executed;
///   `/record`'s other replies (status, usage, "not recording", "already recording") are shown
///   unchanged, the status read from the recording. `SessionView::replay_status` is set from the
///   recording at start and on every published tick; without settings it is never set. Recording
///   only reads the server, so the same ticks are simulated with and without it.
///   `time_scale_buffer` (nullable: `nullptr` runs at the
///   default scale, exactly the pacing without a time scale): read once per loop iteration, at
///   the top. While `paused`, no tick runs, nothing is consumed (a replay key or `/record` is
///   handled on resume) and only a new live profile is
///   published (no respawn, command, chat or tutorial handling, no input consume, and the
///   `SessionView` is republished only to carry a newly taken live profile -- see `profile` below;
///   on entering the pause one SoundScene {tape {0, the thread's sound epoch}, now, no loops} is
///   published: every loop releases at once and playing one-shots hold silent until the next tick's
///   scene resumes them) and the loop polls every 10 ms of wall time; otherwise one tick runs per
///   `tickWallPeriodNs(scale, 10 ms)` of wall time. A change of scale (`percent` or `paused`)
///   restarts the pacing from now (no catch-up burst). The simulation itself (`stepWorld`, tick
///   length) is unaffected. The thread's sound epoch is the steady_clock ns taken once at thread
///   start; every live scene and the pause scene carry it as their tape epoch, and every live
///   scene's tape rate is 1 at any time-scale percent. `spawn_release_buffer`
///   (nullable: `nullptr` means no SPAWN NOW): each new request (request_id 0 and repeats ignored)
///   calls `GameServer::releaseSpawnHold(k_ego_agent_id)` between ticks. Local play shows no
///   kill-cam (`SessionView::killcam` stays inactive). Every server
///   match event that `app::localDeathCause(event, k_ego_agent_id, <suicide pending>)` classifies
///   counts one more `SessionView::local_death` with that cause; a suicide request whose
///   `GameServer::killAgent` returned true is pending until the next such kill or the ego's next
///   fresh body.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.requests`
///   (iteration start to the input consume), with a simulated ping `session.client_reconcile` (the
///   snapshot receive loop) and `session.client_predict` (the predict loop), `session.server_tick`
///   (`GameServer::tick`, with the nine `sim.*` children from recordStepTiming), with a recording
///   `session.record` (the feed build and RecordingSession::serverTick), `session.profile`
///   (the live-profile refresh), `session.publish` (the tick-budget warning through the view
///   publish); a paused iteration holds only `session.requests` and republishes the view only
///   when it takes a new live profile. Its
///   live(k_live_window_ns, k_live_history_frames) goes to SessionView::session_profile after the
///   first frame and then whenever k_live_publish_period_ns of wall time have passed since the last
///   publish. Null: no profiling, session_profile stays null.
///   `voice_buffer` (nullable: no voice requests) carries the player's VoiceRequests; a new
///   request_id is handled once. GameServer::admitVoiceCall(k_ego_agent_id, call) decides: k_said
///   publishes voiceChatLine of VoiceDelivery{k_ego_agent_id, call} through publishChatLine and
///   pushes its voiceLineSound over the server's agents and published scoreboard rows to
///   `sound_queue`; k_rate_limited publishes GameServer::voiceBlockedLine(wait_ns) as a
///   k_server_chat_agent_id chat line; k_refused does nothing. `poll_buffer` (nullable: no poll
///   actions) carries the player's PollActionRequests; a new one is taken and dropped, and the
///   published `SessionView::poll` stays empty. After each server tick, the spot lines
///   (GameServer::spotLines) chatVisibleTo the ego are published to the chat overlay through
///   publishChatLine.
void runPhysicsThread(std::stop_token stop_token, LatchedInputBuffer* input_buffer,
                      SnapshotBuffer<SessionView>* session_view_buffer,
                      SnapshotBuffer<RespawnRequest>* respawn_buffer,
                      SnapshotBuffer<IdentityRequest>* identity_buffer,
                      SnapshotBuffer<ConstraintRequest>* constraint_buffer,
                      SnapshotBuffer<TeamRequest>* team_buffer,
                      SnapshotBuffer<SuicideRequest>* suicide_buffer,
                      SnapshotBuffer<ChatRequest>* chat_buffer, SoundQueue* sound_queue,
                      SoundSceneQueue* scene_queue, GameMap const* map, std::string map_name,
                      PlayerState initial_state, Slice initial_slice, PlayerIdentity local_identity,
                      ModeRules mode_rules, std::int32_t ctf_overtime_min, double respawn_delay_s,
                      int bots, int bot_team, int simulated_ping_ms,
                      tutorial::TutorialChannels tutorial,
                      SnapshotBuffer<app::TimeScale> const* time_scale_buffer,
                      SnapshotBuffer<SpawnReleaseRequest> const* spawn_release_buffer = nullptr,
                      profile::ThreadProfile* profile = nullptr,
                      SnapshotBuffer<VoiceRequest> const* voice_buffer = nullptr,
                      SnapshotBuffer<PollActionRequest> const* poll_buffer = nullptr,
                      SnapshotBuffer<ReplayRequest>* replay_buffer = nullptr,
                      std::optional<replay::Settings> replay_settings = std::nullopt);

/// \brief The tutor's scoreboard row: agent tutorial::k_tutor_agent_id on k_spectator_team, every
///   count 0 (so the chat overlay prefixes its lines "(spec)"; the scoreboard drops spectators).
[[nodiscard]] PlayerScore tutorScoreRow();

}  // namespace unbound
