#include "src/fpsz/render/renderer.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {

namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr int k_arc_segments = 16;

SDL_FPoint worldToScreen(const Camera& camera, double world_x, double world_z) {
    SDL_FPoint p;
    p.x = static_cast<float>(camera.m_origin_screen_x + world_x * camera.m_pixels_per_mm);
    p.y = static_cast<float>(camera.m_origin_screen_y - world_z * camera.m_pixels_per_mm);
    return p;
}

// Appends a filled circular-arc fan (center + arc points) to vertices/indices.
void appendArcFan(std::vector<SDL_Vertex>* vertices, std::vector<int>* indices,
                  const Camera& camera, double center_x, double center_z, double radius,
                  double angle_start, double angle_end, const SDL_FColor& color) {
    const int base_index = static_cast<int>(vertices->size());

    SDL_Vertex center_vertex;
    center_vertex.position = worldToScreen(camera, center_x, center_z);
    center_vertex.color = color;
    center_vertex.tex_coord = SDL_FPoint{0.0f, 0.0f};
    vertices->push_back(center_vertex);

    for (int i = 0; i <= k_arc_segments; ++i) {
        const double angle =
            angle_start + (angle_end - angle_start) * static_cast<double>(i) / k_arc_segments;
        const double wx = center_x + radius * std::cos(angle);
        const double wz = center_z + radius * std::sin(angle);

        SDL_Vertex v;
        v.position = worldToScreen(camera, wx, wz);
        v.color = color;
        v.tex_coord = SDL_FPoint{0.0f, 0.0f};
        vertices->push_back(v);
    }

    for (int i = 1; i <= k_arc_segments; ++i) {
        indices->push_back(base_index);
        indices->push_back(base_index + i);
        indices->push_back(base_index + i + 1);
    }
}

// Draws a labeled arrow from `from` to `to` on an ImGui draw list.
void drawArrow(ImDrawList* draw_list, ImVec2 from, ImVec2 to, ImU32 color, const char* label) {
    draw_list->AddLine(from, to, color, 2.0f);

    const ImVec2 delta{to.x - from.x, to.y - from.y};
    const float len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (len > 1.0f) {
        const ImVec2 unit{delta.x / len, delta.y / len};
        const ImVec2 perp{-unit.y, unit.x};
        constexpr float k_head_len = 9.0f;
        constexpr float k_head_width = 4.5f;
        const ImVec2 base{to.x - unit.x * k_head_len, to.y - unit.y * k_head_len};
        const ImVec2 left{base.x + perp.x * k_head_width, base.y + perp.y * k_head_width};
        const ImVec2 right{base.x - perp.x * k_head_width, base.y - perp.y * k_head_width};
        draw_list->AddTriangleFilled(to, left, right, color);
    }
    if (label != nullptr) {
        draw_list->AddText(ImVec2(to.x + 4.0f, to.y + 4.0f), color, label);
    }
}

// Pill/capsule: a rounded-bottom cap, a straight cylindrical body, and a
// rounded-top cap. `base_z` is the ground-contact point (the capsule's
// lowest point), matching how physics treats the player as a point
// sitting on the contact surface. `center_x` here is a *screen-space
// horizontal world coordinate* (signed distance along the slice), not
// necessarily true world x.
void drawCapsule(SDL_Renderer* renderer, const Camera& camera, double center_x, double base_z,
                 const SDL_FColor& color) {
    const double bottom_cap_z = base_z + k_ego_radius_mm;
    const double top_cap_z = base_z + k_ego_height_mm - k_ego_radius_mm;

    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    // Bottom hemisphere (lower half: angles pi..2pi).
    appendArcFan(&vertices, &indices, camera, center_x, bottom_cap_z, k_ego_radius_mm, k_pi,
                 2.0 * k_pi, color);
    // Top hemisphere (upper half: angles 0..pi).
    appendArcFan(&vertices, &indices, camera, center_x, top_cap_z, k_ego_radius_mm, 0.0, k_pi,
                 color);

    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));

    // Cylindrical body connecting the two caps' equators.
    const SDL_FPoint body[4] = {
        worldToScreen(camera, center_x - k_ego_radius_mm, bottom_cap_z),
        worldToScreen(camera, center_x + k_ego_radius_mm, bottom_cap_z),
        worldToScreen(camera, center_x + k_ego_radius_mm, top_cap_z),
        worldToScreen(camera, center_x - k_ego_radius_mm, top_cap_z),
    };
    const SDL_Vertex body_vertices[4] = {
        {body[0], color, SDL_FPoint{0.0f, 0.0f}},
        {body[1], color, SDL_FPoint{0.0f, 0.0f}},
        {body[2], color, SDL_FPoint{0.0f, 0.0f}},
        {body[3], color, SDL_FPoint{0.0f, 0.0f}},
    };
    const int body_indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, body_vertices, 4, body_indices, 6);
}

