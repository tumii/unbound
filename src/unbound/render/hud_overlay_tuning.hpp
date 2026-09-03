#ifndef UNBOUND_APP_HUD_OVERLAY_TUNING_HPP
#define UNBOUND_APP_HUD_OVERLAY_TUNING_HPP

#include <imgui.h>

#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/sim_constants.hpp"

// Tuning for the 3D path's ImGui-foreground-draw-list HUD overlays: the center
// crosshair, the hit-confirmation marker, the 3D nameplate/health bar, the
// corner debug force widget, and the attach-indicator arrow. Screen-pixel
// geometry and ImU32 colors, kept apart from the drawing code (hud_overlays.cpp)
// as a data leaf. Colors/sizes shared with the 2D path live in render/visuals.hpp.
namespace unbound::render {

// Center-screen crosshair for the mouselook views: four short arms around a
// central gap.
constexpr float k_crosshair_arm_px = 8.0f;        // arm length beyond the gap
constexpr float k_crosshair_gap_px = 3.0f;        // empty hole around the exact center
constexpr float k_crosshair_thickness_px = 1.5f;  // line width
constexpr ImU32 k_crosshair_color = IM_COL32(235, 235, 235, 220);

// Hit-confirmation marker: an X (diagonal arms), distinct from the + crosshair,
// shown over the aim point for k_hitmarker_duration_ns after a confirmed hit.
constexpr float k_hitmarker_arm_px = 7.0f;
constexpr float k_hitmarker_gap_px = 4.0f;
constexpr float k_hitmarker_thickness_px = 2.0f;
constexpr ImU32 k_hitmarker_color = IM_COL32(235, 60, 40, 235);
constexpr std::int64_t k_hitmarker_duration_ns = 500'000'000;  // 500 ms

// 3D nameplate + health bar overlay. The anchor comes from worldToScreen's
// perspective camera, so the bar width scales with distance instead of tracking
// the capsule's true screen-space radius.
// World-space float above the capsule's true top (not a screen-space gap
// like 2D's) so the plate visibly clears the head at any camera distance
// before screen-space stacking (gap/border/bar) takes over.
constexpr double k_nameplate_world_gap_mm = 120.0;
// Bar width scales gently with distance: inversely proportional to
// ScreenPoint.depth (view-space mm), referenced at
// k_nameplate_reference_depth_mm, then clamped to [min, max] pixels so
// far-away plates stay legible and near ones don't dominate the screen.
constexpr float k_nameplate_bar_width_px = 80.0f;
constexpr double k_nameplate_reference_depth_mm = 5'000.0;  // 5 m
constexpr float k_nameplate_bar_width_min_px = 24.0f;
constexpr float k_nameplate_bar_width_max_px = 140.0f;

// Corner force widget: a fixed square in the top-right corner of the viewport,
// not a world-space object, so it never moves or scales with the camera.
constexpr float k_widget_size_px = 160.0f;         // background box side length
constexpr float k_widget_margin_px = 16.0f;        // gap from the top/right screen edges
constexpr float k_widget_corner_radius_px = 8.0f;  // background rounding
constexpr ImU32 k_widget_bg_color =
    IM_COL32(15, 15, 20, 160);  // semi-transparent dark, unobtrusive

// Each acceleration vector is rotated into the CURRENT view and drawn at a
// FIXED pixels-per-(m/s^2) scale -- no perspective shrink. Sized so gravity
// (unbound::k_gravity, the single shared source of truth, ~9.81 m/s^2) draws at
// about 1/3 of the widget box.
constexpr double k_widget_px_per_m_per_s2 =
    (k_widget_size_px / 3.0) /
    (unbound::k_gravity.numerical_value_in(unbound::mm / (unbound::s * unbound::s)) / 1000.0);

// The ground normal drawn in the widget is a unit direction, not a force, so
// it does not share the accel arrows' scale -- fixed pixel length instead,
// long enough to read as a "slope compass" among the accel arrows.
constexpr float k_widget_normal_length_px = k_widget_size_px * 0.4f;

// Spawn-selection marker (map-select overlay): a filled disc in the player's
// PRIMARY color, ringed by their SECONDARY color, name above. Screen-space
// pixel floors keep the ring readable at any map zoom / marker distance (see
// spawn_marker.hpp). The world radius comes from view_tuning's map-marker size,
// projected per-camera by the caller.
constexpr float k_spawn_marker_min_radius_px = 12.0f;
constexpr float k_spawn_marker_min_thickness_px = 3.0f;
constexpr float k_spawn_marker_ring_thickness_fraction = 0.24f;
constexpr int k_spawn_marker_fill_alpha = 150;                     // translucent disc
constexpr ImU32 k_spawn_marker_label_bg = IM_COL32(0, 0, 0, 150);  // name legibility backing
constexpr ImU32 k_spawn_marker_label_fg = IM_COL32(255, 255, 255, 255);

// Attach-indicator arrow: a single arrowhead swung around the crosshair,
// pointing at the structure the player is attached to (or, when free, the
// nearest one they could grab). Screen-space HUD only.
constexpr double k_attach_indicator_range_mm = 40'000.0;  // 40 m candidate search radius
constexpr float k_attach_arrow_radius_px =
    46.0f;  // crosshair center -> arrowhead base (HUD-central)
constexpr float k_attach_arrow_length_px = 12.0f;                // arrowhead base -> tip
constexpr float k_attach_arrow_half_px = 8.0f;                   // arrowhead half-width
constexpr ImU32 k_attach_gray_dark = IM_COL32(70, 70, 78, 210);  // free, possible attachment
constexpr ImU32 k_attach_white = IM_COL32(240, 240, 245, 240);   // attached, safely riding
constexpr ImU32 k_attach_red = IM_COL32(230, 45, 35, 245);       // grab attempted and refused
// How long a refused grab flashes red, latched in the render layer since
// PlayerState::attach_refused is a single 100 Hz tick's one-shot flag (see
// drawAttachIndicator3d) -- same class of timed marker as k_hitmarker_duration_ns.
constexpr double k_attach_refused_flash_duration_s = 0.3;  // 300 ms

// Tab scoreboard: one shared ImGui table (ui/scoreboard_layout.hpp groups its
// rows into per-team blocks), framed only around each block's own row span --
// never the whole-table grid borders drawScoreboard used before.
// Vertical space between two blocks' row spans, inside the same table.
constexpr float k_scoreboard_block_gap_px = 8.0f;
// Outline thickness of the per-block frame drawn after EndTable().
constexpr float k_scoreboard_frame_thickness_px = 1.5f;
// Frame/name-text color for a block with no numbered team (the sole block of
// a teamless board, or a stray team_id == 0 group inside a teamed one).
constexpr ImU32 k_scoreboard_neutral_color = IM_COL32(200, 200, 210, 255);
// The team-name row's full-row background wash, tinted from the block's own
// color (teamColor/k_scoreboard_neutral_color) at this alpha -- low enough
// that the row still reads as a wash, not a solid team-colored bar.
constexpr int k_scoreboard_name_row_bg_alpha = 60;
// Total row's background highlight, distinct from the RowBg zebra striping.
constexpr ImU32 k_scoreboard_total_row_bg_color = IM_COL32(255, 255, 255, 30);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAY_TUNING_HPP
