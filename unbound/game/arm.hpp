/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string_view>

#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/grapple.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"

namespace unbound {
inline namespace game {

/// \brief Time the suit's arm (weapon.hpp's ArmThrow) needs to spin up before a throw can
///   launch.
inline constexpr NanosecondI64 k_arm_spinup_ns = 500'000'000 * ns;  // 0.5s

/// \brief Time to refill one missing grenade in the pouch, sequential -- see refillPouch's
///   per-tick refill rule (physics/arm_step.hpp): n missing grenades take n * this.
inline constexpr NanosecondI64 k_grenade_reload_ns = 10'000'000'000 * ns;  // 10s

/// \brief Refill time of one railgun pouch shot (`ArmItem::k_weapon`).
inline constexpr NanosecondI64 k_railgun_reload_ns = 30'000'000'000 * ns;  // 30s

/// \brief Throw swing (windup pose -> release) and return (release -> idle) durations after a
///   launch; their sum must stay below `weapon::describe(an arm throwable).cooldown` (the arm's own
///   reload) so the arm is idle again before the next commit can start -- pinned by the
///   static_assert below rather than derived from any one hardcoded reload figure, since that
///   reload is itself tuned independently.
inline constexpr NanosecondI64 k_arm_throw_swing_ns = 60'000'000 * ns;
inline constexpr NanosecondI64 k_arm_throw_return_ns = 200'000'000 * ns;
static_assert(k_arm_throw_swing_ns + k_arm_throw_return_ns <
                  weapon::describe(weapon::k_default_arm_throw).cooldown,
              "the throw+return cycle must finish inside one arm reload");

static_assert(
    extension<weapon::Protector>(weapon::WeaponType::k_protector)->pouch_reload ==
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->grenade_slots_per_unit *
            k_grenade_reload_ns,
    "the protector refills once per grenade slot it occupies");
static_assert(extension<weapon::Marker>(weapon::WeaponType::k_marker)->pouch_reload ==
                  extension<weapon::Marker>(weapon::WeaponType::k_marker)->grenade_slots_per_unit *
                      k_grenade_reload_ns,
              "the marker refills once per grenade slot it occupies");

/// \brief The display name for `item`, for HUD text that names what the arm currently holds --
///   `weapon::describe(weapon::k_default_arm_throw).display_name` ("Arm") names the throw
///   mechanism, not the item, so it is looked up separately here (`ArmItem` carries no catalogue
///   row of its own).
[[nodiscard]] constexpr std::string_view armItemName(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return "Grenade";
        case ArmItem::k_protector_turret:
            return "Protector";
        case ArmItem::k_marker_turret:
            return "Marker";
        case ArmItem::k_weapon:
            return "Arm weapon";
        case ArmItem::k_grapple:
            return "Grapple";
        case ArmItem::k_flag:
            return "Flag";
    }
    return "Grenade";
}

/// \brief How many of `item` a `suit` carries when full: `suit::describe(suit).grenades` for
///   `k_grenade` (3/4/5), `k_weapon` and `k_grapple` (railgun/grapple carry 3/4/5 shots,
///   the same pouch-sized ladder as grenades); for a placed turret (`k_protector_turret`,
///   `k_marker_turret`) `suit::describe(suit).grenades / grenade_slots_per_unit` of its extension
///   (`weapon::Protector`, `weapon::Marker`), rounded down (marker 1/2/2, protector 0/0/1 for
///   light/medium/heavy; deployables cost grenade slots per unit); 1 for
///   `k_flag` (a carrier holds exactly one flag).
/// \pre `suit` is a valid suit (`suit < suit::SuitType::k_count`, see suit::describe).
[[nodiscard]] constexpr std::uint8_t armCapacity(suit::SuitType suit, ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return suit::describe(suit).grenades;
        case ArmItem::k_protector_turret:
            return suit::describe(suit).grenades /
                   extension<weapon::Protector>(weapon::WeaponType::k_protector)
                       ->grenade_slots_per_unit;
        case ArmItem::k_marker_turret:
            return suit::describe(suit).grenades /
                   extension<weapon::Marker>(weapon::WeaponType::k_marker)->grenade_slots_per_unit;
        case ArmItem::k_weapon:
            return suit::describe(suit).grenades;
        case ArmItem::k_grapple:
            return suit::describe(suit).grenades;
        case ArmItem::k_flag:
            return 1;
    }
    return suit::describe(suit).grenades;
}

