#include "src/fpsz/app/hud_overlays.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

#include "src/fpsz/app/entity_visual_tuning.hpp"  // k_shield_bar_color
#include "src/fpsz/app/hud_overlay_tuning.hpp"
#include "src/fpsz/app/spawn_marker.hpp"
#include "src/fpsz/app/suit_render.hpp"
#include "src/fpsz/physics/surface_contact.hpp"
#include "src/fpsz/render/visuals.hpp"
#include "src/fpsz/render3d/entity_renderer.hpp"

namespace fpsz::app {

void drawCrosshair(int viewport_w, int viewport_h) {
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const cx = static_cast<float>(viewport_w) * 0.5f;
    float const cy = static_cast<float>(viewport_h) * 0.5f;
    float const inner = k_crosshair_gap_px;
    float const outer = k_crosshair_gap_px + k_crosshair_arm_px;
    draw_list->AddLine(ImVec2(cx - outer, cy), ImVec2(cx - inner, cy), k_crosshair_color,
                       k_crosshair_thickness_px);
    draw_list->AddLine(ImVec2(cx + inner, cy), ImVec2(cx + outer, cy), k_crosshair_color,
                       k_crosshair_thickness_px);
    draw_list->AddLine(ImVec2(cx, cy - outer), ImVec2(cx, cy - inner), k_crosshair_color,
                       k_crosshair_thickness_px);
    draw_list->AddLine(ImVec2(cx, cy + inner), ImVec2(cx, cy + outer), k_crosshair_color,
                       k_crosshair_thickness_px);
}

void drawHitMarker(float center_x, float center_y) {
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const inner = k_hitmarker_gap_px;
    float const outer = k_hitmarker_gap_px + k_hitmarker_arm_px;
    draw_list->AddLine(ImVec2(center_x - outer, center_y - outer),
                       ImVec2(center_x - inner, center_y - inner), k_hitmarker_color,
                       k_hitmarker_thickness_px);
    draw_list->AddLine(ImVec2(center_x + inner, center_y + inner),
                       ImVec2(center_x + outer, center_y + outer), k_hitmarker_color,
                       k_hitmarker_thickness_px);
    draw_list->AddLine(ImVec2(center_x - outer, center_y + outer),
                       ImVec2(center_x - inner, center_y + inner), k_hitmarker_color,
                       k_hitmarker_thickness_px);
    draw_list->AddLine(ImVec2(center_x + inner, center_y - inner),
                       ImVec2(center_x + outer, center_y - outer), k_hitmarker_color,
                       k_hitmarker_thickness_px);
}

void drawNameplate3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     fpsz::PlayerState const& state, char const* name) {
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const total_height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    fpsz::render3d::Vec3 anchor = toRenderVec3(state.position);
    anchor.z += total_height_mm + k_nameplate_world_gap_mm;

    fpsz::render3d::ScreenPoint const top = fpsz::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), anchor);
    if (top.behind) return;

    float const bar_w =
        std::clamp(static_cast<float>(k_nameplate_bar_width_px * k_nameplate_reference_depth_mm /
                                      std::max(top.depth, 1.0)),
                   k_nameplate_bar_width_min_px, k_nameplate_bar_width_max_px);

    double const armor_max = static_cast<double>(armorMaxForSuitType(state.suit_type));
    float const health_frac =
        armor_max > 0.0
            ? static_cast<float>(std::clamp(static_cast<double>(state.armor) / armor_max, 0.0, 1.0))
            : 0.0f;

    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    float const b = fpsz::k_status_bar_border_px;
    float const x = static_cast<float>(top.x);
    float const bar_bottom_y = static_cast<float>(top.y);
    float const bar_top_y = bar_bottom_y - fpsz::k_status_bar_height_px;
    float const inner_left = x - bar_w * 0.5f;
    float const inner_right = inner_left + bar_w;

    // White border frame, dark backing, green fill -- same three-rect stack
    // and same colors as drawCapsuleStatusBars (render/visuals.hpp).
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };
    draw_list->AddRectFilled(ImVec2(inner_left - b, bar_top_y - b),
                             ImVec2(inner_right + b, bar_bottom_y + b),
                             im_color(fpsz::k_status_bar_border_color));
    draw_list->AddRectFilled(ImVec2(inner_left, bar_top_y), ImVec2(inner_right, bar_bottom_y),
                             im_color(fpsz::k_status_bar_backing_color));
    draw_list->AddRectFilled(ImVec2(inner_left, bar_top_y),
                             ImVec2(inner_left + bar_w * health_frac, bar_bottom_y),
                             im_color(fpsz::k_health_fill_color));

    // Shield overlay: semi-transparent blue over the bar frame (same rect as
    // the white frame above), filled left-to-right by shield fraction, drawn
    // AFTER the health fill so it overlays it -- mirrors renderer.cpp's
    // drawCapsuleStatusBars layering.
    float const shield_frac = shieldFraction(state);
    draw_list->AddRectFilled(
        ImVec2(inner_left - b, bar_top_y - b),
        ImVec2(inner_left - b + (bar_w + 2.0f * b) * shield_frac, bar_bottom_y + b),
        k_shield_bar_color);

    if (name != nullptr && name[0] != '\0') {
        ImVec2 const text_size = ImGui::CalcTextSize(name);
        ImVec2 const text_pos(x - text_size.x * 0.5f,
                              bar_top_y - b - fpsz::k_status_bar_gap_px - text_size.y);
        draw_list->AddText(text_pos, IM_COL32(255, 255, 255, 255), name);
    }
}

