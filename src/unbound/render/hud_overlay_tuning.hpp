/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#ifndef UNBOUND_APP_HUD_OVERLAY_TUNING_HPP
#define UNBOUND_APP_HUD_OVERLAY_TUNING_HPP

#include <imgui.h>

#include <cstdint>

#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

// Tuning for the 3D path's ImGui-foreground-draw-list HUD overlays: the
// hit-confirmation marker, the 3D nameplate/health bar, the corner debug
// force widget, and the attach-indicator arrow. Screen-pixel geometry and
// ImU32 colors, kept apart from the drawing code (hud_overlays.cpp) as a data
// leaf. Colors/sizes shared with the 2D path live in render/visuals.hpp. The
// center crosshair's constants live in render/hud_layout.hpp's
// defaultHudLines (it is a HUD layout element, not a fixed overlay). Also the
// HUD's warning amber, which the loadout screen shares.
namespace unbound::render {

// The HUD's warning amber: the fps readout below 95% of its cap (hud.cpp), and the loadout
// screen's preview card title (app/loadout_screen.cpp).
constexpr ImU32 k_hud_warning_amber = IM_COL32(240, 210, 60, 255);

// Hit-confirmation marker: an X (diagonal arms), distinct from the + crosshair,
// shown over the aim point for k_hitmarker_duration_ns after a confirmed hit.
constexpr float k_hitmarker_arm_px = 7.0f;
constexpr float k_hitmarker_gap_px = 4.0f;
constexpr float k_hitmarker_thickness_px = 2.0f;
constexpr ImU32 k_hitmarker_color = IM_COL32(235, 60, 40, 235);
constexpr std::int64_t k_hitmarker_duration_ns = 500'000'000;  // 500 ms

// Predicted-hit marker: the hit marker's X, thin and white, over the aim point for
// k_hitmarker_duration_ns after a joined client's prediction saw an own hit.
constexpr float k_hitmarker_predicted_thickness_px = 1.0f;
constexpr ImU32 k_hitmarker_predicted_color = IM_COL32(255, 255, 255, 235);

// The hurt ring's plain-damage colour (render/hurt_ring.hpp): the hit marker's own red, derived
// from k_hitmarker_color's own r, g, b (never restated as a separate literal) as a `Color`
// (matching `render::k_overcharge_color`, the overcharge ring's colour) so the draw code (hud.cpp)
// hands either ring's colour to one mesh routine; its alpha is 255 and unused, alpha is supplied
// per vertex.
constexpr Color k_hurt_ring_color{static_cast<U8>((k_hitmarker_color >> IM_COL32_R_SHIFT) & 0xFF),
                                  static_cast<U8>((k_hitmarker_color >> IM_COL32_G_SHIFT) & 0xFF),
                                  static_cast<U8>((k_hitmarker_color >> IM_COL32_B_SHIFT) & 0xFF),
                                  255};
// The mesh resolution of both crosshair rings, the overcharge ring and the hurt ring (hud.cpp's
// drawDamageRings): per ring, radial rows
// sample render::overchargeRingVertexAlpha over [border - width, border] and
// render::hurtRingVertexAlpha over [border, render::hurtRingOuterPx], angular segments sample
// render::hurtArcWeight's own bearing/feather shape (and the arc's reach) all the way round
// -- both are pure rendering-quality knobs, no pure function depends on either, chosen generous
// enough that the mesh's own linear interpolation between samples reads as a smooth gradient
// rather than countable steps.
constexpr int k_hurt_ring_radial_rows = 16;
constexpr int k_hurt_ring_angular_segments = 96;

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

// Corner force widget: drawn at the `debug_vectors` HUD element's resolved rect (never a
// world-space object, so it never moves or scales with the camera), sized/positioned by that
// element's `size=`/`offset=` in configs/default.hud.cfg. k_widget_size_px stays the reference
// square the arrow-scale math below assumes -- it matches the element's default 160x160 size but
// does not itself place the box.
constexpr float k_widget_size_px = 160.0f;         // arrow-scale reference side length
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

// Two force labels closer together than this (Euclidean, screen px) overprint into an unreadable
// smear -- net force with nothing else pushing sits exactly on top of gravity's own arrow, for
// instance. A little taller than one line of the widget's own text (see hud_overlays_3d.cpp's
// placeForceLabel).
constexpr float k_force_label_min_separation_px = 14.0f;

// A force's on-screen arrow (widget-center to its scaled tip) must reach at least this length
// (px) before its label is drawn at all. k_debug_vector_min_accel_mm_per_s2 (visuals.hpp) already
// gates movement/air-drag in world space, but that gate does not guarantee a visible arrow once
// scaled to the widget's pixels-per-(m/s^2) -- without this, a handful of near-zero vectors (e.g.
// a near-cancelled net force) still stack their labels beside whatever arrow happens to be there.
constexpr float k_force_arrow_min_length_px = 6.0f;

// Two of the widget's arrows (drawn from the same shared center) whose tips land within this many
// screen pixels of each other read as one arrowhead overprinting another (e.g. the grey ground-
// normal echo sitting exactly on a green thrust arrow) -- the shorter of the pair is nudged
// sideways by k_force_arrow_offset_px, perpendicular to its own direction, so both stay visible.
constexpr float k_force_arrow_coincidence_px = 2.0f;
constexpr float k_force_arrow_offset_px = 6.0f;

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
// pointing at the lock face within the ski field's reach (drawAttachIndicator3d).
// Screen-space HUD only.
constexpr float k_attach_arrow_radius_px =
    46.0f;  // crosshair center -> arrowhead base (HUD-central)
constexpr float k_attach_arrow_length_px = 12.0f;               // arrowhead base -> tip
constexpr float k_attach_arrow_half_px = 8.0f;                  // arrowhead half-width
constexpr ImU32 k_attach_white = IM_COL32(240, 240, 245, 240);  // attached, safely riding

// Tab scoreboard: one shared ImGui table (ui/scoreboard_layout.hpp groups its
// rows into per-team blocks), framed only around each block's own row span,
// never with whole-table grid borders.
// Vertical space between two blocks' row spans, inside the same table.
constexpr float k_scoreboard_block_gap_px = 8.0f;
// The Tab scoreboard window's top edge, as a fraction of the UI height.
constexpr float k_scoreboard_top_fraction = 0.12f;
// Space the Tab scoreboard window keeps free below it, in logical px.
constexpr float k_scoreboard_bottom_margin_px = 12.0f;
// Outline thickness of the per-block frame drawn after EndTable().
constexpr float k_scoreboard_frame_thickness_px = 1.5f;
// The team-name row's full-row background wash, tinted from the block's team effect colour
// at this alpha -- low enough that the row still reads as a wash, not a solid team-colored bar.
constexpr int k_scoreboard_name_row_bg_alpha = 60;
// Total row's background highlight, distinct from the RowBg zebra striping.
constexpr ImU32 k_scoreboard_total_row_bg_color = IM_COL32(255, 255, 255, 30);
// The spectators group's frame: a neutral grey, no team's colour.
constexpr ImU32 k_scoreboard_spectator_frame_color = IM_COL32(170, 170, 170, 255);
// Clear space between the spectators group's text and its frame's left and right lines, in logical
// px, and half the space between two of its columns: the label's "+" or "-" stands free of the
// line beside it.
constexpr float k_scoreboard_spectator_padding_x_px = 8.0f;

// The "not ready" veil over a weapon or arm row ("grayed out overlay over selected weapon"): a
// chaingun spinning up, an arm charging toward its spin-up, an arm-slot weapon deploying.
// Engineering: grey enough to read as greyed out, translucent enough that the row's text and bar
// stay readable through it.
constexpr ImU32 k_not_ready_overlay_color = IM_COL32(70, 70, 70, 170);

}  // namespace unbound::render

#endif  // UNBOUND_APP_HUD_OVERLAY_TUNING_HPP
