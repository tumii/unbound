/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/impact_behaviors.hpp"
#include "unbound/common/weapon/payloads.hpp"
#include "unbound/common/weapon/slot.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"

namespace unbound {
inline namespace game {

/// \brief One of a suit's six inventory slots: the melee slot, four numbered weapon POSITIONS
///   (`k_weapon_1..4`, no size of their own -- capacity is a per-suit count,
///   `suit::describe(suit).capacity`), and the arm slot. Declaration order is the wire/array index
///   every `Loadout`/`PlayerState` inventory field uses. A suit exposes `suit::weaponPositionCount`
///   of the four positions, always the lowest ones. `k_arm`: the utility
///   arm as a weapon slot of its own (the railgun, or a small weapon the arm fires), occupied iff
///   the arm fires a weapon (`armItemForWeapon == ArmItem::k_weapon`) at runtime; never selected by
///   the numbered keys nor `defaultSpawnSlot` (see `nthWeaponSlot`).
enum class InventorySlot : std::uint8_t {
    k_melee,
    k_weapon_1,
    k_weapon_2,
    k_weapon_3,
    k_weapon_4,
    k_arm,
};

/// \brief Number of `InventorySlot` values -- the fixed width of every per-slot array
///   (`Loadout::weapons`, `AgentSpawn::loadout.weapons`/`slot_cooldown_remaining`).
inline constexpr std::size_t k_inventory_slot_count = 6;

/// \brief One `weapon::WeaponType` per inventory slot.
using SlotWeapons = std::array<weapon::WeaponType, k_inventory_slot_count>;

/// \brief `k_sword` in every slot -- the default of a fresh weapon array (`AgentLoadout::weapons`).
inline constexpr SlotWeapons k_all_melee_weapons = [] {
    SlotWeapons weapons{};
    weapons.fill(weapon::WeaponType::k_sword);
    return weapons;
}();

static_assert(
    [] {
        for (suit::SuitDescription const& d : suit::k_suits) {
            if (suit::weaponPositionCount(d.type) >
                static_cast<std::uint8_t>(InventorySlot::k_weapon_4)) {
                return false;
            }
        }
        return true;
    }(),
    "every suit's weapon positions fit the four k_weapon_n slots");

/// \brief Whether `suit` has inventory slot `s` at all.
/// \detail The melee slot and the arm slot are always present, on every suit. `k_weapon_n` (n in
///   1..4) is present iff `n <= suit::weaponPositionCount(suit)` -- the numbered positions are
///   always the lowest ones a suit exposes.
/// \pre `suit` is a valid suit (`suit < suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] constexpr bool suitHasSlot(suit::SuitType suit, InventorySlot s) {
    if (s == InventorySlot::k_melee || s == InventorySlot::k_arm) return true;
    return static_cast<std::uint8_t>(s) <= suit::weaponPositionCount(suit);
}

/// \brief The capacity rule over `weapons`' four positions (`k_weapon_1..4`; the melee and arm
///   entries are ignored, `k_none` is ignored). Side arms: their count is at most
///   `capacity.sidearm`; a side arm rides the side-arm carrier and no other. Small, medium and
///   large: for each class c from large down to small, the number of carried weapons whose own
///   category ranks >= c is at most the suit's own capacity summed over classes >= c. A
///   melee-category or arm-category weapon parked in a position always fails.
/// \pre Every entry of `weapons` is a valid `weapon::WeaponType`; `suit` is a valid suit (`suit <
/// suit::SuitType::k_count`, see suit::describe).
/// \detail Examples: heavy with two mediums and no large: 2 <= 1 + 1, one medium rides the large
///   carrier; three mediums: 3 <= 2 is false. Any suit with two side arms: false, whatever is free.
[[nodiscard]] constexpr bool capacityHolds(
    suit::SuitType suit, std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons) {
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    std::uint8_t n_sidearm = 0;
    std::uint8_t n_small = 0;
    std::uint8_t n_medium = 0;
    std::uint8_t n_large = 0;
    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    for (std::size_t i = first; i <= last; ++i) {
        weapon::WeaponType const w = weapons[i];
        if (w == weapon::WeaponType::k_none) continue;
        switch (weapon::describe(w).category) {
            case weapon::WeaponCategoryType::k_melee:
            default:  // melee, arm and none never sit in a numbered weapon slot
                return false;
            case weapon::WeaponCategoryType::k_side_arm:
                ++n_sidearm;
                break;
            case weapon::WeaponCategoryType::k_small:
                ++n_small;
                break;
            case weapon::WeaponCategoryType::k_medium:
                ++n_medium;
                break;
            case weapon::WeaponCategoryType::k_large:
                ++n_large;
                break;
        }
    }
    if (n_sidearm > cap.sidearm) return false;
    if (n_large > cap.large) return false;
    if (static_cast<std::uint8_t>(n_large + n_medium) > cap.large + cap.medium) return false;
    if (static_cast<std::uint8_t>(n_large + n_medium + n_small) >
        cap.large + cap.medium + cap.small) {
        return false;
    }
    return true;
}

/// \brief Whether a valid loadout can put a weapon of category `own` on a carrier of class
///   `carrier`, ignoring how many carriers a suit has.
/// \detail `own == k_side_arm`: only `carrier == k_side_arm`. `own == k_small`: `k_small`,
///   `k_medium`, `k_large` or `k_arm`. `own == k_medium`: `k_medium` or `k_large`.
///   `own == k_large`: `k_large`. False for every other `own` (`k_melee`, `k_arm`, `k_none`,
///   `k_count`) and for `carrier` of `k_none`, `k_melee` or `k_count`. Agrees with `carrierClass`
///   on every set `capacityHolds` accepts, and with `fitsArmSlot` on `k_side_arm`, `k_small`,
///   `k_medium` and `k_large` weapons. Pure, constexpr.
[[nodiscard]] constexpr bool carrierTakes(weapon::WeaponCategoryType carrier,
                                          weapon::WeaponCategoryType own) {
    using Category = weapon::WeaponCategoryType;
    switch (own) {
        case Category::k_side_arm:
            return carrier == Category::k_side_arm;
        case Category::k_small:
            return carrier == Category::k_small || carrier == Category::k_medium ||
                   carrier == Category::k_large || carrier == Category::k_arm;
        case Category::k_medium:
            return carrier == Category::k_medium || carrier == Category::k_large;
        case Category::k_large:
            return carrier == Category::k_large;
        default:
            return false;
    }
}

/// \brief Which of `suit`'s carriers holds the weapon in `slot`, named by the carrier's size
///   class: `k_melee` for an occupied `InventorySlot::k_melee`, `k_arm` for an occupied
///   `InventorySlot::k_arm`, `k_none` for an empty slot (`weapon::WeaponType::k_none`), and for an
///   occupied numbered position the class of the carrier assigned to it.
/// \pre `suit < suit::SuitType::k_count`; every entry of `weapons` a valid `weapon::WeaponType`.
/// \detail The suit has `describe(suit).capacity.sidearm/small/medium/large` carriers of each
///   class. The occupied positions `k_weapon_1..4` whose category is side arm, small, medium or
///   large are taken in order of category descending (large first), ties by position ascending;
///   each takes the smallest class `c >= its own category` (the `WeaponCategoryType` ranking of
///   `slotMeetsCapacity`) that still has a free carrier. A position that finds none, or whose
///   weapon has another category, gets its own category. Consequences: when `capacityHolds(suit,
///   weapons)`, every occupied position gets a class at least its own category and no class is
///   returned for more positions than its capacity; when every weapon's category has a carrier
///   of its own, the result is the weapon's own category; when `capacityHolds` holds, a side arm's
///   class is `k_side_arm`. Examples: heavy with `chaingun_m`, `disc_launcher_m` in positions 3
///   and 4 -> `k_medium` for position 3, `k_large` for position 4; medium with a pistol in
///   positions 1..3, a raw array `capacityHolds` rejects -> `k_side_arm`, `k_small`, `k_medium`.
///   Pure, constexpr.
[[nodiscard]] constexpr weapon::WeaponCategoryType carrierClass(suit::SuitType suit,
                                                                SlotWeapons const& weapons,
                                                                InventorySlot slot) {
    using Category = weapon::WeaponCategoryType;
    weapon::WeaponType const own_weapon = weapons[static_cast<std::size_t>(slot)];
    if (own_weapon == weapon::WeaponType::k_none) return Category::k_none;
    if (slot == InventorySlot::k_melee) return Category::k_melee;
    if (slot == InventorySlot::k_arm) return Category::k_arm;
    Category const own_category = weapon::category(own_weapon);
    auto const carried = [](Category c) {
        return c == Category::k_side_arm || c == Category::k_small || c == Category::k_medium ||
               c == Category::k_large;
    };
    if (!carried(own_category)) return own_category;
    suit::WeaponCapacity const& cap = suit::describe(suit).capacity;
    std::size_t const first_class = toUnderlying(Category::k_side_arm);
    std::array<std::uint8_t, 4> free_carriers = {cap.sidearm, cap.small, cap.medium, cap.large};
    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    for (std::size_t rank = toUnderlying(Category::k_large) + 1; rank-- > first_class;) {
        for (std::size_t i = first; i <= last; ++i) {
            weapon::WeaponType const w = weapons[i];
            if (w == weapon::WeaponType::k_none || toUnderlying(weapon::category(w)) != rank) {
                continue;
            }
            std::optional<Category> assigned;
            for (std::size_t c = rank; c <= toUnderlying(Category::k_large); ++c) {
                if (free_carriers[c - first_class] > 0) {
                    --free_carriers[c - first_class];
                    assigned = static_cast<Category>(c);
                    break;
                }
            }
            if (i == static_cast<std::size_t>(slot)) return assigned.value_or(own_category);
        }
    }
    return own_category;
}

/// \brief Divisor applied to the suit's `slot_switch_duration` for a switch to the slot the
///   side-arm carrier carries: 3, a third of the suit's switch (50 ms on every shipped suit).
inline constexpr std::int64_t k_sidearm_switch_divisor = 3;

/// \brief Granularity a shortened switch duration is rounded up to: 10 ms, one physics tick
///   (physics pins the equality with a static_assert; `k_physics_tick_ns` itself lives in physics).
inline constexpr NanosecondI64 k_slot_switch_granularity = 10'000'000 * ns;

/// \brief How long the utility arm's and the heavy's large arm's draw takes: a
///   switch TO the occupied arm slot or to the slot the large carrier carries. A whole multiple of
///   `k_slot_switch_granularity`.
inline constexpr NanosecondI64 k_robot_arm_draw_duration = 400'000'000 * ns;
static_assert(toNanos(k_robot_arm_draw_duration) % toNanos(k_slot_switch_granularity) == 0,
              "the robot-arm draw must be a whole number of switch granules");

/// \brief The time a switch TO `slot` takes. `carrierClass(suit, weapons, slot)` decides:
///   `k_side_arm` -> `suit::describe(suit).slot_switch_duration / k_sidearm_switch_divisor`
///   rounded up to a whole multiple of `k_slot_switch_granularity`; `k_arm`
///   (the occupied arm slot) and `k_large` (the heavy's large arm) -> `k_robot_arm_draw_duration`;
///   every other class (small, medium, melee, an empty slot) ->
///   `suit::describe(suit).slot_switch_duration`.
/// \detail The carrier decides, never the weapon's own category: the slot the side-arm carrier
///   carries is the fast one. The slot being switched away from plays no part (its put-away is
///   presentation only, animation/weapon_progress.hpp `slotStowProgress`). Always > 0 (every suit's
///   duration is > 0). Pure, constexpr.
/// \pre `suit` is a valid suit::SuitType; `slot` < `k_inventory_slot_count`.
[[nodiscard]] constexpr NanosecondI64 slotSwitchDuration(suit::SuitType suit,
                                                         SlotWeapons const& weapons,
                                                         InventorySlot slot) {
    NanosecondI64 const full = suit::describe(suit).slot_switch_duration;
    weapon::WeaponCategoryType const carrier = carrierClass(suit, weapons, slot);
    if (carrier == weapon::WeaponCategoryType::k_arm ||
        carrier == weapon::WeaponCategoryType::k_large) {
        return k_robot_arm_draw_duration;
    }
    if (carrier != weapon::WeaponCategoryType::k_side_arm) return full;
    std::int64_t const step_ns = toNanos(k_slot_switch_granularity) * k_sidearm_switch_divisor;
    return (toNanos(full) + step_ns - 1) / step_ns * k_slot_switch_granularity;
}

/// \brief A player's suit plus what sits in each of its six inventory slots
///   (`weapon::WeaponType::k_none` = empty). The sixth, `InventorySlot::k_arm`, holds the arm's own
///   weapon: one arm weapon per combination (a grenade or mine of one behavior x payload, the
///   grapple, the protector), the railgun, or a small weapon the arm fires;
///   an empty arm slot throws the default grenade (`weapon::k_default_arm_throw`). The one source
///   of truth for "what can this player fire" -- `PlayerState` derives its
///   `weapons`/`arm_weapon`/`arm_item` from it at spawn (`armWeapon`, `armItemForWeapon`), the wire
///   carries it in `SpawnRequestData`, and the loadout screen is the only place a player edits one.
struct Loadout {
    suit::SuitType suit = suit::SuitType::k_light;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons = k_all_melee_weapons;
};

/// \brief Whether `t` may sit in the arm slot: an arm item (throwable, grapple, protector,
///   marker), the railgun, or a small-category weapon. Never a side arm, a medium or large weapon,
///   `k_none` or `weapon::WeaponType::k_flag_throw`.
/// \todo ISSUE 26-09-16-10 Protector turret chaingun damage and arm_only small-category check
[[nodiscard]] constexpr bool fitsArmSlot(weapon::WeaponType t) {
    if (t == weapon::WeaponType::k_flag_throw) return false;
    if (weapon::isArmItemWeapon(t) || weapon::isArmOnly(t)) return true;
    return weapon::category(t) == weapon::WeaponCategoryType::k_small;
}

/// \brief The weapon the arm of `loadout` holds: its arm slot, or `weapon::k_default_arm_throw` for
/// an
///   empty one.
[[nodiscard]] constexpr weapon::WeaponType armWeapon(Loadout const& loadout) {
    weapon::WeaponType const w = loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    return w != weapon::WeaponType::k_none ? w : weapon::k_default_arm_throw;
}

/// \brief What the arm does with `w`: throw it (a grenade or mine), place a protector or a marker
///   turret, cast the grapple, or fire it as a weapon (the railgun, a small weapon).
[[nodiscard]] constexpr ArmItem armItemForWeapon(weapon::WeaponType w) {
    if (weapon::isArmThrowable(w)) return ArmItem::k_grenade;
    if (w == weapon::WeaponType::k_protector) return ArmItem::k_protector_turret;
    if (w == weapon::WeaponType::k_marker) return ArmItem::k_marker_turret;
    if (w == weapon::WeaponType::k_grapple) return ArmItem::k_grapple;
    return ArmItem::k_weapon;
}

/// \brief `armItemForWeapon(armWeapon(loadout))`.
[[nodiscard]] constexpr ArmItem armItem(Loadout const& loadout) {
    return armItemForWeapon(armWeapon(loadout));
}

}  // namespace game