/// \brief The refill time of one `item`: `k_grenade_reload_ns` (10 s) for a grenade,
///   `weapon::Protector::pouch_reload` (50 s) for the protector, `weapon::Marker::pouch_reload`
///   (20 s) for the marker, `k_railgun_reload_ns` (30 s) for
///   the arm weapon's pouch, `weapon::Grapple::pouch_reload` (30 s) for the grapple's pouch,
///   `k_grenade_reload_ns` for `k_flag` (unread: `armCapacity`/`arm.items_ready` are both 1 for the
///   whole time the arm holds the flag, so the refill rule never fires -- documented rather than
///   left undefined).
[[nodiscard]] constexpr NanosecondI64 armReloadNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
            return k_grenade_reload_ns;
        case ArmItem::k_protector_turret:
            return extension<weapon::Protector>(weapon::WeaponType::k_protector)->pouch_reload;
        case ArmItem::k_marker_turret:
            return extension<weapon::Marker>(weapon::WeaponType::k_marker)->pouch_reload;
        case ArmItem::k_weapon:
            return k_railgun_reload_ns;
        case ArmItem::k_grapple:
            return extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->pouch_reload;
        case ArmItem::k_flag:
            return k_grenade_reload_ns;
    }
    return k_grenade_reload_ns;
}

/// \brief Spin-up before the arm launches `item`: `k_arm_spinup_ns` (0.5s) for a grenade, the
///   protector, the marker, the flag and the grapple
///   (the grapple deploys over 0.5 s; a shorter tap launches when the charge reaches it); 0 for
///   `k_weapon` (fires through the hand-weapon path, not `stepArm`, so this value is unread for it;
///   its deploy is the arm slot's draw, `k_robot_arm_draw_duration`). Pure, constexpr.
[[nodiscard]] constexpr NanosecondI64 armSpinupNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
        case ArmItem::k_protector_turret:
        case ArmItem::k_marker_turret:
        case ArmItem::k_flag:
        case ArmItem::k_grapple:
            return k_arm_spinup_ns;
        case ArmItem::k_weapon:
            return 0 * ns;
    }
    return k_arm_spinup_ns;
}

/// \brief The arm's own reload after launching `item`: `weapon::describe(an arm
/// throwable).cooldown`
///   for a grenade, the protector or the marker,
///   `weapon::describe(weapon::WeaponType::k_flag_throw).cooldown` for the flag,
///   `weapon::describe(weapon::WeaponType::k_grapple).cooldown` (1.5s) for the
///   grapple, 0 for `k_weapon` (the arm weapon reloads through
///   `AgentLive::slots.cooldown_remaining[k_arm]` like any other weapon slot, not this value --
///   unread for it, documented rather than left undefined).
[[nodiscard]] constexpr NanosecondI64 armFireCooldownNs(ArmItem item) {
    switch (item) {
        case ArmItem::k_grenade:
        case ArmItem::k_protector_turret:
        case ArmItem::k_marker_turret:
            return weapon::describe(weapon::k_default_arm_throw).cooldown;
        case ArmItem::k_flag:
            return weapon::describe(weapon::WeaponType::k_flag_throw).cooldown;
        case ArmItem::k_grapple:
            return weapon::describe(weapon::WeaponType::k_grapple).cooldown;
        case ArmItem::k_weapon:
            return 0 * ns;
    }
    return weapon::describe(weapon::k_default_arm_throw).cooldown;
}

/// \brief Whether launching `item` is driven by the throw key (`PlayerInputState::throw_held`)
///   through `stepArm`: false for `k_weapon` (F instead selects `InventorySlot::k_arm`, and fire
///   fires it through the ordinary weapon-slot path), true for every other item (grenade,
///   protector, marker, grapple, flag).
[[nodiscard]] constexpr bool armUsesThrowKey(ArmItem item) { return item != ArmItem::k_weapon; }

/// \brief True when launching `item` with `arm_weapon` places a deployable instead of throwing:
///   `item == k_protector_turret` or `item == k_marker_turret` (whatever `arm_weapon` is), or
///   `item == k_grenade` with an arm
///   throwable (`weapon::isArmThrowable`) whose behavior is `k_placed` (a ground mine); false for
///   `k_flag` and every other combination (`stepWorld`'s throw loop branches on `k_flag` before
///   this is ever consulted, so that case is belt-and-braces).
[[nodiscard]] constexpr bool armPlaces(ArmItem item, weapon::WeaponType arm_weapon) {
    if (item == ArmItem::k_protector_turret || item == ArmItem::k_marker_turret) return true;
    return item == ArmItem::k_grenade && weapon::isArmThrowable(arm_weapon) &&
           weapon::behavior(arm_weapon) == weapon::ImpactBehavior::k_placed;
}

