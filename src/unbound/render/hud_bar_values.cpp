#include "src/unbound/render/hud_bar_values.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"

namespace unbound::render {

namespace {

// Runtime-SuitType bridges, same call-site-dispatch pattern as hud.cpp/main.cpp/renderer.cpp:
// suit.hpp deliberately doesn't export these, so each app-layer file keeps its own small local
// copy.
std::int32_t armorMaxForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::armorMax();
        case SuitType::k_medium:
            return MediumSuit::armorMax();
        case SuitType::k_heavy:
            return HeavySuit::armorMax();
    }
    return LightSuit::armorMax();
}

std::int32_t energyMaxForSuitType(SuitType suit_type) {
    switch (suit_type) {
        case SuitType::k_light:
            return LightSuit::energyMax();
        case SuitType::k_medium:
            return MediumSuit::energyMax();
        case SuitType::k_heavy:
            return HeavySuit::energyMax();
    }
    return LightSuit::energyMax();
}

float clampedRatio(std::int32_t value, std::int32_t max_value) {
    if (max_value <= 0) return 0.0f;
    return std::clamp(static_cast<float>(value) / static_cast<float>(max_value), 0.0f, 1.0f);
}

double speedMmPerS(PlayerState const& snap) {
    double const vx = static_cast<double>(snap.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(snap.velocity.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(snap.velocity.z.numerical_value_in(mm / s));
    return std::sqrt(vx * vx + vy * vy + vz * vz);
}

double speedKph(PlayerState const& snap) {
    return speedInUnit(speedMmPerS(snap), SpeedUnit::k_kmh);
}

}  // namespace

float armFillFraction(PlayerState const& snap) {
    std::int64_t const arm_charge = toNanos(snap.arm_charge_ns);
    if (arm_charge > 0) {
        std::int64_t const spinup = toNanos(armSpinupNs(snap.arm_item));
        float const fraction =
            spinup > 0 ? static_cast<float>(arm_charge) / static_cast<float>(spinup) : 1.0f;
        return std::clamp(fraction, 0.0f, 1.0f);
    }
    std::int64_t const cooldown = toNanos(armFireCooldownNs(snap.arm_item));
    std::int64_t const remaining = toNanos(snap.arm_cooldown_remaining);
    float const fraction =
        cooldown > 0 ? 1.0f - static_cast<float>(remaining) / static_cast<float>(cooldown) : 1.0f;
    return std::clamp(fraction, 0.0f, 1.0f);
}

float hudBarFraction(HudBarStat stat, PlayerState const& snap) {
    switch (stat) {
        case HudBarStat::k_health:
            return clampedRatio(snap.armor, armorMaxForSuitType(snap.suit_type));
        case HudBarStat::k_shield:
            return clampedRatio(snap.shield, k_shield_max_hitpoints);
        case HudBarStat::k_energy:
            return clampedRatio(snap.energy, energyMaxForSuitType(snap.suit_type));
        case HudBarStat::k_speed:
            return std::clamp(static_cast<float>(speedKph(snap) / k_hud_speed_bar_max_kph), 0.0f,
                              1.0f);
        case HudBarStat::k_arm:
            return armFillFraction(snap);
    }
    return 0.0f;
}

std::string hudBarStatName(HudBarStat stat) {
    switch (stat) {
        case HudBarStat::k_health:
            return "Health";
        case HudBarStat::k_shield:
            return "Shield";
        case HudBarStat::k_energy:
            return "Energy";
        case HudBarStat::k_speed:
            return "Speed";
        case HudBarStat::k_arm:
            return "Arm";
    }
    return "";
}

std::string hudBarValueText(HudBarStat stat, PlayerState const& snap, SpeedUnit unit) {
    char text[32];
    switch (stat) {
        case HudBarStat::k_health:
            std::snprintf(text, sizeof(text), "%d/%d", snap.armor,
                          armorMaxForSuitType(snap.suit_type));
            return text;
        case HudBarStat::k_shield:
            std::snprintf(text, sizeof(text), "%d/%d", snap.shield, k_shield_max_hitpoints);
            return text;
        case HudBarStat::k_energy:
            std::snprintf(text, sizeof(text), "%d/%d%s", snap.energy,
                          energyMaxForSuitType(snap.suit_type),
                          snap.overcharge_remaining_ns > 0 * ns ? " OC" : "");
            return text;
        case HudBarStat::k_speed:
            std::snprintf(text, sizeof(text), "%d",
                          static_cast<int>(std::lround(speedInUnit(speedMmPerS(snap), unit))));
            return text;
        case HudBarStat::k_arm:
            return "";
    }
    return "";
}

std::string hudBarUnitCaption(HudBarStat stat, SpeedUnit unit) {
    if (stat != HudBarStat::k_speed) return "";
    return std::string(speedUnitCaption(unit));
}

float weaponRowFill(PlayerState const& snap, std::uint8_t slot) {
    WeaponType const weapon = snap.weapons[slot];
    if (hasMagazine(weapon)) {
        std::int64_t const reload = toNanos(weaponSpec(weapon).magazine_reload);
        std::int64_t const remaining = toNanos(snap.magazine_reload_remaining[slot]);
        if (reload <= 0 || remaining <= 0) return 1.0f;
        return std::clamp(1.0f - static_cast<float>(remaining) / static_cast<float>(reload), 0.0f,
                          1.0f);
    }
    std::int64_t const cooldown = toNanos(weaponSpec(weapon).fire_cooldown);
    std::int64_t const remaining = toNanos(snap.slot_cooldown_remaining[slot]);
    if (cooldown <= 0) return 1.0f;
    return std::clamp(1.0f - static_cast<float>(remaining) / static_cast<float>(cooldown), 0.0f,
                      1.0f);
}

std::string weaponRowMagazineText(PlayerState const& snap, std::uint8_t slot) {
    WeaponType const weapon = snap.weapons[slot];
    if (!hasMagazine(weapon)) return "";
    char text[16];
    std::snprintf(text, sizeof(text), "%d/%d", snap.magazine_rounds[slot],
                  weaponSpec(weapon).magazine);
    return text;
}

std::string hudBarLabel(HudBarStat stat, PlayerState const& snap, SpeedUnit unit) {
    std::string label = hudBarStatName(stat);
    std::string const value = hudBarValueText(stat, snap, unit);
    if (!value.empty()) label += " " + value;
    std::string const unit_caption = hudBarUnitCaption(stat, unit);
    if (!unit_caption.empty()) label += " " + unit_caption;
    return label;
}

}  // namespace unbound::render
