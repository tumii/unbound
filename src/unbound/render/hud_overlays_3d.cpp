/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hud_overlays_3d.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/render/entity_renderer.hpp"
#include "src/unbound/render/grapple_aim_mark.hpp"
#include "src/unbound/render/hud_common.hpp"  // drawSpawnMarkerScreen
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/knowledge_marker.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/suit/suits.hpp"

namespace unbound::render {

// ISSUE 26-10-18-04 Nameplates: dark colours illegible, drawn through bodies
void drawNameplate3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     unbound::PlayerState const& state, char const* name, SDL_FColor name_color,
                     SDL_FColor effect_color) {
    unbound::render3d::EntityRenderer::CapsuleDims const dims =
        capsuleDimsForSuit(state.spawn.suit_type);
    double const total_height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    unbound::render3d::Vec3 anchor = toRenderVec3(state.live.body.position);
    anchor.z += total_height_mm + k_nameplate_world_gap_mm;

    unbound::render3d::ScreenPoint const top = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), anchor);
    if (top.behind) return;

    float const bar_w =
        std::clamp(static_cast<float>(k_nameplate_bar_width_px * k_nameplate_reference_depth_mm /
                                      std::max(top.depth, 1.0)),
                   k_nameplate_bar_width_min_px, k_nameplate_bar_width_max_px);

    double const armor_max = static_cast<double>(suit::describe(state.spawn.suit_type).armor);
    float const health_frac =
        armor_max > 0.0 ? static_cast<float>(std::clamp(
                              static_cast<double>(state.live.vitals.armor) / armor_max, 0.0, 1.0))
                        : 0.0f;

    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    float const b = unbound::k_status_bar_border_px;
    float const x = static_cast<float>(top.x);
    float const bar_bottom_y = static_cast<float>(top.y);
    float const bar_top_y = bar_bottom_y - unbound::k_status_bar_height_px;
    float const inner_left = x - bar_w * 0.5f;
    float const inner_right = inner_left + bar_w;

    // White border frame, dark backing, green fill -- same three-rect stack
    // and same colors as drawCapsuleStatusBars (render/visuals.hpp).
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };
    draw_list->AddRectFilled(ImVec2(inner_left - b, bar_top_y - b),
                             ImVec2(inner_right + b, bar_bottom_y + b),
                             im_color(unbound::k_status_bar_border_color));
    draw_list->AddRectFilled(ImVec2(inner_left, bar_top_y), ImVec2(inner_right, bar_bottom_y),
                             im_color(unbound::k_status_bar_backing_color));
    draw_list->AddRectFilled(ImVec2(inner_left, bar_top_y),
                             ImVec2(inner_left + bar_w * health_frac, bar_bottom_y),
                             im_color(unbound::k_health_fill_color));

    float const shield_frac = shieldFraction(state);
    ImU32 const shield_overlay = IM_COL32(
        static_cast<int>(effect_color.r * 255.0f), static_cast<int>(effect_color.g * 255.0f),
        static_cast<int>(effect_color.b * 255.0f), unbound::k_shield_bar_overlay_alpha);
    draw_list->AddRectFilled(
        ImVec2(inner_left - b, bar_top_y - b),
        ImVec2(inner_left - b + (bar_w + 2.0f * b) * shield_frac, bar_bottom_y + b),
        shield_overlay);

    if (name != nullptr && name[0] != '\0') {
        ImVec2 const text_size = ImGui::CalcTextSize(name);
        ImVec2 const text_pos(x - text_size.x * 0.5f,
                              bar_top_y - b - unbound::k_status_bar_gap_px - text_size.y);
        SDL_FColor const plate = name_color;
        draw_list->AddText(
            text_pos,
            IM_COL32(static_cast<int>(plate.r * 255.0f), static_cast<int>(plate.g * 255.0f),
                     static_cast<int>(plate.b * 255.0f), 255),
            name);
    }
}

void drawSpawnMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                       unbound::render3d::Vec3 const& world_pos,
                       unbound::render3d::Vec3 const& world_dir, double radius_mm, SDL_Color fill,
                       SDL_Color ring, char const* name) {
    unbound::render3d::ScreenPoint const center = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), world_pos);
    if (center.behind) return;

    // On-screen radius: project a point one world-radius to the camera's right
    // and measure the pixel gap. Falls back to the pixel floor if that offset
    // point lands behind the camera (grazing angles).
    unbound::render3d::CameraBasis const basis = unbound::render3d::cameraBasis(camera);
    unbound::render3d::Vec3 const edge = world_pos + basis.right * radius_mm;
    unbound::render3d::ScreenPoint const edge_sp = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), edge);
    float projected_radius_px = k_spawn_marker_min_radius_px;
    if (!edge_sp.behind) {
        double const dx = edge_sp.x - center.x;
        double const dy = edge_sp.y - center.y;
        projected_radius_px = static_cast<float>(std::sqrt(dx * dx + dy * dy));
    }
    // Heading: project a point one world-radius along the spawn facing and take
    // the screen-space delta from the marker center (zero when it lands behind).
    float heading_dx = 0.0f;
    float heading_dy = 0.0f;
    unbound::render3d::ScreenPoint const head_sp = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h),
        world_pos + world_dir * radius_mm);
    if (!head_sp.behind) {
        heading_dx = static_cast<float>(head_sp.x - center.x);
        heading_dy = static_cast<float>(head_sp.y - center.y);
    }
    drawSpawnMarkerScreen(static_cast<float>(center.x), static_cast<float>(center.y),
                          projected_radius_px, fill, ring, name, heading_dx, heading_dy);
}

