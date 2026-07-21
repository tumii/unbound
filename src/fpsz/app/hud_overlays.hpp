#ifndef FPSZ_APP_HUD_OVERLAYS_HPP
#define FPSZ_APP_HUD_OVERLAYS_HPP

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
