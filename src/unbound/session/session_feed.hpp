/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/round_sightings.hpp"
#include "src/unbound/session/replay_rounds.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/spool_state.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/voice_line.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"

// The view helpers every session thread main shares (so the replay thread builds its
// SessionView the same way), plus
// applyViewMessage for the view-only messages a recorded stream carries.
namespace unbound {

/// \brief How many match announcements the match-event ring keeps (only bounds memory; banners
///   age out far inside it, and the event log shows at most k_event_log_max_visible of them).
inline constexpr std::size_t k_max_match_event_backlog = 32;

/// \brief Now on the process-monotonic steady_clock, in ns: the wall clock sound events and chat
///   lines are stamped with (the sound thread schedules against the same clock).
[[nodiscard]] std::int64_t nowNs();

/// \brief The catalogue path for a resolved map stem (map_catalog.hpp's vocabulary):
///   "maps/" + stem + k_map_file_suffix, e.g. "ubd_cave" -> "maps/ubd_cave.map.ubd", the shape
///   mapFilePath (unbound/common/file_kinds.hpp) gives for a stem.
[[nodiscard]] std::string mapPathForStem(std::string const& stem);

/// \brief Appends `ChatLineTag{line.from_agent, line.scope, line.text, now_ns,
///   line.spotted_agent, voice_call}` to `ring` (dropping the oldest beyond k_max_chat_backlog)
///   and republishes the whole ring through `session_view->setChat`.
/// \pre `ring` and `session_view` are non-null.
void publishChatLine(ChatLine const& line, std::int64_t now_ns, std::deque<ChatLineTag>* ring,
                     SessionViewBuilder* session_view,
                     std::optional<VoiceCall> voice_call = std::nullopt);

/// \brief Appends `event` stamped `now_ns` to `ring`, dropping the oldest beyond
///   k_max_match_event_backlog.
/// \pre `ring` is non-null.
void pushMatchEvent(MatchEventData const& event, std::int64_t now_ns,
                    std::deque<MatchEventTag>* ring);

/// \brief Removes from `ring` every event that names a zone (`zone_index != k_flag_no_zone`); the
///   rest keeps its order. For a map change: the index would name another map's zone.
/// \pre `ring` is non-null.
void dropZoneEvents(std::deque<MatchEventTag>* ring);

/// \brief The render-side match view of the broadcast `state`: its fields copied, `round_based`
///   from the mode's rules (`shootout_lines` included), `events` = `events`, the local agent and
///   team as given, `mode_announced` true, and the phase deadline re-expressed as
///   `phase_remaining_ns` = phase_ends_ns - world_ns (0 once passed).
[[nodiscard]] MatchViewState makeMatchView(MatchStateData const& state, std::int64_t world_ns,
                                           std::uint64_t local_agent_id, std::uint8_t local_team,
                                           std::deque<MatchEventTag> const& events);

/// \brief A wire stats row as the render-side scoreboard row: every field copied, `counts`
///   included.
[[nodiscard]] PlayerScore toPlayerScore(ScoreEntryData const& entry);

/// \brief A wire spawn marker (int mm, direction in milli-units) as the render-side tag (double
///   mm, unit direction).
[[nodiscard]] SpawnMarkerTag toSpawnMarkerTag(SpawnMarkerEntryData const& entry);

/// \brief The view state a message stream builds up besides the builder itself.
struct StreamViewState {
    std::deque<ChatLineTag> chat_ring;
    std::deque<MatchEventTag> match_event_ring;
    std::optional<MatchStateData> match_state;
};

/// \brief The client's SessionInfo for a decoded k_session_info: `unclamped` is
///   `!info.constraint.clamped()`; `respawn_delay_s`, `spawn_reservation_distance_m`, `map_name`
///   and `slice_view_allowed` are copied as they are. Pure.
[[nodiscard]] SessionInfo sessionInfoOf(SessionInfoData const& info);

/// \brief Applies one view-only datagram to `view` and `state`.
/// \detail k_roster -> setRoster (the decoded identities); k_spectators -> setSpectators (the
///   decoded list); k_spawn_markers -> setSpawnMarkers (toSpawnMarkerTag per row); k_stats ->
///   setStats (toPlayerScore per row); k_match_state ->
///   `state->match_state` and setSession(current session, its team_count) (the match view itself
///   is the caller's: makeMatchView needs the world clock); k_session_info -> setSession(its
///   sessionInfoOf, current team_count); k_chat_line -> publishChatLine at
///   `stamp_ns` into `state->chat_ring`; k_voice_line -> when voiceDeliveryShown(decoded),
///   publishChatLine(voiceChatLine(decoded), stamp_ns, &state->chat_ring, view, decoded.call)
///   (the live client's rule); a line that is not shown changes nothing; k_match_event ->
///   pushMatchEvent at `stamp_ns` into `state->match_event_ring` (the builder is unchanged);
///   k_match_summary -> setMatchSummary(decoded, stamp_ns). Any other type, and a datagram
///   `messageType` or its decoder rejects, changes nothing and does not throw.
/// \pre `state` and `view` are non-null.
void applyViewMessage(std::vector<std::byte> const& datagram, std::int64_t stamp_ns,
                      StreamViewState* state, SessionViewBuilder* view);

/// \brief How much scene time before the position the chat overlay and the event log are rebuilt
///   from: longer than either one's on-screen life and than the life of the longest voice timer
///   a chat line starts (a 45 s call, its 3 s blink and 1 s fade), so a timer called up to 49 s
///   before the position still shows its row.
inline constexpr std::int64_t k_one_shot_window_ns = 50'000'000'000;

/// \brief How long a replay keeps a recorded one-tick edge (jump, dash, fire, reload) in
///   `SessionView::replay_inputs`, ns. Engineering choice: a 10 ms edge falls between 60 fps
///   frames most of the time; 150 ms is nine frames at 100 % speed.
inline constexpr std::int64_t k_replay_input_edge_hold_ns = 150'000'000;

/// \brief The per-iteration publish-from-a-reader, shared by runReplayThread and the live threads'
///   spooled state.
/// \detail Remembers, between calls, the previously published world and position, the last
///   world tick fed to the trails, the loops' per-agent velocities and whether decoding is failing.
///   Not thread-safe; one per publishing thread.
class SpoolPublisher {
   public:
    /// \brief A publisher that remembers nothing: its first publish has no prev_position
    ///   continuity and pushes no sounds.
    SpoolPublisher() = default;
    /// \brief A publisher that remembers `previous_position` as the previously published position
    ///   (and no world): unless jumped, its first publish pushes the sounds of
    ///   (previous_position, p] (runReplayThread seeds the clock's start, so the first iteration
    ///   plays the events it advanced over).
    explicit SpoolPublisher(NanosecondI64 previous_position)
        : m_previous_position(previous_position) {}