namespace {

// Filled chevron at radius from (cx, cy), pointing outward along `angle` (math
// convention: ccw, +x right, +y up). Screen y grows downward, so the y basis is
// negated here.
void drawAttachArrowhead(ImDrawList* draw_list, float cx, float cy, double angle, ImU32 color) {
    float const dx = static_cast<float>(std::cos(angle));
    float const dy = static_cast<float>(-std::sin(angle));
    float const px = -dy;  // screen-space perpendicular
    float const py = dx;
    ImVec2 const tip(cx + dx * (k_attach_arrow_radius_px + k_attach_arrow_length_px),
                     cy + dy * (k_attach_arrow_radius_px + k_attach_arrow_length_px));
    ImVec2 const base(cx + dx * k_attach_arrow_radius_px, cy + dy * k_attach_arrow_radius_px);
    ImVec2 const left(base.x + px * k_attach_arrow_half_px, base.y + py * k_attach_arrow_half_px);
    ImVec2 const right(base.x - px * k_attach_arrow_half_px, base.y - py * k_attach_arrow_half_px);
    draw_list->AddTriangleFilled(tip, left, right, color);
}

// Screen-space line + arrowhead, no label -- same arrowhead geometry as renderer.cpp's drawArrow
// (shared via render/visuals.hpp); the widget draws several of these from
// a single shared origin (the widget center) instead of one from a world-projected point. Label
// placement is a separate step (placeForceLabel below): a force's arrow endpoint is not always
// where its own label ends up drawn.
void drawScreenArrow(ImDrawList* draw_list, ImVec2 const& from_px, ImVec2 const& to_px,
                     ImU32 color) {
    draw_list->AddLine(from_px, to_px, color, 2.0f);
    ImVec2 const delta{to_px.x - from_px.x, to_px.y - from_px.y};
    float const len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (len > 1.0f) {
        ImVec2 const unit{delta.x / len, delta.y / len};
        ImVec2 const perp{-unit.y, unit.x};
        ImVec2 const base{to_px.x - unit.x * unbound::k_debug_arrow_head_length_px,
                          to_px.y - unit.y * unbound::k_debug_arrow_head_length_px};
        ImVec2 const left{base.x + perp.x * unbound::k_debug_arrow_head_width_px,
                          base.y + perp.y * unbound::k_debug_arrow_head_width_px};
        ImVec2 const right{base.x - perp.x * unbound::k_debug_arrow_head_width_px,
                           base.y - perp.y * unbound::k_debug_arrow_head_width_px};
        draw_list->AddTriangleFilled(to_px, left, right, color);
    }
}

/// \brief Nudges `*anchor` straight down by `k_force_label_min_separation_px` (in `hud_overlay_
///   tuning.hpp`), repeatedly, until it is at least that far (Euclidean) from every point already
///   in `*placed`, then appends the final position to `*placed`.
/// \detail Two force arrows drawn from the same widget center coincide whenever their underlying
///   accelerations are equal (net force with nothing else pushing sits exactly on gravity's own
///   arrow, for instance) -- their labels would otherwise overprint into an unreadable smear.
///   Called once per labeled arrow, in draw order, so an earlier force's label never moves for a
///   later one; deterministic given the same call order. `placed` accumulates across one widget's
///   whole draw (one vector per `drawDebugForceWidget3d` call).
void placeForceLabel(std::vector<ImVec2>* placed, ImVec2* anchor) {
    for (bool moved = true; moved;) {
        moved = false;
        for (ImVec2 const& p : *placed) {
            float const dx = anchor->x - p.x;
            float const dy = anchor->y - p.y;
            if (dx * dx + dy * dy <
                k_force_label_min_separation_px * k_force_label_min_separation_px) {
                anchor->y += k_force_label_min_separation_px;
                moved = true;
            }
        }
    }
    placed->push_back(*anchor);
}

// One force's arrow, from the widget's shared center to `to_px` -- `length_px` is that arrow's
// TRUE on-screen length (never touched by resolveArrowCoincidences' nudge below), so it keeps
// gating whether the arrow is long enough to label even after `to_px` itself has moved.
// `label == nullptr` for the unlabeled ground-normal echo.
struct WidgetArrow {
    ImVec2 to_px;
    float length_px = 0.0f;
    ImU32 color = 0;
    char const* label = nullptr;
};

/// \brief Nudges the shorter of any two arrows in `*arrows` whose tips land within
///   `k_force_arrow_coincidence_px` (hud_overlay_tuning.hpp) of each other sideways by
///   `k_force_arrow_offset_px`, perpendicular to its own direction from `center`.
/// \detail Two of the widget's arrows read as one overprinting the other whenever their underlying
///   vectors coincide on screen -- a near-zero net force sitting exactly on gravity's own arrow, or
///   the grey ground-normal echo landing on a green thrust arrow. Compares every pair once (`i <
///   j`); of a coinciding pair, the arrow with the smaller `length_px` is nudged (a tie nudges the
///   later one, `j`, for a deterministic result), leaving the longer, more informative arrow
///   exactly where it was computed. A near-zero-length arrow (already at `center`, so it has no
///   direction of its own to be perpendicular to) nudges along a fixed axis instead. Mutates
///   `to_px` only -- `length_px` is left alone, so a later pair's comparison and the label-length
///   gate in `drawDebugForceWidget3d` both keep reading each arrow's true magnitude.
void resolveArrowCoincidences(ImVec2 const& center, std::vector<WidgetArrow>* arrows) {
    for (std::size_t i = 0; i < arrows->size(); ++i) {
        for (std::size_t j = i + 1; j < arrows->size(); ++j) {
            WidgetArrow& a = (*arrows)[i];
            WidgetArrow& b = (*arrows)[j];
            float const dx = a.to_px.x - b.to_px.x;
            float const dy = a.to_px.y - b.to_px.y;
            if (dx * dx + dy * dy >= k_force_arrow_coincidence_px * k_force_arrow_coincidence_px) {
                continue;
            }
            WidgetArrow& shorter = a.length_px < b.length_px ? a : b;
            float const dir_x = shorter.to_px.x - center.x;
            float const dir_y = shorter.to_px.y - center.y;
            float const dir_len = std::sqrt(dir_x * dir_x + dir_y * dir_y);
            ImVec2 const perp =
                dir_len > 1.0f ? ImVec2{-dir_y / dir_len, dir_x / dir_len} : ImVec2{1.0f, 0.0f};
            shorter.to_px.x += perp.x * k_force_arrow_offset_px;
            shorter.to_px.y += perp.y * k_force_arrow_offset_px;
        }
    }
}

// Same vector set, colors, and labels as renderer.cpp's drawDebugVectors
// (render/visuals.hpp's DebugForceStyle constants): gravity, movement (when
// non-negligible), air drag (when non-negligible), thrust (while jetting),
// net -- plus the ground normal (gray, unlabeled, matching the at-ego line's
// look). Arrows radiate from the widget's center; direction is the world
// vector rotated into the current view (screen_dx = dot(camera_right, v),
// screen_dy = -dot(camera_up, v) -- screen y grows downward, so "up" in view
// space is negative screen y). `rect` is the `debug_vectors` HUD element's
// resolved screen rect (render/hud_layout.hpp's resolveHudRect), so the
// widget always sits where the HUD layout puts it rather than a position
// baked into this file. Every arrow (including the ground normal) is
// collected into one list first, so resolveArrowCoincidences can nudge any
// pair of them apart -- not just the labeled ones -- before any of them are
// actually drawn; a label is then only drawn for an arrow whose own
// (pre-nudge) length clears k_force_arrow_min_length_px, so a vector too
// short to read as a visible arrow doesn't still stack a label onto
// whatever else is nearby.
// ISSUE 26-09-07-05 Hairline in the sky while jetting is a debug vector drawn without a head
void drawDebugForceWidget3d(unbound::render3d::Camera3D const& camera, HudRect const& rect,
                            unbound::PlayerState const& state,
                            unbound::PlayerDebugInfo const& debug) {
    unbound::render3d::CameraBasis const basis = unbound::render3d::cameraBasis(camera);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };

    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    draw_list->AddRectFilled(box_min, box_max, k_widget_bg_color, k_widget_corner_radius_px);
    ImVec2 const center((box_min.x + box_max.x) * 0.5f, (box_min.y + box_max.y) * 0.5f);