// `detail` sits in `unbound` itself, outside the inline namespace `game`: a `detail` nested in
// the inline namespace would be found beside `unbound::detail` (common/angle.hpp,
// common/vec3.hpp) and make every `detail::` name ambiguous.
namespace detail {

/// \brief How many distinct values `field` takes over the arm throwables of `weapon::k_weapons`.
template <typename T>
[[nodiscard]] consteval std::size_t armThrowDistinctCount(T (*field)(weapon::WeaponType)) {
    std::array<T, weapon::k_weapons.size()> seen{};
    std::size_t count = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!weapon::isArmThrowable(d.type)) continue;
        T const value = field(d.type);
        if (std::find(seen.begin(), seen.begin() + count, value) == seen.begin() + count) {
            seen[count++] = value;
        }
    }
    return count;
}

/// \brief The distinct values `field` takes over the arm throwables, in `weapon::k_weapons` order
///   of first appearance.
/// \pre `N == armThrowDistinctCount(field)`.
template <typename T, std::size_t N>
[[nodiscard]] consteval std::array<T, N> armThrowDistinct(T (*field)(weapon::WeaponType)) {
    std::array<T, N> out{};
    std::size_t count = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!weapon::isArmThrowable(d.type)) continue;
        T const value = field(d.type);
        if (std::find(out.begin(), out.begin() + count, value) == out.begin() + count) {
            out[count++] = value;
        }
    }
    return out;
}

