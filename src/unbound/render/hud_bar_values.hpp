/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>
#include <string>
#include <vector>

#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/speed_unit.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

// The `bar` element's reading: the filled fraction and label text for a stat, extracted out of
// hud.cpp's inline arithmetic so it is testable without ImGui/a GPU. Pure, no ImGui, no SDL --
// depends on hud_layout.hpp (HudBarStat) and state (PlayerState) only, both edges
// render:hud already has.
namespace unbound::render {

/// \brief The speed at which a `speed` bar is full.
inline constexpr double k_hud_speed_bar_max_kph = 360.0;

/// \brief The filled fraction of a `bar` element showing `stat` for `snap`, in [0, 1].
/// \detail health = armor / the suit's armorMax; shield = shield / k_shield_max_hitpoints; energy =
///   energy / the suit's energyMax; speed = |velocity| in km/h over k_hud_speed_bar_max_kph (360);
///   arm = armFillFraction(snap). A zero maximum yields 0; every result is clamped to [0, 1], so a
///   negative or over-maximum reading never leaves the bar. Pure.
/// \pre `snap.suit_type` is a valid suit (`< suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] float hudBarFraction(HudBarStat stat, PlayerState const& snap);

/// \brief The word a `bar` element's row-name caption draws above its bar for `stat`: "Health",
///   "Shield", "Energy", "Speed", "Arm" -- the same "row name above its bar" shape
///   `drawWeaponsElement` draws for a weapon row. Pure.
[[nodiscard]] std::string hudBarStatName(HudBarStat stat);

/// \brief The numeric reading a `bar` element draws inside its own bar (bottom-right, in front of
///   the fill) for `stat`: "<armor>/<max>" (health), "<shield>/<max>" (shield), "<energy>/<max>"
///   (energy, the two counts always integers, the suit's maxima, unaffected by overcharge --
///   the yellow `drawOverchargePulse` overlay is the energy bar's own overcharge cue, in place of
///   an " OC" text suffix), the bare integer of the player's speed expressed in `unit`
///   (speedInUnit, rounded half away from zero, NO unit suffix), or empty (arm -- its bar is a
///   plain reload/charge gauge with no discrete number to show, so only its `hudBarStatName`
///   caption draws). `unit` is ignored for every stat but speed. Pure.
/// \pre `snap.suit_type` is a valid suit (`< suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] std::string hudBarValueText(HudBarStat stat, PlayerState const& snap, SpeedUnit unit);

/// \brief The caption a `bar` element draws directly BELOW its own bar: `speedUnitCaption(unit)`
///   for speed, empty for every other stat. Pure.
[[nodiscard]] std::string hudBarUnitCaption(HudBarStat stat, SpeedUnit unit);

/// \brief `hudBarStatName(stat)`, `hudBarValueText(stat, snap, unit)` and
///   `hudBarUnitCaption(stat, unit)` joined by single spaces, any empty part skipped: "Health
///   <armor>/<max>", "Shield <shield>/<max>", "Energy <energy>/<max>", "Speed <value> <unit
///   caption>", "Arm". Pure.
[[nodiscard]] std::string hudBarLabel(HudBarStat stat, PlayerState const& snap, SpeedUnit unit);

/// \brief The name a weapon row of `snap`'s `slot` starts with: `weapon::displayName` of the
///   slot's weapon, followed by " (guided)" when `guidedCarrierSlot(snap, slot)`
///   (kinematics/wrist_laser.hpp: the large carrier's slot, or the arm slot while the arm fires a
///   weapon), that weapon has a ballistic aim (`hasBallisticAim`, unbound/kinematics/weapon.hpp)
///   and `snap.live.look.guided` is set -- the persistent, colour-independent cue that the
///   shoulder weapons' laser and ballistic aim are on. The cue shows whether or not that slot is
///   current (the latch is shared and survives switches). Every other row, and every row while
///   unguided, is the bare display name. Pure.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`; `snap.spawn.suit_type` valid.
[[nodiscard]] std::string weaponRowName(PlayerState const& snap, InventorySlot slot);

/// \brief The arm slot's bar fill in [0, 1].
/// \detail While charging (`arm.charge_ns > 0`): `arm.charge_ns / armSpinupNs(snap.arm_item)`
///   (weapon.hpp; 1 once the spin-up is reached, and immediately 1 when `armSpinupNs` is 0 -- the
///   `k_weapon` item, which never charges). Otherwise the reload
///   drain `1 - arm.cooldown_remaining / armFireCooldownNs(snap.arm_item)` (weapon.hpp -- 300ms
///   for a grenade/protector/marker, the grapple's own 1.5s cycle for `k_grapple`; 1 when nothing
///   is reloading). Clamped to [0, 1]. Pure.
[[nodiscard]] float armFillFraction(PlayerState const& snap);

/// \brief The weapon row's fill for `slot`: for a magazine weapon (`hasMagazine`) `1 -
///   magazine_reload_remaining[slot] / magazine_reload` while a reload runs, else 1; for every
///   other weapon (the chainguns included) `1 - slot_cooldown_remaining[slot] / fire_cooldown` (1
///   at a cooldown of 0). Clamped to [0, 1]. Pure.
/// \detail A magazine weapon's bar only ever tracks the reload, never the burst interval. A
///   chaingun's spin-up is not part of the fill (it is the grey overlay, `weaponRowReadiness`), so
///   its bar flickers at its rate of fire.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] float weaponRowFill(PlayerState const& snap, InventorySlot slot);

/// \brief How ready the weapon in `slot` is to fire, for the grey overlay that covers the right
///   `1 - r` of its row; nullopt draws no overlay.
/// \detail `r = spin_ns / weaponSpinup(w)` (clamped to [0, 1]) when `slot ==
///   snap.slots.current`, its weapon `w` has `weaponSpinup(w) > 0` (the chainguns) and `spin_ns <
///   weaponSpinup(w)` -- so 0 (fully grey) for a current chaingun at rest. nullopt for every
///   other case: a spun-up chaingun, a chaingun that is not current, every weapon without a
///   spin-up, and every draw (ordinary draws show nothing). Pure.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] std::optional<float> weaponRowReadiness(PlayerState const& snap, InventorySlot slot);

/// \brief How ready the arm is, for the grey overlay on the arm row; nullopt draws none.
/// \detail In order:
///   - `arm.item == k_weapon` and the arm slot not current: nullopt;
///   - `arm.item == k_weapon`, the arm slot current and its draw running (`switched_at` set and
///     `now - switched_at < k_robot_arm_draw_duration`): `(now - switched_at) /
///     k_robot_arm_draw_duration`;
///   - `arm.item == k_weapon`, the arm slot current and drawn: `weaponRowReadiness(snap,
///     InventorySlot::k_arm)`, so an arm-slot chaingun spinning up reads its spin fraction and
///     every weapon without a spin-up, or spun up, reads nullopt;
///   - any other item charging (`arm.charge_ns > 0`) with `armSpinupNs(arm.item) > 0` and
///     `charge_ns < armSpinupNs(arm.item)`: `charge_ns / armSpinupNs(arm.item)`;
///   - otherwise nullopt (idle, charged past the spin-up).
///   Every value clamped to [0, 1]. Pure.
/// \pre `now >= *snap.slots.switched_at` when set.
[[nodiscard]] std::optional<float> armRowReadiness(PlayerState const& snap, TickPoint now);

/// \brief `"<rounds>/<magazine>"` for a magazine weapon in `slot`, `""` for every other weapon.
///   Pure.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
[[nodiscard]] std::string weaponRowMagazineText(PlayerState const& snap, InventorySlot slot);

/// \brief The fill colour of the arm row's live pips for arm `item` (thrown weapon `arm_weapon`):
///   `k_grenade` the payload's own colour (`weapon::describe(weapon::payload(arm_weapon)).color`,
///   white `Color{255, 255, 255, 255}` when the payload has none); `k_weapon`
///   `weapon::color(k_railgun)`; `k_grapple` `weapon::color(k_grapple)`; every other item
///   (`k_protector_turret`, `k_marker_turret`, `k_flag`)
///   `weapon::color(weapon::k_default_arm_throw)`. `arm_weapon` is
///   read only for `k_grenade`. Pure.
/// \pre for `k_grenade`, `arm_weapon` is a valid `weapon::WeaponType`.
[[nodiscard]] Color armPipColor(ArmItem item, weapon::WeaponType arm_weapon);

/// \brief Where the energy bar marks "enough for k dashes": `k * dash_energy_cost / energy` of
///   `suit::describe(t)` for k = 1 .. floor(energy / dash_energy_cost), ascending.
/// \pre `t` is a valid suit (`< suit::SuitType::k_count`).
/// \detail Never empty (the suit table guarantees `0 < dash_energy_cost <= energy`); every value
///   in (0, 1]; the last is 1 exactly when `energy` is a multiple of the cost. Each value is
///   computed as `float(k * dash_energy_cost) / float(energy)`. Pure.
[[nodiscard]] std::vector<float> dashMarkerFractions(suit::SuitType t);

}  // namespace unbound::render
