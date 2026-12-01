/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_carry_slot.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// Where each slot's gun is on its switch path (its draw or its stow), and the per-slot records the
// presentation fold keeps so that a switch interrupting another carries every gun on from where it
// was. Pure functions of the loadout tables, the slots datum and the presentation record;
// presentation reads them, the sim does not.
namespace unbound {

/// \brief How long `slot`'s stow path lasts: `k_robot_arm_draw_duration` when
///   `robotCarried(suit, weapons, slot)`, else `suit::describe(suit).slot_switch_duration`.
///   Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr NanosecondI64 slotStowDuration(suit::SuitType suit,
                                                       SlotWeapons const& weapons,
                                                       InventorySlot slot) {
    if (robotCarried(suit, weapons, slot)) return k_robot_arm_draw_duration;
    return suit::describe(suit).slot_switch_duration;
}

/// \brief The duration of `slot`'s `kind` path: `slotSwitchDuration(suit, weapons, slot)` for
///   `k_draw`, `slotStowDuration(suit, weapons, slot)` for `k_stow`. Pure, constexpr.
/// \pre as `robotCarried`; `kind != k_none`.
[[nodiscard]] constexpr NanosecondI64 slotPathDuration(suit::SuitType suit,
                                                       SlotWeapons const& weapons,
                                                       InventorySlot slot, SlotPathKind kind) {
    if (kind == SlotPathKind::k_draw) return slotSwitchDuration(suit, weapons, slot);
    return slotStowDuration(suit, weapons, slot);
}

/// \brief A gun on a switch path at one instant: the path, its path time (strictly inside
///   `(0, duration)` when `reversed`, in `[0, duration)` otherwise) and its direction.
struct SlotPathPoint {
    SlotPathKind kind;
    NanosecondI64 time;
    bool reversed;
    constexpr bool operator==(SlotPathPoint const&) const = default;
};

/// \brief Where `slot`'s gun is on a switch path at `now`; nullopt while it rests (in the hands
///   when `slot` is current, else stowed) or while a hand-carry rule poses it.
/// \pre `slot`, `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`; `state.spawn.suit_type`
///   valid; `now >= *state.live.slots.switched_at` when set.
/// \detail nullopt when `switched_at` is empty or the slot holds `k_none`. Else, with `e = now -
///   *switched_at`, `r = presentation.slot_paths[slot]` and `D(k) = slotPathDuration(suit,
///   weapons, slot, k)`:
///   - Record (`r.kind != k_none` and `0 <= r.at <= D(r.kind)`): forward, `t = r.at + e`, on the
///     path while `t < D(r.kind)`; reversed, `t = r.at - e`, on the path while `t > 0`. On the
///     path the result is `{r.kind, t, r.reversed}`, off it nullopt.
///   - No such record (a record with `at` outside that range counts as none), fresh rule:
///     - `slot` is the current slot: nullopt when `drawnFromCarry(state, presentation)`; else
///       `{k_draw, e, false}` while `e < D(k_draw)`, nullopt after.
///     - `slot` is `presentation.previous_slot` and not the current slot: nullopt when
///       `carriedHandSlot(state, presentation) == slot`; else `{k_stow, e, false}` while `e <
///       D(k_stow)`, nullopt after.
///     - any other slot: nullopt.
///   The speed lance is not considered beyond what the two carry predicates do. With every record
///   `k_none` the current slot's result is `slotSwitchProgress`'s clock and the previous slot's is
///   `slotStowProgress`'s. Pure.
[[nodiscard]] inline std::optional<SlotPathPoint> slotPathAt(PlayerState const& state,
                                                             AgentPresentation const& presentation,
                                                             InventorySlot slot, TickPoint now) {
    if (!state.live.slots.switched_at.has_value()) return std::nullopt;
    suit::SuitType const suit = state.spawn.suit_type;
    SlotWeapons const& weapons = state.spawn.loadout.weapons;
    auto const index = static_cast<std::size_t>(slot);
    if (weapons[index] == weapon::WeaponType::k_none) return std::nullopt;
    NanosecondI64 const e = now - *state.live.slots.switched_at;
    SlotPath const& r = presentation.slot_paths[index];
    if (r.kind != SlotPathKind::k_none) {
        NanosecondI64 const d = slotPathDuration(suit, weapons, slot, r.kind);
        if (r.at >= 0 * ns && r.at <= d) {
            if (r.reversed) {
                NanosecondI64 const t = r.at - e;
                if (t > 0 * ns) return SlotPathPoint{r.kind, t, true};
                return std::nullopt;
            }
            NanosecondI64 const t = r.at + e;
            if (t < d) return SlotPathPoint{r.kind, t, false};
            return std::nullopt;
        }
    }
    auto const raw = static_cast<std::uint8_t>(slot);
    if (raw == state.live.slots.current) {
        if (drawnFromCarry(state, presentation)) return std::nullopt;
        if (e < slotPathDuration(suit, weapons, slot, SlotPathKind::k_draw)) {
            return SlotPathPoint{SlotPathKind::k_draw, e, false};
        }
        return std::nullopt;
    }
    if (raw == presentation.previous_slot) {
        if (carriedHandSlot(state, presentation) == slot) return std::nullopt;
        if (e < slotPathDuration(suit, weapons, slot, SlotPathKind::k_stow)) {
            return SlotPathPoint{SlotPathKind::k_stow, e, false};
        }
    }
    return std::nullopt;
}

