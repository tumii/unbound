#pragma once

#include <cstdint>

#include "src/unbound/render/renderer_api.hpp"

namespace unbound::render {

/// \brief Whose suit the 3D backend draws as the first-person self this frame.
enum class FirstPersonSubject : std::uint8_t {
    k_none,      ///< no first-person self: every agent and the ego draw as seen from outside
    k_ego,       ///< the ego's own first-person view
    k_followed,  ///< the agent `scene.follow_state` names, followed in first person
};

/// \brief The first-person subject of `scene`.
/// \detail In order: `map_select` or `scene.camera_override` set -> k_none;
///   `scene.follow_active` -> k_followed when `scene.follow_first_person`, else k_none (the
///   ego is never the subject while a follow camera is active);
///   `scene.view_mode == ViewMode::k_first` and `scene.ego_has_body` -> k_ego; otherwise k_none.
///   Total over every input. Pure.
[[nodiscard]] inline FirstPersonSubject firstPersonSubject(FrameScene const& scene,
                                                           bool map_select) {
    if (map_select || scene.camera_override.has_value()) return FirstPersonSubject::k_none;
    if (scene.follow_active) {
        return scene.follow_first_person ? FirstPersonSubject::k_followed
                                         : FirstPersonSubject::k_none;
    }
    if (scene.view_mode == ViewMode::k_first && scene.ego_has_body) {
        return FirstPersonSubject::k_ego;
    }
    return FirstPersonSubject::k_none;
}

}  // namespace unbound::render