inline constexpr auto k_arm_throw_behaviors =
    armThrowDistinct<weapon::ImpactBehavior, armThrowDistinctCount(&weapon::behavior)>(
        &weapon::behavior);
inline constexpr auto k_arm_throw_payloads =
    armThrowDistinct<weapon::PayloadType, armThrowDistinctCount(&weapon::payload)>(
        &weapon::payload);

}  // namespace detail

inline namespace game {

/// \brief The distinct behaviors of the arm throwables (`weapon::isArmThrowable`), in
///   `weapon::k_weapons` order of first appearance -- the loadout screen's chassis options
///   (today impact, bouncy, sticky, hover, placed).
[[nodiscard]] constexpr std::span<weapon::ImpactBehavior const> armThrowBehaviors() {
    return detail::k_arm_throw_behaviors;
}

/// \brief The distinct payloads of the arm throwables, in `weapon::k_weapons` order of first
///   appearance -- the loadout screen's payload options: explosive, impulse, shock, rubber, in that
///   order.
[[nodiscard]] constexpr std::span<weapon::PayloadType const> armThrowPayloads() {
    return detail::k_arm_throw_payloads;
}

static_assert(
    [] {
        for (weapon::ImpactBehavior const b : detail::k_arm_throw_behaviors) {
            for (weapon::PayloadType const p : detail::k_arm_throw_payloads) {
                if (weapon::armThrowWeapon(b, p) == weapon::WeaponType::k_none) return false;
            }
        }
        return true;
    }(),
    "every arm throwable behavior x payload has a throwable");

/// \brief The arm throwable named by a behavior name and a payload name (`weapon::name` of each,
///   e.g. "sticky", "shock"): a name that is no arm throwable's behavior reads as `k_bouncy`, a
///   name that is no arm throwable's payload as `k_explosive`, each independently.
/// \detail What the `loadouts` config fields (`loadout_N_grenade_chassis`,
///   `loadout_N_grenade_payload`) and the scene viewer's `--grenade b:p` read back. An unknown
///   name, an empty one, or the name of a behavior/payload no throwable has ("none", "kinetic")
///   all fall back the same way; both unknown give `weapon::k_default_arm_throw`. Never `k_none`:
///   every behavior x payload of `armThrowBehaviors()` x `armThrowPayloads()` has a throwable.
[[nodiscard]] constexpr weapon::WeaponType armThrowFromNames(std::string_view behavior,
                                                             std::string_view payload) {
    std::optional<weapon::ImpactBehavior> const b = weapon::impactBehaviorFromName(behavior);
    std::optional<weapon::PayloadType> const p = weapon::payloadFromName(payload);
    std::span<weapon::ImpactBehavior const> const behaviors = armThrowBehaviors();
    std::span<weapon::PayloadType const> const payloads = armThrowPayloads();
    bool const known_behavior =
        b.has_value() && std::find(behaviors.begin(), behaviors.end(), *b) != behaviors.end();
    bool const known_payload =
        p.has_value() && std::find(payloads.begin(), payloads.end(), *p) != payloads.end();
    return weapon::armThrowWeapon(known_behavior ? *b : weapon::ImpactBehavior::k_bouncy,
                                  known_payload ? *p : weapon::PayloadType::k_explosive);
}

/// \brief The arm weapon a loadout screen's separate choices name: the throwable of `behavior` x
///   `payload` for `k_grenade` (`weapon::k_default_arm_throw` if no throwable has that pair), the
///   protector/marker/grapple for theirs, `fired` for `k_weapon` (`k_railgun` if `fired` is
///   `k_none`, an arm item or does not fit the arm slot, so a side arm reads as `k_railgun`);
///   `weapon::k_default_arm_throw` for anything else (the flag).
[[nodiscard]] constexpr weapon::WeaponType armWeaponForChoices(ArmItem item,
                                                               weapon::ImpactBehavior behavior,
                                                               weapon::PayloadType payload,
                                                               weapon::WeaponType fired) {
    switch (item) {
        case ArmItem::k_grenade: {
            weapon::WeaponType const w = weapon::armThrowWeapon(behavior, payload);
            return w != weapon::WeaponType::k_none ? w : weapon::k_default_arm_throw;
        }
        case ArmItem::k_protector_turret:
            return weapon::WeaponType::k_protector;
        case ArmItem::k_marker_turret:
            return weapon::WeaponType::k_marker;
        case ArmItem::k_grapple:
            return weapon::WeaponType::k_grapple;
        case ArmItem::k_weapon:
            // anything the arm cannot fire (nothing, an arm item, a weapon too big for the arm)
            // falls back to the railgun
            return fired != weapon::WeaponType::k_none && !weapon::isArmItemWeapon(fired) &&
                           fitsArmSlot(fired)
                       ? fired
                       : weapon::WeaponType::k_railgun;
        default:
            return weapon::k_default_arm_throw;
    }
}

/// \brief `weapons[k_arm]` of `loadout` from those choices (see `armWeaponForChoices`) -- the
///   loadout screen's and config's one write path to the arm.
/// \detail The default grenade (`weapon::k_default_arm_throw`) is stored as an empty arm slot, its
///   canonical form.
constexpr void setArmChoices(Loadout& loadout, ArmItem item, weapon::ImpactBehavior behavior,
                             weapon::PayloadType payload, weapon::WeaponType fired) {
    weapon::WeaponType const w = armWeaponForChoices(item, behavior, payload, fired);
    loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        w == weapon::k_default_arm_throw ? weapon::WeaponType::k_none : w;
}

/// \brief Switches the arm of `loadout` to `item` (`setArmChoices`), keeping its throwable choice
///   -- the behavior and payload of the arm weapon if it is a throwable, `k_bouncy`/`k_explosive`
///   otherwise -- and its fired weapon (the arm weapon while the arm fires one, `k_none`
///   otherwise).
constexpr void setArmItem(Loadout& loadout, ArmItem item) {
    weapon::WeaponType const current = armWeapon(loadout);
    bool const throwable = weapon::isArmThrowable(current);
    weapon::WeaponType const fired =
        armItem(loadout) == ArmItem::k_weapon ? current : weapon::WeaponType::k_none;
    setArmChoices(loadout, item,
                  throwable ? weapon::behavior(current) : weapon::ImpactBehavior::k_bouncy,
                  throwable ? weapon::payload(current) : weapon::PayloadType::k_explosive, fired);
}

/// \brief Arms `loadout` with `throwable` (the default grenade as an empty arm slot, see
///   `setArmChoices`).
/// \pre `weapon::isArmThrowable(throwable)`.
constexpr void setGrenade(Loadout& loadout, weapon::WeaponType throwable) {
    setArmChoices(loadout, ArmItem::k_grenade, weapon::behavior(throwable),
                  weapon::payload(throwable), weapon::WeaponType::k_none);
}

/// \brief Whether putting `t` into `slot` of `loadout` keeps the per-slot rules (`suit` has
///   `slot`; `k_none` always fits a slot the suit has; the arm slot takes exactly what
///   `fitsArmSlot` allows -- a placed turret (protector, marker) only on a suit whose
///   `armCapacity` for it is at least 1; an arm item or the railgun never fits any
///   other slot; a melee-category weapon only in `k_melee`) and, for the four numbered positions,
///   `capacityHolds` once `t` is placed there -- the loadout screen's live option filter.
/// \pre `loadout.weapons`' entries and `t` are valid `weapon::WeaponType`s; `loadout.suit` is a
///   valid suit (`< suit::SuitType::k_count`, see suit::describe).
/// \detail A slot the suit lacks never fits anything, not even `k_none` -- the caller (the
///   loadout screen) never draws a combo for such a slot in the first place, so this only matters
///   to a direct caller.
[[nodiscard]] constexpr bool weaponFitsLoadout(Loadout const& loadout, InventorySlot slot,
                                               weapon::WeaponType t) {
    if (!suitHasSlot(loadout.suit, slot)) return false;
    if (t == weapon::WeaponType::k_none) return true;
    if (slot == InventorySlot::k_arm) {
        if (!fitsArmSlot(t)) return false;
        return armCapacity(loadout.suit, armItemForWeapon(t)) >= 1;
    }
    if (weapon::isArmItemWeapon(t) || weapon::isArmOnly(t)) return false;
    weapon::WeaponDescription const& spec = weapon::describe(t);
    if (slot == InventorySlot::k_melee) return spec.category == weapon::WeaponCategoryType::k_melee;
    if (spec.category == weapon::WeaponCategoryType::k_melee) return false;
    std::array<weapon::WeaponType, k_inventory_slot_count> trial = loadout.weapons;
    trial[static_cast<std::size_t>(slot)] = t;
    return capacityHolds(loadout.suit, trial);
}

/// \brief The server's admission rule for a loadout: whether `loadout` may be spawned as-is.
/// \detail True iff, for every slot `i`: the weapon byte is a valid `weapon::WeaponType`; a slot
///   the suit lacks is empty; and a non-empty slot passes `weaponFitsLoadout`'s per-slot rules
///   (the arm slot `fitsArmSlot` plus a placed turret's `armCapacity >= 1`; an arm item or the
///   railgun in no other slot; the melee slot melee-category). Once every slot passes,
///   `capacityHolds(loadout.suit, loadout.weapons)` must hold across the four numbered positions,
///   and the melee slot must not be empty. An empty arm slot is valid (the default grenade). Pure.
/// \pre `loadout.suit` is a valid suit (`< suit::SuitType::k_count`, see suit::describe); an
///   untrusted suit byte is range-checked by the wire decoder first.
[[nodiscard]] constexpr bool validateLoadout(Loadout const& loadout) {
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        weapon::WeaponType const w = loadout.weapons[i];
        if (static_cast<std::size_t>(w) >= toUnderlying(weapon::WeaponType::k_count)) return false;
        if (!suitHasSlot(loadout.suit, slot)) {
            if (w != weapon::WeaponType::k_none) return false;
            continue;
        }
        if (w == weapon::WeaponType::k_none) continue;
        if (slot == InventorySlot::k_arm) {
            if (!fitsArmSlot(w)) return false;
            if (armCapacity(loadout.suit, armItemForWeapon(w)) < 1) return false;
            continue;
        }
        if (weapon::isArmItemWeapon(w) || weapon::isArmOnly(w)) return false;
        if (slot == InventorySlot::k_melee &&
            weapon::category(w) != weapon::WeaponCategoryType::k_melee) {
            return false;
        }
    }
    if (!capacityHolds(loadout.suit, loadout.weapons)) return false;
    return loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] !=
           weapon::WeaponType::k_none;
}

