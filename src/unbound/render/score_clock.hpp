#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace unbound {

/// \brief "m:ss" of `remaining_s` truncated to whole seconds (minutes unpadded, seconds two
///   digits); "--:--" for remaining_s <= 0. Pure.
/// \detail A separate copy of hud_common.cpp's own `clockText`: render:hud may not depend on
///   render:hud_common.
/// \todo ISSUE 26-09-15-11 Remove HUD/UI value duplicates forced by layering
[[nodiscard]] std::string scoreClockText(double remaining_s);

/// \brief What the score element's phase row shows.
struct ScorePhase {
    std::string_view phase_name;  ///< "warmup" / "live" / "intermission"
    double remaining_s = 0.0;     ///< 0 = no clock running
    bool round_based = false;
    std::uint32_t round_index = 0;
    bool overtime = false;  ///< only meaningful with phase_name "live"
};

/// \brief The phase row: "warmup"; "intermission " + scoreClockText(remaining_s); for "live"
///   (and any other phase_name): scoreClockText(remaining_s), or with `overtime`
///   "overtime " + scoreClockText(remaining_s) when remaining_s > 0 and "overtime" when not;
///   round-based modes prefix "round " + (round_index + 1) + " ". Pure.
/// \detail `overtime` is ignored for "warmup" and "intermission".
[[nodiscard]] std::string scorePhaseText(ScorePhase const& phase);

}  // namespace unbound
