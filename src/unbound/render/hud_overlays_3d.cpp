#include "src/unbound/render/hud_overlays_3d.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/physics/surface_contact.hpp"
#include "src/unbound/render/entity_renderer.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"  // k_shield_bar_color
#include "src/unbound/render/hud_common.hpp"            // drawSpawnMarkerScreen
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/attach_support.hpp"  // isFaceGripLoaded

namespace unbound::render {

void drawNameplate3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                     unbound::PlayerState const& state, char const* name) {
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const total_height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    unbound::render3d::Vec3 anchor = toRenderVec3(state.position);
    anchor.z += total_height_mm + k_nameplate_world_gap_mm;

    unbound::render3d::ScreenPoint const top = unbound::render3d::worldToScreen(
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

    // Shield overlay: semi-transparent blue over the bar frame (same rect as
    // the white frame above), filled left-to-right by shield fraction, drawn
    // AFTER the health fill so it overlays it -- mirrors renderer.cpp's
    // drawCapsuleStatusBars layering.
    float const shield_frac = shieldFraction(state);
    draw_list->AddRectFilled(
        ImVec2(inner_left - b, bar_top_y - b),
        ImVec2(inner_left - b + (bar_w + 2.0f * b) * shield_frac, bar_bottom_y + b),
        render::k_shield_bar_color);

    if (name != nullptr && name[0] != '\0') {
        ImVec2 const text_size = ImGui::CalcTextSize(name);
        ImVec2 const text_pos(x - text_size.x * 0.5f,
                              bar_top_y - b - unbound::k_status_bar_gap_px - text_size.y);
        // White, pulled toward the team hue for a teamed agent (visuals.hpp).
        SDL_FColor const plate =
            unbound::teamTinted(SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f}, state.team_id);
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
// (shared via render/visuals.hpp), factored out here since the widget draws several of these from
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
// baked into this file.
void drawDebugForceWidget3d(unbound::render3d::Camera3D const& camera, HudRect const& rect,
                            unbound::PlayerState const& state) {
    unbound::render3d::CameraBasis const basis = unbound::render3d::cameraBasis(camera);
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };

    ImVec2 const box_min(rect.x, rect.y);
    ImVec2 const box_max(rect.x + rect.w, rect.y + rect.h);
    draw_list->AddRectFilled(box_min, box_max, k_widget_bg_color, k_widget_corner_radius_px);
    ImVec2 const center((box_min.x + box_max.x) * 0.5f, (box_min.y + box_max.y) * 0.5f);

    // Labels are placed only after every arrow this widget draws is known (placeForceLabel needs
    // the full set to push a later force's label clear of an earlier one it lands on).
    std::vector<ImVec2> placed_labels;

    // accel is state.debug.*_accel in mm/s^2 (physics' native scale, see
    // physics/state.hpp); /1000 converts to m/s^2 to match
    // k_widget_px_per_m_per_s2 before rotating into the view and scaling.
    auto const arrow_for = [&](unbound::Vec3d const& accel, unbound::DebugForceStyle const& style) {
        unbound::render3d::Vec3 const accel_mm{accel.x, accel.y, accel.z};
        double const screen_dx = unbound::render3d::dot(basis.right, accel_mm) / 1000.0;
        double const screen_dy = -unbound::render3d::dot(basis.up, accel_mm) / 1000.0;
        ImVec2 const to_px(center.x + static_cast<float>(screen_dx * k_widget_px_per_m_per_s2),
                           center.y + static_cast<float>(screen_dy * k_widget_px_per_m_per_s2));
        ImU32 const color = im_color(style.color);
        drawScreenArrow(draw_list, center, to_px, color);
        if (style.label != nullptr) {
            ImVec2 label_pos(to_px.x + 4.0f, to_px.y + 4.0f);
            placeForceLabel(&placed_labels, &label_pos);
            draw_list->AddText(label_pos, color, style.label);
        }
    };

    arrow_for(state.debug.gravity_accel, unbound::k_debug_gravity_style);
    if (unbound::dot(state.debug.movement_accel, state.debug.movement_accel) >
        unbound::k_debug_vector_min_accel_mm_per_s2 * unbound::k_debug_vector_min_accel_mm_per_s2) {
        arrow_for(state.debug.movement_accel, unbound::k_debug_movement_style);
    }
    if (unbound::dot(state.debug.air_drag_accel, state.debug.air_drag_accel) >
        unbound::k_debug_vector_min_accel_mm_per_s2 * unbound::k_debug_vector_min_accel_mm_per_s2) {
        arrow_for(state.debug.air_drag_accel, unbound::k_debug_air_drag_style);
    }
    if (state.jetting) {
        arrow_for(state.debug.thrust_accel, unbound::k_debug_thrust_style);
    }
    arrow_for(state.debug.net_accel, unbound::k_debug_net_style);

    // Ground normal echo (unit direction, fixed widget-space length -- see
    // k_widget_normal_length_px above; no accel scale applies).
    unbound::render3d::Vec3 const normal{state.debug.ground_normal.x, state.debug.ground_normal.y,
                                         state.debug.ground_normal.z};
    double const normal_dx = unbound::render3d::dot(basis.right, normal);
    double const normal_dy = -unbound::render3d::dot(basis.up, normal);
    ImVec2 const normal_to_px(center.x + static_cast<float>(normal_dx * k_widget_normal_length_px),
                              center.y + static_cast<float>(normal_dy * k_widget_normal_length_px));
    drawScreenArrow(draw_list, center, normal_to_px,
                    im_color(unbound::k_debug_ground_normal_color));
}

// The `debug_vectors` element's own shipped default (render/hud_layout.hpp's defaultHudLines),
// parsed once: the fallback rect drawDebugVectors3d uses when the active HUD layout carries no
// debug_vectors element at all (a null layout, or a personal `.hud.cfg` that predates this
// element) -- one source of truth for that rect (`anchor=top-right offset=-16,60`, below the
// ping/fps cluster) rather than a second copy of its numbers here.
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
                           int viewport_h, unbound::PlayerState const& state,
                           unbound::GameMap const& map) {
    // attach_refused is a single 100 Hz sim tick's one-shot flag but this draws
    // once per render frame, so it's latched into a wall-clock timer here --
    // same timestamp-and-compare shape as the hit-confirmation marker
    // (k_hitmarker_duration_ns), sized for this render-local (non-networked)
    // flag instead of a cross-thread event buffer.
    static double last_refused_at_s = -1e9;
    if (state.attach_refused) last_refused_at_s = ImGui::GetTime();
    bool const refused_flash =
        ImGui::GetTime() - last_refused_at_s < k_attach_refused_flash_duration_s;

    unbound::render3d::Vec3 dir{};  // world direction the arrow points (need not be unit)
    ImU32 color = 0;

    bool const latched = state.structure_supported || state.wall_supported;
    if (latched) {
        if (!ui::isFaceGripLoaded(state)) {
            // Riding, but the grip bears no load on this face (a walkable roof/bridge/floor, or
            // any structure shallower than the sim's grip taper allows) -- the ordinary ski
            // contact carries the body, so this reads as skiing, not attaching: no arrow.
            return;
        }
        // Into the face (-outward normal); rotates with the normal as the ride
        // curves, which is what swings the arrowhead around the crosshair.
        unbound::Vec3<double> const& n = state.attach_normal;
        dir = {-n.x, -n.y, -n.z};
        color = k_attach_white;  // safely attached; no speed hysteresis anymore
    } else {
        // Nearest surface a fresh ski grab could take: this is purely a
        // wall-ride affordance, so it needs a STEEP face (below the sim's own
        // walk/ski cutoff, k_walk_support_cos) -- a flat roof/bridge/floor is
        // walkable, not ski-grabbable, and must show no arrow. Also angle-gated
        // like the sim's fresh attach (not past vertical). No speed gate: the
        // sim's structure attach no longer has one.
        unbound::render3d::EntityRenderer::CapsuleDims const dims =
            capsuleDimsForSuit(state.suit_type);
        double const half_h = 0.5 * (static_cast<double>(dims.cylinder_height_mm) +
                                     2.0 * static_cast<double>(dims.radius_mm));
        unbound::render3d::Vec3 const feet = toRenderVec3(state.position);
        double const cz = feet.z + half_h;  // capsule center (position is at the feet)
        unbound::Vec3<unbound::Length> const center{feet.x * unbound::mm, feet.y * unbound::mm,
                                                    cz * unbound::mm};
        unbound::NearestSurface const near = unbound::nearestStructureSurface(
            map.structures, center, k_attach_indicator_range_mm * unbound::mm);
        if (!near.found) return;
        if (!unbound::isFreshGrabbableFace(near.normal)) return;  // overhang: no fresh grab
        if (unbound::isWalkableFace(near.normal)) return;         // flat/walkable: not a wall
        dir = {near.point.x.numerical_value_in(unbound::mm) - feet.x,
               near.point.y.numerical_value_in(unbound::mm) - feet.y,
               near.point.z.numerical_value_in(unbound::mm) - cz};
        color = refused_flash ? k_attach_red : k_attach_gray_dark;
    }

    // Project the world direction onto the active camera's right/up basis; its
    // screen angle places the arrowhead around the crosshair center.
    unbound::render3d::CameraBasis const basis = unbound::render3d::cameraBasis(camera);
    double const right = unbound::render3d::dot(basis.right, dir);
    double const up = unbound::render3d::dot(basis.up, dir);
    if (right * right + up * up < 1e-12)
        return;  // direction along the view axis: no screen bearing
    double const angle = std::atan2(up, right);
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();
    drawAttachArrowhead(draw_list, static_cast<float>(viewport_w) * 0.5f,
                        static_cast<float>(viewport_h) * 0.5f, angle, color);
}