    // accel is debug.*_accel in mm/s^2 (physics' native scale, see
    // state/debug.hpp); /1000 converts to m/s^2 to match
    // k_widget_px_per_m_per_s2 before rotating into the view and scaling.
    auto const accel_to_px = [&](unbound::Vec3d const& accel) {
        unbound::render3d::Vec3 const accel_mm{accel.x, accel.y, accel.z};
        double const screen_dx = unbound::render3d::dot(basis.right, accel_mm) / 1000.0;
        double const screen_dy = -unbound::render3d::dot(basis.up, accel_mm) / 1000.0;
        return ImVec2(center.x + static_cast<float>(screen_dx * k_widget_px_per_m_per_s2),
                      center.y + static_cast<float>(screen_dy * k_widget_px_per_m_per_s2));
    };

    std::vector<WidgetArrow> arrows;
    auto const push_arrow = [&](ImVec2 const& to_px, unbound::DebugForceStyle const& style) {
        float const dx = to_px.x - center.x;
        float const dy = to_px.y - center.y;
        arrows.push_back(
            WidgetArrow{to_px, std::sqrt(dx * dx + dy * dy), im_color(style.color), style.label});
    };

    push_arrow(accel_to_px(debug.gravity_accel), unbound::k_debug_gravity_style);
    if (unbound::dot(debug.movement_accel, debug.movement_accel) >
        unbound::k_debug_vector_min_accel_mm_per_s2 * unbound::k_debug_vector_min_accel_mm_per_s2) {
        push_arrow(accel_to_px(debug.movement_accel), unbound::k_debug_movement_style);
    }
    if (unbound::dot(debug.air_drag_accel, debug.air_drag_accel) >
        unbound::k_debug_vector_min_accel_mm_per_s2 * unbound::k_debug_vector_min_accel_mm_per_s2) {
        push_arrow(accel_to_px(debug.air_drag_accel), unbound::k_debug_air_drag_style);
    }
    if (state.live.body.jetting) {
        push_arrow(accel_to_px(debug.thrust_accel), unbound::k_debug_thrust_style);
    }
    push_arrow(accel_to_px(debug.net_accel), unbound::k_debug_net_style);

