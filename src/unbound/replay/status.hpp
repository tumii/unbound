/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief What the render thread shows: the fidelity being recorded (none when idle), a counter
///   that rises by one on every saved file (stop or ring save), and that file's name.
/// \detail `session` names the RecordingSession that reported it: unique per session within the
///   process, never 0 (0 is a default Status, before any session reported). Each session counts
///   its own `saves` from 0, so a change of `session` restarts the count.
struct Status {
    std::optional<Fidelity> recording;
    std::uint64_t session = 0;
    std::uint32_t saves = 0;
    std::string last_saved;
};

}  // namespace unbound::replay
