#ifndef UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
#define UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP

#include <SDL3/SDL.h>

#include <span>
#include <vector>

#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/ui/tutorial_view.hpp"

// The backend-agnostic ImGui-foreground HUD overlays: the hit-confirmation
// marker, the screen-space spawn-selection ring, and the Tab scoreboard. No
// camera, no GPU, no render3d -- pure ImGui over view data -- so BOTH the 2D
// and 3D backends draw them without either pulling the other's package.
namespace unbound::render {

/// \brief Draws the hit-confirmation X over the aim point (screen center in mouselook, else the
///   mouse cursor).
void drawHitMarker(float center_x, float center_y);

/// \brief Draws the spawn-selection marker: a filled disc in `fill` (primary color) outlined by a
///   screen-space-min-width ring in `ring` (secondary color), `name` above it.
/// \detail `cx`/`cy` are the marker center in pixels, `projected_radius_px` its world radius
///   already projected by the caller; `heading_dx`/`heading_dy` a screen-space facing (a ~zero
///   vector draws no arrow).
void drawSpawnMarkerScreen(float cx, float cy, float projected_radius_px, SDL_Color fill,
                           SDL_Color ring, char const* name, float heading_dx, float heading_dy);

/// \brief Draws the Tab-held scoreboard: pre-joined `rows` (name + authoritative stats), sorted by
///   kills then damage.
/// \detail The roster/bots join happens upstream (the render loop). One team per standalone block
///   (ui/scoreboard_layout.hpp decides the row grouping/order and derives each block's total)
///   inside a single shared ImGui table, so every block's columns share one set of widths; a
///   teamless board (no row carries a nonzero team_id) draws as one block.
void drawScoreboard(std::vector<unbound::ScoreRow> const& rows, int window_width,
                    int window_height);

/// \brief Draws the always-on match HUD: team scores + the phase clock at the top centre (clear of
///   the top-left fps/ping + chat stack and the bottom-left status bars), a spectator's queue
///   strip under it, and the transient round banner lower on screen.
/// \detail A `match.show`-false view draws nothing.
void drawMatchHud(unbound::MatchHudView const& match, int window_width, int window_height);

/// \brief Draws the join funnel's prompt window: a "CHOOSE YOUR ..." panel naming the step the
///   funnel is waiting on, plus the keys that satisfy it.
/// \detail Fixed to the window's top-right corner at view_tuning.hpp's
///   `k_funnel_dialog_width_px` (wrapped, not auto-width -- see hud_overlays_common.cpp),
///   `anchor_top_y` below the top edge -- main.cpp stacks it directly under the Loadout panel via
///   ui/funnel_dialog_layout.hpp's joinPromptAnchorY, so the text that names a dialog reads right
///   next to it instead of floating over the map overview. Takes no input so a click still reaches
///   the map picker underneath. A `prompt.show`-false prompt (the funnel is complete) draws
///   nothing.
void drawJoinPrompt(ui::JoinPrompt const& prompt, int window_width, float anchor_top_y);

/// \brief Draws the tutorial checklist panel: title, one row per task (`[x]` green #5AD25A
///   text for done, `[>]` white for active, `[ ]` grey #8C8C8C for upcoming), the prompt
///   (wrapped) and the hint, then `view.caps` as key caps (labels per TutorialCap: LEFT RIGHT UP
///   DOWN JET FIRE "2" "3" K-cap "RESPAWN", "SIDE", "VIEW"; key names via capKeyName;
///   `caps_lit[i]` lights cap i).
/// \pre `caps_lit.size() == view.caps.size()`; `window_width > 0`.
/// \detail Fixed at the right edge: width 360 px, x = window_width - 376, y = 212 (below the
///   default 180 px minimap), background #000000A0, title 20 px, rows 16 px on a 22 px pitch,
///   prompt 16 px wrapped to the width, caps 40 px with a 4 px gap, 12 px padding. Every
///   `{placeholder}` in `view.message`/`view.hint` is substituted here (`ui::substituteKeyNames`
///   against `names`) before drawing -- the caller passes the raw, un-substituted text. `caps`'
///   own key names come from `names` via `ui::capKeyName`. `view.active == false` draws nothing.
///   Takes no input (a NoInputs foreground draw), like drawJoinPrompt.
void drawTutorialPanel(ui::TutorialView const& view, std::span<bool const> caps_lit,
                       ui::TutorialKeyNames const& names, int window_width, int window_height);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAYS_COMMON_HPP