// Draws a capsule (two semicircular caps + a connecting rectangle)
// between two arbitrary points in the slice+z render plane, oriented
// along the line between them -- unlike drawCapsule (always vertical,
// for the upright ego), this can point any direction, e.g. a
// projectile's actual swept path over one tick (so a fast ball reads as
// a continuous shape from where it was to where it is, instead of a
// dot that visibly jumps tick to tick). Falls back to a plain circle at
// from_s/from_z if the two points coincide (e.g. just spawned, or
// resting and not moving this tick).
void drawSweptCapsule(SDL_Renderer* renderer, const Camera& camera, double from_s, double from_z,
                      double to_s, double to_z, double radius, const SDL_FColor& color) {
    const double ds = to_s - from_s;
    const double dz = to_z - from_z;
    const double sweep_length = std::sqrt(ds * ds + dz * dz);

    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    if (sweep_length < 1e-6) {
        appendArcFan(&vertices, &indices, camera, from_s, from_z, radius, 0.0, 2.0 * k_pi, color);
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                           indices.data(), static_cast<int>(indices.size()));
        return;
    }

    const double theta = std::atan2(dz, ds);
    // Tail cap (at "from"): half circle facing away from "to".
    appendArcFan(&vertices, &indices, camera, from_s, from_z, radius, theta + k_pi / 2.0,
                 theta + 3.0 * k_pi / 2.0, color);
    // Head cap (at "to"): half circle facing the direction of travel.
    appendArcFan(&vertices, &indices, camera, to_s, to_z, radius, theta - k_pi / 2.0,
                 theta + k_pi / 2.0, color);

    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));

    // Rectangular body connecting the two caps' equators, perpendicular
    // to the direction of travel.
    const double perp_s = -std::sin(theta) * radius;
    const double perp_z = std::cos(theta) * radius;
    const SDL_FPoint body[4] = {
        worldToScreen(camera, from_s + perp_s, from_z + perp_z),
        worldToScreen(camera, to_s + perp_s, to_z + perp_z),
        worldToScreen(camera, to_s - perp_s, to_z - perp_z),
        worldToScreen(camera, from_s - perp_s, from_z - perp_z),
    };
    const SDL_Vertex body_vertices[4] = {
        {body[0], color, SDL_FPoint{0.0f, 0.0f}},
        {body[1], color, SDL_FPoint{0.0f, 0.0f}},
        {body[2], color, SDL_FPoint{0.0f, 0.0f}},
        {body[3], color, SDL_FPoint{0.0f, 0.0f}},
    };
    const int body_indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, body_vertices, 4, body_indices, 6);
}

}  // namespace

double sliceCoordinate(const Slice& slice, double world_x, double world_y) {
    return dot(Vec3d{world_x - slice.m_origin.m_x, world_y - slice.m_origin.m_y, 0.0},
               slice.m_direction);
}

Vec3d screenToWorld(const Camera& camera, const Slice& slice, float screen_x, float screen_y) {
    const double s = (screen_x - camera.m_origin_screen_x) / camera.m_pixels_per_mm;
    const double world_z = (camera.m_origin_screen_y - screen_y) / camera.m_pixels_per_mm;
    return Vec3d{slice.m_origin.m_x + slice.m_direction.m_x * s,
                 slice.m_origin.m_y + slice.m_direction.m_y * s, world_z};
}

void sliceVisibleRange(const Slice& slice, const GameMap& map, double* s_min, double* s_max) {
    const double half_width_mm = map.m_width_m * 1000.0 / 2.0;
    const double half_depth_mm = map.m_depth_m * 1000.0 / 2.0;

    double lo = -std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::max();

    // Clips [lo, hi] against one axis-aligned slab (the map's x or y
    // bound), the way ray/AABB intersection does.
    const auto clip_axis = [&](double origin, double dir, double half_extent) {
        if (std::abs(dir) < 1e-12) return;  // line is constant along this axis; no constraint here
        double t0 = (-half_extent - origin) / dir;
        double t1 = (half_extent - origin) / dir;
        if (t0 > t1) std::swap(t0, t1);
        lo = std::max(lo, t0);
        hi = std::min(hi, t1);
    };
    clip_axis(slice.m_origin.m_x, slice.m_direction.m_x, half_width_mm);
    clip_axis(slice.m_origin.m_y, slice.m_direction.m_y, half_depth_mm);

    *s_min = lo;
    *s_max = hi;
}

