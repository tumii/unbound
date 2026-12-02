/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_thread.hpp"

#include <algorithm>
#include <chrono>
#include <optional>
#include <thread>

#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief `clock` after `command`.
void applyCommand(PlaybackCommand const& command, replay::PlaybackClock* clock) {
    switch (command.kind) {
        case PlaybackCommandKind::k_faster:
            clock->faster();
            break;
        case PlaybackCommandKind::k_slower:
            clock->slower();
            break;
        case PlaybackCommandKind::k_reset:
            clock->reset();
            break;
        case PlaybackCommandKind::k_toggle_pause:
            clock->togglePause();
            break;
        case PlaybackCommandKind::k_jump_by:
            clock->jumpBy(command.ns * ns);
            break;
        case PlaybackCommandKind::k_jump_to:
            clock->jumpTo(command.ns * ns);
            break;
        case PlaybackCommandKind::k_set_speed:
            clock->setSpeed(command.percent);
            break;
    }
}

}  // namespace

void runReplayThread(std::stop_token stop_token, replay::ReplayReader reader, std::string file_name,
                     SnapshotBuffer<SessionView>* session_view_buffer,
                     SnapshotBuffer<PlaybackCommand> const* commands, SoundQueue* sound_queue,
                     SoundSceneQueue* scene_queue, profile::ThreadProfile* profile) {
    replay::PlaybackClock clock(reader.start(), reader.end());
    SessionViewBuilder view;
    SpoolPublisher publisher(clock.position());
    std::uint64_t last_request_id = 0;
    std::uint64_t seen_jumps = clock.jumps();
    auto last_wall = std::chrono::steady_clock::now();
    auto next_tick = last_wall;
    app::ProfileInstall const profile_install(profile);
    app::LiveProfilePublisher profile_publisher;
    while (!stop_token.stop_requested()) {
        std::optional<profile::FrameScope> frame_scope;
        frame_scope.emplace();
        std::optional<profile::Scope> replay_scope;
        replay_scope.emplace("session.replay");
        PlaybackCommand const command = commands->read();
        if (command.request_id != 0 && command.request_id != last_request_id) {
            last_request_id = command.request_id;
            applyCommand(command, &clock);
        }
        auto const wall_now = std::chrono::steady_clock::now();
        clock.advance(
            std::chrono::duration_cast<std::chrono::nanoseconds>(wall_now - last_wall).count() *
            ns);
        last_wall = wall_now;
        bool const jumped = clock.jumps() != seen_jumps;
        seen_jumps = clock.jumps();
        publisher.publish(reader, clock, jumped, false, false, file_name, nowNs(), &view,
                          sound_queue, scene_queue);
        view.setSessionProfile(profile_publisher.refresh(profile, profile::nowNs()));
        view.publish(session_view_buffer);
        replay_scope.reset();
        frame_scope.reset();

        next_tick += std::chrono::nanoseconds(k_physics_tick_ns);
        next_tick = std::max(next_tick, std::chrono::steady_clock::now());
        std::this_thread::sleep_until(next_tick);
    }
}

}  // namespace unbound
