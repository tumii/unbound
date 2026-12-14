/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_HUD_OVERLAYS_HPP
#define UNBOUND_APP_HUD_OVERLAYS_HPP

#include <SDL3/SDL.h>

#include <optional>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/debug.hpp"

// The 3D path's world-anchored ImGui overlays, drawn into the background draw list (under the HUD
// layout and every ImGui window): the perspective-anchored
// nameplate/health bar, the attach-indicator arrow, the corner debug force widget + at-ego ground
// normal, and the Tab scoreboard. The center crosshair belongs to the HUD layout (render/hud.cpp's
// drawHudLayout, render/hud_layout.hpp's default `line` elements) -- both backends draw it, not
// just this one. No GPU work -- drawn between ImGui::NewFrame() and ImGui::Render() each frame. All
// read snapshots, never the sim.
namespace unbound::render {

/// \todo ISSUE 26-12-14-08 Nameplates and the arm-row label are low-contrast on light backgrounds
/// \brief Draws the nameplate + health/shield bar above an agent, anchored via worldToScreen; the
///   name (when non-empty) in `name_color`'s RGB (the agent's resolved player colour), opaque. The
///   shield overlay over the bar is `effect_color`'s RGB (the agent's resolved effect colour) at
///   alpha `k_shield_bar_overlay_alpha`.
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
/// \todo ISSUE 26-10-20-00 Shield overlay in the effect colour blends with the health fill
void drawNameplate3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     unbound::PlayerState const& state, char const* name, SDL_FColor name_color,
                     SDL_FColor effect_color);

/// \brief World-space spawn-marker entry (3D map camera): projects `world_pos` and a point offset
///   by `radius_mm` to derive the on-screen radius, projects `world_dir` for the heading arrow,
///   then draws via drawSpawnMarkerScreen.
/// \detail Culled when the marker is behind the camera.
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawSpawnMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                       unbound::render3d::Vec3 const& world_pos,
                       unbound::render3d::Vec3 const& world_dir, double radius_mm, SDL_Color fill,
                       SDL_Color ring, char const* name);

/// \brief Draws the arrowhead swung around the crosshair pointing at the lock face whose outward
///   normal is `face_normal` (the caller's `skiLockFaceNear`), in one style whatever the ski or
///   lock state; draws nothing when `face_normal` is empty.
/// \detail The arrow's world direction is `-face_normal` (into the face), projected onto the
///   camera's right/up basis; its screen angle places the arrowhead around the viewport centre.
///   Nothing is drawn either when that direction lies along the view axis (no screen bearing).
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawAttachIndicator3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, std::optional<unbound::Vec3<double>> face_normal);

/// \brief Draws the corner force widget + at-ego ground-normal line (the F3 debug overlay), at the
///   `debug_vectors` HUD element's resolved rect.
/// \detail F3 (the caller's own gate, not read here) is a deliberate runtime toggle, so it always
///   draws when called -- the `debug_vectors` element's own `enabled` gates only the PASSIVE copy
///   `drawHudLayout` draws every frame (render/hud.cpp's drawDebugVectorsElement), never this F3
///   call site. When `layout` carries a `debug_vectors` element, this draws at that element's
///   resolved rect regardless of `enabled`. When it does not (`layout` is null, or has no such
///   element -- e.g. a personal `.hud.cfg` that predates this element), this falls back to the
///   element's own default rect, the `debug_vectors` element of render/hud_layout.hpp's
///   defaultHudLines (left of the right speed bar), rather than a spot that collides with
///   another element.
///   `debug` is `state`'s force breakdown of the current tick (`FrameScene::agent_debug`).
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawDebugVectors3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        unbound::PlayerState const& state, unbound::PlayerDebugInfo const& debug,
                        HudLayout const* layout);

/// \brief Draws a world-anchored flag marker: four box corners around the projected segment
///   `base_mm`..`top_mm` (half-width `max(12 px, 0.35 x projected height)`) in `color`, `label`
///   centred above with a 1 px dark halo. Draws nothing when either point projects `behind`.
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawFlagMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                      unbound::render3d::Vec3 const& base_mm, unbound::render3d::Vec3 const& top_mm,
                      SDL_FColor color, char const* label);

/// \brief Draws the knowledge corners (`knowledgeCorners(quarters)`, render/knowledge_marker.hpp)
///   of `markerBox` around the projected segment `base_mm`..`top_mm` in `color`, each corner two
///   `k_marker_corner_len_px`, `k_marker_corner_thickness_px` lines along the box edges from that
///   box corner. Nothing when either point projects `behind` or `quarters <= 0`; above 4 draws
///   all four.
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawKnowledgeMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, unbound::render3d::Vec3 const& base_mm,
                           unbound::render3d::Vec3 const& top_mm, SDL_FColor color, int quarters);

/// \brief Draws the red X that marks where a non-attaching grapple cast ends: the two
///   grappleNoAttachMarkLines (grapple_aim_mark.hpp) around worldToScreen(end_mm), each first in
///   opaque black at k_grapple_no_attach_mark_thickness_px + 2 * k_grapple_no_attach_mark_halo_px,
///   then in k_grapple_no_attach_mark_color at k_grapple_no_attach_mark_thickness_px, into the
///   ImGui background draw list (under the HUD layout). Nothing when `end_mm` projects behind
///   the camera. A centre outside the viewport is drawn as is (clipped by ImGui).
///   `viewport_w` x `viewport_h` is the logical UI viewport (render/ui_scale.hpp).
void drawGrappleNoAttachMark3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                               int viewport_h, unbound::render3d::Vec3 const& end_mm);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAYS_HPP
