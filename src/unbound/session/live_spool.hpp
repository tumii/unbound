/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The live spool the networked session threads end each iteration with.

#include <chrono>
#include <cstdint>
#include <optional>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/request_cursor.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

/// \brief The live reader's first world tick as read: the RecordingSession::liveClears() value
///   and the reader's start it was read at, and the tick of the world there.
struct FirstTick {
    std::uint64_t clears = 0;
    NanosecondI64 start{};
    TickPoint tick{};
};

/// \brief A live thread's spooling: the live/spooled state, the publisher
///   and the builder of the spooled view, the last playback command acted on, the wall clock of
///   the last step, and the gate that holds the live code's sounds until the iteration's spool
///   state is known.
struct LiveSpool {
    SpoolState state;
    SpoolPublisher publisher;
    SessionViewBuilder view;
    RequestCursor playback_cursor;
    /// The kill of the local player waiting to start a kill-cam on the next publish, if any
    /// (`app::pendingKillCamFor`).
    std::optional<app::PendingKillCam> pending_killcam;
    /// Whose first person the running (or last) kill-cam follows, and its death's cause.
    std::uint64_t viewer_id = 0;
    app::DeathCause cause = app::DeathCause::k_killed;
    /// How many kill-cams ended on their own this session (`KillCamView::ends`).
    std::uint32_t killcam_ends = 0;
    /// The kill-cam request channel's cursor.
    RequestCursor killcam_cursor;
    /// The spooled kill-cam state is a highlight (KillCamRequestKind::k_highlight), not a death
    /// kill-cam.
    bool highlight = false;
    /// How many highlights ended on their own this session (`HighlightView::ends`).
    std::uint32_t highlight_ends = 0;
    /// The live reader's start, the tick of its world there and the liveClears() value it was read
    /// at; re-read when the start or the clears count changes.
    std::optional<FirstTick> first_tick;
    std::chrono::steady_clock::time_point last_wall = std::chrono::steady_clock::now();
    LiveSoundGate gate;
    /// The tape epoch of the live sounds and scene: the thread's start, then the steady_clock ns
    /// of every return to live (so the mixer flushes the spooled voices).
    std::int64_t live_epoch_ns = nowNs();

    /// \brief Where the live code pushes its sounds this iteration: the gate's sink, settled by
    ///   publishLiveOrSpooled.
    [[nodiscard]] SoundQueue* liveSounds() { return gate.sink(); }
};

/// \brief Ends one live-thread iteration: steps the
///   spool state and publishes either the live view or the spooled one.
/// \detail "Watching" is what the render thread's spectator cameras key on: `live_view`'s local
///   view has no body and is BodilessKind::k_watching (so call it after this iteration's
///   `setWorld`). The newest `commands` entry (nullable buffer; a request_id of 0 or one already
///   seen is no command) is consumed whether or not it is acted on. Without a live reader the state
///   is live. Otherwise `nextSpoolState(state, command, watching, reader start, replay.liveHead(),
///   wall time since the last call)`. Spooled: on entering, `spool->view` becomes a copy of
///   `live_view` and the publisher is reset; the live view's forced team moves, mode changes,
///   replay status, ping, connect progress, timing and local deaths are copied onto `spool->view`;
///   then
///   `SpoolPublisher::publish` (jumped on entering or when the clock's jumps() changed, live,
///   not at live, `&replay.liveSightings()`), after which the live session info and team count
///   replace the recorded ones (the render thread reloads the map and re-reads the clamp from
///   them), and `spool->view` is published; `live_scene` is dropped. Live: on returning,
///   `spool->live_epoch_ns` becomes now and `live_view->resetRoundsAbove(<the spooled view's
///   round_epoch>)` (so the renderer always sees a new epoch at the switch and drops the spooled
///   trails); the PlaybackView is
///   `{true, "live", reader start, head, head, 100, false, viewerAt(head), live, at live}` while
///   `watching` with a reader, inactive otherwise; `live_scene` is published with tape {1,
///   `spool->live_epoch_ns`} and `live_view` is published. The iteration's held sounds are
///   settled after the step (and after the live epoch is renewed on a return to live):
///   `spool->gate.settle(live, spool->live_epoch_ns, sound_queue)`. Before the step and only with a
///   live reader: a pending `k_killed` kill-cam waits (stays pending) while `head < death +
///   k_killcam_round_end_slack_ns`, so the fatal round's end is in the buffer. Then it starts, as
///   `startKillCam(reader start, head, death time, lead, shot)` with the shot
///   `fatalShotTime(oneShotsBetween(death - k_killcam_shot_search_ns, death +
///   k_killcam_round_end_slack_ns), ...)` for `k_killed` and the death for every other cause,
///   when its viewer has a body in the buffer at the kill-cam's start
///   (max(reader start, death - lead)) or at the death, and is dropped either way; the newest new
///   `killcam_requests` entry (nullable) then interacts with or leaves it, and `release_requested`
///   leaves it. Without a reader the pending kill-cam is dropped. A step that ends a kill-cam on
///   its own counts one more `KillCamView::ends`. While a kill-cam is spooled, the live local
///   player and the live chat are carried onto the spooled view (`setLocalPlayer`, `setChat`), so
///   the chat shows what is said now, not the recorded lines. Both views carry the
///   KillCamView: active while a kill-cam is spooled.
///   A k_highlight request (with a reader, no death kill-cam running, the live match phase not
///   k_live) replaces the state with `startHighlight(reader, head, agent, tick)` and follows
///   `agent`; nullopt drops it. A death kill-cam starting ends a highlight; the live phase turning
///   k_live leaves one (leaveKillCam). A highlight that ends on its own counts
///   `HighlightView::ends`, never `KillCamView::ends`. While a highlight runs the KillCamView stays
///   inactive and the HighlightView is {true, agent, ends}; otherwise {false, 0, ends}. Both views
///   carry `rewind_first_tick`: the tick of the reader's world at its start (decoded once per
///   start and live clear), nullopt without a reader or when that world fails to decode.
/// \todo ISSUE 26-09-30-37 Spooling untested paths and unmeasured tick cost
/// \pre spool, live_view, session_view_buffer, sound_queue and scene_queue are non-null; commands
/// and killcam_requests may be null.
void publishLiveOrSpooled(LiveSpool* spool, replay::RecordingSession& replay,
                          SnapshotBuffer<PlaybackCommand> const* commands,
                          SnapshotBuffer<KillCamRequest> const* killcam_requests,
                          bool release_requested, SessionViewBuilder* live_view,
                          SoundScene live_scene, SnapshotBuffer<SessionView>* session_view_buffer,
                          SoundQueue* sound_queue, SoundSceneQueue* scene_queue);

}  // namespace unbound
