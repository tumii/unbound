#pragma once

#include "src/unbound/render/renderer_api.hpp"

namespace unbound::render {

/// \brief The crosshair-family HUD gates one backend's `drawFrame` writes into its `HudState`
///   copy (`HudState::aim_hud` and `HudState::crosshair_hud`, view_state.hpp).
struct AimHudGates {
    bool aim_hud = false;
    bool crosshair_hud = false;
};

/// \brief The 3D backend's crosshair-family gates for `scene`.
/// \detail `aim_hud` = `!overlays_hidden && playing && scene.ego_has_body && scene.view_mode !=
///   ViewMode::k_side && !scene.fly_active`. `crosshair_hud` = `aim_hud`, or `!overlays_hidden &&
///   playing && scene.follow_active && scene.follow_first_person`: a first-person follow shows
///   the followed player's crosshair whatever the follow is for, a kill-cam included. Every
///   other `scene` field is ignored. Pure.
/// \param overlays_hidden `hudOverlaysHidden` of the frame's `HudState`.
/// \param playing Whether the frame shows the world (`sceneShowsWorldState`), not map select.
/// \todo ISSUE 26-09-12-00 Fix crosshair contrast, rasterisation, placement and gate test
[[nodiscard]] inline AimHudGates aimHudGates3d(FrameScene const& scene, bool overlays_hidden,
                                               bool playing) {
    bool const shown = !overlays_hidden && playing;
    bool const aim_hud =
        shown && scene.ego_has_body && scene.view_mode != ViewMode::k_side && !scene.fly_active;
    return AimHudGates{
        .aim_hud = aim_hud,
        .crosshair_hud = aim_hud || (shown && scene.follow_active && scene.follow_first_person)};
}

/// \brief The 2D backend's crosshair-family gates for `scene`: both `!overlays_hidden &&
///   playing && scene.ego_has_body`. The 2D backend has no mouselook view, free camera or
///   first-person follow to narrow or widen them by, so every other `scene` field is ignored.
///   Pure.
/// \param overlays_hidden `hudOverlaysHidden` of the frame's `HudState`.
/// \param playing Whether the frame shows the world (`sceneShowsWorldState`), not map select.
[[nodiscard]] inline AimHudGates aimHudGates2d(FrameScene const& scene, bool overlays_hidden,
                                               bool playing) {
    bool const aim_hud = !overlays_hidden && playing && scene.ego_has_body;
    return AimHudGates{.aim_hud = aim_hud, .crosshair_hud = aim_hud};
}

}  // namespace unbound::render
