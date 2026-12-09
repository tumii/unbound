/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <filesystem>

#include "src/unbound/replay/replay_format.hpp"

namespace unbound::replay {

/// \brief How a RecordingSession records.
struct Settings {
    Fidelity fidelity = Fidelity::k_low;  ///< used by start() without an explicit fidelity
    bool record_on_start = false;         ///< auto-record: the first beginMap opens a file
    bool ring = false;                    ///< keep a k_high Ring of k_ring_span_ticks
    std::filesystem::path directory;      ///< created on the first file open
    bool live_buffer = false;  ///< keep the whole map in memory as a readable k_low replay
};

}  // namespace unbound::replay