Camera makeDefaultCamera(int window_width, int window_height) {
    Camera camera;
    camera.m_pixels_per_mm = k_max_pixels_per_mm;
    camera.m_origin_screen_x = window_width / 2.0;
    camera.m_origin_screen_y = window_height - 100.0;  // ground line 100px above the bottom edge
    return camera;
}

double minPixelsPerMm(const GameMap& map, const Slice& slice, int window_width) {
    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);
    return window_width / (s_max - s_min);
}

void applyZoom(Camera* camera, double wheel_y, double min_pixels_per_mm) {
    constexpr double k_zoom_step_factor = 1.15;
    camera->m_pixels_per_mm *= std::pow(k_zoom_step_factor, wheel_y);
    if (camera->m_pixels_per_mm < min_pixels_per_mm) camera->m_pixels_per_mm = min_pixels_per_mm;
    if (camera->m_pixels_per_mm > k_max_pixels_per_mm)
        camera->m_pixels_per_mm = k_max_pixels_per_mm;
}

void followCamera(Camera* camera, double target_slice_coord, double target_world_z,
                  const GameMap& map, const Slice& slice, int window_width, int window_height) {
    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);
    const double half_visible_width_mm = window_width / (2.0 * camera->m_pixels_per_mm);

    double center = target_slice_coord;
    const double min_center = s_min + half_visible_width_mm;
    const double max_center = s_max - half_visible_width_mm;
    if (min_center > max_center) {
        center = (s_min + s_max) / 2.0;  // whole in-map segment already fits on screen
    } else if (center > max_center) {
        center = max_center;
    } else if (center < min_center) {
        center = min_center;
    }

    camera->m_origin_screen_x = window_width / 2.0 - center * camera->m_pixels_per_mm;
    // No horizontal-edge-style clamp vertically (the map has no height
    // boundary), so this just centers the player vertically on screen.
    camera->m_origin_screen_y = window_height / 2.0 + target_world_z * camera->m_pixels_per_mm;
}

void drawGround(SDL_Renderer* renderer, const Camera& camera, const GameMap& map,
                const Slice& slice, int window_width, int window_height) {
    constexpr int k_samples = 160;
    const double half_width_mm = window_width / (2.0 * camera.m_pixels_per_mm);
    // Sample relative to the camera's *current* center (in slice
    // coordinates), not slice-distance 0 -- otherwise, once the camera
    // has followed the player away from the origin, the sampled range
    // can miss the visible window entirely.
    const double center_s =
        (window_width / 2.0 - camera.m_origin_screen_x) / camera.m_pixels_per_mm;

    std::vector<SDL_FPoint> curve_points;
    curve_points.reserve(k_samples + 1);
    for (int i = 0; i <= k_samples; ++i) {
        const double s = center_s - half_width_mm + (2.0 * half_width_mm) * i / k_samples;
        const double world_x = slice.m_origin.m_x + slice.m_direction.m_x * s;
        const double world_y = slice.m_origin.m_y + slice.m_direction.m_y * s;
        const GroundSample ground = sampleGround(map, world_x, world_y);
        curve_points.push_back(worldToScreen(camera, s, ground.m_height_mm));
    }

    // Solid-looking fill: a vertical curtain from the curve down to the
    // bottom of the window.
    SDL_SetRenderDrawColor(renderer, 70, 60, 55, 255);
    for (const SDL_FPoint& p : curve_points) {
        SDL_RenderLine(renderer, p.x, p.y, p.x, static_cast<float>(window_height));
    }

    SDL_SetRenderDrawColor(renderer, 150, 140, 130, 255);
    SDL_RenderLines(renderer, curve_points.data(), static_cast<int>(curve_points.size()));
}

void drawPlayer(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                const PlayerState& state) {
    const double s = sliceCoordinate(slice, static_cast<double>(state.m_position.m_x),
                                     static_cast<double>(state.m_position.m_y));
    drawCapsule(renderer, camera, s, static_cast<double>(state.m_position.m_z),
                SDL_FColor{0.3f, 0.8f, 0.5f, 1.0f});
}