void drawDebugVectors3d(unbound::render3d::Camera3D const& camera, int viewport_w, int viewport_h,
                        unbound::PlayerState const& state, HudLayout const* layout) {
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
    drawDebugForceWidget3d(camera, rect, state);

    // Ground-normal line: true world-scale (not force-scaled), from the
    // sampled ground point through the capsule's height plus 1m -- mirrors
    // renderer.cpp's drawDebugVectors, minus the slice-horizontal projection
    // (unneeded: the 3D camera already sees the real world x/y).
    unbound::render3d::EntityRenderer::CapsuleDims const dims = capsuleDimsForSuit(state.suit_type);
    double const height_mm =
        static_cast<double>(dims.cylinder_height_mm) + 2.0 * static_cast<double>(dims.radius_mm);
    double const height_above_ground_mm =
        static_cast<double>(unbound::toMillimeters(state.position.z)) -
        state.debug.ground_height_mm;
    if (height_above_ground_mm < unbound::k_ground_normal_show_distance_mm) {
        double const line_length_mm = height_mm + unbound::k_ground_normal_extension_above_ego_mm;
        unbound::render3d::Vec3 const world_xy = toRenderVec3(state.position);
        unbound::render3d::Vec3 const ground_point{world_xy.x, world_xy.y,
                                                   state.debug.ground_height_mm};
        unbound::render3d::Vec3 const normal{
            state.debug.ground_normal.x, state.debug.ground_normal.y, state.debug.ground_normal.z};
        unbound::render3d::Vec3 const line_end = ground_point + normal * line_length_mm;

        unbound::render3d::ScreenPoint const from = unbound::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), ground_point);
        unbound::render3d::ScreenPoint const to = unbound::render3d::worldToScreen(
            camera, static_cast<double>(viewport_w), static_cast<double>(viewport_h), line_end);
        if (!from.behind && !to.behind) {
            ImGui::GetForegroundDrawList()->AddLine(
                ImVec2(static_cast<float>(from.x), static_cast<float>(from.y)),
                ImVec2(static_cast<float>(to.x), static_cast<float>(to.y)),
                IM_COL32(
                    unbound::k_debug_ground_normal_color.r, unbound::k_debug_ground_normal_color.g,
                    unbound::k_debug_ground_normal_color.b, unbound::k_debug_ground_normal_color.a),
                1.0f);
        }
    }
}

}  // namespace unbound::render
