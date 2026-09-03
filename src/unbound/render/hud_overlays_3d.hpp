#ifndef UNBOUND_APP_HUD_OVERLAYS_HPP
#define UNBOUND_APP_HUD_OVERLAYS_HPP

#include <SDL3/SDL.h>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/world/map_data.hpp"

// The 3D path's ImGui-foreground-draw-list HUD overlays: the center crosshair,
// the hit-confirmation marker, the perspective-anchored nameplate/health bar,
// the attach-indicator arrow, the corner debug force widget + at-ego ground
// normal, and the Tab scoreboard. No GPU work -- drawn between ImGui::NewFrame()
// and ImGui::Render() each frame. All read snapshots, never the sim.
namespace unbound::render {

// Center crosshair for the mouselook views (four short arms around a gap).
void drawCrosshair(int viewport_w, int viewport_h);

// Nameplate + health/shield bar above an agent, anchored via worldToScreen.
void drawNameplate3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     unbound::PlayerState const& state, char const* name);

// World-space entry (3D map camera): projects `world_pos` and a point offset by
// `radius_mm` to derive the on-screen radius, projects `world_dir` for the
// heading arrow, then draws via drawSpawnMarkerScreen. Culled when the marker is
// behind the camera.
void drawSpawnMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                       unbound::render3d::Vec3 const& world_pos,
                       unbound::render3d::Vec3 const& world_dir, double radius_mm, SDL_Color fill,
                       SDL_Color ring, char const* name);

// Arrowhead swung around the crosshair, pointing at the attached (or nearest
// grabbable) face -- a structure surface or a shaft wall alike.
void drawAttachIndicator3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, unbound::PlayerState const& state,
                           unbound::GameMap const& map);

// Corner force widget + at-ego ground-normal line (the F3 debug overlay).
void drawDebugVectors3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        unbound::PlayerState const& state);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAYS_HPP