/// \brief Repairs `loadout` so `validateLoadout` holds on the result. Pure.
/// \detail Per slot: an out-of-range weapon byte, a weapon in a slot the suit lacks, anything in
///   the arm slot `fitsArmSlot` rejects (or a placed turret whose `armCapacity` on the suit is 0:
///   the protector below the heavy), an arm item or the railgun outside the arm
///   slot, or a non-melee weapon in the melee slot becomes `k_none` (an emptied arm slot throws the
///   default grenade, which is also canonically stored as an empty arm slot). After every slot is
///   fixed, an empty melee slot (always present -- every suit has it) becomes `k_sword`. Then the
///   four numbered positions (`k_weapon_1..4`) are walked in order, greedily: each position's
///   weapon is kept only if `capacityHolds(loadout.suit, weapons)` still holds with every earlier
///   position's own (already-decided) contents and this one's -- so the FIRST weapon that would
///   push a class over capacity survives and every later one that would is cleared to `k_none`
///   (deterministic, left to right).
/// \pre `loadout.suit` is a valid suit (`< suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] constexpr Loadout sanitizeLoadout(Loadout const& loadout) {
    Loadout result = loadout;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        auto const slot = static_cast<InventorySlot>(i);
        weapon::WeaponType& w = result.weapons[i];
        if (static_cast<std::size_t>(w) >= toUnderlying(weapon::WeaponType::k_count) ||
            !suitHasSlot(result.suit, slot)) {
            w = weapon::WeaponType::k_none;
            continue;
        }
        if (w == weapon::WeaponType::k_none) continue;
        if (slot == InventorySlot::k_arm) {
            // the default grenade's canonical form is an empty arm slot
            if (!fitsArmSlot(w) || armCapacity(result.suit, armItemForWeapon(w)) < 1 ||
                w == weapon::k_default_arm_throw) {
                w = weapon::WeaponType::k_none;
            }
            continue;
        }
        if (weapon::isArmItemWeapon(w) || weapon::isArmOnly(w)) {
            w = weapon::WeaponType::k_none;
            continue;
        }
        if (slot == InventorySlot::k_melee &&
            weapon::category(w) != weapon::WeaponCategoryType::k_melee) {
            w = weapon::WeaponType::k_none;
        }
    }
    std::size_t const melee_index = static_cast<std::size_t>(InventorySlot::k_melee);
    if (result.weapons[melee_index] == weapon::WeaponType::k_none) {
        result.weapons[melee_index] = weapon::WeaponType::k_sword;
    }

    std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
    std::array<weapon::WeaponType, k_inventory_slot_count> trial = result.weapons;
    for (std::size_t i = first; i <= last; ++i) trial[i] = weapon::WeaponType::k_none;
    for (std::size_t i = first; i <= last; ++i) {
        trial[i] = result.weapons[i];
        if (!capacityHolds(result.suit, trial)) {
            trial[i] = weapon::WeaponType::k_none;
            result.weapons[i] = weapon::WeaponType::k_none;
        }
    }

    return result;
}

