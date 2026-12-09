/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The rules a commanded mode change starts: shared by the chat parser (its parse-time flag-mode
// check) and both server-command executors.

#include <cstdint>
#include <string_view>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound {

/// \brief The rules `/mode` applies: rulesFor(kind) with the configured friendly_fire,
///   flag_return_s, flag_kill_holder, flag_kill_others and flag_hold_score kept, and overtime_min =
///   ctf_overtime_min (GameConfig) when kind is k_ctf.
[[nodiscard]] ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                              std::int32_t ctf_overtime_min);

/// \brief The rules a mode change starts: rulesForCommandedMode(kind, configured,
///   ctf_overtime_min), then withModePreset with the preset named `preset` when it is non-empty
///   and names one, then withRuleOverlay(…, overlay). Pure.
/// \pre `preset` is empty or names a k_mode_presets row whose kind is `kind`.
[[nodiscard]] ModeRules rulesForModeChange(ModeKind kind, std::string_view preset,
                                           ModeRules const& configured,
                                           std::int32_t ctf_overtime_min,
                                           RuleOverlay const& overlay);

}  // namespace unbound
