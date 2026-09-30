#pragma once

#include <cstdint>
#include <optional>
#include <string>

namespace unbound {

/// \brief A replay's playback state for the playback label and (R4) the HUD timeline
///   (PLAN-replay-playback); `active` false outside replays. Times are recording times in ns;
///   `percent` is the playback speed (never 0 while active); `viewer` the recording's viewer at
///   `position_ns` (ReplayReader::viewerAt).
struct PlaybackView {
    bool active = false;
    std::string file_name;
    std::int64_t start_ns = 0;
    std::int64_t end_ns = 0;
    std::int64_t position_ns = 0;
    int percent = 100;
    bool paused = false;
    std::optional<std::uint64_t> viewer;
};

}  // namespace unbound