void drawTrail(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
               const std::vector<TrailEntry>& trail, std::int64_t now_ns) {
    constexpr std::int64_t k_trail_lifetime_ns = 1'000'000'000;  // 1 second
    constexpr float k_start_alpha = 0.5f;

    for (const TrailEntry& entry : trail) {
        const std::int64_t age_ns = now_ns - entry.m_timestamp_ns;
        if (age_ns < 0 || age_ns >= k_trail_lifetime_ns) continue;

        const float age_fraction =
            static_cast<float>(age_ns) / static_cast<float>(k_trail_lifetime_ns);
        const float alpha = k_start_alpha * (1.0f - age_fraction);

        const double s = sliceCoordinate(slice, static_cast<double>(entry.m_position.m_x),
                                         static_cast<double>(entry.m_position.m_y));
        drawCapsule(renderer, camera, s, static_cast<double>(entry.m_position.m_z),
                    SDL_FColor{0.3f, 0.8f, 0.5f, alpha});
    }
}

// Draws one projectile's fading trail (one historical position per
// physics tick, same fade curve as DrawTrail) as a chain of capsules
// connecting consecutive ticks' positions -- a continuous swept path,
// like DrawProjectiles' own prev-to-current capsule, instead of
// isolated per-tick dots that could visibly gap apart at high speed.
// `trail` is chronological (oldest first); each segment is colored by
// its older (trailing) endpoint's age, so the path fades smoothly from
// tail to head.
void drawProjectileTrail(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                         const std::vector<TrailEntry>& trail, std::int64_t now_ns) {
    constexpr std::int64_t k_trail_lifetime_ns = 1'000'000'000;  // 1 second
    constexpr float k_start_alpha = 0.5f;

    for (std::size_t i = 0; i + 1 < trail.size(); ++i) {
        const TrailEntry& from_entry = trail[i];
        const TrailEntry& to_entry = trail[i + 1];
        const std::int64_t age_ns = now_ns - from_entry.m_timestamp_ns;
        if (age_ns < 0 || age_ns >= k_trail_lifetime_ns) continue;

        const float age_fraction =
            static_cast<float>(age_ns) / static_cast<float>(k_trail_lifetime_ns);
        const float alpha = k_start_alpha * (1.0f - age_fraction);

        const double from_s = sliceCoordinate(slice, static_cast<double>(from_entry.m_position.m_x),
                                              static_cast<double>(from_entry.m_position.m_y));
        const double to_s = sliceCoordinate(slice, static_cast<double>(to_entry.m_position.m_x),
                                            static_cast<double>(to_entry.m_position.m_y));
        drawSweptCapsule(renderer, camera, from_s, static_cast<double>(from_entry.m_position.m_z),
                         to_s, static_cast<double>(to_entry.m_position.m_z), k_projectile_radius_mm,
                         SDL_FColor{0.85f, 0.15f, 0.15f, alpha});
    }
}

