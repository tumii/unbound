/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_bar_values.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"

namespace unbound::render {

namespace {

float clampedRatio(std::int32_t value, std::int32_t max_value) {
    if (max_value <= 0) return 0.0f;
    return std::clamp(static_cast<float>(value) / static_cast<float>(max_value), 0.0f, 1.0f);
}

double speedMmPerS(PlayerState const& snap) {
    double const vx = static_cast<double>(snap.live.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(snap.live.body.velocity.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(snap.live.body.velocity.z.numerical_value_in(mm / s));
    return std::sqrt(vx * vx + vy * vy + vz * vz);
}

double speedKph(PlayerState const& snap) {
    return speedInUnit(speedMmPerS(snap), SpeedUnit::k_kmh);
}

}  // namespace

float armFillFraction(PlayerState const& snap) {
    std::int64_t const arm_charge = toNanos(snap.live.arm.charge_ns);
    if (arm_charge > 0) {
        std::int64_t const spinup = toNanos(armSpinupNs(snap.live.arm.item));
        float const fraction =
            spinup > 0 ? static_cast<float>(arm_charge) / static_cast<float>(spinup) : 1.0f;
        return std::clamp(fraction, 0.0f, 1.0f);
    }
    std::int64_t const cooldown = toNanos(armFireCooldownNs(snap.live.arm.item));
    std::int64_t const remaining = toNanos(snap.live.arm.cooldown_remaining);
    float const fraction =
        cooldown > 0 ? 1.0f - static_cast<float>(remaining) / static_cast<float>(cooldown) : 1.0f;
    return std::clamp(fraction, 0.0f, 1.0f);
}

float hudBarFraction(HudBarStat stat, PlayerState const& snap) {
    switch (stat) {
        case HudBarStat::k_health:
            return clampedRatio(snap.live.vitals.armor, suit::describe(snap.spawn.suit_type).armor);
        case HudBarStat::k_shield:
            return clampedRatio(snap.live.vitals.shield, k_shield_max_hitpoints);
        case HudBarStat::k_energy:
            return clampedRatio(snap.live.vitals.energy,
                                suit::describe(snap.spawn.suit_type).energy);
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
            std::snprintf(text, sizeof(text), "%d/%d", snap.live.vitals.armor,
                          suit::describe(snap.spawn.suit_type).armor);
            return text;
        case HudBarStat::k_shield:
            std::snprintf(text, sizeof(text), "%d/%d", snap.live.vitals.shield,
                          k_shield_max_hitpoints);
            return text;
        case HudBarStat::k_energy:
            std::snprintf(text, sizeof(text), "%d/%d", snap.live.vitals.energy,
                          suit::describe(snap.spawn.suit_type).energy);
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

float weaponRowFill(PlayerState const& snap, InventorySlot slot) {
    auto const i = static_cast<std::size_t>(slot);
    weapon::WeaponType const weapon = snap.spawn.loadout.weapons[i];
    if (hasMagazine(weapon)) {
        std::int64_t const reload = toNanos(magazineReload(weapon));
        std::int64_t const remaining = toNanos(snap.live.slots.magazine_reload_remaining[i]);
        if (reload <= 0 || remaining <= 0) return 1.0f;
        return std::clamp(1.0f - static_cast<float>(remaining) / static_cast<float>(reload), 0.0f,
                          1.0f);
    }
    std::int64_t const cooldown = toNanos(weapon::describe(weapon).cooldown);
    std::int64_t const remaining = toNanos(snap.live.slots.cooldown_remaining[i]);
    if (cooldown <= 0) return 1.0f;
    return std::clamp(1.0f - static_cast<float>(remaining) / static_cast<float>(cooldown), 0.0f,
                      1.0f);
}

std::optional<float> weaponRowReadiness(PlayerState const& snap, InventorySlot slot) {
    if (static_cast<std::uint8_t>(slot) != snap.live.slots.current) return std::nullopt;
    std::int64_t const spinup =
        toNanos(weaponSpinup(snap.spawn.loadout.weapons[static_cast<std::size_t>(slot)]));
    std::int64_t const spin = toNanos(snap.live.slots.spin_ns);
    if (spinup <= 0 || spin >= spinup) return std::nullopt;
    return std::clamp(static_cast<float>(spin) / static_cast<float>(spinup), 0.0f, 1.0f);
}

std::optional<float> armRowReadiness(PlayerState const& snap, TickPoint now) {
    if (snap.live.arm.item == ArmItem::k_weapon) {
        if (snap.live.slots.current != static_cast<std::uint8_t>(InventorySlot::k_arm)) {
            return std::nullopt;
        }
        if (snap.live.slots.switched_at.has_value()) {
            std::int64_t const elapsed = toNanos(now - *snap.live.slots.switched_at);
            std::int64_t const draw = toNanos(k_robot_arm_draw_duration);
            if (elapsed < draw) {
                return std::clamp(static_cast<float>(elapsed) / static_cast<float>(draw), 0.0f,
                                  1.0f);
            }
        }
        return weaponRowReadiness(snap, InventorySlot::k_arm);
    }
    std::int64_t const charge = toNanos(snap.live.arm.charge_ns);
    std::int64_t const spinup = toNanos(armSpinupNs(snap.live.arm.item));
    if (charge <= 0 || spinup <= 0 || charge >= spinup) return std::nullopt;
    return std::clamp(static_cast<float>(charge) / static_cast<float>(spinup), 0.0f, 1.0f);
}

std::vector<float> dashMarkerFractions(suit::SuitType t) {
    auto const& spec = suit::describe(t);
    auto const energy = spec.energy;
    auto const cost = spec.dash_energy_cost;
    std::vector<float> out;
    for (auto k = decltype(cost){1}; k * cost <= energy; ++k) {
        out.push_back(static_cast<float>(k * cost) / static_cast<float>(energy));
    }
    return out;
}

Color armPipColor(ArmItem item, weapon::WeaponType arm_weapon) {
    switch (item) {
        case ArmItem::k_grenade:
            return weapon::describe(weapon::payload(arm_weapon))
                .color.value_or(Color{255, 255, 255, 255});
        case ArmItem::k_weapon:
            return weapon::color(weapon::WeaponType::k_railgun);
        case ArmItem::k_grapple:
            return weapon::color(weapon::WeaponType::k_grapple);
        default:
            return weapon::color(weapon::k_default_arm_throw);
    }
}

std::string weaponRowMagazineText(PlayerState const& snap, InventorySlot slot) {
    auto const i = static_cast<std::size_t>(slot);
    weapon::WeaponType const weapon = snap.spawn.loadout.weapons[i];
    if (!hasMagazine(weapon)) return "";
    char text[16];
    std::snprintf(text, sizeof(text), "%d/%d", snap.live.slots.magazine_rounds[i],
                  magazineRounds(weapon));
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

std::string weaponRowName(PlayerState const& snap, InventorySlot slot) {
    weapon::WeaponType const weapon = snap.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    std::string name(weapon::displayName(weapon));
    bool const large = carrierClass(snap.spawn.suit_type, snap.spawn.loadout.weapons, slot) ==
                       weapon::WeaponCategoryType::k_large;
    if (large && snap.live.look.large_laser_off && hasBallisticAim(weapon)) name += " (dumb fire)";
    return name;
}

}  // namespace unbound::render