    // Ground normal echo (unit direction, fixed widget-space length -- see
    // k_widget_normal_length_px above; no accel scale applies). Unlabeled, but still takes part in
    // the coincidence pass below (see resolveArrowCoincidences' own doc comment).
    unbound::render3d::Vec3 const normal{debug.ground_normal.x, debug.ground_normal.y,
                                         debug.ground_normal.z};
    double const normal_dx = unbound::render3d::dot(basis.right, normal);
    double const normal_dy = -unbound::render3d::dot(basis.up, normal);
    ImVec2 const normal_to_px(center.x + static_cast<float>(normal_dx * k_widget_normal_length_px),
                              center.y + static_cast<float>(normal_dy * k_widget_normal_length_px));
    arrows.push_back(WidgetArrow{normal_to_px, k_widget_normal_length_px,
                                 im_color(unbound::k_debug_ground_normal_color), nullptr});

    resolveArrowCoincidences(center, &arrows);

    // Labels are placed only after every arrow this widget draws is known (placeForceLabel needs
    // the full set to push a later force's label clear of an earlier one it lands on).
    std::vector<ImVec2> placed_labels;
    for (WidgetArrow const& arrow : arrows) {
        drawScreenArrow(draw_list, center, arrow.to_px, arrow.color);
        if (arrow.label == nullptr || arrow.length_px < k_force_arrow_min_length_px) continue;
        ImVec2 label_pos(arrow.to_px.x + 4.0f, arrow.to_px.y + 4.0f);
        placeForceLabel(&placed_labels, &label_pos);
        draw_list->AddText(label_pos, arrow.color, arrow.label);
    }
}

// The `debug_vectors` element's own shipped default (render/hud_layout.hpp's defaultHudLines),
// parsed once: the fallback rect drawDebugVectors3d uses when the active HUD layout carries no
// debug_vectors element at all (a null layout, or a personal `.hud.cfg` that predates this
// element) -- one source of truth for that rect (left of the right speed bar) rather than a
// second copy of its numbers here.
HudElement const& defaultDebugVectorsElement() {
    static HudLayout const k_layout = parseHudLayout(defaultHudLines());
    for (HudElement const& element : k_layout.elements) {
        if (element.type == HudElementType::k_debug_vectors) return element;
    }
    static HudElement const k_fallback{};
    return k_fallback;  // unreachable: defaultHudLines() always carries one, pinned by
                        // hud_layout_test's DefaultHudLinesTest suite.
}

}  // namespace

void drawAttachIndicator3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, std::optional<unbound::Vec3<double>> face_normal) {
    if (!face_normal.has_value()) return;
    unbound::render3d::Vec3 const dir{-face_normal->x, -face_normal->y, -face_normal->z};
    ImU32 const color = k_attach_white;
    unbound::render3d::CameraBasis const basis = unbound::render3d::cameraBasis(camera);
    double const right = unbound::render3d::dot(basis.right, dir);
    double const up = unbound::render3d::dot(basis.up, dir);
    if (right * right + up * up < 1e-12) return;
    double const angle = std::atan2(up, right);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawAttachArrowhead(draw_list, static_cast<float>(viewport_w) * 0.5f,
                        static_cast<float>(viewport_h) * 0.5f, angle, color);
}

