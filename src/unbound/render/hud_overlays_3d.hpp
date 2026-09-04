#ifndef UNBOUND_APP_HUD_OVERLAYS_HPP
#define UNBOUND_APP_HUD_OVERLAYS_HPP

#include <SDL3/SDL.h>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/world/map_data.hpp"

// The 3D path's ImGui-foreground-draw-list HUD overlays: the perspective-anchored
// nameplate/health bar, the attach-indicator arrow, the corner debug force widget + at-ego ground
// normal, and the Tab scoreboard. The center crosshair moved to the HUD layout (render/hud.cpp's
// drawHudLayout, render/hud_layout.hpp's default `line` elements) -- both backends draw it now, not
// just this one. No GPU work -- drawn between ImGui::NewFrame() and ImGui::Render() each frame. All
// read snapshots, never the sim.
namespace unbound::render {

/// \brief Draws the nameplate + health/shield bar above an agent, anchored via worldToScreen.
void drawNameplate3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     unbound::PlayerState const& state, char const* name);

/// \brief World-space spawn-marker entry (3D map camera): projects `world_pos` and a point offset
///   by `radius_mm` to derive the on-screen radius, projects `world_dir` for the heading arrow,
///   then draws via drawSpawnMarkerScreen.
/// \detail Culled when the marker is behind the camera.
void drawSpawnMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                       unbound::render3d::Vec3 const& world_pos,
                       unbound::render3d::Vec3 const& world_dir, double radius_mm, SDL_Color fill,
                       SDL_Color ring, char const* name);

/// \brief Draws the arrowhead swung around the crosshair, pointing at the attached (or nearest
///   grabbable) face -- a structure surface or a shaft wall alike.
void drawAttachIndicator3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, unbound::PlayerState const& state,
                           unbound::GameMap const& map);

/// \brief Draws the corner force widget + at-ego ground-normal line (the F3 debug overlay), at the
///   `debug_vectors` HUD element's resolved rect.
/// \detail A no-op when `layout` is null or carries no `debug_vectors` element, or when that
///   element's `enabled` is false -- the F3 key toggles this call site, not this gate, so the
///   overlay only ever appears where the HUD layout says `debug_vectors` may draw (`enabled=0` by
///   default, `anchor=top-right offset=-16,212`, below the minimap).
void drawDebugVectors3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        unbound::PlayerState const& state, HudLayout const* layout);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAYS_HPP