/// \brief The inventory index of the n-th OCCUPIED non-melee, non-arm slot (1-based) of
///   `weapons`, in `InventorySlot` order (`k_weapon_1..4`), skipping `k_none`.
/// \pre None; every input is answered.
/// \detail Returns nullopt when `n == 0`, `n > 4`, or fewer than `n` such slots are occupied. The
///   melee slot (index 0) and the arm slot (`InventorySlot::k_arm` -- F
///   alone selects it, never a numbered key) are never counted and never returned. Pure,
///   constexpr.
[[nodiscard]] constexpr std::optional<std::uint8_t> nthWeaponSlot(
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons, std::uint8_t n) {
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    if (n == 0 || n > arm_index - 1) return std::nullopt;
    std::uint8_t occupied_seen = 0;
    for (std::size_t i = 1; i < arm_index; ++i) {
        if (weapons[i] == weapon::WeaponType::k_none) continue;
        ++occupied_seen;
        if (occupied_seen == n) return static_cast<std::uint8_t>(i);
    }
    return std::nullopt;
}

/// \brief The rank of `slot` among the OCCUPIED non-melee, non-arm slots of `weapons` (1-based):
///   the `n` with `nthWeaponSlot(weapons, n) == slot`, so the numbered key `n` selects it.
/// \pre `static_cast<std::size_t>(slot) < k_inventory_slot_count`.
/// \detail nullopt for the melee slot, the arm slot and an empty slot. Pure, constexpr.
[[nodiscard]] constexpr std::optional<std::uint8_t> weaponSlotRank(
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons, InventorySlot slot) {
    auto const target = static_cast<std::uint8_t>(slot);
    for (std::uint8_t n = 1;; ++n) {
        std::optional<std::uint8_t> const at = nthWeaponSlot(weapons, n);
        if (!at.has_value()) return std::nullopt;
        if (*at == target) return n;
    }
}

