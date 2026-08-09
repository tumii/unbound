#ifndef UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
#define UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP

#include <SDL3/SDL.h>

#include <vector>

#include "src/unbound/app/join_prompt.hpp"
#include "src/unbound/render_api/renderer.hpp"
#include "src/unbound/render_api/view_state.hpp"

// The backend-agnostic ImGui-foreground HUD overlays: the hit-confirmation
// marker, the screen-space spawn-selection ring, and the Tab scoreboard. No
// camera, no GPU, no render3d -- pure ImGui over view data -- so BOTH the 2D
// and 3D backends draw them without either pulling the other's package.
namespace unbound::app {

// Hit-confirmation X over the aim point (screen center in mouselook, else the
// mouse cursor).
void drawHitMarker(float center_x, float center_y);

// Spawn-selection marker: a filled disc in `fill` (primary color) outlined by a
// screen-space-min-width ring in `ring` (secondary color), `name` above it.
// `cx`/`cy` are the marker center in pixels, `projected_radius_px` its world
// radius already projected by the caller; `heading_dx`/`heading_dy` a screen-
// space facing (a ~zero vector draws no arrow).
void drawSpawnMarkerScreen(float cx, float cy, float projected_radius_px, SDL_Color fill,
                           SDL_Color ring, char const* name, float heading_dx, float heading_dy);

// Tab-held scoreboard: pre-joined rows (name + authoritative stats), sorted by
// kills then damage. The roster/bots join happens upstream (the render loop).
void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, int window_width,
                    int window_height);

// The always-on match HUD: team scores + the phase clock at the top centre
// (clear of the top-left fps/ping + chat stack and the bottom-left status
// bars), a spectator's queue strip under it, and the transient round banner
// lower on screen. A `show`-false view draws nothing.
void drawMatchHud(unbound::MatchHudView const& match, int window_width, int window_height);

// The join funnel's prompt window: a large centre-ish "CHOOSE YOUR ..." panel
// naming the step the funnel is waiting on, plus the keys that satisfy it. Sits
// below the match banner and clear of every corner overlay, and takes no input
// so a click still reaches the map picker underneath. A `show`-false prompt
// (the funnel is complete) draws nothing.
void drawJoinPrompt(JoinPrompt const& prompt, int window_width, int window_height);

}  // namespace unbound::app

#endif  // UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