void drawSpawnMarkerScreen(float cx, float cy, float projected_radius_px, SDL_Color fill,
                           SDL_Color ring, char const* name, float heading_dx, float heading_dy) {
    SpawnMarkerRing const geom =
        spawnMarkerRing(projected_radius_px, k_spawn_marker_min_radius_px,
                        k_spawn_marker_min_thickness_px, k_spawn_marker_ring_thickness_fraction);
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    ImU32 const fill_col = IM_COL32(fill.r, fill.g, fill.b, k_spawn_marker_fill_alpha);
    ImU32 const ring_col = IM_COL32(ring.r, ring.g, ring.b, 255);
    ImVec2 const center(cx, cy);
    draw_list->AddCircleFilled(center, geom.radius_px, fill_col, 0);
    draw_list->AddCircle(center, geom.radius_px, ring_col, 0, geom.thickness_px);

    // Heading indicator: a ring-edge arrow along the spawn facing. `heading_*`
    // is a screen-space direction (each view supplies it in its own projection);
    // a ~zero vector means "no heading known", so nothing is drawn.
    double const hlen = std::sqrt(static_cast<double>(heading_dx) * heading_dx +
                                  static_cast<double>(heading_dy) * heading_dy);
    if (hlen > 1e-3) {
        constexpr float k_heading_len_px = 14.0f;  // reach beyond the ring
        constexpr float k_heading_head_px = 5.0f;  // arrowhead half-size
        float const ux = static_cast<float>(heading_dx / hlen);
        float const uy = static_cast<float>(heading_dy / hlen);
        ImVec2 const base(cx + ux * geom.radius_px, cy + uy * geom.radius_px);
        ImVec2 const tip(cx + ux * (geom.radius_px + k_heading_len_px),
                         cy + uy * (geom.radius_px + k_heading_len_px));
        draw_list->AddLine(base, tip, ring_col, geom.thickness_px);
        ImVec2 const px(-uy, ux);  // screen-space perpendicular
        ImVec2 const wing(tip.x - ux * k_heading_head_px, tip.y - uy * k_heading_head_px);
        draw_list->AddTriangleFilled(
            tip, ImVec2(wing.x + px.x * k_heading_head_px, wing.y + px.y * k_heading_head_px),
            ImVec2(wing.x - px.x * k_heading_head_px, wing.y - px.y * k_heading_head_px), ring_col);
    }

    if (name != nullptr && name[0] != '\0') {
        ImVec2 const text_size = ImGui::CalcTextSize(name);
        ImVec2 const text_pos(cx - text_size.x * 0.5f,
                              cy - geom.radius_px - geom.thickness_px - text_size.y - 2.0f);
        draw_list->AddRectFilled(
            ImVec2(text_pos.x - 3.0f, text_pos.y - 1.0f),
            ImVec2(text_pos.x + text_size.x + 3.0f, text_pos.y + text_size.y + 1.0f),
            k_spawn_marker_label_bg, 3.0f);
        draw_list->AddText(text_pos, k_spawn_marker_label_fg, name);
    }
}