/// \brief `slot_paths` after the change from `before` to `after`.
/// \pre `before` and `after` are the same agent; `next` is the presentation of `after` with
///   `previous_slot` and `hand_slot` already folded; slots as `slotPathAt`.
/// \detail With `T1 = before.live.slots.switched_at`, `T2 = after.live.slots.switched_at`:
///   - `T2` empty: every record `k_none`.
///   - `T2 == T1`: `prev.slot_paths` unchanged.
///   - `T1` set and `*T2 < *T1` (a correction to an earlier switch): every record `k_none`.
///   - otherwise (a new switch stamp; also one that leaves `current` unchanged): per slot `s`,
///     with `P = slotPathAt(before, prev, s, *T2)`: `k_none` when `P` is empty or
///     `carriedHandSlot(after, next) == s`; else `{P->kind, reversed, P->time}` with `reversed`
///     false when the gun's goal is the path's end and true when it is the path's start: the goal
///     of the current slot of `after` is the hands (a draw's end, a stow's start), every other
///     slot's is its stow (a stow's end, a draw's start).
///   So a gun mid-path keeps its path and path time across the switch, carries on when its goal
///   is unchanged and turns back when it flipped; under the new records the current slot's gun
///   is off its path no later than the longer of its `slotSwitchDuration` and `slotStowDuration`
///   after `*T2` (they differ only for the side-arm carrier's slot, whose draw is shorter than
///   its stow: turned back late in its stow, it is still on its way when the switch gate
///   lifts). With `T1` empty and `T2` set every record is `k_none` (no gun was on a path). Pure.
[[nodiscard]] inline std::array<SlotPath, k_inventory_slot_count> foldSlotPaths(
    AgentPresentation const& prev, PlayerState const& before, PlayerState const& after,
    AgentPresentation const& next) {
    std::optional<TickPoint> const& t1 = before.live.slots.switched_at;
    std::optional<TickPoint> const& t2 = after.live.slots.switched_at;
    std::array<SlotPath, k_inventory_slot_count> paths{};
    if (!t2.has_value()) return paths;
    if (t2 == t1) return prev.slot_paths;
    if (t1.has_value() && *t2 < *t1) return paths;
    std::optional<InventorySlot> const kept = carriedHandSlot(after, next);
    for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
        auto const slot = static_cast<InventorySlot>(s);
        if (kept == slot) continue;
        std::optional<SlotPathPoint> const point = slotPathAt(before, prev, slot, *t2);
        if (!point.has_value()) continue;
        bool const to_hands = s == after.live.slots.current;
        bool const reversed = to_hands == (point->kind == SlotPathKind::k_stow);
        paths[s] = SlotPath{point->kind, reversed, point->time};
    }
    return paths;
}

}  // namespace unbound