    /// \brief Fills `view` with the frame at `clock.position()` (= p) of `reader`, pushes its
    ///   sounds to `sound_queue` and publishes its scene to `scene_queue`; the caller publishes
    ///   `view`.
    /// \detail In order:
    ///   1. The world is `reader.worldAt(p)`, with `constraint` from the latest k_session_info and
    ///      `friendly_fire` from the latest k_sim_rules among `reader.convergentAt(p)`
    ///      (neither rides a world record). Rounds step: (a) when `jumped`, the round queue
    ///      (ReplayRoundQueue) and its read position are reset, also when the world fails to
    ///      decode; the rest runs only when this publish decoded its world (a failed decode keeps
    ///      the previous world): when the speed is negative or the world tick is earlier than the
    ///      last one observed since the last reset, the queue and read position are reset; (b) at a
    ///      positive speed (paused included) the queue notes the decoded world (`noteWorld`), then
    ///      reads the `k_game_events` of `oneShotsBetween(from, to)`, with `to` = min(p +
    ///      k_replay_round_lookahead_ns, clock.end()) and `from` = the end of the last read, or
    ///      p - k_replay_round_backscan_ns when nothing was read since the last reset or
    ///      construction; it reads only when from < to, through `addEvents(decodeGameEvents(..),
    ///      world.agents)`, and skips undecodable batches; then `applyGhosts(&world, sightings)`,
    ///      so a non-beam round a world holds late or never flies from its muzzle. A publish that
    ///      is itself `jumped` already shows ghosts: it resets, then reads from p -
    ///      k_replay_round_backscan_ns in the same call. (c) The prev-position chaining below sees
    ///      the ghosts like every other projectile. Every agent and projectile that was in the
    ///      previously published world under the same id gets `prev_position` = its previously
    ///      published position, unless `jumped` (or nothing was published since construction or
    ///      `reset`); otherwise `prev_position` = `position`. A world that fails to decode keeps
    ///      the previously published world (an empty one before the first) and prints
    ///      "[replay] <file_name>: cannot decode the world at <p> ns: <what>" once each time
    ///      decoding starts failing. Then `setReplayInputs` gets
    ///      `reader.inputsAt(p, k_replay_input_edge_hold_ns)`, each entry copied into a
    ///      `ReplayAgentInput`; an empty list when the world or presentation failed to decode.
    ///      When only `inputsAt` throws, the list is empty, nothing is printed, and the world and
    ///      presentation are published exactly as on success.
    ///   2. `setWorld(world, k_unspawned_agent_id, {}, BodilessKind::k_watching,
    ///      k_spectator_team)` and `setPresentation(reader.presentationAt(p))` (the recorded
    ///      presentation; an empty one when the world failed to decode); chat, roster, spectators,
    ///      stats and spawn markers set empty and the session set to `SessionInfo{}` with
    ///      team_count 0, then every `convergentAt(p)` datagram through applyViewMessage stamped
    ///      `now_ns`, then every `oneShotsBetween(p - k_one_shot_window_ns, p)` datagram stamped
    ///      `now_ns - (p - its time)`; then `setMatch(makeMatchView(latest match state (default
    ///      when none), world.tick, k_unspawned_agent_id, k_spectator_team, the rebuilt
    ///      match-event ring))`.
    ///   3. Tape: {0 while `clock.paused()`, else percent / 100; epoch}, where the epoch becomes
    ///      `now_ns` on the first publish since construction or `reset`, when `jumped`, and when
    ///      the speed's sign differs from the last publish's (pausing keeps it). The scene is
    ///      published before this publish's sounds are pushed. Sounds, only when a previous
    ///      position is remembered (the last publish's, or the constructor's seed),
    ///      `!jumped` and p differs from it: every event of `playbackSoundEvents(
    ///      reader.oneShotsBetween(previous position, p'), previous position, p, viewerAt(p),
    ///      world.agents, the view's stats after step 2 (empty when null), the remembered agent
    ///      positions, tape, now_ns)` is pushed to
    ///      `sound_queue`, with p' = p at a positive
    ///      speed and p - k_max_cue_duration_ns at a negative one (so a reversed cue can start
    ///      before the tape reaches its event); then every event of `playbackVoiceSounds(the same
    ///      messages, previous position, p, world.agents, the view's stats after step 2 (empty
    ///      when null), the view's roster, tape, now_ns)` is pushed, after them. Then every agent
    ///      position of `world` is remembered (observeAgentPositions; the memory is cleared on
    ///      `reset` and when `jumped`). Scene (always published to `scene_queue`):
    ///      `collectSoundScene(world, tape, now_ns)`, then, unless step 4 resets the rounds in this
    ///      call (jumped, a negative speed, or the world tick earlier than the last one observed),
    ///      the loops of `beamHumLoops(the view's ended_rounds as last published, world.tick)`
    ///      appended; its loops emptied while `clock.paused()`.
    ///   4. Trails: `resetRounds()` when `jumped`, the speed is negative, or the world tick is
    ///      earlier than the last one observed since the last reset; otherwise
    ///      `observeRounds(world)` (the world with its ghosts), then the queue's
    ///      `takeDue(world.tick)` through `addEndedRounds` when non-empty, so a beam round no world
    ///      record held is drawn as ended at its own end tick, from its fire position.
    ///   5. `setReplayPlayback({true, file_name, clock.start(), clock.end(), p, percent, paused,
    ///      viewerAt(p), live, at_live})`.
    /// \pre `reader.hasWorld()`; the pointers are non-null.
    void publish(replay::ReplayReader& reader, replay::PlaybackClock const& clock, bool jumped,
                 bool live, bool at_live, std::string const& file_name, std::int64_t now_ns,
                 SessionViewBuilder* view, SoundQueue* sound_queue, SoundSceneQueue* scene_queue,
                 replay::RoundSightings const* sightings = nullptr);
    /// \brief Forgets the previously published world and position, the last observed world
    ///   tick, the remembered agent positions, the tape epoch and direction, the decode-failure
    ///   state, and the round queue and its read position, as if default-constructed (the next
    ///   publish has no prev_position continuity and pushes no sounds).
    void reset();

