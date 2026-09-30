#pragma once

#include <string>

#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_format.hpp"

namespace unbound::app {

/// \brief The label under the time-scale label (PLAN-replay-recording): "SAVED <status.last_saved>"
///   when `show_saved`; otherwise "REC low" / "REC high" while `status.recording` is set;
///   otherwise "". Pure.
[[nodiscard]] inline std::string replayLabel(replay::Status const& status, bool show_saved) {
    if (show_saved) return "SAVED " + status.last_saved;
    if (status.recording) return "REC " + std::string(replay::fidelityName(*status.recording));
    return {};
}

}  // namespace unbound::app
