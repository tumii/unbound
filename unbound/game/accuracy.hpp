/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {
inline namespace game {

/// \brief The fewest rounds of a weapon that rank it for accuracy: the best-accuracy award
///   (rules/awards.hpp) and the summary's top/flop lists (ui/match_summary_layout.hpp).
inline constexpr std::int64_t k_accuracy_min_rounds = 10;

}  // namespace game
}  // namespace unbound
