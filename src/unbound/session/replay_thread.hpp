/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <stop_token>
#include <string>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "unbound/profile/thread_profile.hpp"

// The fourth session thread main. It plays one decoded replay file under a
// PlaybackClock and publishes a SessionView the render thread shows exactly like a live
// spectator's.
namespace unbound {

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
///      and `friendly_fire` from the latest k_sim_rules at the position (neither rides a
///      world record). Every agent and projectile that was in the previously published world
///      under the same id gets `prev_position` = its previously published position, unless a
///      jump happened; otherwise `prev_position` = `position`. A world that fails to decode keeps
///      the previously published world (an empty one before the first) and is logged once each
///      time decoding starts failing. With the world, `SessionView::replay_inputs` is set to
///      `reader.inputsAt(position, k_replay_input_edge_hold_ns)` (empty when the world fails to
///      decode or when only that call throws; the world path is then unchanged).
///   3. `setWorld(world, k_unspawned_agent_id, {}, BodilessKind::k_watching,
///      k_spectator_team)`; the view-only state is rebuilt from scratch every iteration: chat,
///      roster, spectators, stats and spawn markers set empty and the session set to
///      `SessionInfo{}` with team_count 0 (so a type with no record at or before
///      the position shows its default, also after a backward jump), then every
///      `convergentAt(position)` datagram through applyViewMessage, then every
///      `oneShotsBetween(position - k_one_shot_window_ns, position)` datagram stamped `now -
///      (position - its time)`, `now` being this iteration's nowNs() (the process-monotonic steady
///      clock chat lines and sounds share); then `setMatch(makeMatchView(latest match state
///      (default when none), world.tick, k_unspawned_agent_id, k_spectator_team, the rebuilt
///      match-event ring))`.
///   4. Tape and sounds as `SpoolPublisher::publish` step 3 (the previous position of the
///      first iteration being `reader.start()`, so it plays what the first advance passed
///      over): forward one-shots play at their recording time, reversed ones end at it; the
///      scene carries the tape (rate percent / 100, 0 while paused, a new epoch on the first
///      iteration, every jump and every change of the speed's sign) and the loops of
///      `collectSoundScene(world)` (none while paused).
///   5. Trails: `resetRounds()` when a jump happened, the speed is negative, or the world tick is
///      earlier than the last observed one; otherwise `observeRounds(world)`.
///   6. `setReplayPlayback({true, file_name, start, end, position, percent, paused,
///      viewerAt(position)})` with `PlaybackView::markers` = the one pointer built before the
///      loop (never copied), and publish.
///   Before the loop the thread scans the file once (`replay::findHighlights`) and builds the
///   markers with `session::timelineMarkersFor`, names from the k_roster datagram among
///   `convergentAt(reader.end())` (none: every id prints "#<id>"); a throw from the scan leaves
///   the markers null and prints one line "[replay] <file_name>: highlights: <what>" on stdout.
///   `profile` (nullable): when non-null, installed on this thread until it returns; each loop
///   iteration is one frame ending before the pacing sleep, holding the scopes `session.replay`
///   (the whole iteration's work). Its live(k_live_window_ns, k_live_history_frames) goes to
///   SessionView::session_profile after the first frame and then whenever k_live_publish_period_ns
///   of wall time have passed since the last publish. Null: no profiling, session_profile stays
///   null.
/// \pre The pointers other than `profile` are non-null and outlive the call.
void runReplayThread(std::stop_token stop_token, replay::ReplayReader reader, std::string file_name,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<PlaybackCommand> const* commands, SoundQueue* sound_queue,
                     SoundSceneQueue* scene_queue, profile::ThreadProfile* profile = nullptr);

}  // namespace unbound
