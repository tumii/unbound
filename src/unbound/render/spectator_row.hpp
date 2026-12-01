/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"

namespace unbound::render {

/// \brief What the status glyph of a spectator row shows: nothing, a skull (no living body) or
///   the carried flag (in `SpectatorRow::flag_team`'s cloth).
enum class SpectatorStatus : std::uint8_t { k_none, k_dead, k_flag };

/// \brief One player-list line of the spectator HUD, already resolved (ui::buildSpectatorRows
///   builds it; render/hud.cpp draws it; render/spectator_hud_geometry.hpp hit-tests it).
struct SpectatorRow {
    std::uint64_t agent_id = 0;
    std::uint8_t team = 0;
    std::string name;
    suit::SuitType suit = suit::SuitType::k_light;
    /// \brief Fraction of the suit's armor maximum, [0, 1].
    float health = 0.0f;
    /// \brief Fraction of the shield maximum, [0, 1].
    float shield = 0.0f;
    /// \brief Fraction of the suit's energy maximum, [0, 1].
    float energy = 0.0f;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// \brief `ui::weaponBadge(weapon)`, resolved by the builder so render never reaches ui.
    std::string weapon_badge;
    double speed_mm_s = 0.0;
    SpectatorStatus status = SpectatorStatus::k_none;
    /// \brief The carried flag's team; meaningful only for `SpectatorStatus::k_flag`.
    std::uint8_t flag_team = 0;
    bool followed = false;
};

}  // namespace unbound::render
