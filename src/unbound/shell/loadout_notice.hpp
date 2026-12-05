/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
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

/// \brief The notice text for a refused pick of the loadout named `name`: exactly
///   `"Loadout " + name + " not selectable"` (no quotes, no trailing punctuation; `name` verbatim,
///   empty allowed and giving `"Loadout  not selectable"`).
[[nodiscard]] inline std::string loadoutRefusedText(std::string_view name) {
    std::string text = "Loadout ";
    text.append(name);
    text.append(" not selectable");
    return text;
}

/// \brief Why the suit cap refuses `suit`: the second line of a refused pick's notice.
/// \detail With D = suit::displayName(suit):
///   - `thirds == 0`: exactly D + " suits are disabled".
///   - `thirds == 1` or `thirds == 2`: exactly D + " is limited to " + thirds + "/3 of your team ("
///     + taken + " of " + cap + " taken)", numbers in decimal without padding.
///   - `thirds >= 3` (k_suit_cap_unlimited: no cap applies): the empty string.
///   `cap` and `taken` are printed as given and not checked against each other. Pure.
/// \pre `suit` is a valid SuitType.
[[nodiscard]] inline std::string suitCapReasonText(suit::SuitType suit, std::uint8_t thirds,
                                                   std::size_t cap, std::size_t taken) {
    if (thirds >= 3) return {};
    std::string text(suit::displayName(suit));
    if (thirds == 0) {
        text.append(" suits are disabled");
        return text;
    }
    text.append(" is limited to ");
    text.append(std::to_string(static_cast<unsigned>(thirds)));
    text.append("/3 of your team (");
    text.append(std::to_string(taken));
    text.append(" of ");
    text.append(std::to_string(cap));
    text.append(" taken)");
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
