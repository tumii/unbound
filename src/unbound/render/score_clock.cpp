/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/score_clock.hpp"

#include <cstdio>

namespace unbound {

std::string scoreClockText(double remaining_s) {
    if (remaining_s <= 0.0) return "--:--";
    int const total = static_cast<int>(remaining_s);
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%d:%02d", total / 60, total % 60);
    return buffer;
}

std::string scorePhaseText(ScorePhase const& phase) {
    std::string text;
    if (phase.phase_name == "warmup") {
        text = "warmup";
    } else if (phase.phase_name == "intermission") {
        text = "intermission " + scoreClockText(phase.remaining_s);
    } else if (phase.overtime) {
        text = phase.remaining_s > 0.0 ? "overtime " + scoreClockText(phase.remaining_s)
                                       : std::string("overtime");
    } else {
        text = scoreClockText(phase.remaining_s);
    }
    if (phase.round_based) text = "round " + std::to_string(phase.round_index + 1) + " " + text;
    return text;
}

}  // namespace unbound