/// \brief The inventory slot a fresh spawn should have equipped: among `weapons`' OCCUPIED
///   non-melee, non-arm positions, the one whose weapon's own catalogue category
///   (`weapon::describe(...).category`, the sidearm < small < medium < large ladder `slot.hpp`'s
///   `weapon::WeaponCategoryType` declares) ranks highest.
/// \pre None; every input is answered, including an all-empty-non-melee loadout.
/// \detail A tie (two occupied positions whose weapons share a category, e.g. two small-category
///   weapons in a heavy suit's `k_weapon_1`/`k_weapon_2`) resolves to the HIGHER slot
///   index. Falls back to the melee slot (`InventorySlot::k_melee`) when no non-melee, non-arm
///   position is occupied -- the arm slot (`InventorySlot::k_arm`) is never returned, even when
///   it is the loadout's only occupied non-melee slot (it is not the spawn
///   default). Pure, constexpr.
[[nodiscard]] constexpr std::uint8_t defaultSpawnSlot(
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons) {
    std::uint8_t best_index = static_cast<std::uint8_t>(InventorySlot::k_melee);
    std::optional<weapon::WeaponCategoryType> best_category;
    std::size_t const arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    for (std::size_t i = 1; i < arm_index; ++i) {
        weapon::WeaponType const w = weapons[i];
        if (w == weapon::WeaponType::k_none) continue;
        // an arm item ranks lowest, like the melee category it replaced as the former arm-throw
        // row's filler (the arm category itself sits outside the size ranking)
        weapon::WeaponCategoryType const category =
            weapon::describe(w).category == weapon::WeaponCategoryType::k_arm
                ? weapon::WeaponCategoryType::k_melee
                : weapon::describe(w).category;
        if (!best_category.has_value() ||
            static_cast<int>(category) >= static_cast<int>(*best_category)) {
            best_category = category;
            best_index = static_cast<std::uint8_t>(i);
        }
    }
    return best_index;
}

