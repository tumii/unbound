/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "src/unbound/render/suit_model.hpp"

// How much of the ego's own suit its first-person view draws. A data leaf with its token
// conversions and the pure draw gate; the `graphics` config spells the same tokens as its
// `self_view` EnumField choices (config and render may not depend on each other; an app-side
// test keeps the two spellings in step).
namespace unbound::render {

/// \todo ISSUE 26-11-19-06 First-person view models: chaingun box, heavy shoulder blob
/// \brief How much of the ego's own suit the 3D first-person view draws, from nothing to the
///   whole body. The `graphics` config's `self_view` tokens are "none" | "low" | "med" | "high",
///   in this order. Read only by the ego's own first-person view; every other camera and every
///   other agent ignore it.
enum class SelfView : std::uint8_t { k_none, k_low, k_med, k_high };

/// \brief "none" -> k_none, "low" -> k_low, "med" -> k_med, "high" -> k_high; anything else
///   (case-sensitive, untrimmed, including "" and "medium") -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<SelfView> selfViewFromToken(std::string_view token) {
    if (token == "none") return SelfView::k_none;
    if (token == "low") return SelfView::k_low;
    if (token == "med") return SelfView::k_med;
    if (token == "high") return SelfView::k_high;
    return std::nullopt;
}

/// \brief The token of `view`; inverse of `selfViewFromToken`. Pure. An out-of-range enum value
///   yields "med".
[[nodiscard]] constexpr std::string_view selfViewToken(SelfView view) {
    switch (view) {
        case SelfView::k_none:
            return "none";
        case SelfView::k_low:
            return "low";
        case SelfView::k_high:
            return "high";
        case SelfView::k_med:
            break;
    }
    return "med";
}

/// \brief Which groups of the ego's own draws its first-person view makes.
struct SelfViewDraws {
    /// Held and stowed weapons and items and the robot arms: weapon boxes, the arm-slot weapon,
    /// the utility arm, the large carrier arm, the held placeable and the held throwable.
    bool held_items = false;
    /// The first-person arms (render/entity_effects.hpp `addFirstPersonArms`: shoulders, upper
    /// arms, elbows, forearms, hands, wrist laser box; the same parts in every suit model).
    bool arms = false;
    /// The headless suit body (`addFirstPersonBody`: every part except head and jaw, the hands
    /// and the wrist laser box; no helmet optics).
    bool body = false;
    /// What third person draws around the body: contact shadow, ski board, thrusters, melee
    /// swing.
    bool body_effects = false;
};

/// \brief The draw groups of `view` for suits drawn as `model`. Pure, total over every
///   enumerator pair.
/// \detail
///   - `k_none`: all four false.
///   - `k_low`: `held_items` only.
///   - `k_med`: `held_items`; `arms` iff `model != SuitModel::k_capsule` (a capsule has no arms).
///   - `k_high`: `held_items` and `body_effects`; `body` iff `model != SuitModel::k_capsule` (the
///     eye sits inside the capsule); `arms` false, because the body already contains the
///     forearms and hands.
///   - `held_items` is true for every level but `k_none`. `arms` and `body` are never both true.
///     An out-of-range `view` is treated as `k_med`.
[[nodiscard]] constexpr SelfViewDraws selfViewDraws(SelfView view, SuitModel model) {
    bool const has_limbs = model != SuitModel::k_capsule;
    switch (view) {
        case SelfView::k_none:
            return SelfViewDraws{};
        case SelfView::k_low:
            return SelfViewDraws{.held_items = true};
        case SelfView::k_high:
            return SelfViewDraws{.held_items = true, .body = has_limbs, .body_effects = true};
        case SelfView::k_med:
            break;
    }
    return SelfViewDraws{.held_items = true, .arms = has_limbs};
}

}  // namespace unbound::render