void drawDebugVectors3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        unbound::PlayerState const& state, unbound::PlayerDebugInfo const& debug,
                        HudLayout const* layout) {
    HudElement const* debug_vectors_element = nullptr;
    if (layout != nullptr) {
        for (HudElement const& element : layout->elements) {
            if (element.type == HudElementType::k_debug_vectors) {
                debug_vectors_element = &element;
                break;
            }
        }
    }
    HudElement const& element =
        debug_vectors_element != nullptr ? *debug_vectors_element : defaultDebugVectorsElement();
    HudRect const rect = resolveHudRect(element, static_cast<float>(viewport_w),
                                        static_cast<float>(viewport_h), 0.0f, 0.0f);
    drawDebugForceWidget3d(camera, rect, state, debug);

    // Ground-normal line: true world-scale (not force-scaled), from the
    // sampled ground point through the capsule's height plus 1m -- mirrors
    // renderer.cpp's drawDebugVectors, minus the slice-horizontal projection
    // (unneeded: the 3D camera already sees the real world x/y).
    unbound::render3d::EntityRenderer::CapsuleDims const dims =
        capsuleDimsForSuit(state.spawn.suit_type);
    double const height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    double const height_above_ground_mm =
        static_cast<double>(unbound::toMillimeters(state.live.body.position.z)) -
        debug.ground_height_mm;
    if (height_above_ground_mm < unbound::k_ground_normal_show_distance_mm) {
        double const line_length_mm = height_mm + unbound::k_ground_normal_extension_above_ego_mm;
        unbound::render3d::Vec3 const world_xy = toRenderVec3(state.live.body.position);
        unbound::render3d::Vec3 const ground_point{world_xy.x, world_xy.y, debug.ground_height_mm};
        unbound::render3d::Vec3 const normal{debug.ground_normal.x, debug.ground_normal.y,
                                             debug.ground_normal.z};
        unbound::render3d::Vec3 const line_end = ground_point + normal * line_length_mm;

        unbound::render3d::ScreenPoint const from = unbound::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), ground_point);
        unbound::render3d::ScreenPoint const to = unbound::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), line_end);
        if (!from.behind && !to.behind) {
            ImGui::GetBackgroundDrawList()->AddLine(
                ImVec2(static_cast<float>(from.x), static_cast<float>(from.y)),
                ImVec2(static_cast<float>(to.x), static_cast<float>(to.y)),
                IM_COL32(
                    unbound::k_debug_ground_normal_color.r, unbound::k_debug_ground_normal_color.g,
                    unbound::k_debug_ground_normal_color.b, unbound::k_debug_ground_normal_color.a),
                1.0f);
        }
    }
}

namespace {

constexpr int k_box_corner_count = 4;

/// \brief `color` as an ImGui colour, each channel scaled to 0..255 and truncated.
ImU32 markerColor(SDL_FColor color) {
    return IM_COL32(static_cast<int>(color.r * 255.0f), static_cast<int>(color.g * 255.0f),
                    static_cast<int>(color.b * 255.0f), static_cast<int>(color.a * 255.0f));
}

/// \brief Draws each of `corners` of `box` as two `k_marker_corner_len_px` lines along the box
///   edges from that box corner, `k_marker_corner_thickness_px` thick, in `col`.
void drawMarkerCorners(ImDrawList* draw_list, MarkerBox const& box,
                       std::vector<BoxCorner> const& corners, ImU32 col) {
    auto const corner = [&](float x, float y, float dir_x, float dir_y) {
        draw_list->AddLine(ImVec2(x, y), ImVec2(x + dir_x * k_marker_corner_len_px, y), col,
                           k_marker_corner_thickness_px);
        draw_list->AddLine(ImVec2(x, y), ImVec2(x, y + dir_y * k_marker_corner_len_px), col,
                           k_marker_corner_thickness_px);
    };
    for (BoxCorner const which : corners) {
        switch (which) {
            case BoxCorner::k_top_left:
                corner(box.min_x, box.min_y, 1.0f, 1.0f);
                break;
            case BoxCorner::k_bottom_left:
                corner(box.min_x, box.max_y, 1.0f, -1.0f);
                break;
            case BoxCorner::k_bottom_right:
                corner(box.max_x, box.max_y, -1.0f, -1.0f);
                break;
            case BoxCorner::k_top_right:
                corner(box.max_x, box.min_y, -1.0f, 1.0f);
                break;
        }
    }
}

}  // namespace

void drawFlagMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                      unbound::render3d::Vec3 const& base_mm, unbound::render3d::Vec3 const& top_mm,
                      SDL_FColor color, char const* label) {
    unbound::render3d::ScreenPoint const base_sp = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), base_mm);
    unbound::render3d::ScreenPoint const top_sp = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), top_mm);
    if (base_sp.behind || top_sp.behind) return;

    constexpr float k_label_font_px = 14.0f;

    MarkerBox const box = markerBox(static_cast<float>(base_sp.x), static_cast<float>(base_sp.y),
                                    static_cast<float>(top_sp.x), static_cast<float>(top_sp.y));
    float const min_y = box.min_y;
    float const cx = (box.min_x + box.max_x) * 0.5f;

    ImU32 const col = markerColor(color);
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    drawMarkerCorners(draw_list, box, knowledgeCorners(k_box_corner_count), col);

    ImVec2 const text_size = ImGui::GetFont()->CalcTextSizeA(k_label_font_px, 1.0e9f, 0.0f, label);
    ImVec2 const text_pos(cx - text_size.x * 0.5f, min_y - text_size.y - 4.0f);
    ImU32 const halo = IM_COL32(0, 0, 0, 255);
    draw_list->AddText(ImGui::GetFont(), k_label_font_px,
                       ImVec2(text_pos.x - 1.0f, text_pos.y - 1.0f), halo, label);
    draw_list->AddText(ImGui::GetFont(), k_label_font_px,
                       ImVec2(text_pos.x + 1.0f, text_pos.y + 1.0f), halo, label);
    draw_list->AddText(ImGui::GetFont(), k_label_font_px, text_pos, col, label);
}

void drawKnowledgeMarker3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                           int viewport_h, unbound::render3d::Vec3 const& base_mm,
                           unbound::render3d::Vec3 const& top_mm, SDL_FColor color, int quarters) {
    if (quarters <= 0) return;
    unbound::render3d::ScreenPoint const base_sp = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), base_mm);
    unbound::render3d::ScreenPoint const top_sp = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), top_mm);
    if (base_sp.behind || top_sp.behind) return;
    MarkerBox const box = markerBox(static_cast<float>(base_sp.x), static_cast<float>(base_sp.y),
                                    static_cast<float>(top_sp.x), static_cast<float>(top_sp.y));
    drawMarkerCorners(ImGui::GetBackgroundDrawList(), box, knowledgeCorners(quarters),
                      markerColor(color));
}

void drawGrappleNoAttachMark3d(unbound::render3d::Camera3D const& camera, int viewport_w,
                               int viewport_h, unbound::render3d::Vec3 const& end_mm) {
    unbound::render3d::ScreenPoint const center = unbound::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), end_mm);
    if (center.behind) return;
    std::array<MarkLine, 2> const lines =
        grappleNoAttachMarkLines(static_cast<float>(center.x), static_cast<float>(center.y));
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
    ImU32 const halo = IM_COL32(0, 0, 0, 255);
    ImU32 const color = ImGui::ColorConvertFloat4ToU32(
        ImVec4{k_grapple_no_attach_mark_color[0], k_grapple_no_attach_mark_color[1],
               k_grapple_no_attach_mark_color[2], k_grapple_no_attach_mark_color[3]});
    float const halo_thickness =
        k_grapple_no_attach_mark_thickness_px + 2.0f * k_grapple_no_attach_mark_halo_px;
    for (MarkLine const& line : lines) {
        draw_list->AddLine(ImVec2{line.x0, line.y0}, ImVec2{line.x1, line.y1}, halo,
                           halo_thickness);
    }
    for (MarkLine const& line : lines) {
        draw_list->AddLine(ImVec2{line.x0, line.y0}, ImVec2{line.x1, line.y1}, color,
                           k_grapple_no_attach_mark_thickness_px);
    }
}

}  // namespace unbound::render
