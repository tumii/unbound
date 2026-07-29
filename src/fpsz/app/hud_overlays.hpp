#ifndef FPSZ_APP_HUD_OVERLAYS_HPP
#define FPSZ_APP_HUD_OVERLAYS_HPP

#include <SDL3/SDL.h>

#include <vector>

#include "src/fpsz/app/session.hpp"
#include "src/fpsz/physics/state.hpp"
#include "src/fpsz/render3d/camera3d.hpp"
#include "src/fpsz/world/map_data.hpp"

// The 3D path's ImGui-foreground-draw-list HUD overlays: the center crosshair,
// the hit-confirmation marker, the perspective-anchored nameplate/health bar,
// the attach-indicator arrow, the corner debug force widget + at-ego ground
// normal, and the Tab scoreboard. No GPU work -- drawn between ImGui::NewFrame()
// and ImGui::Render() each frame. All read snapshots, never the sim.
namespace fpsz::app {

// Center crosshair for the mouselook views (four short arms around a gap).
void drawCrosshair(int viewport_w, int viewport_h);

// Hit-confirmation X over the aim point.
void drawHitMarker(float center_x, float center_y);

// Nameplate + health/shield bar above an agent, anchored via worldToScreen.
void drawNameplate3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     fpsz::PlayerState const& state, char const* name);

// Spawn-selection marker for the map-select screen: a filled disc in `fill`
// (the player's primary color) outlined by a screen-space-min-width ring in
// `ring` (their secondary color), with `name` above it. Screen-space entry:
// `cx`/`cy` are the marker center in pixels and `projected_radius_px` its world
// radius already projected by the caller (2D birds-eye path). `heading_dx`/
// `heading_dy` are a screen-space facing direction (a ~zero vector draws no
// heading arrow).
void drawSpawnMarkerScreen(float cx, float cy, float projected_radius_px, SDL_Color fill,
                           SDL_Color ring, char const* name, float heading_dx, float heading_dy);

// World-space entry (3D map camera): projects `world_pos` and a point offset by
// `radius_mm` to derive the on-screen radius, projects `world_dir` for the
// heading arrow, then draws via drawSpawnMarkerScreen. Culled when the marker is
// behind the camera.
void drawSpawnMarker3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                       fpsz::render3d::Vec3 const& world_pos, fpsz::render3d::Vec3 const& world_dir,
                       double radius_mm, SDL_Color fill, SDL_Color ring, char const* name);

// Arrowhead swung around the crosshair, pointing at the attached (or nearest
// grabbable) structure.
void drawAttachIndicator3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                           fpsz::PlayerState const& state, fpsz::GameMap const& map);

// Corner force widget + at-ego ground-normal line (the F3 debug overlay).
void drawDebugVectors3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        fpsz::PlayerState const& state);

// Tab-held scoreboard: authoritative server stats joined with the roster for
// names (bots named locally), sorted by kills.
void drawScoreboard(std::vector<fpsz::PlayerScore> const& scores,
                    std::vector<fpsz::PlayerTag> const& roster,
                    std::vector<fpsz::PlayerState> const& bots, int window_width,
                    int window_height);

}  // namespace fpsz::app

#endif  // FPSZ_APP_HUD_OVERLAYS_HPP
