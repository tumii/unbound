#pragma once

#include <cstdint>
#include <stop_token>
#include <string>

#include "src/unbound/app/playback_command.hpp"
#include "src/unbound/app/session_feed.hpp"
#include "src/unbound/app/session_view.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"

// PLAN-replay-playback: the fourth session thread main. It plays one decoded replay file under a
// PlaybackClock and publishes a SessionView the render thread shows exactly like a live
// spectator's.
namespace unbound {

/// \brief Left/Right jump by this much recording time.
inline constexpr std::int64_t k_jump_short_ns = 5'000'000'000;
/// \brief Shift+Left/Right jump by this much recording time.
inline constexpr std::int64_t k_jump_long_ns = 30'000'000'000;

/// \brief The replay thread main: publishes one SessionView per k_physics_tick_ns of wall time
///   from `reader` under a replay::PlaybackClock over [reader.start(), reader.end()] (starting at
///   start, 100 %, playing), until `stop_token` is stopped.
/// \detail Each iteration, in order (steps 2 to 6 are one `SpoolPublisher::publish` with `live`
///   and `at_live` false, followed by the publish):
///   1. The command in `commands`, when its request_id is non-zero and differs from the last one
///      acted on, is applied to the clock (faster, slower, reset, togglePause, jumpBy(ns),
///      jumpTo(ns)); then the clock advances by the wall time elapsed since the last iteration.
///      A jump "happened" this iteration when the clock's jumps() changed.
///   2. The world is `reader.worldAt(position)`, with `constraint` from the latest k_session_info
///      and `phase`/`friendly_fire` from the latest k_sim_rules at the position (neither rides a
///      world record). Every agent and projectile that was in the previously published world
///      under the same id gets `prev_position` = its previously published position, unless a
///      jump happened; otherwise `prev_position` = `position`. A world that fails to decode keeps
///      the previously published world (an empty one before the first) and is logged once each
///      time decoding starts failing.
///   3. `setWorld(world, k_unspawned_agent_id, {0,0,0}, BodilessKind::k_watching,
///      k_spectator_team)`; the view-only state is rebuilt from scratch every iteration: chat,
///      roster, stats and spawn markers set empty and the session set to `SessionInfo{}` with
///      team_count 0 (so a type with no record at or before the position shows its default,
///      also after a backward jump), then every `convergentAt(position)` datagram through
///      applyViewMessage, then every `oneShotsBetween(position - k_one_shot_window_ns, position)`
///      datagram stamped `now - (position - its time)`; then `setMatch(makeMatchView(latest match
///      state (default when none), world.tick, k_unspawned_agent_id, k_spectator_team, the rebuilt
///      match-event ring))`.
///   4. Sounds, only when the clock moved without a jump: for every k_game_events datagram in
///      `oneShotsBetween(previous position, position)` (the previous position of the first
///      iteration being `reader.start()`, so it plays what the first advance passed over) (newest
///      first in reverse), each k_fire and k_explosion event is pushed to `sound_queue` at now with
///      `playback_rate` = percent / 100, origin k_local when its owner is `viewerAt(position)`,
///      else k_remote. Loops: while paused an empty set, otherwise `collectLoops(world.agents)`
///      each with `rate` = percent / 100.
///   5. Trails: `resetRounds()` when a jump happened, the speed is negative, or the world tick is
///      earlier than the last observed one; otherwise `observeRounds(world)`.
///   6. `setReplayPlayback({true, file_name, start, end, position, percent, paused,
///      viewerAt(position)})` and publish.
/// \pre The pointers are non-null and outlive the call.
void runReplayThread(std::stop_token stop_token, replay::ReplayReader reader, std::string file_name,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<PlaybackCommand> const* commands, SoundQueue* sound_queue,
                     SoundSceneQueue* scene_queue);

}  // namespace unbound
