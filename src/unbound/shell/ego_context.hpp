/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/types.hpp"

namespace unbound::app {

/// \brief Builds the key mapper's EgoContext from the last published SessionView's local player
///   and the lock face the attach arrow points at.
/// \detail `nearest_face_normal` is resolved by the caller (main.cpp: physics/ski_field.hpp's
///   `skiLockFaceNear` over the world's solids, the same value the attach arrow draws) and
///   passed through unchanged as EgoContext's
///   facing_face_normal; this function itself touches no map or structure data, only
///   `view.local`. When `view.local.has_body` is false every EgoContext field is left at its
///   default (false / all-melee inventory / slot 0 / `ArmItem::k_grenade` / k_light / empty /
///   zero),
///   matching "no ego to derive context from" -- `nearest_face_normal` is ignored in that case.
///   Otherwise grounded/jetting/weapons/current_slot/arm_item/melee_deployed
///   (`live.melee.deployed`)/suit_type come straight from
///   `view.local.state` (`arm_item` is what lets `KeyMapper::map`'s
///   `arm_is_weapon` gate actually see a `k_weapon`/`k_grapple` arm), and attached is
///   `view.local.state.body.ski_locked`. `velocity_mm_s` is `view.local.state.live.body.velocity`
///   in mm/s, `ski_normal` is `view.local.state.live.body.ski_normal` and
///   `jump_cooldown_remaining` is `view.local.state.live.body.jump_cooldown_remaining`; all zero
///   without a body.
[[nodiscard]] EgoContext egoContextFrom(SessionView const& view,
                                        std::optional<Vec3d> nearest_face_normal);

}  // namespace unbound::app