/// \brief The loadout a suit spawns with when the player has chosen none of its own.
/// \detail light: {sword, pistol, disc_launcher_s, none, none, none}; medium: {sword, pistol,
///   chaingun_s, disc_launcher_m, none, none}; heavy: {sword, shotgun, chaingun_s,
///   disc_launcher_m, mortar, none} -- the arm slot (sixth entry) is always `k_none` (the default
///   grenade). Every one of the three always satisfies
///   `validateLoadout` (and, in particular, `capacityHolds`). `k_count` gets the light loadout.
[[nodiscard]] constexpr Loadout defaultLoadout(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return Loadout{suit::SuitType::k_light,
                           {weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
                            weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_none,
                            weapon::WeaponType::k_none, weapon::WeaponType::k_none}};
        case suit::SuitType::k_medium:
            return Loadout{suit::SuitType::k_medium,
                           {weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
                            weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_disc_launcher_m,
                            weapon::WeaponType::k_none, weapon::WeaponType::k_none}};
        case suit::SuitType::k_heavy:
            return Loadout{suit::SuitType::k_heavy,
                           {weapon::WeaponType::k_sword, weapon::WeaponType::k_shotgun,
                            weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_disc_launcher_m,
                            weapon::WeaponType::k_mortar, weapon::WeaponType::k_none}};
        case suit::SuitType::k_count:
            break;
    }
    return Loadout{suit::SuitType::k_light,
                   {weapon::WeaponType::k_sword, weapon::WeaponType::k_pistol,
                    weapon::WeaponType::k_disc_launcher_s, weapon::WeaponType::k_none,
                    weapon::WeaponType::k_none, weapon::WeaponType::k_none}};
}

}  // namespace game
}  // namespace unbound