void drawDebugVectors(const Camera& camera, const Slice& slice, const PlayerState& state) {
    ImDrawList* draw_list = ImGui::GetForegroundDrawList();

    const double center_s = sliceCoordinate(slice, static_cast<double>(state.m_position.m_x),
                                            static_cast<double>(state.m_position.m_y));
    const double center_z = static_cast<double>(state.m_position.m_z) + k_ego_height_mm * 0.5;
    const SDL_FPoint origin_sdl = worldToScreen(camera, center_s, center_z);
    const ImVec2 origin(origin_sdl.x, origin_sdl.y);

    // Fixed screen-space scale (independent of camera zoom) so the
    // overlay stays legible at any zoom level: gravity always draws at
    // ~70px.
    constexpr double k_accel_pixels_per_unit = 70.0 / k_gravity_mm_per_second2;
    constexpr double k_min_accel_to_draw = 50.0;  // mm/s^2, skip near-zero arrows

    // Projects a world-space (x,y,z) vector onto the slice's horizontal
    // axis (for screen x) and keeps z as screen y, so an arrow lying
    // entirely along the slice direction draws as purely horizontal
    // regardless of the slice's actual world-space angle.
    const auto accel_point = [&](const Vec3d& a) {
        const double horizontal = dot(Vec3d{a.m_x, a.m_y, 0.0}, slice.m_direction);
        return ImVec2(origin.x + static_cast<float>(horizontal * k_accel_pixels_per_unit),
                      origin.y - static_cast<float>(a.m_z * k_accel_pixels_per_unit));
    };

    drawArrow(draw_list, origin, accel_point(state.m_debug_gravity_accel),
              IM_COL32(255, 80, 80, 255), "gravity");
    if (dot(state.m_debug_movement_accel, state.m_debug_movement_accel) >
        k_min_accel_to_draw * k_min_accel_to_draw) {
        drawArrow(draw_list, origin, accel_point(state.m_debug_movement_accel),
                  IM_COL32(255, 180, 60, 255), "movement");
    }
    if (dot(state.m_debug_air_drag_accel, state.m_debug_air_drag_accel) >
        k_min_accel_to_draw * k_min_accel_to_draw) {
        drawArrow(draw_list, origin, accel_point(state.m_debug_air_drag_accel),
                  IM_COL32(100, 160, 255, 255), "air drag");
    }
    if (state.m_jetting) {
        drawArrow(draw_list, origin, accel_point(state.m_debug_thrust_accel),
                  IM_COL32(80, 255, 120, 255), "thrust");
    }
    drawArrow(draw_list, origin, accel_point(state.m_debug_net_accel), IM_COL32(255, 255, 255, 255),
              "net");

    // Ground perpendicular: only relevant near the ground (the closer to
    // a real contact, the more it matters), and drawn at true world
    // scale -- from the ground itself, through the ego's full height,
    // and 1m further -- rather than a fixed-length debug arrow, so it
    // reads as "this is the surface's actual tilt here", not a force.
    constexpr double k_ground_normal_show_distance_mm = 2000.0;        // 2m
    constexpr double k_ground_normal_extension_above_ego_mm = 1000.0;  // 1m
    const double height_above_ground_mm =
        static_cast<double>(state.m_position.m_z) - state.m_debug_ground_height_mm;
    if (height_above_ground_mm < k_ground_normal_show_distance_mm) {
        const double line_length_mm = k_ego_height_mm + k_ground_normal_extension_above_ego_mm;
        const double normal_horizontal =
            dot(Vec3d{state.m_debug_ground_normal.m_x, state.m_debug_ground_normal.m_y, 0.0},
                slice.m_direction);
        const SDL_FPoint ground_point_sdl =
            worldToScreen(camera, center_s, state.m_debug_ground_height_mm);
        const SDL_FPoint line_end_sdl = worldToScreen(
            camera, center_s + normal_horizontal * line_length_mm,
            state.m_debug_ground_height_mm + state.m_debug_ground_normal.m_z * line_length_mm);
        draw_list->AddLine(ImVec2(ground_point_sdl.x, ground_point_sdl.y),
                           ImVec2(line_end_sdl.x, line_end_sdl.y), IM_COL32(160, 160, 160, 255),
                           1.0f);
    }
}

void drawProjectiles(SDL_Renderer* renderer, const Camera& camera, const Slice& slice,
                     const std::vector<ProjectileState>& projectiles) {
    const SDL_FColor red{0.85f, 0.15f, 0.15f, 1.0f};
    for (const ProjectileState& p : projectiles) {
        // A capsule spanning this tick's actual swept path (prev ->
        // current), not just a circle at the current position -- a fast
        // ball can otherwise visibly "jump" between ticks instead of
        // reading as continuous motion.
        const double prev_s = sliceCoordinate(slice, static_cast<double>(p.m_prev_position.m_x),
                                              static_cast<double>(p.m_prev_position.m_y));
        const double s = sliceCoordinate(slice, static_cast<double>(p.m_position.m_x),
                                         static_cast<double>(p.m_position.m_y));
        drawSweptCapsule(renderer, camera, prev_s, static_cast<double>(p.m_prev_position.m_z), s,
                         static_cast<double>(p.m_position.m_z), k_projectile_radius_mm, red);
    }
}

BirdsEyeCamera makeBirdsEyeCamera(const GameMap& map, int window_width, int window_height) {
    const double margin_px = 40.0;
    const double usable_width = window_width - 2.0 * margin_px;
    const double usable_height = window_height - 2.0 * margin_px;
    const double pixels_per_mm =
        std::min(usable_width / (map.m_width_m * 1000.0), usable_height / (map.m_depth_m * 1000.0));

    BirdsEyeCamera camera;
    camera.m_pixels_per_mm = pixels_per_mm;
    camera.m_origin_screen_x = window_width / 2.0;
    camera.m_origin_screen_y = window_height / 2.0;
    return camera;
}

