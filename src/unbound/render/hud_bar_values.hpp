#pragma once

#include <string>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/hud_layout.hpp"

// The `bar` element's reading: the filled fraction and label text for a stat, extracted (PLAN-
// hud-editor) out of hud.cpp's inline arithmetic so it is testable without ImGui/a GPU. Pure, no
// ImGui, no SDL -- depends on hud_layout.hpp (HudBarStat) and physics:types (PlayerState) only,
// both edges render:hud already has.
namespace unbound::render {

/// \brief The speed at which a `speed` bar is full.
inline constexpr double k_hud_speed_bar_max_kph = 360.0;

/// \brief The filled fraction of a `bar` element showing `stat` for `snap`, in [0, 1].
/// \detail health = armor / the suit's armorMax; shield = shield / k_shield_max_hitpoints; energy =
///   energy / the suit's energyMax; speed = |velocity| in km/h over k_hud_speed_bar_max_kph (360);
///   arm = armFillFraction(snap). A zero maximum yields 0; every result is clamped to [0, 1], so a
///   negative or over-maximum reading never leaves the bar. Pure.
[[nodiscard]] float hudBarFraction(HudBarStat stat, PlayerState const& snap);

/// \brief The label a `bar` element draws for `stat`: "Health <armor>/<max>",
///   "Shield <shield>/<max>", "Energy <energy>/<max>" (integers, the suit's maxima), "Speed <kph>
///   km/h" (rounded to an integer), "Arm". Pure.
[[nodiscard]] std::string hudBarLabel(HudBarStat stat, PlayerState const& snap);

/// \brief The arm slot's bar fill in [0, 1].
/// \detail While charging (`arm_charge_ns > 0`): `arm_charge_ns / k_arm_spinup_ns` (1 once the
///   spin-up is reached). Otherwise the reload drain `1 - arm_cooldown_remaining /
///   weaponSpec(k_arm_throw).fire_cooldown` (1 when nothing is reloading). Clamped to [0, 1]. Pure.
[[nodiscard]] float armFillFraction(PlayerState const& snap);

}  // namespace unbound::render
