#pragma once

#include <optional>

#include "src/unbound/app/session.hpp"
#include "src/unbound/core/types.hpp"
#include "src/unbound/input/keymap.hpp"

namespace unbound::app {

/// \brief Builds the key mapper's EgoContext from the last published LocalPlayerView and the
///   attach indicator's nearest face.
/// \detail `nearest_face_normal` is resolved by the caller (main.cpp, from the same map query the
///   attach-indicator arrow already runs) and passed through unchanged as EgoContext's
///   facing_face_normal; this function itself touches no map or structure data, only `view`. When
///   `view.has_body` is false every EgoContext field is left at its default (false / all-melee
///   inventory / slot 0 / k_light / empty), matching "no ego to derive context from" --
///   `nearest_face_normal` is ignored in that case. Otherwise grounded/jetting/weapons/
///   current_slot/suit_type come straight from `view.state`, and attached is
///   `view.state.structure_supported || view.state.wall_supported`.
[[nodiscard]] EgoContext egoContextFrom(LocalPlayerView const& view,
                                        std::optional<Vec3d> nearest_face_normal);

}  // namespace unbound::app