/// \brief The deployable a placing arm puts down: `k_protector_turret` -> protector turret,
///   `k_marker_turret` -> marker turret, every other item -> `k_mine`.
/// \pre `armPlaces(item, arm_weapon)` for the loadout's arm weapon (meaningless otherwise).
[[nodiscard]] constexpr DeployableKind armPlacedKind(ArmItem item) {
    switch (item) {
        case ArmItem::k_protector_turret:
            return DeployableKind::k_protector_turret;
        case ArmItem::k_marker_turret:
            return DeployableKind::k_marker_turret;
        case ArmItem::k_grenade:
        case ArmItem::k_weapon:
        case ArmItem::k_grapple:
        case ArmItem::k_flag:
            break;
    }
    return DeployableKind::k_mine;
}

/// \brief True when `item == k_grenade` and `arm_weapon`'s behavior is `k_hover` (a mine that
///   settles mid-air/on contact) or `k_placed` (a ground mine, placed directly) -- either way the
///   pouch's items become `DeployableKind::k_mine` deployables that outlive their own throw,
///   unlike every other throwable. False for every other `item`,
///   `k_flag` included.
[[nodiscard]] constexpr bool armCarriesMines(ArmItem item, weapon::WeaponType arm_weapon) {
    return item == ArmItem::k_grenade &&
           (weapon::behavior(arm_weapon) == weapon::ImpactBehavior::k_hover ||
            weapon::behavior(arm_weapon) == weapon::ImpactBehavior::k_placed);
}

/// \brief An arm pouch: how many items are ready and the running refill's remaining time.
/// \todo ISSUE 26-09-29-14 Pouch Doxygen, test gaps and ArmPouch placement
struct ArmPouch {
    std::uint8_t items_ready = 0;
    NanosecondI64 refill_remaining = 0 * ns;
    constexpr bool operator==(ArmPouch const&) const = default;
};

/// \brief The pouch a respawn starts with: `last` (the pouch of the agent's last live tick) aged
///   by `dead_for` under a continuous refill rule for item `new_item` on suit `suit`, then
///   clamped to `armCapacity(suit, new_item)`.
/// \detail With `cap = armCapacity(suit, new_item)`, `r = armReloadNs(new_item)`, `n =
///   min(last.items_ready, cap)`, `left = last.refill_remaining` if `n < cap` else 0: if `n ==
///   cap` the result is `{cap, 0}`. Otherwise time `dead_for` first finishes the running refill
///   (`left`, or a fresh `r` when `left == 0`), then whole refills of `r` each, one item per
///   finished refill, until `cap`; the result's `refill_remaining` is what is left of the refill
///   running at the end (0 when full). So `dead_for < left` gives `{n, left - dead_for}` (no item
///   added, even 1 ns short of the finish); `dead_for == left` gives `{n + 1, r}` (or `{cap, 0}`
///   when `n + 1 == cap`). A running `left` longer than `r` (a refill carried over from an item
///   with a longer reload) still has to finish first. `r <= 0` (an item without reload) gives
///   `{cap, 0}`. Unlike `refillPouch`, which spends one tick starting each refill before the
///   countdown begins, no tick is spent starting a refill here, so a dead refill of an item
///   completes about one tick sooner than the same refill live. Pure, integer arithmetic on ns.
/// \pre `dead_for >= 0`; `suit` valid.
[[nodiscard]] constexpr ArmPouch carriedArmPouch(ArmPouch last, NanosecondI64 dead_for,
                                                 suit::SuitType suit, ArmItem new_item) {
    std::uint8_t const cap = armCapacity(suit, new_item);
    std::int64_t const reload = toNanos(armReloadNs(new_item));
    std::uint8_t const count = last.items_ready < cap ? last.items_ready : cap;
    if (count >= cap || reload <= 0) return ArmPouch{cap, 0 * ns};
    std::int64_t const running = toNanos(last.refill_remaining);
    std::int64_t const left = running > 0 ? running : reload;
    std::int64_t const elapsed = toNanos(dead_for);
    if (elapsed < left) return ArmPouch{count, (left - elapsed) * ns};
    std::int64_t const after_first = elapsed - left;
    std::int64_t const gained = 1 + after_first / reload;
    if (gained >= static_cast<std::int64_t>(cap - count)) return ArmPouch{cap, 0 * ns};
    return ArmPouch{static_cast<std::uint8_t>(count + gained),
                    (reload - after_first % reload) * ns};
}

}  // namespace game
}  // namespace unbound
