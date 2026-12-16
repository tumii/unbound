/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>

// The order of the three FOV settings fov_min_deg <= fov_deg <= fov_max_deg: the rule an editor
// applies to keep it and the warning a saved config earns when it does not hold. Header-only,
// dependency-free leaf.
namespace unbound {

/// \brief Which of the three FOV settings an editor changed.
enum class FovField : std::uint8_t { k_min, k_rest, k_max };

/// \brief Restores fov_min_deg <= fov_deg <= fov_max_deg after `edited` changed, by moving the
///   other two to it and never the edited one.
/// \detail Edited min: rest rises to min if below it, then max rises to rest if below it.
///   Edited max: rest falls to max if above it, then min falls to rest if above it. Edited rest:
///   min falls to rest if above it, max rises to rest if below it. A trio already in order is
///   unchanged; afterwards `*min <= *rest <= *max` always holds and the edited value is the one
///   passed in. Pure apart from the three outputs.
/// \pre min, rest, max non-null.
inline void pushFovNeighbours(int* min, int* rest, int* max, FovField edited) {
    switch (edited) {
        case FovField::k_min:
            *rest = std::max(*rest, *min);
            *max = std::max(*max, *rest);
            break;
        case FovField::k_max:
            *rest = std::min(*rest, *max);
            *min = std::min(*min, *rest);
            break;
        case FovField::k_rest:
            *min = std::min(*min, *rest);
            *max = std::max(*max, *rest);
            break;
    }
}

/// \brief The warning a config earns when its FOV trio is out of order: nullopt when
///   min <= rest <= max; else "fov_min_deg <= fov_deg <= fov_max_deg does not hold (<min>,
///   <rest>, <max>): zoom runs from <lo> to <hi>", lo and hi the smallest and largest of the
///   three (how the game orders them at run time). Pure.
[[nodiscard]] inline std::optional<std::string> fovOrderWarning(int min, int rest, int max) {
    if (min <= rest && rest <= max) return std::nullopt;
    int const lo = std::min({min, rest, max});
    int const hi = std::max({min, rest, max});
    return "fov_min_deg <= fov_deg <= fov_max_deg does not hold (" + std::to_string(min) + ", " +
           std::to_string(rest) + ", " + std::to_string(max) + "): zoom runs from " +
           std::to_string(lo) + " to " + std::to_string(hi);
}

}  // namespace unbound