void drawSpawnMarker3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                       fpsz::render3d::Vec3 const& world_pos, fpsz::render3d::Vec3 const& world_dir,
                       double radius_mm, SDL_Color fill, SDL_Color ring, char const* name) {
    fpsz::render3d::ScreenPoint const center = fpsz::render3d::worldToScreen(
        camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), world_pos);
    if (center.behind) return;

    // On-screen radius: project a point one world-radius to the camera's right
    // and measure the pixel gap. Falls back to the pixel floor if that offset
    // point lands behind the camera (grazing angles).
    fpsz::render3d::CameraBasis const basis = fpsz::render3d::cameraBasis(camera);
    fpsz::render3d::Vec3 const edge = world_pos + basis.right * radius_mm;
    fpsz::render3d::ScreenPoint const edge_sp = fpsz::render3d::worldToScreen(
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
    fpsz::render3d::ScreenPoint const head_sp = fpsz::render3d::worldToScreen(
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

// Screen-space line + arrowhead + optional label -- same arrowhead geometry
// as renderer.cpp's drawArrow (shared via render/visuals.hpp), factored out
// here since the widget draws several of these from a single shared origin
// (the widget center) instead of one from a world-projected point.
void drawScreenArrow(ImDrawList* draw_list, ImVec2 const& from_px, ImVec2 const& to_px, ImU32 color,
                     char const* label) {
    draw_list->AddLine(from_px, to_px, color, 2.0f);
    ImVec2 const delta{to_px.x - from_px.x, to_px.y - from_px.y};
    float const len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (len > 1.0f) {
        ImVec2 const unit{delta.x / len, delta.y / len};
        ImVec2 const perp{-unit.y, unit.x};
        ImVec2 const base{to_px.x - unit.x * fpsz::k_debug_arrow_head_length_px,
                          to_px.y - unit.y * fpsz::k_debug_arrow_head_length_px};
        ImVec2 const left{base.x + perp.x * fpsz::k_debug_arrow_head_width_px,
                          base.y + perp.y * fpsz::k_debug_arrow_head_width_px};
        ImVec2 const right{base.x - perp.x * fpsz::k_debug_arrow_head_width_px,
                           base.y - perp.y * fpsz::k_debug_arrow_head_width_px};
        draw_list->AddTriangleFilled(to_px, left, right, color);
    }
    if (label != nullptr) {
        draw_list->AddText(ImVec2(to_px.x + 4.0f, to_px.y + 4.0f), color, label);
    }
}

// Same vector set, colors, and labels as renderer.cpp's drawDebugVectors
// (render/visuals.hpp's DebugForceStyle constants): gravity, movement (when
// non-negligible), air drag (when non-negligible), thrust (while jetting),
// net -- plus the ground normal (gray, unlabeled, matching the at-ego line's
// look). Arrows radiate from the widget's center; direction is the world
// vector rotated into the current view (screen_dx = dot(camera_right, v),
// screen_dy = -dot(camera_up, v) -- screen y grows downward, so "up" in view
// space is negative screen y).
void drawDebugForceWidget3d(fpsz::render3d::Camera3D const& camera, int viewport_w,
                            fpsz::PlayerState const& state) {
    fpsz::render3d::CameraBasis const basis = fpsz::render3d::cameraBasis(camera);
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };

    ImVec2 const box_min(static_cast<float>(viewport_w) - k_widget_margin_px - k_widget_size_px,
                         k_widget_margin_px);
    ImVec2 const box_max(box_min.x + k_widget_size_px, box_min.y + k_widget_size_px);
    draw_list->AddRectFilled(box_min, box_max, k_widget_bg_color, k_widget_corner_radius_px);
    ImVec2 const center((box_min.x + box_max.x) * 0.5f, (box_min.y + box_max.y) * 0.5f);

    // accel is state.debug.*_accel in mm/s^2 (physics' native scale, see
    // physics/state.hpp); /1000 converts to m/s^2 to match
    // k_widget_px_per_m_per_s2 before rotating into the view and scaling.
    auto const arrow_for = [&](fpsz::Vec3d const& accel, fpsz::DebugForceStyle const& style) {
        fpsz::render3d::Vec3 const accel_mm{accel.x, accel.y, accel.z};
        double const screen_dx = fpsz::render3d::dot(basis.right, accel_mm) / 1000.0;
        double const screen_dy = -fpsz::render3d::dot(basis.up, accel_mm) / 1000.0;
        ImVec2 const to_px(center.x + static_cast<float>(screen_dx * k_widget_px_per_m_per_s2),
                           center.y + static_cast<float>(screen_dy * k_widget_px_per_m_per_s2));
        drawScreenArrow(draw_list, center, to_px, im_color(style.color), style.label);
    };

    arrow_for(state.debug.gravity_accel, fpsz::k_debug_gravity_style);
    if (fpsz::dot(state.debug.movement_accel, state.debug.movement_accel) >
        fpsz::k_debug_vector_min_accel_mm_per_s2 * fpsz::k_debug_vector_min_accel_mm_per_s2) {
        arrow_for(state.debug.movement_accel, fpsz::k_debug_movement_style);
    }
    if (fpsz::dot(state.debug.air_drag_accel, state.debug.air_drag_accel) >
        fpsz::k_debug_vector_min_accel_mm_per_s2 * fpsz::k_debug_vector_min_accel_mm_per_s2) {
        arrow_for(state.debug.air_drag_accel, fpsz::k_debug_air_drag_style);
    }
    if (state.jetting) {
        arrow_for(state.debug.thrust_accel, fpsz::k_debug_thrust_style);
    }
    arrow_for(state.debug.net_accel, fpsz::k_debug_net_style);

    // Ground normal echo (unit direction, fixed widget-space length -- see
    // k_widget_normal_length_px above; no accel scale applies).
    fpsz::render3d::Vec3 const normal{state.debug.ground_normal.x, state.debug.ground_normal.y,
                                      state.debug.ground_normal.z};
    double const normal_dx = fpsz::render3d::dot(basis.right, normal);
    double const normal_dy = -fpsz::render3d::dot(basis.up, normal);
    ImVec2 const normal_to_px(center.x + static_cast<float>(normal_dx * k_widget_normal_length_px),
                              center.y + static_cast<float>(normal_dy * k_widget_normal_length_px));
    drawScreenArrow(draw_list, center, normal_to_px, im_color(fpsz::k_debug_ground_normal_color),
                    nullptr);
}

}  // namespace