   private:
    /// \brief publish's rounds step (a) after the jump reset, and (b), on the freshly decoded
    /// `world`.
    void applyRoundGhosts(replay::ReplayReader& reader, replay::PlaybackClock const& clock,
                          replay::RoundSightings const* sightings, WorldState* world);

    std::optional<WorldState> m_previous_world;
    std::optional<NanosecondI64> m_previous_position;
    std::optional<TickPoint> m_last_observed_tick;
    std::map<std::uint64_t, SoundVec3> m_last_positions;
    bool m_decode_failing = false;
    std::optional<std::int64_t> m_epoch_ns;
    std::optional<bool> m_forward;
    ReplayRoundQueue m_rounds;
    std::optional<NanosecondI64> m_rounds_read_to;
};

/// \brief Holds a live thread's sounds of one iteration until that iteration's spool state is
///   known, so entering spooling mutes the iteration it happens in and returning to live plays
///   the iteration it happens in.
class LiveSoundGate {
   public:
    /// \brief The queue the live code pushes this iteration's sounds to.
    [[nodiscard]] SoundQueue* sink();
    /// \brief Empties the held sounds: when `live`, pushes each to `out` in push order with
    ///   tape_epoch_ns = live_epoch_ns (every other field unchanged); otherwise discards them.
    /// \pre out is non-null when live.
    void settle(bool live, std::int64_t live_epoch_ns, SoundQueue* out);

