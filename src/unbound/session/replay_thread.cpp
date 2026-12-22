/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/replay_thread.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/highlights.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/session/live_profile.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/timeline_markers.hpp"
#include "src/unbound/world/player_name.hpp"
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

/// \brief Agent id -> name from the k_roster datagram among `reader.convergentAt(reader.end())`;
///   empty when there is none or it fails to decode.
/// \detail Each name is cleanPlayerName(name, k_max_player_name_bytes) of the recorded one; an
///   empty name stays empty.
std::map<std::uint64_t, std::string> rosterNames(replay::ReplayReader const& reader) {
    std::map<std::uint64_t, std::string> names;
    for (std::vector<std::byte> const& datagram : reader.convergentAt(reader.end())) {
        try {
            if (messageType(datagram) != MessageType::k_roster) continue;
            for (AgentIdentity const& identity : decodeRoster(datagram))
                names[identity.agent_id] = cleanPlayerName(identity.name, k_max_player_name_bytes);
        } catch (std::exception const&) {
            names.clear();
        }
    }
    return names;
}

/// \brief The timeline markers of every highlight of `reader`'s file; null (and one line
///   "[replay] <file_name>: highlights: <what>" on stdout) when the scan throws.
/// \pre reader.hasWorld().
std::shared_ptr<std::vector<TimelineMarker> const> scanMarkers(replay::ReplayReader& reader,
                                                               std::string const& file_name) {
    try {
        std::vector<replay::Highlight> const highlights = replay::findHighlights(reader);
        return std::make_shared<std::vector<TimelineMarker> const>(session::timelineMarkersFor(
            highlights, rosterNames(reader), reader.start().numerical_value_in(ns)));
    } catch (std::exception const& error) {
        std::cout << "[replay] " << file_name << ": highlights: " << error.what() << std::endl;
        return nullptr;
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
    std::shared_ptr<std::vector<TimelineMarker> const> const markers =
        scanMarkers(reader, file_name);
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
        PlaybackView playback = view.current().replay_playback;
        playback.markers = markers;
        view.setReplayPlayback(std::move(playback));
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