void drawAttachIndicator3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                           fpsz::PlayerState const& state, fpsz::GameMap const& map) {
    // attach_refused is a single 100 Hz sim tick's one-shot flag but this draws
    // once per render frame, so it's latched into a wall-clock timer here --
    // same timestamp-and-compare shape as the hit-confirmation marker
    // (k_hitmarker_duration_ns), sized for this render-local (non-networked)
    // flag instead of a cross-thread event buffer.
    static double last_refused_at_s = -1e9;
    if (state.attach_refused) last_refused_at_s = ImGui::GetTime();
    bool const refused_flash =
        ImGui::GetTime() - last_refused_at_s < k_attach_refused_flash_duration_s;

    fpsz::render3d::Vec3 dir{};  // world direction the arrow points (need not be unit)
    ImU32 color = 0;

    if (state.structure_supported && fpsz::isWalkableFace(state.attach_normal)) {
        return;  // walkable roof/bridge/floor, not a wall ride: no arrow
    }

    if (state.structure_supported) {
        // Into the face (-outward normal); rotates with the normal as the ride
        // curves, which is what swings the arrowhead around the crosshair.
        fpsz::Vec3<double> const& n = state.attach_normal;
        dir = {-n.x, -n.y, -n.z};
        color = k_attach_white;  // safely attached; no speed hysteresis anymore
    } else {
        // Nearest surface a fresh ski grab could take: this is purely a
        // wall-ride affordance, so it needs a STEEP face (below the sim's own
        // walk/ski cutoff, k_walk_support_cos) -- a flat roof/bridge/floor is
        // walkable, not ski-grabbable, and must show no arrow. Also angle-gated
        // like the sim's fresh attach (not past vertical). No speed gate: the
        // sim's structure attach no longer has one.
        fpsz::render3d::EntityRenderer::CapsuleDims const dims =
            capsuleDimsForSuit(state.suit_type);
        double const half_h = 0.5 * (static_cast<double>(dims.cylinder_height_mm) +
                                     2.0 * static_cast<double>(dims.radius_mm));
        fpsz::render3d::Vec3 const feet = toRenderVec3(state.position);
        double const cz = feet.z + half_h;  // capsule center (position is at the feet)
        fpsz::Vec3<fpsz::Length> const center{feet.x * fpsz::mm, feet.y * fpsz::mm, cz * fpsz::mm};
        fpsz::NearestSurface const near = fpsz::nearestStructureSurface(
            map.structures, center, k_attach_indicator_range_mm * fpsz::mm);
        if (!near.found) return;
        if (!fpsz::isFreshGrabbableFace(near.normal)) return;  // overhang: no fresh grab
        if (fpsz::isWalkableFace(near.normal)) return;         // flat/walkable: not a wall
        dir = {near.point.x.numerical_value_in(fpsz::mm) - feet.x,
               near.point.y.numerical_value_in(fpsz::mm) - feet.y,
               near.point.z.numerical_value_in(fpsz::mm) - cz};
        color = refused_flash ? k_attach_red : k_attach_gray_dark;
    }

    // Project the world direction onto the active camera's right/up basis; its
    // screen angle places the arrowhead around the crosshair center.
    fpsz::render3d::CameraBasis const basis = fpsz::render3d::cameraBasis(camera);
    double const right = fpsz::render3d::dot(basis.right, dir);
    double const up = fpsz::render3d::dot(basis.up, dir);
    if (right * right + up * up < 1e-12)
        return;  // direction along the view axis: no screen bearing
    double const angle = std::atan2(up, right);
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    drawAttachArrowhead(draw_list, static_cast<float>(viewport_w) * 0.5f,
                        static_cast<float>(viewport_h) * 0.5f, angle, color);
}

