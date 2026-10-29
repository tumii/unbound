#pragma once

#include <algorithm>
#include <string>
#include <string_view>

#include "unbound/common/suit/suits.hpp"

// The on-screen confirmation of a saved-loadout pick: its text and its fade. The funnel
// (shell/funnel.hpp) starts it; the app draws it.

namespace unbound::app {

/// \brief Seconds the notice stays fully opaque after the pick. Engineering value.
inline constexpr double k_loadout_notice_hold_s = 2.0;
/// \brief Seconds of the linear fade that follows the hold. Engineering value.
inline constexpr double k_loadout_notice_fade_s = 1.0;

/// \brief The notice text for a pick of the loadout named `name`: exactly
///   `"Loadout " + name + " selected"` (no quotes, no trailing punctuation; `name` verbatim,
///   empty allowed and giving `"Loadout  selected"`).
[[nodiscard]] inline std::string loadoutSelectedText(std::string_view name) {
    std::string text = "Loadout ";
    text.append(name);
    text.append(" selected");
    return text;
}

/// \brief The notice for a spawn whose suit is capped: exactly suit::displayName(suit) + " is
///   full on your team".
[[nodiscard]] inline std::string suitFullText(suit::SuitType suit) {
    std::string text(suit::displayName(suit));
    text.append(" is full on your team");
    return text;
}

/// \brief The notice's opacity `age_s` seconds after the pick: 1 for `0 <= age_s <=
///   k_loadout_notice_hold_s`, then linear from 1 to 0 over the next `k_loadout_notice_fade_s`
///   (`1 - (age_s - hold) / fade`), 0 from `hold + fade` on. Monotonically non-increasing in
///   `age_s` and always in [0, 1].
/// \pre `age_s >= 0` and finite (callers clamp a negative age to 0).
[[nodiscard]] inline float loadoutNoticeAlpha(double age_s) {
    if (age_s <= k_loadout_notice_hold_s) return 1.0F;
    double const fade = 1.0 - (age_s - k_loadout_notice_hold_s) / k_loadout_notice_fade_s;
    return static_cast<float>(std::clamp(fade, 0.0, 1.0));
}

}  // namespace unbound::app
