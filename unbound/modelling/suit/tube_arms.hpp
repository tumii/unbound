#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The CORE-style aux arms: one flexible, extensible tube per stow slot and side, rooted on the
// backpack's side, and the keys of the path a stowed gun takes between its stow and the hands.
// Plain data and constexpr lookups; the poses built on it are animation/tube_switch.hpp's.
// Every point and direction here is in the body frame: origin the feet, axes the heading's right,
// horizontal forward and world up.
namespace unbound {
inline namespace modelling {

/// \brief The stow slots a tube pair serves: the small carrier's, low on the pack, and the medium
///   carrier's, high on the pack.
enum class StowSlot : U8 { k_small, k_medium };

/// \brief Which of a slot's two tubes: the right one holds a gun by its rear, the left one by its
///   front.
enum class TubeSide : U8 { k_right, k_left };

/// \brief How many `StowSlot` values there are.
inline constexpr std::size_t k_stow_slot_count = 2;

/// \brief A tube's root on the pack and its section, body frame.
/// \detail `base` is the root on the pack's side edge, `base_tangent` the direction the tube
///   leaves the pack in, `radius` its round section's radius, `base_flatten` the base section's
///   width : depth ratio (the base is that much wider than deep, so it sits between body and gun;
///   the section rounds out along the tube), and `rest_end` where the free tube's end rests (its U
///   around the pack side).
struct TubeArmGeometry {
    FrameOffsetMm base;
    DirectionMilli base_tangent;
    MilliMeterI32 radius;
    U8 base_flatten;
    FrameOffsetMm rest_end;
    constexpr bool operator==(TubeArmGeometry const&) const = default;
};

/// \brief A gun's pose on its switch path, body frame: `anchor` is the gun's rear attach point
///   (`tubeRearAttach`, the centre of its rear face), `forward` its barrel axis, `up` its up axis
///   (the grip hangs along `-up`). Both directions are unit within 1/1000 and orthogonal.
struct GunKey {
    FrameOffsetMm anchor;
    DirectionMilli forward;
    DirectionMilli up;
    constexpr bool operator==(GunKey const&) const = default;
};

/// \brief The keys of a stowed gun's paths: `stow` on the pack, `swing` swung out to the right,
///   `hand_over` beside the right hip where the right hand takes it, `take_over` in front of the
///   chest where the left hand takes it over, `hand_back` beside the left hip where the left tube
///   takes it, `swing_back` swung out to the left.
struct TubeSwitchKeys {
    GunKey stow;
    GunKey swing;
    GunKey hand_over;
    GunKey take_over;
    GunKey hand_back;
    GunKey swing_back;
    constexpr bool operator==(TubeSwitchKeys const&) const = default;
};

/// \brief One slot's own rows: its stow and swing keys and its right tube (the left tube is its
///   mirror image).
struct TubeSlotRow {
    GunKey stow;
    GunKey swing;
    TubeArmGeometry right_tube;
};

/// \brief One suit's rows: its slots (nullopt where the suit has no such stow slot) and the keys
///   both slots share.
struct TubeSuitRow {
    std::array<std::optional<TubeSlotRow>, k_stow_slot_count> slots;
    GunKey hand_over;
    GunKey take_over;
};

/// \brief How far behind the muzzle end the front attach point sits: 30 mm (engineering: on the
///   barrel's top, clear of the muzzle face).
inline constexpr MilliMeterI32 k_tube_front_attach_setback = 30 * mm;

/// \brief Light, medium and heavy rows (indexed by `suit::SuitType`), hand-authored from the pack,
/// hip
///   and thruster geometry and refined by `tools/arm_layout --tubes`.
/// \detail Small stows sit on the lower pack above the stow floor, medium stows on the upper pack,
///   both pointing straight back with the grip to the right, their rear face behind the pack's
///   rear by the tube's flattened base. The swing points back with the grip up, swung out to the
///   right; on the heavy it passes outside the main cluster and below the waist thrusters.
///   `hand_over` points down beside the right hip with the grip back; `take_over` lies in front of
///   the chest pointing left with the grip down.
inline constexpr std::array<TubeSuitRow, 3> k_tube_rows{{
    {.slots = {{TubeSlotRow{
                    .stow = {.anchor = {.right = 0 * mm, .forward = -160 * mm, .up = 1125 * mm},
                             .forward = {0, -1000, 0},
                             .up = {-1000, 0, 0}},
                    .swing = {.anchor = {.right = 230 * mm, .forward = -190 * mm, .up = 1110 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .right_tube =
                        {.base = {.right = 140 * mm, .forward = -130 * mm, .up = 1110 * mm},
                         .base_tangent = {0, -1000, 0},
                         .radius = 14 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 190 * mm, .forward = -230 * mm, .up = 1020 * mm}}},
                std::nullopt}},
     .hand_over = {.anchor = {.right = 290 * mm, .forward = 60 * mm, .up = 1130 * mm},
                   .forward = {0, 0, -1000},
                   .up = {0, 1000, 0}},
     .take_over = {.anchor = {.right = 170 * mm, .forward = 300 * mm, .up = 1180 * mm},
                   .forward = {-1000, 0, 0},
                   .up = {0, 0, 1000}}},
    {.slots = {{TubeSlotRow{
                    .stow = {.anchor = {.right = 0 * mm, .forward = -190 * mm, .up = 1245 * mm},
                             .forward = {0, -1000, 0},
                             .up = {-1000, 0, 0}},
                    .swing = {.anchor = {.right = 260 * mm, .forward = -220 * mm, .up = 1220 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .right_tube =
                        {.base = {.right = 152 * mm, .forward = -160 * mm, .up = 1230 * mm},
                         .base_tangent = {0, -1000, 0},
                         .radius = 16 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 210 * mm, .forward = -260 * mm, .up = 1140 * mm}}},
                TubeSlotRow{
                    .stow = {.anchor = {.right = 0 * mm, .forward = -190 * mm, .up = 1420 * mm},
                             .forward = {0, -1000, 0},
                             .up = {-1000, 0, 0}},
                    .swing = {.anchor = {.right = 260 * mm, .forward = -220 * mm, .up = 1340 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .right_tube =
                        {.base = {.right = 160 * mm, .forward = -160 * mm, .up = 1410 * mm},
                         .base_tangent = {0, -1000, 0},
                         .radius = 16 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 220 * mm, .forward = -260 * mm, .up = 1320 * mm}}}}},
     .hand_over = {.anchor = {.right = 340 * mm, .forward = 80 * mm, .up = 1230 * mm},
                   .forward = {0, 0, -1000},
                   .up = {0, 1000, 0}},
     .take_over = {.anchor = {.right = 200 * mm, .forward = 360 * mm, .up = 1300 * mm},
                   .forward = {-1000, 0, 0},
                   .up = {0, 0, 1000}}},
    {.slots = {{TubeSlotRow{
                    .stow = {.anchor = {.right = 0 * mm, .forward = -235 * mm, .up = 1325 * mm},
                             .forward = {0, -1000, 0},
                             .up = {-1000, 0, 0}},
                    .swing = {.anchor = {.right = 410 * mm, .forward = -260 * mm, .up = 1280 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .right_tube =
                        {.base = {.right = 170 * mm, .forward = -205 * mm, .up = 1310 * mm},
                         .base_tangent = {0, -1000, 0},
                         .radius = 18 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 240 * mm, .forward = -300 * mm, .up = 1230 * mm}}},
                TubeSlotRow{
                    .stow = {.anchor = {.right = 0 * mm, .forward = -235 * mm, .up = 1560 * mm},
                             .forward = {0, -1000, 0},
                             .up = {-1000, 0, 0}},
                    .swing = {.anchor = {.right = 410 * mm, .forward = -260 * mm, .up = 1280 * mm},
                              .forward = {0, -1000, 0},
                              .up = {0, 0, -1000}},
                    .right_tube =
                        {.base = {.right = 205 * mm, .forward = -205 * mm, .up = 1540 * mm},
                         .base_tangent = {0, -1000, 0},
                         .radius = 18 * mm,
                         .base_flatten = 2,
                         .rest_end = {.right = 270 * mm, .forward = -300 * mm, .up = 1460 * mm}}}}},
     .hand_over = {.anchor = {.right = 430 * mm, .forward = 100 * mm, .up = 1340 * mm},
                   .forward = {0, 0, -1000},
                   .up = {0, 1000, 0}},
     .take_over = {.anchor = {.right = 230 * mm, .forward = 420 * mm, .up = 1450 * mm},
                   .forward = {-1000, 0, 0},
                   .up = {0, 0, 1000}}},
}};

/// \brief `d` mirrored across the body's mid-plane: its `right` component negated.
[[nodiscard]] constexpr DirectionMilli mirroredDirection(DirectionMilli d) {
    return DirectionMilli{
        .right = static_cast<std::int16_t>(-d.right), .forward = d.forward, .up = d.up};
}

/// \brief `d` reversed: every component negated.
[[nodiscard]] constexpr DirectionMilli reversedDirection(DirectionMilli d) {
    return DirectionMilli{.right = static_cast<std::int16_t>(-d.right),
                          .forward = static_cast<std::int16_t>(-d.forward),
                          .up = static_cast<std::int16_t>(-d.up)};
}

/// \brief `key` mirrored across the body's mid-plane: the anchor's, `forward`'s and `up`'s
///   `right` components negated (the gun's own `right`, `cross(forward, up)`, then follows from
///   them, so the mirrored gun stays right-handed).
[[nodiscard]] constexpr GunKey mirroredKey(GunKey key) {
    return GunKey{.anchor = mirroredAcrossRight(key.anchor),
                  .forward = mirroredDirection(key.forward),
                  .up = mirroredDirection(key.up)};
}

/// \brief The stow slot a carrier class is stowed in by tubes: `k_small` for `k_small`, `k_medium`
///   for `k_medium`, nullopt for every other class (side-arm, large, arm, melee, none: no tube
///   holds those).
[[nodiscard]] constexpr std::optional<StowSlot> tubeStowSlot(weapon::WeaponCategoryType carrier) {
    if (carrier == weapon::WeaponCategoryType::k_small) return StowSlot::k_small;
    if (carrier == weapon::WeaponCategoryType::k_medium) return StowSlot::k_medium;
    return std::nullopt;
}

/// \brief The tube of `suit`'s `slot` on `side`; nullopt when the suit has no such stow slot (the
///   light's medium slot).
/// \detail The right tube is the row's `right_tube`; the left tube its mirror image: `base` and
///   `rest_end` with `right` negated, `base_tangent` with its `right` component negated, the same
///   `radius` and `base_flatten`.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<TubeArmGeometry> tubeArm(suit::SuitType suit, StowSlot slot,
                                                               TubeSide side) {
    std::optional<TubeSlotRow> const& row =
        k_tube_rows[static_cast<std::size_t>(suit)].slots[static_cast<std::size_t>(slot)];
    if (!row.has_value()) return std::nullopt;
    TubeArmGeometry tube = row->right_tube;
    if (side == TubeSide::k_left) {
        tube.base = mirroredAcrossRight(tube.base);
        tube.base_tangent = mirroredDirection(tube.base_tangent);
        tube.rest_end = mirroredAcrossRight(tube.rest_end);
    }
    return tube;
}

/// \brief The keys of `suit`'s `slot`; nullopt when the suit has no such stow slot (the light's
///   medium slot).
/// \detail `stow` and `swing` are the slot's own; `hand_over` and `take_over` are the suit's, so
///   both slots of a suit share them. `hand_back` mirrors `hand_over` across the body's mid-plane
///   (`mirroredKey`) with `forward` then reversed (the barrel up instead of down, the grip still
///   back); `swing_back` is `mirroredKey(swing)`. So on every row: `stow.forward` points straight
///   back (`(0, -1000, 0)`) and `stow.up` is `(-1000, 0, 0)` (the grip, along `-up`, to the
///   right); `hand_over.forward` points down (`(0, 0, -1000)`) and `hand_back.forward` up.
/// \pre `suit` valid (`< suit::SuitType::k_count`).
[[nodiscard]] constexpr std::optional<TubeSwitchKeys> tubeSwitchKeys(suit::SuitType suit,
                                                                     StowSlot slot) {
    TubeSuitRow const& suit_row = k_tube_rows[static_cast<std::size_t>(suit)];
    std::optional<TubeSlotRow> const& row = suit_row.slots[static_cast<std::size_t>(slot)];
    if (!row.has_value()) return std::nullopt;
    GunKey hand_back = mirroredKey(suit_row.hand_over);
    hand_back.forward = reversedDirection(hand_back.forward);
    return TubeSwitchKeys{.stow = row->stow,
                          .swing = row->swing,
                          .hand_over = suit_row.hand_over,
                          .take_over = suit_row.take_over,
                          .hand_back = hand_back,
                          .swing_back = mirroredKey(row->swing)};
}

/// \brief Where the right tube holds `type`: the centre of its rear face, in the weapon frame
///   (right, forward, up) relative to the centre of its folded envelope
///   (`weaponFoldedHalfExtents`):
///   `(0, -h.forward, 0)`. The grip (`weaponGripPoint`) stays free for the hand. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeRearAttach(weapon::WeaponType type) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    return FrameOffsetMm{.right = 0 * mm, .forward = -h.forward, .up = 0 * mm};
}

/// \brief Where the left tube (and the human left hand at the take-over) holds `type`: on the top
///   face of its folded envelope, `min(k_tube_front_attach_setback, h.forward)` behind the front
///   face, in the weapon frame relative to the envelope's centre: `(0, h.forward - setback,
///   h.up)`. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeFrontAttach(weapon::WeaponType type) {
    FrameOffsetMm const h = weaponFoldedHalfExtents(type);
    MilliMeterI32 const setback =
        h.forward < k_tube_front_attach_setback ? h.forward : k_tube_front_attach_setback;
    return FrameOffsetMm{.right = 0 * mm, .forward = h.forward - setback, .up = h.up};
}

}  // namespace modelling
}  // namespace unbound