void drawDebugVectors3d(fpsz::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        fpsz::PlayerState const& state) {
    drawDebugForceWidget3d(camera, viewport_w, state);

    // Ground-normal line: true world-scale (not force-scaled), from the
    // sampled ground point through the capsule's height plus 1m -- mirrors
    // renderer.cpp's drawDebugVectors, minus the slice-horizontal projection
    // (unneeded: the 3D camera already sees the real world x/y).
    fpsz::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    double const height_above_ground_mm =
        static_cast<double>(fpsz::toMillimeters(state.position.z)) - state.debug.ground_height_mm;
    if (height_above_ground_mm < fpsz::k_ground_normal_show_distance_mm) {
        double const line_length_mm = height_mm + fpsz::k_ground_normal_extension_above_ego_mm;
        fpsz::render3d::Vec3 const world_xy = toRenderVec3(state.position);
        fpsz::render3d::Vec3 const ground_point{world_xy.x, world_xy.y,
                                                state.debug.ground_height_mm};
        fpsz::render3d::Vec3 const normal{state.debug.ground_normal.x, state.debug.ground_normal.y,
                                          state.debug.ground_normal.z};
        fpsz::render3d::Vec3 const line_end = ground_point + normal * line_length_mm;

        fpsz::render3d::ScreenPoint const from = fpsz::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), ground_point);
        fpsz::render3d::ScreenPoint const to = fpsz::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), line_end);
        if (!from.behind && !to.behind) {
            ImGui::GetForegroundDrawList()->AddLine(
                ImVec2(static_cast<float>(from.x), static_cast<float>(from.y)),
                ImVec2(static_cast<float>(to.x), static_cast<float>(to.y)),
                IM_COL32(fpsz::k_debug_ground_normal_color.r, fpsz::k_debug_ground_normal_color.g,
                         fpsz::k_debug_ground_normal_color.b, fpsz::k_debug_ground_normal_color.a),
                1.0f);
        }
    }
}

void drawScoreboard(std::vector<fpsz::PlayerScore> const& scores,
                    std::vector<fpsz::PlayerTag> const& roster,
                    std::vector<fpsz::PlayerState> const& bots, int window_width,
                    int window_height) {
    auto const name_for = [&](std::uint64_t id) -> std::string {
        for (fpsz::PlayerTag const& t : roster) {
            if (t.agent_id == id) return t.name;
        }
        for (fpsz::PlayerState const& b : bots) {
            if (b.agent_id == id) return botName(b.suit_type);
        }
        return "agent " + std::to_string(id);
    };
    std::vector<fpsz::PlayerScore> rows = scores;
    std::sort(rows.begin(), rows.end(), [](fpsz::PlayerScore const& a, fpsz::PlayerScore const& b) {
        return a.kills != b.kills ? a.kills > b.kills : a.damage_dealt > b.damage_dealt;
    });

    ImGui::SetNextWindowPos(ImVec2(window_width * 0.5f, window_height * 0.12f), ImGuiCond_Always,
                            ImVec2(0.5f, 0.0f));
    ImGui::Begin("Scoreboard", nullptr,
                 ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings);
    if (ImGui::BeginTable("scores", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
        for (char const* header : {"player", "K", "D", "dmg", "recv", "top m/s"}) {
            ImGui::TableSetupColumn(header);
        }
        ImGui::TableHeadersRow();
        for (fpsz::PlayerScore const& s : rows) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(name_for(s.agent_id).c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.kills));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.deaths));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_dealt));
            ImGui::TableNextColumn();
            ImGui::Text("%lld", static_cast<long long>(s.damage_taken));
            ImGui::TableNextColumn();
            ImGui::Text("%.1f", static_cast<double>(s.top_speed_mm_s) / 1000.0);
        }
        ImGui::EndTable();
    }
    ImGui::End();
}

}  // namespace fpsz::app