   private:
    SoundQueue m_held;
};

/// \brief The client role's record-only bounce datagrams: k_game_events datagrams of
///   map_generation `generation` carrying bounceNetEvents(own) then bounceNetEvents(remote), at
///   most k_max_game_events_per_message events each, in order; empty when both are empty.
[[nodiscard]] std::vector<std::vector<std::byte>> deducedBounceDatagrams(
    std::vector<BounceEvent> const& own, std::vector<BounceEvent> const& remote,
    std::uint32_t generation);

/// \brief A kill-cam over the live buffer [start, head] for a death at recording time
///   `death_time` that replays `lead` before it (`lead` is `app::killCamLead` of the respawn
///   delay), slowing into the shot fired at `shot_time` (nullopt: the death time).
/// \detail A spooled state that replays `[max(start, death_time - lead), death_time +
///   k_killcam_tail_ns]`: its clock spans [start, head] at max(start, death_time - lead)
///   (clamped to head), playing, at `app::killCamSlowMotionPercent(that position, shot,
///   death_time)`, with `killcam = {death_time + k_killcam_tail_ns, not interacted, shot}` and
///   `killcam_ended` false (shot = `shot_time.value_or(death_time)`). Pure.
/// \pre lead > 0; start <= head; `shot_time` (when set) <= death_time.
[[nodiscard]] SpoolState startKillCam(NanosecondI64 start, NanosecondI64 head,
                                      NanosecondI64 death_time, NanosecondI64 lead,
                                      std::optional<NanosecondI64> shot_time = std::nullopt);

/// \brief The earliest recording time in [start, end], on the k_physics_tick_ns grid from
///   `start`, at which `tick_at` reaches `tick` (tick_at(t) >= tick); `end` when it never does.
/// \pre start <= end; `tick_at` is non-decreasing on [start, end].
/// \detail `start` when tick_at(start) >= tick. Found by bisection over the grid times
///   start + i * k_physics_tick_ns <= end: at most ceil(log2((end - start) / k_physics_tick_ns +
///   1)) + 1 calls of `tick_at`. Pure apart from `tick_at`.
[[nodiscard]] NanosecondI64 recordingTimeOfTick(
    NanosecondI64 start, NanosecondI64 end, TickPoint tick,
    std::function<TickPoint(NanosecondI64)> const& tick_at);

/// \brief The highlight of `agent` at world tick `tick` over the live buffer [reader.start(),
///   head], or nullopt when it cannot play.
/// \pre reader.start() <= head when `reader.hasWorld()`.
/// \detail nullopt when !reader.hasWorld(), tick < reader.worldAt(reader.start()).tick, or
///   tick > reader.worldAt(head).tick (either of those worlds failing to decode also gives
///   nullopt). Otherwise, with m = recordingTimeOfTick(reader.start(), head, tick, t ->
///   reader.worldAt(t).tick) (a probe that fails to decode gives nullopt): nullopt when `agent`
///   has a body neither in reader.worldAt(max(reader.start(), m - app::k_highlight_lead_ns)) nor
///   in reader.worldAt(m) (a world that fails to decode counts as without it); else
///   startKillCam(reader.start(), head, m, app::k_highlight_lead_ns, m).
[[nodiscard]] std::optional<SpoolState> startHighlight(replay::ReplayReader& reader,
                                                       NanosecondI64 head, std::uint64_t agent,
                                                       TickPoint tick);

/// \brief The recording time the round that killed the local player was fired, for a kill by
///   `killer` with `MatchEventData::detail` `kill_detail` that entered the buffer at `death_time`,
///   from `one_shots` (file order; the caller passes
///   `ReplayReader::oneShotsBetween(death_time - k_killcam_shot_search_ns, death_time +
///   k_killcam_round_end_slack_ns)`).
/// \detail Only messages with `time <= death_time + k_killcam_round_end_slack_ns` whose
///   `messageType` is `k_game_events` and that decode (`decodeGameEvents`; a datagram that
///   throws is skipped, never rethrown) count; within a message, events in their order.
///   1. `kill_detail >= toUnderlying(weapon::WeaponType::k_count)` (the melee fallback,
///      environment, collision, crater), `kill_detail` naming `k_none`, or `kill_detail` naming a
///      weapon with `weapon::isMeleeWeapon` (a swing fires no round) -> `death_time`.
///   2. The fatal round: of the `k_explosion` and `k_despawn` events with `owner == killer` and
///      `weapon` == the kill's weapon in messages up to `death_time +
///      k_killcam_round_end_slack_ns` (a joiner records the round's end up to one game-event
///      batch after the kill), the last one (latest message time, last in order on a tie).
///      None -> `death_time`.
///   3. The shot: of the `k_fire` events with the same owner (`killer`), the fatal round's
///      `projectile_id` and the kill's weapon, in messages at or before both the fatal round's
///      message and `death_time` (by time), the last one. Its message's time is the result;
///      none -> `death_time`.
///   Events of other kinds (`k_attach`, `k_bounce`), other owners or other weapons never count.
///   The result is never after `death_time`. Pure.
[[nodiscard]] NanosecondI64 fatalShotTime(std::vector<replay::TimedMessage> const& one_shots,
                                          std::uint64_t killer, std::uint8_t kill_detail,
                                          NanosecondI64 death_time);

/// \brief `state` with its kill-cam marked interacted (a camera key, the look button or a HUD
///   click the thread does not see as a playback command). Any other state is returned unchanged.
///   Pure.
[[nodiscard]] SpoolState interactKillCam(SpoolState state);

/// \brief Leaves a kill-cam for live: the skip (any other key) and the release (SPAWN NOW) both
///   end it this way. A kill-cam state becomes live (`killcam_ended` false: this is not an end on
///   its own); any other state is returned unchanged. Pure.
[[nodiscard]] SpoolState leaveKillCam(SpoolState state);

/// \brief One live-thread iteration of the live/spooled state machine: `state` after the head
///   moved to `head`, `wall` of wall time passed, and `command` (nullopt = none new this
///   iteration) arrived. Pure.
/// \detail `killcam_ended` of the result is false unless step 2 or 3 below ends a kill-cam.
///   In order:
///   1. `!watching` and not a kill-cam: live (any command is ignored). A kill-cam ignores
///      `watching`.
///   2. Spooled and `head` < the clock's end (the buffer was cleared and restarted): live, with
///      `killcam_ended` when it was a kill-cam. Otherwise, spooled: `setEnd(head)`.
///   3. Spooled, not a kill-cam, and not paused: `advance(wall)`; then a positive speed at `head`
///      ("forward play reaches the head") is live. A kill-cam not interacted with: when paused
///      below the clock's end (it was paused at an earlier head that has since grown), it plays
///      on (`togglePause`); its speed is set to `app::killCamSlowMotionPercent(position, shot,
///      death)` (death = `killcam.end - k_killcam_tail_ns`, shot = `killcam.shot_time`); then
///      `advance(wall)`; a position at or past its `killcam.end` is live with `killcam_ended`;
///      otherwise the speed is set again for the new position, so a returned un-interacted
///      kill-cam's `clock->percent()` always equals the curve at its `clock->position()`. A
///      step with a playback command marks it interacted (step 4): from then on the speed
///      changes only by commands. An interacted kill-cam: `advance(wall)` unless paused; reaching
///      `head` pauses there (the clock's own end rule) and never goes live.
///   A kill-cam's command (step 4) acts as from spooled and marks it interacted, except that
///   where the spooled rule would go live (k_toggle_pause while paused at `head` with a positive
///   speed, a k_jump_by landing on `head`, a k_jump_to at or past `head`) the kill-cam stays,
///   paused at `head`.
///   4. The command, from live: k_toggle_pause -> spooled at `head`, paused, 100 %;
///      k_slower -> spooled at `head`, 95 % (one `slower` from 100), playing; k_faster and
///      k_reset -> ignored; k_jump_by(d) -> d < 0: spooled at max(start, head + d), 100 %,
///      playing; d >= 0 ignored; k_jump_to(t) -> t < head: spooled at max(start, t), 100 %,
///      playing; t >= head ignored; k_set_speed(p) -> `snappedPlaybackPercent(p) >= 100`
///      ignored (live cannot run ahead of the head), otherwise spooled at `head` at that speed,
///      playing (a negative speed plays backwards from `head`). From spooled: k_toggle_pause ->
///      when paused with a positive speed at `head`, live; otherwise the clock's `togglePause` (so
///      unpausing at `start` with a negative speed moves to `head` and plays backwards from there);
///      k_slower, k_faster, k_reset -> the clock's `slower`, `faster`, `reset` (stays spooled, also
///      at 100 %); k_jump_by(d) -> the clock's `jumpBy(d)`, then live when that lands on `head`;
///      k_jump_to(t) -> t >= head: live; otherwise the clock's `jumpTo(t)`; k_set_speed(p) ->
///      the clock's `setSpeed(p)` (stays spooled, also at 100 % or more).
///   A spooled clock created here spans [start, head] and counts the jump to its first position
///   (`jumps()` >= 1); the caller treats entering the spooled state as a jump anyway. Returning
///   to live drops the clock.
/// \pre start <= head; wall >= 0.
/// \todo ISSUE 26-09-30-36 Kill-cam thread paths untested
[[nodiscard]] SpoolState nextSpoolState(SpoolState state,
                                        std::optional<PlaybackCommand> const& command,
                                        bool watching, NanosecondI64 start, NanosecondI64 head,
                                        NanosecondI64 wall);

}  // namespace unbound
