/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief What the render thread shows: the fidelity being recorded (none when idle), a counter
///   that rises by one on every saved file (stop or ring save), and that file's name.
struct Status {
    std::optional<Fidelity> recording;
    std::uint32_t saves = 0;
    std::string last_saved;
};

}  // namespace unbound::replay