Vec3d birdsEyeScreenToWorld(const BirdsEyeCamera& camera, float screen_x, float screen_y) {
    return Vec3d{(screen_x - camera.m_origin_screen_x) / camera.m_pixels_per_mm,
                 (screen_y - camera.m_origin_screen_y) / camera.m_pixels_per_mm, 0.0};
}

void drawBirdsEyeView(SDL_Renderer* renderer, const BirdsEyeCamera& camera, const GameMap& map,
                      const Vec3d* spawn_point, float mouse_x, float mouse_y) {
    constexpr int k_grid_samples = 60;
    const double half_width_mm = map.m_width_m * 1000.0 / 2.0;
    const double half_depth_mm = map.m_depth_m * 1000.0 / 2.0;
    const double cell_w = (2.0 * half_width_mm) / k_grid_samples;
    const double cell_h = (2.0 * half_depth_mm) / k_grid_samples;

    // First pass: sample heights so the shading can normalize against
    // this map's actual min/max instead of an assumed range.
    std::vector<double> heights(static_cast<std::size_t>(k_grid_samples) * k_grid_samples);
    double min_height = 1e18;
    double max_height = -1e18;
    for (int iy = 0; iy < k_grid_samples; ++iy) {
        const double world_y = -half_depth_mm + (iy + 0.5) * cell_h;
        for (int ix = 0; ix < k_grid_samples; ++ix) {
            const double world_x = -half_width_mm + (ix + 0.5) * cell_w;
            const double h = sampleGround(map, world_x, world_y).m_height_mm;
            heights[static_cast<std::size_t>(iy) * k_grid_samples + ix] = h;
            min_height = std::min(min_height, h);
            max_height = std::max(max_height, h);
        }
    }
    const double height_range = std::max(1.0, max_height - min_height);

    for (int iy = 0; iy < k_grid_samples; ++iy) {
        const double world_y = -half_depth_mm + iy * cell_h;
        for (int ix = 0; ix < k_grid_samples; ++ix) {
            const double world_x = -half_width_mm + ix * cell_w;
            const double h = heights[static_cast<std::size_t>(iy) * k_grid_samples + ix];
            const double t = (h - min_height) / height_range;  // 0=lowest, 1=highest
            const Uint8 shade = static_cast<Uint8>(40.0 + 180.0 * t);

            const float sx0 =
                static_cast<float>(camera.m_origin_screen_x + world_x * camera.m_pixels_per_mm);
            const float sy0 =
                static_cast<float>(camera.m_origin_screen_y + world_y * camera.m_pixels_per_mm);
            const float sx1 = static_cast<float>(camera.m_origin_screen_x +
                                                 (world_x + cell_w) * camera.m_pixels_per_mm);
            const float sy1 = static_cast<float>(camera.m_origin_screen_y +
                                                 (world_y + cell_h) * camera.m_pixels_per_mm);

            const SDL_FRect rect{sx0, sy0, sx1 - sx0, sy1 - sy0};
            SDL_SetRenderDrawColor(renderer, shade, shade, static_cast<Uint8>(shade * 0.9), 255);
            SDL_RenderFillRect(renderer, &rect);
        }
    }

    // Map boundary outline.
    SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
    const SDL_FRect border{
        static_cast<float>(camera.m_origin_screen_x - half_width_mm * camera.m_pixels_per_mm),
        static_cast<float>(camera.m_origin_screen_y - half_depth_mm * camera.m_pixels_per_mm),
        static_cast<float>(2.0 * half_width_mm * camera.m_pixels_per_mm),
        static_cast<float>(2.0 * half_depth_mm * camera.m_pixels_per_mm),
    };
    SDL_RenderRect(renderer, &border);

    if (spawn_point != nullptr) {
        const float px = static_cast<float>(camera.m_origin_screen_x +
                                            spawn_point->m_x * camera.m_pixels_per_mm);
        const float py = static_cast<float>(camera.m_origin_screen_y +
                                            spawn_point->m_y * camera.m_pixels_per_mm);

        // Crosshair marker at the chosen spawn point.
        SDL_SetRenderDrawColor(renderer, 255, 220, 60, 255);
        SDL_RenderLine(renderer, px - 8, py, px + 8, py);
        SDL_RenderLine(renderer, px, py - 8, px, py + 8);

        // Live preview line out to the current mouse position, showing
        // the slice direction that would be picked by clicking now.
        SDL_SetRenderDrawColor(renderer, 255, 220, 60, 160);
        SDL_RenderLine(renderer, px, py, mouse_x, mouse_y);
    }
}

}  // namespace fpsz
