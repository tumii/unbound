/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/world/color_scheme.hpp"

namespace unbound::shell {

/// \brief The colour settings a config holds: `color_scheme` via colorSchemeFromName, each
///   `color_<side>_<role>` with alpha 255 and its `_percent`.
/// \detail An unknown `color_scheme` word cannot arrive from a parsed config (the descriptor
///   rejects it at parse, so the field holds a valid word); a hand-set unknown word reads as
///   `k_default`. The percents are passed through as held (the descriptor bounds them to
///   0..100 at parse). A default `GameConfig` gives a value-initialised `ColorSettings`.
[[nodiscard]] ColorSettings colorSettingsFromConfig(GameConfig const& config);

}  // namespace unbound::shell
