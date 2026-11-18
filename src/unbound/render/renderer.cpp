#include "src/unbound/render/renderer.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/baton_parts.hpp"
#include "src/unbound/animation/buckler_pose.hpp"
#include "src/unbound/animation/grapple_pose.hpp"
#include "src/unbound/animation/gripper_pose.hpp"
#include "src/unbound/animation/speed_lance_pose.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/render/bounds_grid_tuning.hpp"
#include "src/unbound/render/buckler_flash.hpp"
#include "src/unbound/render/buckler_slice.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/hover_mine_pose.hpp"
#include "src/unbound/render/melee_trail.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/overcharge_visual.hpp"
#include "src/unbound/render/rubber_patch_visual.hpp"
#include "src/unbound/render/shield_flash.hpp"
#include "src/unbound/render/shield_regen.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/slice_ground.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/rope.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/kinematics/weapon.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr int k_arc_segments = 16;

SDL_FPoint worldToScreen(Camera const& camera, double world_x, double world_z) {
    SDL_FPoint p;
    p.x = static_cast<float>(camera.origin_screen_x + world_x * camera.pixels_per_mm);
    p.y = static_cast<float>(camera.origin_screen_y - world_z * camera.pixels_per_mm);
    return p;
}

// `color`'s rgb scaled by `scale` (alpha untouched) -- the 2D counterpart of
// entity_effects.cpp's own scaledRgb, used by drawArm to darken the body colour the same way the
// 3D addArm does (render::k_arm_darken_scale).
SDL_FColor scaledColor(SDL_FColor color, double scale) {
    return {static_cast<float>(color.r * scale), static_cast<float>(color.g * scale),
            static_cast<float>(color.b * scale), color.a};
}

// Appends a filled circular-arc fan (center + arc points) to vertices/indices. Every arc point
// below `min_z` is raised onto it, so with the centre at or above `min_z` the fan is the arc's
// sector clipped to `z >= min_z`.
void appendArcFan(std::vector<SDL_Vertex>* vertices, std::vector<int>* indices,
                  Camera const& camera, double center_x, double center_z, double radius,
                  double angle_start, double angle_end, SDL_FColor const& color,
                  double min_z = -std::numeric_limits<double>::infinity()) {
    int const base_index = static_cast<int>(vertices->size());

    SDL_Vertex center_vertex;
    center_vertex.position = worldToScreen(camera, center_x, center_z);
    center_vertex.color = color;
    center_vertex.tex_coord = SDL_FPoint{0.0f, 0.0f};
    vertices->push_back(center_vertex);

    for (int i = 0; i <= k_arc_segments; ++i) {
        double const angle =
            angle_start + (angle_end - angle_start) * static_cast<double>(i) / k_arc_segments;
        double const wx = center_x + radius * std::cos(angle);
        double const wz = std::max(center_z + radius * std::sin(angle), min_z);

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

// Screen-space (already-projected pixel) filled circle -- the SDL_Renderer equivalent of
// ImDrawList::AddCircleFilled, for symbols placed by render/minimap_layout.hpp math rather than
// the world Camera above.
void appendScreenCircleFan(std::vector<SDL_Vertex>* vertices, std::vector<int>* indices,
                           SDL_FPoint center, float radius_px, SDL_FColor const& color) {
    int const base_index = static_cast<int>(vertices->size());
    vertices->push_back(SDL_Vertex{center, color, SDL_FPoint{0.0f, 0.0f}});
    for (int i = 0; i <= k_arc_segments; ++i) {
        double const angle = 2.0 * k_pi * static_cast<double>(i) / k_arc_segments;
        SDL_FPoint const p{center.x + radius_px * static_cast<float>(std::cos(angle)),
                           center.y + radius_px * static_cast<float>(std::sin(angle))};
        vertices->push_back(SDL_Vertex{p, color, SDL_FPoint{0.0f, 0.0f}});
    }
    for (int i = 1; i <= k_arc_segments; ++i) {
        indices->push_back(base_index);
        indices->push_back(base_index + i);
        indices->push_back(base_index + i + 1);
    }
}

void drawScreenFilledCircle(SDL_Renderer* renderer, SDL_FPoint center, float radius_px,
                            SDL_FColor const& color) {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    appendScreenCircleFan(&vertices, &indices, center, radius_px, color);
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

// Screen-space unfilled ring -- the SDL_Renderer equivalent of ImDrawList::AddCircle, for the
// team/viewer rings and the fading blast ring.
void drawScreenCircleOutline(SDL_Renderer* renderer, SDL_FPoint center, float radius_px,
                             SDL_FColor const& color) {
    std::array<SDL_FPoint, static_cast<std::size_t>(k_arc_segments) + 1> points{};
    for (int i = 0; i <= k_arc_segments; ++i) {
        double const angle = 2.0 * k_pi * static_cast<double>(i) / k_arc_segments;
        points[static_cast<std::size_t>(i)] =
            SDL_FPoint{center.x + radius_px * static_cast<float>(std::cos(angle)),
                       center.y + radius_px * static_cast<float>(std::sin(angle))};
    }
    SDL_SetRenderDrawColorFloat(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderLines(renderer, points.data(), static_cast<int>(points.size()));
}

// A filled triangle in screen space -- the flag pennant fill (drawFlagBirdsEye).
void drawScreenFilledTriangle(SDL_Renderer* renderer, SDL_FPoint a, SDL_FPoint b, SDL_FPoint c,
                              SDL_FColor const& color) {
    SDL_Vertex const vertices[3] = {
        {a, color, SDL_FPoint{0.0f, 0.0f}},
        {b, color, SDL_FPoint{0.0f, 0.0f}},
        {c, color, SDL_FPoint{0.0f, 0.0f}},
    };
    int const indices[3] = {0, 1, 2};
    SDL_RenderGeometry(renderer, nullptr, vertices, 3, indices, 3);
}

// A thick screen-space segment as a filled rectangle -- render::overviewSuitGlyph's medium/heavy
// bars, which need a real thickness SDL_RenderLines (always 1 px) cannot give.
void drawScreenThickSegment(SDL_Renderer* renderer, SDL_FPoint from, SDL_FPoint to,
                            float thickness_px, SDL_FColor const& color) {
    float const dx = to.x - from.x;
    float const dy = to.y - from.y;
    float const len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-6f) return;
    float const half = thickness_px * 0.5f;
    float const px = -dy / len * half;
    float const py = dx / len * half;
    SDL_FPoint const body[4] = {
        SDL_FPoint{from.x + px, from.y + py},
        SDL_FPoint{to.x + px, to.y + py},
        SDL_FPoint{to.x - px, to.y - py},
        SDL_FPoint{from.x - px, from.y - py},
    };
    SDL_Vertex const body_vertices[4] = {
        {body[0], color, SDL_FPoint{0.0f, 0.0f}},
        {body[1], color, SDL_FPoint{0.0f, 0.0f}},
        {body[2], color, SDL_FPoint{0.0f, 0.0f}},
        {body[3], color, SDL_FPoint{0.0f, 0.0f}},
    };
    int const body_indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, body_vertices, 4, body_indices, 6);
}

// Draws the white suit glyph (already-computed, render::overviewSuitGlyph) inside an agent's
// overview disc.
void drawOverviewSuitGlyphSdl(SDL_Renderer* renderer, SDL_FPoint center,
                              render::OverviewSuitGlyph const& glyph) {
    SDL_FColor const white{1.0f, 1.0f, 1.0f, 1.0f};
    auto const to_screen = [&](render::OverviewScreenPoint const& p) {
        return SDL_FPoint{center.x + p.x, center.y + p.y};
    };
    if (glyph.has_dot) {
        drawScreenFilledCircle(renderer, center, glyph.dot_radius_px, white);
    }
    for (int i = 0; i < glyph.segment_count; ++i) {
        render::OverviewGlyphSegment const& segment = glyph.segments[i];
        drawScreenThickSegment(renderer, to_screen(segment.from), to_screen(segment.to),
                               segment.thickness_px, white);
    }
}

// One structure footprint filled + rimmed, screen-space (render::overviewToScreen already applied
// to its corners) -- the bird's-eye counterpart of render/hud.cpp's drawOverviewStructureSymbol.
void drawFootprintBirdsEye(SDL_Renderer* renderer, render::OverviewView const& view,
                           OverviewStructure const& structure) {
    std::array<SDL_FPoint, 4> pts{};
    for (std::size_t i = 0; i < 4; ++i) {
        render::OverviewScreenPoint const p =
            render::overviewToScreen(view, structure.corners[i].x_mm, structure.corners[i].y_mm);
        pts[i] = SDL_FPoint{p.x, p.y};
    }
    SDL_FColor const fill{structure.fill.r, structure.fill.g, structure.fill.b, structure.fill.a};
    SDL_Vertex const vertices[4] = {
        {pts[0], fill, SDL_FPoint{0.0f, 0.0f}},
        {pts[1], fill, SDL_FPoint{0.0f, 0.0f}},
        {pts[2], fill, SDL_FPoint{0.0f, 0.0f}},
        {pts[3], fill, SDL_FPoint{0.0f, 0.0f}},
    };
    int const indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, vertices, 4, indices, 6);

    SDL_FPoint const loop[5] = {pts[0], pts[1], pts[2], pts[3], pts[0]};
    SDL_SetRenderDrawColorFloat(renderer, structure.rim.r, structure.rim.g, structure.rim.b,
                                structure.rim.a);
    SDL_RenderLines(renderer, loop, 5);
}

// One flag/flagstand pennant, screen-space -- the bird's-eye counterpart of
// render/hud.cpp's drawOverviewFlagSymbol. `filled` draws the flag itself (team-filled, white
// rim/pole); `!filled` draws the stand (team-coloured contour only, no fill).
void drawFlagBirdsEye(SDL_Renderer* renderer, render::OverviewView const& view,
                      ColorPalette const& palette, OverviewFlag const& flag, bool filled,
                      float scale) {
    render::OverviewScreenPoint const base =
        filled ? render::overviewToScreen(view, flag.x_mm, flag.y_mm)
               : render::overviewToScreen(view, flag.stand_x_mm, flag.stand_y_mm);
    render::OverviewFlagSymbol const symbol =
        render::overviewFlagSymbol(base, render::k_overview_flag_height_px * scale);
    SDL_FColor const team_color = opaqueSdlColor(paletteTeam(palette, flag.team_id).effect);
    SDL_FPoint const pole_base{base.x, base.y};
    SDL_FPoint const pole_top{symbol.pole_top.x, symbol.pole_top.y};
    SDL_FPoint const tip{symbol.pennant[1].x, symbol.pennant[1].y};
    SDL_FPoint const attach{symbol.pennant[2].x, symbol.pennant[2].y};
    SDL_FPoint const loop[4] = {pole_top, tip, attach, pole_top};

    if (filled) {
        SDL_SetRenderDrawColorFloat(renderer, 1.0f, 1.0f, 1.0f, 1.0f);
        SDL_RenderLine(renderer, pole_base.x, pole_base.y, pole_top.x, pole_top.y);
        drawScreenFilledTriangle(renderer, pole_top, tip, attach, team_color);
        SDL_SetRenderDrawColorFloat(renderer, 1.0f, 1.0f, 1.0f, 1.0f);
        SDL_RenderLines(renderer, loop, 4);
    } else {
        SDL_SetRenderDrawColorFloat(renderer, team_color.r, team_color.g, team_color.b, 1.0f);
        SDL_RenderLine(renderer, pole_base.x, pole_base.y, pole_top.x, pole_top.y);
        SDL_RenderLines(renderer, loop, 4);
    }
}

// The bird's-eye counterpart of render/hud.cpp's drawMinimapElement agent/shot/blast/flag loop:
// same render/minimap_layout.hpp symbol math (position, suit radius, fill luma, team hue), so the
// spawn/map screen shows the same overview symbols the in-game minimap does, scaled by `view`'s
// own footprint (overviewSymbolScale) instead of a small HUD box.
void drawOverviewSymbolsBirdsEye(SDL_Renderer* renderer, render::OverviewView const& view,
                                 ColorPalette const& palette, OverviewFrame const& frame) {
    float const scale = render::overviewSymbolScale(view);

    for (OverviewBlast const& blast : frame.blasts) {
        std::int64_t const age_ns = std::max<std::int64_t>(blast.age_ns, 0);
        if (age_ns >= k_explosion_visual_lifetime_ns) continue;
        float const alpha =
            1.0f - static_cast<float>(age_ns) / static_cast<float>(k_explosion_visual_lifetime_ns);
        render::OverviewScreenPoint const p =
            render::overviewToScreen(view, blast.x_mm, blast.y_mm);
        float const radius_px = std::max(static_cast<float>(blast.radius_mm * view.pixels_per_mm),
                                         render::k_overview_blast_min_radius_px * scale);
        SDL_FColor color = colorForProjectileKind(blast.kind);
        color.a = alpha;
        drawScreenCircleOutline(renderer, SDL_FPoint{p.x, p.y}, radius_px, color);
    }

    for (OverviewShot const& shot : frame.shots) {
        render::OverviewScreenPoint const p = render::overviewToScreen(view, shot.x_mm, shot.y_mm);
        drawScreenFilledCircle(renderer, SDL_FPoint{p.x, p.y},
                               render::k_overview_shot_radius_px * scale,
                               colorForProjectileKind(shot.kind));
    }

    // Every stand's contour first, then every flag's filled pennant -- at home the two coincide
    // and the filled pennant covers the contour (render/hud.cpp's drawMinimapElement order).
    for (OverviewFlag const& flag : frame.flags)
        drawFlagBirdsEye(renderer, view, palette, flag, false, scale);
    for (OverviewFlag const& flag : frame.flags)
        drawFlagBirdsEye(renderer, view, palette, flag, true, scale);

    auto const draw_agent = [&](OverviewAgent const& agent) {
        render::OverviewScreenPoint const c =
            render::overviewToScreen(view, agent.x_mm, agent.y_mm);
        SDL_FPoint const center{c.x, c.y};
        float const radius_px =
            render::overviewAgentRadiusPx(agent.suit, view, ImGui::GetFontSize());
        render::OverviewSuitGlyph const glyph =
            render::overviewSuitGlyph(agent.suit, radius_px, scale);
        float const disc_radius_px = glyph.disc_radius_px;
        float const luma = render::k_overview_agent_fill_luma;
        drawScreenFilledCircle(renderer, center, disc_radius_px,
                               SDL_FColor{luma, luma, luma, 1.0f});
        if (!agent.sparse) drawOverviewSuitGlyphSdl(renderer, center, glyph);
        drawScreenCircleOutline(renderer, center, disc_radius_px,
                                opaqueSdlColor(paletteTeam(palette, agent.team_id).effect));
        if (agent.is_viewer) {
            drawScreenCircleOutline(renderer, center, disc_radius_px + 1.5f * scale,
                                    SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
            if (agent.heading_milli_x != 0 || agent.heading_milli_y != 0) {
                float const dx = static_cast<float>(agent.heading_milli_x) / 1000.0f;
                float const dy = static_cast<float>(agent.heading_milli_y) / 1000.0f;
                float const len = render::k_overview_heading_tick_factor * radius_px;
                SDL_SetRenderDrawColorFloat(renderer, 1.0f, 1.0f, 1.0f, 1.0f);
                // World (x, y) -> screen offset, the same y-flipped sign convention
                // overviewToScreen uses for every point this drawer places (world +y is screen up).
                SDL_RenderLine(renderer, center.x, center.y, center.x + dx * len,
                               center.y - dy * len);
            }
        }
    };
    OverviewAgent const* viewer = nullptr;
    for (OverviewAgent const& agent : frame.agents) {
        if (agent.is_viewer) {
            viewer = &agent;
            continue;
        }
        draw_agent(agent);
    }
    if (viewer != nullptr) draw_agent(*viewer);
}

// Draws a labeled arrow from `from` to `to` on an ImGui draw list.
void drawArrow(ImDrawList* draw_list, ImVec2 from, ImVec2 to, ImU32 color, char const* label) {
    draw_list->AddLine(from, to, color, 2.0f);

    ImVec2 const delta{to.x - from.x, to.y - from.y};
    float const len = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (len > 1.0f) {
        ImVec2 const unit{delta.x / len, delta.y / len};
        ImVec2 const perp{-unit.y, unit.x};
        ImVec2 const base{to.x - unit.x * k_debug_arrow_head_length_px,
                          to.y - unit.y * k_debug_arrow_head_length_px};
        ImVec2 const left{base.x + perp.x * k_debug_arrow_head_width_px,
                          base.y + perp.y * k_debug_arrow_head_width_px};
        ImVec2 const right{base.x - perp.x * k_debug_arrow_head_width_px,
                           base.y - perp.y * k_debug_arrow_head_width_px};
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
void drawCapsule(SDL_Renderer* renderer, Camera const& camera, double center_x, double base_z,
                 double radius_mm, double height_mm, SDL_FColor const& color) {
    double const bottom_cap_z = base_z + radius_mm;
    double const top_cap_z = base_z + height_mm - radius_mm;

    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    // Bottom hemisphere (lower half: angles pi..2pi).
    appendArcFan(&vertices, &indices, camera, center_x, bottom_cap_z, radius_mm, k_pi, 2.0 * k_pi,
                 color);
    // Top hemisphere (upper half: angles 0..pi).
    appendArcFan(&vertices, &indices, camera, center_x, top_cap_z, radius_mm, 0.0, k_pi, color);

    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));

    // Cylindrical body connecting the two caps' equators.
    SDL_FPoint const body[4] = {
        worldToScreen(camera, center_x - radius_mm, bottom_cap_z),
        worldToScreen(camera, center_x + radius_mm, bottom_cap_z),
        worldToScreen(camera, center_x + radius_mm, top_cap_z),
        worldToScreen(camera, center_x - radius_mm, top_cap_z),
    };
    SDL_Vertex const body_vertices[4] = {
        {body[0], color, SDL_FPoint{0.0f, 0.0f}},
        {body[1], color, SDL_FPoint{0.0f, 0.0f}},
        {body[2], color, SDL_FPoint{0.0f, 0.0f}},
        {body[3], color, SDL_FPoint{0.0f, 0.0f}},
    };
    int const body_indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, body_vertices, 4, body_indices, 6);
}

// Draws a capsule (two semicircular caps + a connecting rectangle) between
// two arbitrary points in the slice+z render plane, oriented along the line
// between them -- unlike drawCapsule (always vertical, for the upright
// ego), this can point any direction, e.g. a projectile's swept path over
// one tick, so a fast ball reads as continuous instead of jumping tick to
// tick. Falls back to a plain circle at from_s/from_z if the two points
// coincide (e.g. just spawned, or resting).
void drawSweptCapsule(SDL_Renderer* renderer, Camera const& camera, double from_s, double from_z,
                      double to_s, double to_z, double radius, SDL_FColor const& color) {
    double const ds = to_s - from_s;
    double const dz = to_z - from_z;
    double const sweep_length = std::sqrt(ds * ds + dz * dz);

    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;

    if (sweep_length < 1e-6) {
        appendArcFan(&vertices, &indices, camera, from_s, from_z, radius, 0.0, 2.0 * k_pi, color);
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                           indices.data(), static_cast<int>(indices.size()));
        return;
    }

    double const theta = std::atan2(dz, ds);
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
    double const perp_s = -std::sin(theta) * radius;
    double const perp_z = std::cos(theta) * radius;
    SDL_FPoint const body[4] = {
        worldToScreen(camera, from_s + perp_s, from_z + perp_z),
        worldToScreen(camera, to_s + perp_s, to_z + perp_z),
        worldToScreen(camera, to_s - perp_s, to_z - perp_z),
        worldToScreen(camera, from_s - perp_s, from_z - perp_z),
    };
    SDL_Vertex const body_vertices[4] = {
        {body[0], color, SDL_FPoint{0.0f, 0.0f}},
        {body[1], color, SDL_FPoint{0.0f, 0.0f}},
        {body[2], color, SDL_FPoint{0.0f, 0.0f}},
        {body[3], color, SDL_FPoint{0.0f, 0.0f}},
    };
    int const body_indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, body_vertices, 4, body_indices, 6);
}

// A plain rectangle (no rounded caps, unlike drawSweptCapsule) of half width `half_width`
// connecting two points in the slice+z render plane -- the arm's own segment shape (drawArm), so
// two segments meeting at a joint don't double up a rounded cap where the joint's circle already
// reads as the joint. Draws nothing for a degenerate (near-zero-length) segment.
void drawSegmentRect(SDL_Renderer* renderer, Camera const& camera, double from_s, double from_z,
                     double to_s, double to_z, double half_width, SDL_FColor const& color) {
    double const ds = to_s - from_s;
    double const dz = to_z - from_z;
    double const length = std::sqrt(ds * ds + dz * dz);
    if (length < 1e-6) return;

    double const theta = std::atan2(dz, ds);
    double const perp_s = -std::sin(theta) * half_width;
    double const perp_z = std::cos(theta) * half_width;
    SDL_FPoint const body[4] = {
        worldToScreen(camera, from_s + perp_s, from_z + perp_z),
        worldToScreen(camera, to_s + perp_s, to_z + perp_z),
        worldToScreen(camera, to_s - perp_s, to_z - perp_z),
        worldToScreen(camera, from_s - perp_s, from_z - perp_z),
    };
    SDL_Vertex const body_vertices[4] = {
        {body[0], color, SDL_FPoint{0.0f, 0.0f}},
        {body[1], color, SDL_FPoint{0.0f, 0.0f}},
        {body[2], color, SDL_FPoint{0.0f, 0.0f}},
        {body[3], color, SDL_FPoint{0.0f, 0.0f}},
    };
    int const body_indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, body_vertices, 4, body_indices, 6);
}

// --- Per-capsule health/shield readout (drawn above each agent) ---

// Blue capsule border: a slightly larger capsule drawn behind the body, visible only while
// render::shieldFlashAlpha(state) > 0 -- up to 600ms after the shield last blocked damage, at that
// alpha. Color is shared with the 3D shield shell (render/visuals.hpp).
constexpr double k_capsule_border_px = 3.0;

// Health + shield bars, in screen pixels. Width follows the capsule's on-screen
// size but is clamped to a minimum so the readout stays legible when zoomed out.
// Height/border/gap are shared with the 3D nameplate (render/visuals.hpp); the
// width formula itself is 2D-only (3D scales width by perspective depth instead).
constexpr float k_status_bar_min_width_px = 44.0f;

/// \brief Draws the health(+shield) bar shared by drawCapsuleStatusBars (an agent's armor/shield)
///   and drawDeployableSlices (a deployable's hitpoints/shield) and returns its outer (bordered)
///   rect, so a caller (drawCapsuleStatusBars' nameplate) can position further content off it.
/// \detail White border frame (filled outset), dark backing, `fill_color` health fill sized by
///   `health_frac`, and -- when `has_shield` -- a `shield_color` overlay covering the health bar
///   AND its border exactly, filled left-to-right by `shield_frac`. `anchor_x`/`inner_top_y` are
///   the bar's own (unbordered) top-left-of-center-column screen position.
SDL_FRect drawHealthShieldBar(SDL_Renderer* renderer, float anchor_x, float inner_top_y,
                              float bar_w, float health_frac, SDL_Color fill_color, bool has_shield,
                              float shield_frac, SDL_Color shield_color) {
    float const b = k_status_bar_border_px;
    float const inner_left = anchor_x - bar_w * 0.5f;

    SDL_FRect const border_rect{inner_left - b, inner_top_y - b, bar_w + 2.0f * b,
                                k_status_bar_height_px + 2.0f * b};
    SDL_FRect const inner_rect{inner_left, inner_top_y, bar_w, k_status_bar_height_px};

    SDL_SetRenderDrawColor(renderer, k_status_bar_border_color.r, k_status_bar_border_color.g,
                           k_status_bar_border_color.b, k_status_bar_border_color.a);
    SDL_RenderFillRect(renderer, &border_rect);
    SDL_SetRenderDrawColor(renderer, k_status_bar_backing_color.r, k_status_bar_backing_color.g,
                           k_status_bar_backing_color.b, k_status_bar_backing_color.a);
    SDL_RenderFillRect(renderer, &inner_rect);
    SDL_FRect const health_fill{inner_left, inner_top_y, bar_w * health_frac,
                                k_status_bar_height_px};
    SDL_SetRenderDrawColor(renderer, fill_color.r, fill_color.g, fill_color.b, fill_color.a);
    SDL_RenderFillRect(renderer, &health_fill);

    if (has_shield) {
        SDL_FRect const shield_fill{border_rect.x, border_rect.y, border_rect.w * shield_frac,
                                    border_rect.h};
        SDL_SetRenderDrawColor(renderer, shield_color.r, shield_color.g, shield_color.b,
                               shield_color.a);
        SDL_RenderFillRect(renderer, &shield_fill);
    }
    return border_rect;
}

/// \brief Draws an agent's 2D status bars above its capsule: the green health bar with a white
///   border frame, the shield overlay in `effect_color`'s RGB at k_shield_bar_overlay_alpha (sized
///   to cover the health bar AND its border, filled left-to-right by shield fraction), and `name`
///   (when non-empty) above it in `name_color`.
void drawCapsuleStatusBars(SDL_Renderer* renderer, Camera const& camera, double center_s,
                           double capsule_top_z, double radius_mm, PlayerState const& state,
                           char const* name, SDL_FColor const& name_color,
                           SDL_FColor const& effect_color) {
    double const armor_max = static_cast<double>(suit::describe(state.spawn.suit_type).armor);
    float const armor_frac =
        armor_max > 0.0
            ? static_cast<float>(std::clamp(state.live.vitals.armor / armor_max, 0.0, 1.0))
            : 0.0f;
    float const shield_frac = static_cast<float>(std::clamp(
        static_cast<double>(state.live.vitals.shield) / k_shield_max_hitpoints, 0.0, 1.0));

    SDL_FPoint const top = worldToScreen(camera, center_s, capsule_top_z);
    float const bar_w = std::max(k_status_bar_min_width_px,
                                 static_cast<float>(2.0 * radius_mm * camera.pixels_per_mm));
    float const b = k_status_bar_border_px;
    // Stack upward from `gap` above the capsule: border (b) + bar (H) + border (b).
    float const inner_top = top.y - k_status_bar_gap_px - b - k_status_bar_height_px;

    SDL_FRect const border_rect = drawHealthShieldBar(
        renderer, top.x, inner_top, bar_w, armor_frac, k_health_fill_color,
        /*has_shield=*/true, shield_frac,
        SDL_Color{static_cast<Uint8>(effect_color.r * 255.0f),
                  static_cast<Uint8>(effect_color.g * 255.0f),
                  static_cast<Uint8>(effect_color.b * 255.0f), k_shield_bar_overlay_alpha});

    // Nameplate ABOVE the bar frame: players show their configured name, bots
    // "bot_<suit>". SDL's built-in 8px debug-text font is plenty for the
    // prototype (no font asset), centered on the capsule.
    if (name != nullptr && name[0] != '\0') {
        float const text_w = static_cast<float>(SDL_strlen(name)) *
                             static_cast<float>(SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE);
        float const text_y = border_rect.y - k_status_bar_gap_px -
                             static_cast<float>(SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE);
        SDL_FColor const plate = name_color;
        SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(plate.r * 255.0f),
                               static_cast<Uint8>(plate.g * 255.0f),
                               static_cast<Uint8>(plate.b * 255.0f), 255);
        SDL_RenderDebugText(renderer, top.x - text_w * 0.5f, text_y, name);
    }
}

}  // namespace

double sliceCoordinate(Slice const& slice, double world_x, double world_y) {
    return dot(Vec3d{world_x - slice.origin.x, world_y - slice.origin.y, 0.0}, slice.direction);
}

Vec3d screenToWorld(Camera const& camera, Slice const& slice, float screen_x, float screen_y) {
    double const s = (screen_x - camera.origin_screen_x) / camera.pixels_per_mm;
    double const world_z = (camera.origin_screen_y - screen_y) / camera.pixels_per_mm;
    return Vec3d{slice.origin.x + slice.direction.x * s, slice.origin.y + slice.direction.y * s,
                 world_z};
}

void sliceVisibleRange(Slice const& slice, GameMap const& map, double* s_min, double* s_max) {
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;

    double lo = -std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::max();

    // Clips [lo, hi] against one axis-aligned slab (the map's x or y
    // bound), the way ray/AABB intersection does.
    auto const clip_axis = [&](double origin, double dir, double half_extent) {
        if (std::abs(dir) < 1e-12) return;  // line is constant along this axis; no constraint here
        double t0 = (-half_extent - origin) / dir;
        double t1 = (half_extent - origin) / dir;
        if (t0 > t1) std::swap(t0, t1);
        lo = std::max(lo, t0);
        hi = std::min(hi, t1);
    };
    clip_axis(slice.origin.x, slice.direction.x, half_width_mm);
    clip_axis(slice.origin.y, slice.direction.y, half_depth_mm);

    *s_min = lo;
    *s_max = hi;
}

Camera makeDefaultCamera(int window_width, int window_height) {
    Camera camera;
    camera.pixels_per_mm = k_max_pixels_per_mm;
    camera.origin_screen_x = window_width / 2.0;
    camera.origin_screen_y = window_height - 100.0;  // ground line 100px above the bottom edge
    return camera;
}

double minPixelsPerMm(GameMap const& map, Slice const& slice, int window_width) {
    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);
    return window_width / (s_max - s_min);
}

void applyZoom(Camera* camera, double wheel_y, double min_pixels_per_mm) {
    constexpr double k_zoom_step_factor = 1.15;
    camera->pixels_per_mm *= std::pow(k_zoom_step_factor, wheel_y);
    if (camera->pixels_per_mm < min_pixels_per_mm) camera->pixels_per_mm = min_pixels_per_mm;
    if (camera->pixels_per_mm > k_max_pixels_per_mm) camera->pixels_per_mm = k_max_pixels_per_mm;
}

void followCamera(Camera* camera, double target_slice_coord, double target_world_z,
                  GameMap const& map, Slice const& slice, int window_width, int window_height) {
    double s_min = 0.0, s_max = 0.0;
    sliceVisibleRange(slice, map, &s_min, &s_max);
    double const half_visible_width_mm = window_width / (2.0 * camera->pixels_per_mm);

    double center = target_slice_coord;
    double const min_center = s_min + half_visible_width_mm;
    double const max_center = s_max - half_visible_width_mm;
    if (min_center > max_center) {
        center = (s_min + s_max) / 2.0;  // whole in-map segment already fits on screen
    } else if (center > max_center) {
        center = max_center;
    } else if (center < min_center) {
        center = min_center;
    }

    camera->origin_screen_x = window_width / 2.0 - center * camera->pixels_per_mm;
    // No horizontal-edge-style clamp vertically (the map has no height
    // boundary), so this just centers the player vertically on screen.
    camera->origin_screen_y = window_height / 2.0 + target_world_z * camera->pixels_per_mm;
}

void drawGround(SDL_Renderer* renderer, Camera const& camera, GameMap const& map,
                Slice const& slice, int window_width, int window_height) {
    constexpr int k_samples = 160;
    double const half_width_mm = window_width / (2.0 * camera.pixels_per_mm);
    // Sample relative to the camera's *current* center (in slice
    // coordinates), not slice-distance 0 -- otherwise, once the camera
    // has followed the player away from the origin, the sampled range
    // can miss the visible window entirely.
    double const center_s = (window_width / 2.0 - camera.origin_screen_x) / camera.pixels_per_mm;

    std::vector<render::SliceColumn> const columns = render::sliceGroundColumns(
        map, slice, center_s - half_width_mm, center_s + half_width_mm, k_samples);
    float const window_bottom = static_cast<float>(window_height);
    auto const screen_y = [&](render::SliceColumn const& column, std::optional<double> z_mm,
                              float unbounded) {
        if (!z_mm) return unbounded;
        return std::clamp(worldToScreen(camera, column.s_mm, *z_mm).y, 0.0F, window_bottom);
    };

    SDL_SetRenderDrawColor(renderer, 70, 60, 55, 255);
    for (render::SliceColumn const& column : columns) {
        float const x = worldToScreen(camera, column.s_mm, 0.0).x;
        for (render::SliceSpan const& span : column.spans) {
            SDL_RenderLine(renderer, x, screen_y(column, span.top_mm, 0.0F), x,
                           screen_y(column, span.bottom_mm, window_bottom));
        }
    }

    SDL_SetRenderDrawColor(renderer, 150, 140, 130, 255);
    for (std::size_t i = 1; i < columns.size(); ++i) {
        render::SliceColumn const& left = columns[i - 1];
        render::SliceColumn const& right = columns[i];
        if (left.spans.size() != right.spans.size()) continue;
        for (std::size_t k = 0; k < left.spans.size(); ++k) {
            for (bool const top : {true, false}) {
                std::optional<double> const a =
                    top ? left.spans[k].top_mm : left.spans[k].bottom_mm;
                std::optional<double> const b =
                    top ? right.spans[k].top_mm : right.spans[k].bottom_mm;
                if (!a || !b) continue;
                SDL_FPoint const p = worldToScreen(camera, left.s_mm, *a);
                SDL_FPoint const q = worldToScreen(camera, right.s_mm, *b);
                SDL_RenderLine(renderer, p.x, p.y, q.x, q.y);
            }
        }
    }
}

namespace {

/// \brief The horizontal distance from world (x, y) to the slice line (x/y only).
/// \pre `slice.direction` is a unit vector in x/y.
double slicePerpendicularDistance(Slice const& slice, double world_x, double world_y) {
    double const rel_x = world_x - slice.origin.x;
    double const rel_y = world_y - slice.origin.y;
    return std::abs(rel_x * slice.direction.y - rel_y * slice.direction.x);
}

// Where the slice line crosses a yaw-oriented footprint rectangle centered at
// world (cx, cy) with half-extents (hx, hy): the slice-coordinate span
// [s_lo, s_hi], or nullopt if the line misses the rectangle. Same slab-clip as
// sliceVisibleRange, done in the rectangle's local (un-yawed) frame.
std::optional<std::pair<double, double>> sliceRectSpan(Slice const& slice, double cx, double cy,
                                                       double yaw, double hx, double hy) {
    double const ex_x = std::cos(yaw), ex_y = std::sin(yaw);   // local +x axis in world
    double const ey_x = -std::sin(yaw), ey_y = std::cos(yaw);  // local +y axis in world
    double const rel_x = slice.origin.x - cx, rel_y = slice.origin.y - cy;
    double const o_lx = rel_x * ex_x + rel_y * ex_y;
    double const o_ly = rel_x * ey_x + rel_y * ey_y;
    double const d_lx = slice.direction.x * ex_x + slice.direction.y * ex_y;
    double const d_ly = slice.direction.x * ey_x + slice.direction.y * ey_y;

    double lo = -std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::max();
    auto const clip = [&](double origin, double dir, double half) {
        if (std::abs(dir) < 1e-12) {
            if (std::abs(origin) > half) hi = -std::numeric_limits<double>::max();  // never inside
            return;
        }
        double t0 = (-half - origin) / dir;
        double t1 = (half - origin) / dir;
        if (t0 > t1) std::swap(t0, t1);
        lo = std::max(lo, t0);
        hi = std::min(hi, t1);
    };
    clip(o_lx, d_lx, hx);
    clip(o_ly, d_ly, hy);
    if (lo >= hi) return std::nullopt;
    return std::make_pair(lo, hi);
}

// Fills a convex quad given as four (slice-coord, world-z) corners in order, then strokes its
// outline in `outline_color` at `outline_thickness_px` (<=1 is a plain 1px loop; a larger value
// grows the loop outward from its own centroid in ~0.5px steps -- SDL_RenderLines itself has no
// thickness parameter).
void fillSliceQuad(SDL_Renderer* renderer, Camera const& camera, std::array<double, 4> const& s,
                   std::array<double, 4> const& z, SDL_FColor fill_color, SDL_FColor outline_color,
                   float outline_thickness_px) {
    SDL_FPoint p[4];
    for (int i = 0; i < 4; ++i) p[i] = worldToScreen(camera, s[i], z[i]);
    SDL_Vertex const verts[4] = {
        {p[0], fill_color, SDL_FPoint{0.0f, 0.0f}},
        {p[1], fill_color, SDL_FPoint{0.0f, 0.0f}},
        {p[2], fill_color, SDL_FPoint{0.0f, 0.0f}},
        {p[3], fill_color, SDL_FPoint{0.0f, 0.0f}},
    };
    int const idx[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, verts, 4, idx, 6);

    SDL_SetRenderDrawColorFloat(renderer, outline_color.r, outline_color.g, outline_color.b,
                                outline_color.a);
    SDL_FPoint const centroid{(p[0].x + p[1].x + p[2].x + p[3].x) * 0.25f,
                              (p[0].y + p[1].y + p[2].y + p[3].y) * 0.25f};
    int const steps =
        std::max(1, static_cast<int>(std::lround((outline_thickness_px - 1.0f) * 2.0f)) + 1);
    for (int step = 0; step < steps; ++step) {
        float const grow = static_cast<float>(step) * 0.5f;
        SDL_FPoint loop[5];
        for (int i = 0; i < 4; ++i) {
            SDL_FPoint const dir{p[i].x - centroid.x, p[i].y - centroid.y};
            float const len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            float const scale = len > 1e-6f ? (len + grow) / len : 1.0f;
            loop[i] = SDL_FPoint{centroid.x + dir.x * scale, centroid.y + dir.y * scale};
        }
        loop[4] = loop[0];
        SDL_RenderLines(renderer, loop, 5);
    }
}

// Fills a convex polygon given as (slice-coord, world-z) points in any order around its interior
// (sorted here by angle about their centroid), then strokes its outline the same way
// fillSliceQuad does. Fewer than three points draw nothing.
// ISSUE 26-10-11-08 Tapered box: untested paths and small leftovers
void fillSlicePolygon(SDL_Renderer* renderer, Camera const& camera,
                      std::vector<std::pair<double, double>> points, SDL_FColor fill_color,
                      SDL_FColor outline_color, float outline_thickness_px) {
    if (points.size() < 3) return;
    double centre_s = 0.0;
    double centre_z = 0.0;
    for (auto const& [ps, pz] : points) {
        centre_s += ps;
        centre_z += pz;
    }
    centre_s /= static_cast<double>(points.size());
    centre_z /= static_cast<double>(points.size());
    std::ranges::sort(points, [&](auto const& a, auto const& b) {
        return std::atan2(a.second - centre_z, a.first - centre_s) <
               std::atan2(b.second - centre_z, b.first - centre_s);
    });

    std::vector<SDL_FPoint> screen;
    screen.reserve(points.size());
    for (auto const& [ps, pz] : points) screen.push_back(worldToScreen(camera, ps, pz));
    SDL_FPoint const centroid = worldToScreen(camera, centre_s, centre_z);

    std::vector<SDL_Vertex> verts;
    verts.reserve(screen.size() + 1);
    verts.push_back({centroid, fill_color, SDL_FPoint{0.0f, 0.0f}});
    for (SDL_FPoint const& q : screen) verts.push_back({q, fill_color, SDL_FPoint{0.0f, 0.0f}});
    std::vector<int> idx;
    idx.reserve(screen.size() * 3);
    int const n = static_cast<int>(screen.size());
    for (int i = 0; i < n; ++i) {
        idx.push_back(0);
        idx.push_back(1 + i);
        idx.push_back(1 + (i + 1) % n);
    }
    SDL_RenderGeometry(renderer, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(),
                       static_cast<int>(idx.size()));

    SDL_SetRenderDrawColorFloat(renderer, outline_color.r, outline_color.g, outline_color.b,
                                outline_color.a);
    int const steps =
        std::max(1, static_cast<int>(std::lround((outline_thickness_px - 1.0f) * 2.0f)) + 1);
    std::vector<SDL_FPoint> loop(screen.size() + 1);
    for (int step = 0; step < steps; ++step) {
        float const grow = static_cast<float>(step) * 0.5f;
        for (int i = 0; i < n; ++i) {
            SDL_FPoint const dir{screen[i].x - centroid.x, screen[i].y - centroid.y};
            float const len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            float const scale = len > 1e-6f ? (len + grow) / len : 1.0f;
            loop[i] = SDL_FPoint{centroid.x + dir.x * scale, centroid.y + dir.y * scale};
        }
        loop[n] = loop[0];
        SDL_RenderLines(renderer, loop.data(), n + 1);
    }
}

// The (slice-coord, world-z) points where the vertical slice plane cuts the twelve edges of a
// tapered box: the corners of its exact convex cross-section (unordered, possibly repeated).
std::vector<std::pair<double, double>> taperedBoxSlicePoints(Slice const& slice,
                                                             StructurePrimitive const& box) {
    double const cos_yaw = std::cos(box.yaw_rad);
    double const sin_yaw = std::sin(box.yaw_rad);
    double const hz = box.half_z_mm;
    std::array<Vec3d, 8> corners{};
    for (int level = 0; level < 2; ++level) {
        double const local_z = level == 0 ? -hz : hz;
        BoxSectionMm const section = boxSectionAt(box, local_z);
        std::array<std::pair<double, double>, 4> const local{
            std::pair{section.min_x_mm, section.min_y_mm},
            std::pair{section.max_x_mm, section.min_y_mm},
            std::pair{section.max_x_mm, section.max_y_mm},
            std::pair{section.min_x_mm, section.max_y_mm}};
        for (int i = 0; i < 4; ++i) {
            auto const [lx, ly] = local[i];
            corners[level * 4 + i] =
                Vec3d{box.center_x_mm + cos_yaw * lx - sin_yaw * ly,
                      box.center_y_mm + sin_yaw * lx + cos_yaw * ly, box.center_z_mm + local_z};
        }
    }
    auto const side_of = [&](Vec3d const& q) {
        return (q.x - slice.origin.x) * slice.direction.y -
               (q.y - slice.origin.y) * slice.direction.x;
    };
    std::vector<std::pair<double, double>> points;
    auto const cut = [&](int a, int b) {
        double const fa = side_of(corners[a]);
        double const fb = side_of(corners[b]);
        if ((fa > 0.0 && fb > 0.0) || (fa < 0.0 && fb < 0.0)) return;
        if (fa == fb) {
            for (Vec3d const& q : {corners[a], corners[b]}) {
                points.emplace_back(sliceCoordinate(slice, q.x, q.y), q.z);
            }
            return;
        }
        double const t = fa / (fa - fb);
        Vec3d const q = corners[a] + (corners[b] - corners[a]) * t;
        points.emplace_back(sliceCoordinate(slice, q.x, q.y), q.z);
    };
    for (int i = 0; i < 4; ++i) {
        cut(i, (i + 1) % 4);
        cut(4 + i, 4 + (i + 1) % 4);
        cut(i, 4 + i);
    }
    return points;
}

}  // namespace

void drawPlayBounds2D(SDL_Renderer* renderer, Camera const& camera, GameMap const& map,
                      Slice const& slice, int window_width, int window_height, bool ego_has_body,
                      double ego_x_mm, double ego_y_mm) {
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::array<std::optional<double>, 2> const crossings = boundsLineCrossings(bounds, slice);

    double const s_focus =
        ego_has_body ? sliceCoordinate(slice, ego_x_mm, ego_y_mm)
                     : (window_width / 2.0 - camera.origin_screen_x) / camera.pixels_per_mm;
    double const z_top = camera.origin_screen_y / camera.pixels_per_mm;
    double const z_bottom = (camera.origin_screen_y - window_height) / camera.pixels_per_mm;
    double const z_lo = std::min(z_top, z_bottom);
    double const z_hi = std::max(z_top, z_bottom);

    for (std::optional<double> const& s_c : crossings) {
        if (!s_c.has_value()) continue;
        float const fade = render::boundsGridFade(std::abs(*s_c - s_focus));
        float const alpha = map.bounds_style.color.a * fade;
        if (alpha <= 0.01f) continue;

        SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(map.bounds_style.color.r * 255.0f),
                               static_cast<Uint8>(map.bounds_style.color.g * 255.0f),
                               static_cast<Uint8>(map.bounds_style.color.b * 255.0f),
                               static_cast<Uint8>(alpha * 255.0f));
        SDL_FPoint const top = worldToScreen(camera, *s_c, z_top);
        SDL_FPoint const bottom = worldToScreen(camera, *s_c, z_bottom);
        SDL_RenderLine(renderer, top.x, top.y, bottom.x, bottom.y);

        double const spacing_mm = map.bounds_style.grid_spacing_mm;
        double const first_tick_z = std::ceil(z_lo / spacing_mm) * spacing_mm;
        for (double z = first_tick_z; z <= z_hi; z += spacing_mm) {
            SDL_FPoint const tick_a = worldToScreen(camera, *s_c - render::k_bounds_2d_tick_mm, z);
            SDL_FPoint const tick_b = worldToScreen(camera, *s_c + render::k_bounds_2d_tick_mm, z);
            SDL_RenderLine(renderer, tick_a.x, tick_a.y, tick_b.x, tick_b.y);
        }
    }
}

void drawStructureSlices(SDL_Renderer* renderer, Camera const& camera,
                         std::span<StructurePrimitive const> structures, Slice const& slice,
                         SDL_FColor fill_color, SDL_FColor outline_color,
                         float outline_thickness_px) {
    for (StructurePrimitive const& sp : structures) {
        double const cz = sp.center_z_mm;
        switch (sp.kind) {
            case StructureKind::k_box: {
                if (boxIsTapered(sp)) {
                    fillSlicePolygon(renderer, camera, taperedBoxSlicePoints(slice, sp), fill_color,
                                     outline_color, outline_thickness_px);
                    break;
                }
                auto const span = sliceRectSpan(slice, sp.center_x_mm, sp.center_y_mm, sp.yaw_rad,
                                                sp.half_x_mm, sp.half_y_mm);
                if (!span) break;
                double const z0 = cz - sp.half_z_mm, z1 = cz + sp.half_z_mm;
                fillSliceQuad(renderer, camera,
                              {span->first, span->second, span->second, span->first},
                              {z0, z0, z1, z1}, fill_color, outline_color, outline_thickness_px);
                break;
            }
            case StructureKind::k_wedge: {
                // Footprint is the box's; the top slopes linearly in local x
                // (z = cz + hz*local_x/hx), and local_x is affine in s, so the
                // cross-section is an exact trapezoid.
                auto const span = sliceRectSpan(slice, sp.center_x_mm, sp.center_y_mm, sp.yaw_rad,
                                                sp.half_x_mm, sp.half_y_mm);
                if (!span) break;
                double const ex_x = std::cos(sp.yaw_rad), ex_y = std::sin(sp.yaw_rad);
                auto const local_x = [&](double s) {
                    double const wx = slice.origin.x + slice.direction.x * s - sp.center_x_mm;
                    double const wy = slice.origin.y + slice.direction.y * s - sp.center_y_mm;
                    return wx * ex_x + wy * ex_y;
                };
                double const z_bot = cz - sp.half_z_mm;
                double const hx = std::max(sp.half_x_mm, 1e-9);
                double const top_lo = cz + sp.half_z_mm * local_x(span->first) / hx;
                double const top_hi = cz + sp.half_z_mm * local_x(span->second) / hx;
                fillSliceQuad(renderer, camera,
                              {span->first, span->second, span->second, span->first},
                              {z_bot, z_bot, top_hi, top_lo}, fill_color, outline_color,
                              outline_thickness_px);
                break;
            }
            case StructureKind::k_arc: {
                // Approximated by its bounding cross-section: sample the arc
                // curve for its local x/z extent, treat that footprint like a
                // box. (A zero-thickness shell can't show a true 2D outline;
                // the silhouette is honest about "something is here".)
                int const k_samples = 32;
                double x_min = 1e18, x_max = -1e18, z_min = 1e18, z_max = -1e18;
                for (int i = 0; i <= k_samples; ++i) {
                    double const a =
                        sp.sweep_start_rad + sp.sweep_rad * static_cast<double>(i) / k_samples;
                    double const lx = sp.radius_mm * std::sin(a);
                    double const lz = -sp.radius_mm * std::cos(a);
                    x_min = std::min(x_min, lx);
                    x_max = std::max(x_max, lx);
                    z_min = std::min(z_min, lz);
                    z_max = std::max(z_max, lz);
                }
                double const off_x = (x_min + x_max) * 0.5;
                double const hx = (x_max - x_min) * 0.5;
                double const hl = sp.length_mm * 0.5;
                double const fc_x = sp.center_x_mm + std::cos(sp.yaw_rad) * off_x;
                double const fc_y = sp.center_y_mm + std::sin(sp.yaw_rad) * off_x;
                auto const span = sliceRectSpan(slice, fc_x, fc_y, sp.yaw_rad, hx, hl);
                if (!span) break;
                auto const lift = [&](double s) {
                    double const wx = slice.origin.x + slice.direction.x * s - sp.center_x_mm;
                    double const wy = slice.origin.y + slice.direction.y * s - sp.center_y_mm;
                    return sp.slope * (-std::sin(sp.yaw_rad) * wx + std::cos(sp.yaw_rad) * wy);
                };
                double const lift_lo = lift(span->first), lift_hi = lift(span->second);
                double const z0 = cz + z_min, z1 = cz + z_max;
                fillSliceQuad(renderer, camera,
                              {span->first, span->second, span->second, span->first},
                              {z0 + lift_lo, z0 + lift_hi, z1 + lift_hi, z1 + lift_lo}, fill_color,
                              outline_color, outline_thickness_px);
                break;
            }
            case StructureKind::k_frustum: {
                double const s0 = sliceCoordinate(slice, sp.center_x_mm, sp.center_y_mm);
                double const d = slicePerpendicularDistance(slice, sp.center_x_mm, sp.center_y_mm);
                double const r_b = sp.radius_mm;
                double const r_t = sp.top_radius_mm;
                if (d >= std::max(r_b, r_t)) break;
                double const z0 = cz - sp.half_z_mm;
                double const z1 = cz + sp.half_z_mm;
                double const z_at_d = r_b != r_t ? z0 + (r_b - d) / (r_b - r_t) * (z1 - z0) : z0;
                double const half_bottom = d < r_b ? std::sqrt(r_b * r_b - d * d) : 0.0;
                double const half_top = d < r_t ? std::sqrt(r_t * r_t - d * d) : 0.0;
                double const z_bottom = d < r_b ? z0 : z_at_d;
                double const z_top = d < r_t ? z1 : z_at_d;
                fillSliceQuad(renderer, camera,
                              {s0 - half_bottom, s0 + half_bottom, s0 + half_top, s0 - half_top},
                              {z_bottom, z_bottom, z_top, z_top}, fill_color, outline_color,
                              outline_thickness_px);
                break;
            }
            case StructureKind::k_sphere: {
                double const d = slicePerpendicularDistance(slice, sp.center_x_mm, sp.center_y_mm);
                if (d >= sp.radius_mm) break;
                double const section_radius_mm = std::sqrt(sp.radius_mm * sp.radius_mm - d * d);
                SDL_FPoint const center = worldToScreen(
                    camera, sliceCoordinate(slice, sp.center_x_mm, sp.center_y_mm), cz);
                float const radius_px =
                    static_cast<float>(section_radius_mm * camera.pixels_per_mm);
                drawScreenFilledCircle(renderer, center, radius_px, fill_color);
                int const steps = std::max(
                    1, static_cast<int>(std::lround((outline_thickness_px - 1.0f) * 2.0f)) + 1);
                for (int step = 0; step < steps; ++step) {
                    drawScreenCircleOutline(renderer, center,
                                            radius_px + static_cast<float>(step) * 0.5f,
                                            outline_color);
                }
                break;
            }
            case StructureKind::k_bend: {
                StructureFootprint const f = structureFootprint(sp);
                double const fc_x = 0.5 * (f.corners[0].x_mm + f.corners[2].x_mm);
                double const fc_y = 0.5 * (f.corners[0].y_mm + f.corners[2].y_mm);
                double const hx = 0.5 * std::hypot(f.corners[0].x_mm - f.corners[1].x_mm,
                                                   f.corners[0].y_mm - f.corners[1].y_mm);
                double const hy = 0.5 * std::hypot(f.corners[1].x_mm - f.corners[2].x_mm,
                                                   f.corners[1].y_mm - f.corners[2].y_mm);
                auto const span = sliceRectSpan(slice, fc_x, fc_y, sp.yaw_rad, hx, hy);
                if (!span) break;
                int const k_samples = 32;
                double z_min = 1e18, z_max = -1e18;
                for (int i = 0; i <= k_samples; ++i) {
                    double const a =
                        sp.sweep_start_rad + sp.sweep_rad * static_cast<double>(i) / k_samples;
                    double const lz = -sp.radius_mm * std::cos(a);
                    z_min = std::min(z_min, lz);
                    z_max = std::max(z_max, lz);
                }
                double const z0 = cz + z_min, z1 = cz + z_max;
                fillSliceQuad(renderer, camera,
                              {span->first, span->second, span->second, span->first},
                              {z0, z0, z1, z1}, fill_color, outline_color, outline_thickness_px);
                break;
            }
        }
    }
}

// World-space height (mm) the deployable's own hitpoint bar floats above its box top.
constexpr double k_deployable_bar_height_above_top_mm = 300.0;

/// \brief The half-length (mm) of the 2D side view's own "spin cue" for the vertical disc.
/// \detail Rather than draw a second ellipse, a single line through the mine/grenade's own centre
///   pulses as the disc's own face normal (world +x rotated `vertical_yaw_rad` about world +z, the
///   SAME direction the 3D renderer's own vertical disc axis uses, renderer3d_impl.cpp's
///   `hoverMineDiscAxes`) sweeps toward/away from the slice's own viewing direction
///   (`slice_direction`, a unit 2D world direction; z ignored): `radius_mm *
///   dot((cos(vertical_yaw_rad), sin(vertical_yaw_rad), 0), slice_direction)`. May be negative
///   (the disc's own face currently points along -slice_direction rather than +slice_direction) --
///   the caller takes std::abs for an actual on-screen half-length. Pure.
double hoverMineSpinLineHalfLengthMm(double radius_mm, double vertical_yaw_rad,
                                     Vec3d const& slice_direction) {
    Vec3d const face_normal{std::cos(vertical_yaw_rad), std::sin(vertical_yaw_rad), 0.0};
    return radius_mm * dot(face_normal, slice_direction);
}

/// \brief Draws `hoverMineSpinLineHalfLengthMm`'s own cue: a single line of `color` through world
///   `(center_s, center_z_mm)`, perpendicular to the ground -- purely vertical on screen, matching
///   how the existing disc slice/footprint already reads as flat and horizontal -- spanning
///   `center_z_mm +- hoverMineSpinLineHalfLengthMm(radius_mm, vertical_yaw_rad, slice.direction)`.
void drawHoverMineSpinLine(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                           double center_s, double center_z_mm, double radius_mm,
                           double vertical_yaw_rad, SDL_FColor const& color) {
    double const half_len_mm =
        std::abs(hoverMineSpinLineHalfLengthMm(radius_mm, vertical_yaw_rad, slice.direction));
    SDL_FPoint const top = worldToScreen(camera, center_s, center_z_mm + half_len_mm);
    SDL_FPoint const bottom = worldToScreen(camera, center_s, center_z_mm - half_len_mm);
    SDL_SetRenderDrawColorFloat(renderer, color.r, color.g, color.b, color.a);
    SDL_RenderLine(renderer, bottom.x, bottom.y, top.x, top.y);
}

void drawDeployableSlices(SDL_Renderer* renderer, Camera const& camera,
                          std::vector<DeployableState> const& deployables, Slice const& slice,
                          TickPoint now, FrameScene const& scene, ColorPalette const& palette) {
    for (DeployableState const& d : deployables) {
        StructurePrimitive const solid = deployableSolid(d);
        auto const span = sliceRectSpan(slice, solid.center_x_mm, solid.center_y_mm, solid.yaw_rad,
                                        solid.half_x_mm, solid.half_y_mm);
        if (!span) continue;

        double const hitpoint_fraction =
            d.spawn.hitpoints_max > 0
                ? std::clamp(static_cast<double>(d.live.hitpoints) / d.spawn.hitpoints_max, 0.0,
                             1.0)
                : 0.0;
        RenderAgentColors const owner =
            sceneAgentColors(scene, palette, d.spawn.owner, d.spawn.team_id);
        SDL_FColor const owner_team{owner.team.r, owner.team.g, owner.team.b, 1.0f};
        bool const is_mine = d.spawn.kind == DeployableKind::k_mine;
        SDL_FColor const fill_color = is_mine ? mineBodyColor(d, toNanos(now), owner_team)
                                              : deployableColor(owner_team, hitpoint_fraction);

        bool const regenerating =
            render::shieldRegenerating(d.live.shield, d.spawn.shield_max, d.live.last_damage, now);
        bool const blink_on = (toNanos(now) / k_shield_blink_half_period_ns) % 2 == 0;
        bool const show_shield_outline =
            d.spawn.shield_max > 0 && (regenerating ? blink_on : d.live.shield > 0);
        SDL_FColor const outline_color =
            show_shield_outline ? SDL_FColor{owner.effect.r, owner.effect.g, owner.effect.b, 1.0f}
            : is_mine           ? mineCoreColor(d.spawn.payload)
                                : k_structure_slice_outline;

        std::array<StructurePrimitive, 1> const one_solid{solid};
        drawStructureSlices(renderer, camera, one_solid, slice, fill_color, outline_color);

        double const center_s = (span->first + span->second) * 0.5;

        // The payload core marking, drawn ON TOP of the body -- reads even while the body itself is
        // mid-flash/blink (fill_color above), since the core's own colour never changes with
        // arm/alert state. A ground mine keeps the original inset plate at k_mine_core_radius_scale
        // of its own footprint; a settled hover mine (mine_hovers) shows the vertical disc's own
        // spin cue instead (see hoverMineSpinLineHalfLengthMm's own doc), matching the two-disc
        // figure it shows while still flying (drawProjectiles' own is_hover_mine branch, below).
        if (d.spawn.kind == DeployableKind::k_mine && d.spawn.mine_hovers) {
            render::HoverMinePose const pose = render::hoverMinePose(toNanos(now), d.spawn.id);
            drawHoverMineSpinLine(renderer, camera, slice, center_s, solid.center_z_mm,
                                  solid.half_x_mm, pose.vertical_yaw_rad,
                                  mineCoreColor(d.spawn.payload));
        } else if (d.spawn.kind == DeployableKind::k_mine) {
            StructurePrimitive core_solid = solid;
            core_solid.half_x_mm *= k_mine_core_radius_scale;
            core_solid.half_y_mm *= k_mine_core_radius_scale;
            SDL_FColor const core_color = mineCoreColor(d.spawn.payload);
            std::array<StructurePrimitive, 1> const one_core_solid{core_solid};
            drawStructureSlices(renderer, camera, one_core_solid, slice, core_color, core_color);
        }

        double const top_z =
            solid.center_z_mm + solid.half_z_mm + k_deployable_bar_height_above_top_mm;
        SDL_FPoint const anchor = worldToScreen(camera, center_s, top_z);
        float const bar_w = static_cast<float>((span->second - span->first) * camera.pixels_per_mm);
        float const inner_top = anchor.y - k_status_bar_border_px - k_status_bar_height_px;
        float const hitpoint_frac = static_cast<float>(hitpoint_fraction);
        float const shield_frac =
            d.spawn.shield_max > 0
                ? static_cast<float>(
                      std::clamp(static_cast<double>(d.live.shield) / d.spawn.shield_max, 0.0, 1.0))
                : 0.0f;
        drawHealthShieldBar(renderer, anchor.x, inner_top, bar_w, hitpoint_frac,
                            k_health_fill_color, /*has_shield=*/d.spawn.shield_max > 0, shield_frac,
                            k_shield_bar_color);
    }
}

namespace {
// The PlayerState carrying `agent_id`, or nullptr: the ego (if it has a body) or one of the other
// drawn agents -- the only two places a flag's holder can be found in a FrameScene. Matches
// renderer3d_impl.cpp's own findHolder.
PlayerState const* findFlagHolder(bool ego_has_body, PlayerState const& ego,
                                  std::vector<RenderAgent> const& agents, std::uint64_t agent_id) {
    if (ego_has_body && ego.spawn.agent_id == agent_id) return &ego;
    for (RenderAgent const& other : agents) {
        if (other.state.spawn.agent_id == agent_id) return &other.state;
    }
    return nullptr;
}
}  // namespace

void drawFlagSlices(SDL_Renderer* renderer, Camera const& camera,
                    std::vector<MapObjective> const& flag_stands,
                    std::vector<FlagState> const& flags,
                    std::vector<FlagPresentation> const& flag_presentation, Slice const& slice,
                    bool ego_has_body, PlayerState const& ego, WeaponAim const& ego_aim,
                    std::vector<RenderAgent> const& agents, TickPoint now,
                    ColorPalette const& palette, std::optional<Slice> const& aim_clamp) {
    for (MapObjective const& stand : flag_stands) {
        StructurePrimitive disc;
        disc.center_x_mm = stand.x_mm;
        disc.center_y_mm = stand.y_mm;
        disc.center_z_mm = stand.z_mm + toMillimetersF64(k_flag_stand_thickness_mm) * 0.5;
        disc.half_x_mm = toMillimetersF64(k_flag_stand_radius_mm);
        disc.half_y_mm = toMillimetersF64(k_flag_stand_radius_mm);
        disc.half_z_mm = toMillimetersF64(k_flag_stand_thickness_mm) * 0.5;
        StructurePrimitive socket;
        socket.center_x_mm = stand.x_mm;
        socket.center_y_mm = stand.y_mm;
        socket.center_z_mm = stand.z_mm + toMillimetersF64(k_flag_socket_height_mm) * 0.5;
        socket.half_x_mm = toMillimetersF64(k_flag_socket_radius_mm);
        socket.half_y_mm = toMillimetersF64(k_flag_socket_radius_mm);
        socket.half_z_mm = toMillimetersF64(k_flag_socket_height_mm) * 0.5;
        std::array<StructurePrimitive, 2> const solids{disc, socket};
        drawStructureSlices(renderer, camera, solids, slice, k_flag_stand_color,
                            k_structure_slice_outline);
    }
    for (std::size_t flag_index = 0; flag_index < flags.size(); ++flag_index) {
        FlagState const& flag = flags[flag_index];
        FlagPose pose;
        if (flag.live.phase == FlagPhase::k_carried) {
            PlayerState const* holder = findFlagHolder(ego_has_body, ego, agents, flag.live.holder);
            if (holder == nullptr) continue;
            Vec3<double> const aim_frame =
                holder == &ego ? ego_aim.frame : weaponAimOf(*holder, aim_clamp).frame;
            FlagPresentation const held_presentation = flag_index < flag_presentation.size()
                                                           ? flag_presentation[flag_index]
                                                           : FlagPresentation{};
            pose = heldFlagPose(*holder, flag, held_presentation, aim_frame, now, BodyMotion{});
        } else {
            pose = flagPoseAt(
                unbound::Vec3<double>{static_cast<double>(toMillimeters(flag.live.position.x)),
                                      static_cast<double>(toMillimeters(flag.live.position.y)),
                                      static_cast<double>(toMillimeters(flag.live.position.z))});
        }
        double const pole_bottom_s = sliceCoordinate(slice, pose.pole_bottom.x, pose.pole_bottom.y);
        double const pole_top_s = sliceCoordinate(slice, pose.pole_top.x, pose.pole_top.y);
        drawSegmentRect(renderer, camera, pole_bottom_s, pose.pole_bottom.z, pole_top_s,
                        pose.pole_top.z, toMillimetersF64(k_flag_pole_radius_mm),
                        k_flag_stand_color);

        StructurePrimitive patch;
        patch.center_x_mm = pose.patch_center.x;
        patch.center_y_mm = pose.patch_center.y;
        patch.center_z_mm = pose.patch_center.z;
        patch.half_x_mm = toMillimetersF64(k_flag_patch_mm) * 0.5;
        patch.half_y_mm = toMillimetersF64(k_flag_patch_half_thickness_mm);
        patch.half_z_mm = toMillimetersF64(k_flag_patch_mm) * 0.5;
        SDL_FColor const patch_color =
            opaqueSdlColor(paletteTeam(palette, flag.spawn.team_id).effect);
        std::array<StructurePrimitive, 1> const patch_solid{patch};
        drawStructureSlices(renderer, camera, patch_solid, slice, patch_color,
                            k_structure_slice_outline);
    }
}

// A course marker's own alpha (out of 255) for the outline, matching the fill's own alpha scale
// (40/255) in the doc comment's own ratio -- the outline reads at the marker colour's own alpha.
constexpr float k_course_marker_fill_alpha = 40.0f / 255.0f;
constexpr float k_course_marker_outline_thickness_px = 2.0f;

void drawCourseMarkerSlices(SDL_Renderer* renderer, Camera const& camera,
                            std::vector<CourseMarker> const& markers, Slice const& slice) {
    for (CourseMarker const& marker : markers) {
        StructurePrimitive solid;
        solid.kind = StructureKind::k_box;
        solid.center_x_mm = marker.center_mm.x;
        solid.center_y_mm = marker.center_mm.y;
        solid.center_z_mm = marker.center_mm.z;
        solid.half_x_mm = marker.half_extents_mm.x;
        solid.half_y_mm = marker.half_extents_mm.y;
        solid.half_z_mm = marker.half_extents_mm.z;

        SDL_FColor fill_color{marker.color.r, marker.color.g, marker.color.b,
                              k_course_marker_fill_alpha};
        SDL_FColor const outline_color{marker.color.r, marker.color.g, marker.color.b,
                                       marker.color.a};
        std::array<StructurePrimitive, 1> const one_solid{solid};
        drawStructureSlices(renderer, camera, one_solid, slice, fill_color, outline_color,
                            k_course_marker_outline_thickness_px);
    }
}

// The ski dish's 2D profile (render/ski_dish.hpp skiDishSliceProfile): the filled region between
// the unit cap's meridian (x in [-1, 1], z = R - sqrt(R^2 - x^2)) and its rim chord, scaled by
// (half_width, height / k_ski_dish_mesh_height), turned so its axis is the profile's (up_along,
// up_z) in the slice's (along, z) plane, and anchored at the feet (`center_s`, `base_z`), in the
// effect colour at `alpha`. Fanned from the chord's midpoint, which sees the whole
// (convex) region.
void drawSkiDishProfile(SDL_Renderer* renderer, Camera const& camera, double center_s,
                        double base_z, render::SkiDishProfile const& profile,
                        SDL_FColor effect_color, float alpha) {
    effect_color.a = alpha;
    double const rim_height = render::k_ski_dish_mesh_height;
    double const sphere_radius = (1.0 + rim_height * rim_height) / (2.0 * rim_height);
    double const height_scale = profile.height_mm / rim_height;
    double const tangent_along = profile.up_z;
    double const tangent_z = -profile.up_along;
    auto const to_screen = [&](double local_x, double local_z) {
        double const u = local_x * profile.half_width_mm;
        double const v = local_z * height_scale;
        return worldToScreen(camera, center_s + u * tangent_along + v * profile.up_along,
                             base_z + u * tangent_z + v * profile.up_z);
    };
    auto const vertex_at = [&](double local_x, double local_z) {
        SDL_Vertex v;
        v.position = to_screen(local_x, local_z);
        v.color = effect_color;
        v.tex_coord = SDL_FPoint{0.0f, 0.0f};
        return v;
    };
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    vertices.push_back(vertex_at(0.0, rim_height));
    for (int i = 0; i <= k_arc_segments; ++i) {
        double const x = -1.0 + 2.0 * static_cast<double>(i) / k_arc_segments;
        double const z = sphere_radius - std::sqrt(sphere_radius * sphere_radius - x * x);
        vertices.push_back(vertex_at(x, z));
    }
    for (int i = 1; i <= k_arc_segments; ++i) {
        indices.push_back(0);
        indices.push_back(i);
        indices.push_back(i + 1);
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

/// \brief The ski disc's 2D lens profile: two mirrored caps of half the lens thickness each, drawn
///   with drawSkiDishProfile. The lower cap is anchored at the lens bottom (the feet moved by
///   `-(up_along, up_z) * height_mm` in the slice's (along, z) plane) with the profile's axis; the
///   upper cap is anchored at the feet with the axis negated. Both at `alpha` unchanged: in 2D the
///   halves do not overlap.
void drawSkiDiscLensProfile(SDL_Renderer* renderer, Camera const& camera, double center_s,
                            double base_z, render::SkiDishProfile const& profile,
                            SDL_FColor effect_color, float alpha) {
    render::SkiDishProfile half = profile;
    half.height_mm = profile.height_mm * 0.5;
    drawSkiDishProfile(renderer, camera, center_s - profile.up_along * profile.height_mm,
                       base_z - profile.up_z * profile.height_mm, half, effect_color, alpha);
    half.up_along = -profile.up_along;
    half.up_z = -profile.up_z;
    drawSkiDishProfile(renderer, camera, center_s, base_z, half, effect_color, alpha);
}

// One weapon box, drawn as a filled quad spanning its (forward, up) face -- the box's length x
// height silhouette -- honestly projected into the slice view the same way drawMeleeSwing projects
// the blade and trail slabs. The box's WIDTH (half_extents.x, along `right`) has no representation
// in a 2D side view and is dropped, same as drawCapsule already drops any out-of-slice spread.
void drawWeaponBoxRect(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                       WeaponBoxPose const& pose, SDL_FColor color) {
    double const cx = pose.center.x.numerical_value_in(mm);
    double const cy = pose.center.y.numerical_value_in(mm);
    double const cz = pose.center.z.numerical_value_in(mm);
    double const half_length = pose.half_extents.z.numerical_value_in(mm);
    double const half_height = pose.half_extents.y.numerical_value_in(mm);

    auto const corner = [&](double forward_sign, double up_sign) {
        double const wx =
            cx + pose.forward.x * half_length * forward_sign + pose.up.x * half_height * up_sign;
        double const wy =
            cy + pose.forward.y * half_length * forward_sign + pose.up.y * half_height * up_sign;
        double const wz =
            cz + pose.forward.z * half_length * forward_sign + pose.up.z * half_height * up_sign;
        return worldToScreen(camera, sliceCoordinate(slice, wx, wy), wz);
    };

    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    auto const push = [&](SDL_FPoint p) {
        SDL_Vertex v;
        v.position = p;
        v.color = color;
        v.tex_coord = SDL_FPoint{0.0f, 0.0f};
        vertices.push_back(v);
    };
    push(corner(-1.0, -1.0));
    push(corner(1.0, -1.0));
    push(corner(1.0, 1.0));
    push(corner(-1.0, 1.0));
    indices = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

/// \brief One posed weapon part through `drawWeaponBoxRect`: a `k_box`, `k_rounded_box` or
///   `k_cylinder` part as its own pose; a `k_frustum` part as its bounding box, the pose with
///   `half_extents.x` and `.y` both set to the larger of its two radii (front `x`, rear `y`).
void drawWeaponPartRect(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                        WeaponPartPose const& part, SDL_FColor color) {
    if (part.shape != WeaponPartShape::k_frustum) {
        drawWeaponBoxRect(renderer, camera, slice, part.pose, color);
        return;
    }
    WeaponBoxPose bounds = part.pose;
    Length const radius = std::max(bounds.half_extents.x, bounds.half_extents.y);
    bounds.half_extents.x = radius;
    bounds.half_extents.y = radius;
    drawWeaponBoxRect(renderer, camera, slice, bounds, color);
}

// Every part of every box of animation/weapon_motion.hpp's weaponBoxPoses(state, aim, now,
// BodyMotion{}) (the zero body motion) -- the 2D counterpart of entity_effects.cpp's
// addWeaponBoxes. `aim` is the caller's choice (the ego's own weaponAim of its cursor point,
// weaponAimOf for everyone else -- see drawPlayer's doc comment). Each pose is expanded through
// drawnWeaponParts(pose, weapon, chaingunSpinAngle(state, slot) + crossbowSpinAngle(state, slot), 1
// - weaponOpenFraction(state, now, slot), shotgunBreakRad(state, slot, now), carrierClass(suit,
// weapons, slot)) (animation/baton_parts.hpp: weaponPartPoses except the swung shock baton's rod
// and head; the carrier picks the trigger box or the rail), plus the loose pistol
// magazine (pistolMagazinePose) during a pistol reload in the pistol's colour; every part
// (cylinders included) draws through the same drawWeaponBoxRect projection (drawWeaponPartRect: a
// frustum as its bounding box), using its own half_extents.y/.z as the rect's bounding box. Colour
// is `weaponColor`, not the plain `weaponColor`: identical to it for every weapon but
// `k_shock_baton` (which only a melee slot can ever hold), where it reads cyan instead of the
// fallback red `weaponColor` would otherwise give a row whose own `kind` is the neutral placeholder
// `k_ball`.
// ISSUE 26-09-29-03 Fix weapon model shapes and code nits
void drawWeaponBoxes(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                     PlayerState const& state, AgentPresentation const& presentation,
                     WeaponAim const& aim, TickPoint now) {
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim, now, BodyMotion{}, presentation);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (!poses[i].has_value()) continue;
        weapon::WeaponType const weapon = state.spawn.loadout.weapons[i];
        auto const slot = static_cast<InventorySlot>(i);
        double const spin_rad =
            chaingunSpinAngle(state, presentation, slot, now) + crossbowSpinAngle(state, slot);
        double const fold = 1.0 - weaponOpenFraction(state, presentation, now, slot);
        WeaponPartPoses const parts = drawnWeaponParts(
            *poses[i], weapon, spin_rad, fold, shotgunBreakRad(state, slot, now),
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot));
        SDL_FColor const color = weaponColor(weapon);
        for (std::size_t j = 0; j < parts.count; ++j) {
            drawWeaponPartRect(renderer, camera, slice, parts.parts[j], color);
        }
    }
    std::optional<WeaponBoxPose> const magazine =
        pistolMagazinePose(state, aim, now, BodyMotion{}, presentation);
    if (magazine.has_value()) {
        drawWeaponBoxRect(renderer, camera, slice, *magazine,
                          weaponColor(weapon::WeaponType::k_pistol));
    }
}

// The held-out speed lance (2D): its shaft only, speedLanceShaftBox of speedLancePose, through the
// same drawWeaponBoxRect projection drawWeaponBoxes uses, in the lance's `weaponColor`. Nothing
// while the lance is not out. The taper and the rings are drawn by the 3D view alone.
void drawSpeedLance(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                    PlayerState const& state) {
    std::optional<SpeedLancePose> const pose = speedLancePose(state);
    if (!pose.has_value()) return;
    drawWeaponBoxRect(renderer, camera, slice, speedLanceShaftBox(*pose),
                      weaponColor(weapon::WeaponType::k_speed_lance));
}

// The melee swing trail (2D): render/melee_trail.hpp's buildMeleeTrail's slabs drawn in
// `effect_color` at each slab's own alpha -- the 2D counterpart of entity_effects.cpp's
// addMeleeSwing, from state alone (so a joined client draws a remote swing identically) via the
// same drawWeaponBoxRect projection drawWeaponBoxes uses. The blade slab itself is not drawn here
// -- drawWeaponBoxes' weaponBoxPoses already puts it at meleeBladePose for the melee slot while
// the swing is below progress 1, so drawing it again here would submit it twice. While the melee
// slot holds the shock baton, the trail draws in `weaponColor` (cyan) instead of the wielder's own
// `effect_color` -- the blade's trail keeps personalizing to the wielder, the baton's announces the
// payload instead.
void drawMeleeSwing(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                    PlayerState const& state, SDL_FColor effect_color) {
    std::optional<double> const progress = meleeSwingProgress(state);
    if (!progress.has_value()) return;

    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    SDL_FColor const trail_color = melee_weapon == weapon::WeaponType::k_shock_baton
                                       ? weaponColor(melee_weapon)
                                       : effect_color;
    for (render::MeleeTrailSlab const& slab : render::buildMeleeTrail(state)) {
        SDL_FColor slab_color = trail_color;
        slab_color.a = slab.alpha;
        drawWeaponBoxRect(renderer, camera, slice, slab.pose, slab_color);
    }
}

// One arm joint sphere (2D): a filled circle at (s, z) of the given radius.
void drawArmJointCircle(SDL_Renderer* renderer, Camera const& camera, double s, double z,
                        double radius_mm, SDL_FColor color) {
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    appendArcFan(&vertices, &indices, camera, s, z, radius_mm, 0.0, 2.0 * k_pi, color);
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

// The utility arm (2D): animation/arm_pose.hpp's armPose(state, aim, now, flags, BodyMotion{})
// projected the same way the melee trail and weapon boxes are -- each of its segment_count segments
// as a slice-projected rect of half width segment_radius from joint centre to joint centre, the
// root as a filled circle of segment_radius * k_arm_root_joint_radius_scale, the inner joints at
// segment_radius * k_arm_elbow_joint_radius_scale, the last segment ending at the gripper's hub;
// the gripper of utilityGripperPose as a filled circle of hub_radius at the hub and its digit
// boxes through drawWeaponBoxRect; colours as the 3D addArm (the gripper undarkened whenever
// something hangs off it: k_weapon, k_grapple, k_flag or a placing arm). From state alone, so a
// joined client draws a remote throw identically.
void drawArm(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
             PlayerState const& state, AgentPresentation const& presentation, WeaponAim const& aim,
             TickPoint now, std::span<FlagState const> flags,
             std::span<FlagPresentation const> flag_presentation, SDL_FColor const& body_color,
             SDL_FColor const& effect_color) {
    ArmPose const pose =
        armPose(state, aim, now, flags, BodyMotion{}, presentation, flag_presentation);
    double const segment_radius_mm = pose.segment_radius.numerical_value_in(mm);
    double const root_joint_radius_mm = segment_radius_mm * k_arm_root_joint_radius_scale;
    double const joint_radius_mm = segment_radius_mm * k_arm_elbow_joint_radius_scale;
    SDL_FColor const darkened = scaledColor(body_color, render::k_arm_darken_scale);
    bool const hand_holds_something = state.live.arm.item == ArmItem::k_weapon ||
                                      state.live.arm.item == ArmItem::k_grapple ||
                                      state.live.arm.item == ArmItem::k_flag ||
                                      armPlaces(state.live.arm.item, state.spawn.arm_weapon);
    SDL_FColor const hand_color = hand_holds_something ? body_color : darkened;
    GripperPose const gripper =
        utilityGripperPose(state, aim, now, flags, BodyMotion{}, presentation, flag_presentation);

    auto const slice_coord = [&](Vec3<Length> const& p) {
        return sliceCoordinate(slice, p.x.numerical_value_in(mm), p.y.numerical_value_in(mm));
    };
    for (std::size_t i = 0; i < pose.segment_count; ++i) {
        double const start_s = slice_coord(pose.joint[i]);
        double const start_z = pose.joint[i].z.numerical_value_in(mm);
        Vec3<Length> const& end =
            i + 1 == pose.segment_count ? gripper.hub_center : pose.joint[i + 1];
        double const end_s = slice_coord(end);
        double const end_z = end.z.numerical_value_in(mm);
        double const start_radius_mm = i == 0 ? root_joint_radius_mm : joint_radius_mm;
        drawArmJointCircle(renderer, camera, start_s, start_z, start_radius_mm, darkened);
        drawSegmentRect(renderer, camera, start_s, start_z, end_s, end_z, segment_radius_mm,
                        darkened);
    }
    drawArmJointCircle(renderer, camera, slice_coord(gripper.hub_center),
                       gripper.hub_center.z.numerical_value_in(mm),
                       gripper.hub_radius.numerical_value_in(mm), hand_color);
    for (std::size_t i = 0; i < gripper.count; ++i) {
        drawWeaponBoxRect(renderer, camera, slice, gripper.parts[i], hand_color);
    }
}

// The deployable held into view while it is charged for placing (2D): animation/arm_pose.hpp's
// heldPlaceablePose(state, aim, now, BodyMotion{}) projected like the arm-held weapon box, in
// deployableColor(team_color, 1.0) (the holder's team colour); nothing when it is nullopt.
void drawHeldPlaceable(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                       PlayerState const& state, WeaponAim const& aim, TickPoint now,
                       SDL_FColor team_color) {
    std::optional<WeaponBoxPose> const pose = heldPlaceablePose(state, aim, now, BodyMotion{});
    if (!pose.has_value()) return;
    drawWeaponBoxRect(renderer, camera, slice, *pose, deployableColor(team_color, 1.0));
}

// The arm-held item's own box (2D). ArmItem::k_weapon: animation/arm_pose.hpp's
// armWeaponBoxPose(state, aim, now, BodyMotion{}) expanded through weaponPartPoses on the k_arm
// carrier (so the gun ends in its rail) (weaponBoxPoses itself skips InventorySlot::k_arm, so this
// is the arm-slot weapon's only draw call); draws nothing while the arm slot is empty.
// ArmItem::k_grapple (the launcher hangs at rest and swings to the firing position over its
// spin-up): the same armWeaponBoxPose expanded through weaponPartPoses(pose, k_grapple, 0, 0, 0,
// k_arm) (the launcher's envelope plus its rail), drawn in k_grapple_line_color (the cord's own
// colour). Draws nothing for any other arm_item.
void drawArmWeaponBox(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                      PlayerState const& state, AgentPresentation const& presentation,
                      WeaponAim const& aim, TickPoint now) {
    if (state.live.arm.item == ArmItem::k_grapple) {
        WeaponBoxPose const pose = armWeaponBoxPose(state, aim, now, BodyMotion{}, presentation);
        WeaponPartPoses const parts = weaponPartPoses(pose, weapon::WeaponType::k_grapple, 0.0, 0.0,
                                                      0.0, weapon::WeaponCategoryType::k_arm);
        for (std::size_t i = 0; i < parts.count; ++i) {
            drawWeaponPartRect(renderer, camera, slice, parts.parts[i], k_grapple_line_color);
        }
        return;
    }
    if (state.live.arm.item != ArmItem::k_weapon) return;
    weapon::WeaponType const weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    if (weapon == weapon::WeaponType::k_none) return;
    WeaponBoxPose const pose = armWeaponBoxPose(state, aim, now, BodyMotion{}, presentation);
    WeaponPartPoses const parts =
        weaponPartPoses(pose, weapon, 0.0, 0.0, 0.0, weapon::WeaponCategoryType::k_arm);
    SDL_FColor const color = weaponColor(weapon);
    for (std::size_t i = 0; i < parts.count; ++i) {
        drawWeaponPartRect(renderer, camera, slice, parts.parts[i], color);
    }
}

// The grapple rope (2D, polyline): draws animation/grapple_pose.hpp's
// grappleRopeGeometry(state, ropePath(grapple, muzzle, anchor, map.structures).points_mm, hand)
// with muzzle = grappleMuzzlePoint(state, aim.frame) (the sim's rope owner end) and hand = the
// front-face centre of the launcher drawArmWeaponBox draws (armWeaponBoxPose with BodyMotion{}),
// so the rope leaves the drawn launcher also while it swings back -- as a chain of line segments,
// each pair of consecutive points projected the same way drawArm's segments are (sliceCoordinate
// for the horizontal axis, z as-is), in k_grapple_line_color -- the same geometry, pivots and arcs
// the 3D backend's addGrappleLine draws (as cylinders instead of lines); a rope's anchor leg
// follows a hooked agent/flag every tick, so it stays attached to it, not a fixed cast point. While
// the hook flies or holds, a hook head disc in k_grapple_hook_color sits on the last point: at
// least k_grapple_hook_target_px wide and at least the hook body's own radius. ISSUE 26-09-16-04
// Grapple grip reach and cord anchor
void drawGrappleLine(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                     GameMap const& map, PlayerState const& state,
                     AgentPresentation const& presentation, WeaponAim const& aim, TickPoint now) {
    if (state.live.grapple.phase == GrapplePhase::k_idle) return;
    Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
    Vec3<double> const owner_end_mm{muzzle.x.numerical_value_in(mm),
                                    muzzle.y.numerical_value_in(mm),
                                    muzzle.z.numerical_value_in(mm)};
    WeaponBoxPose const launcher = armWeaponBoxPose(state, aim, now, BodyMotion{}, presentation);
    Vec3<Length> const launcher_front =
        launcher.center + launcher.forward * launcher.half_extents.z;
    Vec3<double> const hand_mm{launcher_front.x.numerical_value_in(mm),
                               launcher_front.y.numerical_value_in(mm),
                               launcher_front.z.numerical_value_in(mm)};
    Vec3<double> const anchor_mm{
        static_cast<double>(state.live.grapple.anchor.x.numerical_value_in(mm)),
        static_cast<double>(state.live.grapple.anchor.y.numerical_value_in(mm)),
        static_cast<double>(state.live.grapple.anchor.z.numerical_value_in(mm))};
    RopePath const path = ropePath(state.live.grapple, owner_end_mm, anchor_mm, map.structures);
    GrappleRope const rope = grappleRopeGeometry(state, path.points_mm, hand_mm);
    if (rope.points_mm.size() < 2) return;

    SDL_FColor const color = k_grapple_line_color;
    SDL_SetRenderDrawColorFloat(renderer, color.r, color.g, color.b, color.a);

    for (std::size_t i = 0; i + 1 < rope.points_mm.size(); ++i) {
        Vec3<double> const& from_mm = rope.points_mm[i];
        Vec3<double> const& to_mm = rope.points_mm[i + 1];
        double const from_s = sliceCoordinate(slice, from_mm.x, from_mm.y);
        double const to_s = sliceCoordinate(slice, to_mm.x, to_mm.y);
        SDL_FPoint const from = worldToScreen(camera, from_s, from_mm.z);
        SDL_FPoint const to = worldToScreen(camera, to_s, to_mm.z);
        SDL_RenderLine(renderer, from.x, from.y, to.x, to.y);
    }

    GrapplePhase const phase = state.live.grapple.phase;
    if (phase != GrapplePhase::k_flying && phase != GrapplePhase::k_attached) return;
    Vec3<double> const& hook_mm = rope.points_mm.back();
    SDL_FPoint const hook =
        worldToScreen(camera, sliceCoordinate(slice, hook_mm.x, hook_mm.y), hook_mm.z);
    double const hook_body_radius_mm =
        weapon::describe(weapon::ProjectileType::k_grapple_hook).radius.numerical_value_in(mm);
    float const hook_radius_px = static_cast<float>(
        std::max(k_grapple_hook_target_px * 0.5, hook_body_radius_mm * camera.pixels_per_mm));
    drawScreenFilledCircle(renderer, hook, hook_radius_px, k_grapple_hook_color);
}

/// \brief One buckler half-orb's cut in the slice view (bucklerSliceArc): a filled half disc of the
///   shell's radius about its centre, in `color`, clipped to `z >= min_z_mm`. Nothing when the
///   pole runs across the slice.
// ISSUE 26-11-14-11 Buckler shell: stale wording and a dead parameter
void drawBucklerShell(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                      BucklerShell const& shell, SDL_FColor const& color,
                      double min_z_mm = -std::numeric_limits<double>::infinity()) {
    std::optional<std::pair<double, double>> const arc = bucklerSliceArc(shell.pole, slice);
    if (!arc.has_value()) return;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    appendArcFan(&vertices, &indices, camera,
                 sliceCoordinate(slice, shell.center.x.numerical_value_in(mm),
                                 shell.center.y.numerical_value_in(mm)),
                 shell.center.z.numerical_value_in(mm), shell.radius.numerical_value_in(mm),
                 arc->first, arc->second, color, min_z_mm);
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

/// \brief The buckler's guarded half of `state`'s capsule in the slice view: the
///   bucklerSliceHalfStadium of the capsule's slice scaled by k_buckler_shell_inflate_scale about
///   its centre, cut normal `(dot(pole_xy, slice.direction), pole.z)`, floor at the feet, filled
///   as a fan from its vertex centroid in `color`. Nothing when that polygon is empty.
void drawBucklerHalfStadium(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                            PlayerState const& state, Vec3<double> const& pole,
                            SDL_FColor const& color) {
    Capsule const capsule = suitCapsule(state.spawn.suit_type);
    double const radius_mm = capsule.radiusMm().numerical_value_in(mm);
    double const half_height_mm = capsule.heightMm().numerical_value_in(mm) / 2.0;
    double const feet_z_mm = state.live.body.position.z.numerical_value_in(mm);
    double const centre_s_mm =
        sliceCoordinate(slice, state.live.body.position.x.numerical_value_in(mm),
                        state.live.body.position.y.numerical_value_in(mm));
    std::vector<std::array<double, 2>> const polygon = render::bucklerSliceHalfStadium(
        centre_s_mm, feet_z_mm + half_height_mm,
        (half_height_mm - radius_mm) * render::k_buckler_shell_inflate_scale,
        radius_mm * render::k_buckler_shell_inflate_scale,
        (pole.x * slice.direction.x) + (pole.y * slice.direction.y), pole.z, feet_z_mm,
        k_arc_segments);
    if (polygon.empty()) return;
    double centroid_s = 0.0;
    double centroid_z = 0.0;
    for (std::array<double, 2> const& p : polygon) {
        centroid_s += p[0];
        centroid_z += p[1];
    }
    centroid_s /= static_cast<double>(polygon.size());
    centroid_z /= static_cast<double>(polygon.size());
    std::vector<SDL_Vertex> vertices;
    vertices.push_back({worldToScreen(camera, centroid_s, centroid_z), color, {0.0F, 0.0F}});
    for (std::array<double, 2> const& p : polygon) {
        vertices.push_back({worldToScreen(camera, p[0], p[1]), color, {0.0F, 0.0F}});
    }
    std::vector<int> indices;
    int const count = static_cast<int>(polygon.size());
    for (int i = 0; i < count; ++i) {
        indices.push_back(0);
        indices.push_back(1 + i);
        indices.push_back(1 + ((i + 1) % count));
    }
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

/// \brief The buckler (2D). With the dome up (bucklerDomeShell `D`): its half stadium
///   (drawBucklerHalfStadium with `D.pole`) in `effect_color` at
///   `std::lerp(k_buckler_dome_2d_alpha * D.open, k_buckler_flash_dome_2d_alpha,
///   bucklerFlash(presentation, now))`, clipped at the capsule's lowest point (the feet, the
///   ground line while standing), then the projector's half disc (bucklerProjectorShell over
///   humanArmPoses' left arm with BodyMotion{}) at k_buckler_projector_2d_alpha. With the buckler
///   down and `b = bucklerBreakFlash(presentation, now) > 0`: the half stadium with
///   bucklerFullDomeShell's pole at `k_buckler_break_dome_2d_alpha * b`, clipped the same way,
///   without the projector. Otherwise nothing.
void drawBuckler(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                 PlayerState const& state, AgentPresentation const& presentation,
                 WeaponAim const& aim, TickPoint now, SDL_FColor const& effect_color) {
    std::optional<BucklerShell> const dome = bucklerDomeShell(state, now);
    SDL_FColor dome_color = effect_color;
    if (!dome.has_value()) {
        float const broken = render::bucklerBreakFlash(presentation, now);
        if (broken <= 0.0F) return;
        dome_color.a = render::k_buckler_break_dome_2d_alpha * broken;
        drawBucklerHalfStadium(renderer, camera, slice, state, bucklerFullDomeShell(state).pole,
                               dome_color);
        return;
    }
    dome_color.a = static_cast<float>(
        std::lerp(static_cast<double>(render::k_buckler_dome_2d_alpha) * dome->open,
                  static_cast<double>(render::k_buckler_flash_dome_2d_alpha),
                  static_cast<double>(render::bucklerFlash(presentation, now))));
    drawBucklerHalfStadium(renderer, camera, slice, state, dome->pole, dome_color);
    std::optional<BucklerShell> const projector = bucklerProjectorShell(
        state, humanArmPoses(state, aim, now, BodyMotion{}, presentation).left, now);
    if (!projector.has_value()) return;
    SDL_FColor projector_color = effect_color;
    projector_color.a = render::k_buckler_projector_2d_alpha;
    drawBucklerShell(renderer, camera, slice, *projector, projector_color);
}

void drawPlayer(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                GameMap const& map, PlayerState const& state, AgentPresentation const& presentation,
                WeaponAim const& aim, TickPoint now, std::span<FlagState const> flags,
                std::span<FlagPresentation const> flag_presentation,
                render::SkiDishHold& ski_dish_hold, RenderAgentColors const& colors,
                char const* name) {
    SDL_FColor const color{colors.team.r, colors.team.g, colors.team.b, colors.team.a};
    SDL_FColor const player_color{colors.player.r, colors.player.g, colors.player.b,
                                  colors.player.a};
    SDL_FColor const effect_color{colors.effect.r, colors.effect.g, colors.effect.b,
                                  colors.effect.a};
    Capsule const capsule = suitCapsule(state.spawn.suit_type);
    double const radius_mm = capsule.radiusMm().numerical_value_in(mm);
    double const height_mm = capsule.heightMm().numerical_value_in(mm);
    double const s = sliceCoordinate(
        slice, static_cast<double>(state.live.body.position.x.numerical_value_in(mm)),
        static_cast<double>(state.live.body.position.y.numerical_value_in(mm)));
    double const base_z = static_cast<double>(state.live.body.position.z.numerical_value_in(mm));

    // Materialising: a filled translucent circle in the effect colour behind the capsule sprite,
    // centered/sized exactly like the 3D backend's ghost shell (render/suit_render.hpp) -- the
    // spawn orb read straight off the state, no separate preview/marker path.
    if (toNanos(state.live.vitals.spawn_hold_remaining_ns) > 0) {
        double const shell_center_z = base_z + render::capsuleCenterUpMm(state.spawn.suit_type);
        double const shell_radius_mm = render::spawnGhostShellRadiusMm(
            state.spawn.suit_type, render::k_spawn_ghost_shell_margin_scale);
        SDL_FColor ghost_color = effect_color;
        ghost_color.a = render::k_spawn_ghost_sphere_alpha;
        std::vector<SDL_Vertex> ghost_vertices;
        std::vector<int> ghost_indices;
        appendArcFan(&ghost_vertices, &ghost_indices, camera, s, shell_center_z, shell_radius_mm,
                     0.0, 2.0 * k_pi, ghost_color);
        SDL_RenderGeometry(renderer, nullptr, ghost_vertices.data(),
                           static_cast<int>(ghost_vertices.size()), ghost_indices.data(),
                           static_cast<int>(ghost_indices.size()));
    }

    // Effect-coloured shield border: invisible until the shield blocks damage, then flashes at peak
    // and fades over 600 ms (render::shieldFlashAlpha) -- nothing drawn while merely holding or
    // regenerating a shield. Drawn as a slightly larger capsule behind the body so it reads as an
    // outline ring.
    float const shield_flash_alpha = render::shieldFlashAlpha(state, presentation, now);
    if (shield_flash_alpha > 0.0f) {
        double const border_mm = k_capsule_border_px / camera.pixels_per_mm;
        SDL_FColor border_color = effect_color;
        border_color.a = shield_flash_alpha;
        drawCapsule(renderer, camera, s, base_z - border_mm, radius_mm + border_mm,
                    height_mm + 2.0 * border_mm, border_color);
    }

    // ISSUE 26-09-20-07 Make overcharge HUD cues consistent (arm row, 2D border)
    // Cyan overcharge border (k_overcharge_color derives from k_shock_hue, no yellow remains): a
    // separate outline pass, drawn regardless of the shield border above -- the shield border is
    // gated purely on shieldFlashAlpha, unrelated to overchargeBlinkOn's own
    // blink clock, so the two can draw on the same tick or not entirely independently of one
    // another.
    if (render::overchargeBlinkOn(isOvercharged(state), now)) {
        double const overcharge_border_mm = k_capsule_border_px / camera.pixels_per_mm;
        SDL_FColor const overcharge_border_color = opaqueSdlColor(render::k_overcharge_color);
        drawCapsule(renderer, camera, s, base_z - overcharge_border_mm,
                    radius_mm + overcharge_border_mm, height_mm + 2.0 * overcharge_border_mm,
                    overcharge_border_color);
    }

    drawCapsule(renderer, camera, s, base_z, radius_mm, height_mm, color);
    if (std::optional<render::SkiDishDraw> const dish =
            render::resolveSkiDish(ski_dish_hold, state, map, now, presentation)) {
        drawSkiDiscLensProfile(renderer, camera, s, base_z + dish->lift_mm,
                               render::skiDishSliceProfile(
                                   render::skiDiscOverGround(dish->pose, map), slice.direction),
                               effect_color, dish->alpha);
    }
    drawMeleeSwing(renderer, camera, slice, state, effect_color);
    drawWeaponBoxes(renderer, camera, slice, state, presentation, aim, now);
    drawSpeedLance(renderer, camera, slice, state);
    drawArmWeaponBox(renderer, camera, slice, state, presentation, aim, now);
    drawHeldPlaceable(renderer, camera, slice, state, aim, now, color);
    drawArm(renderer, camera, slice, state, presentation, aim, now, flags, flag_presentation,
            player_color, effect_color);
    drawGrappleLine(renderer, camera, slice, map, state, presentation, aim, now);
    drawBuckler(renderer, camera, slice, state, presentation, aim, now, effect_color);
    drawCapsuleStatusBars(renderer, camera, s, base_z + height_mm, radius_mm, state, name,
                          player_color, effect_color);
}

// Draws a chain of swept capsules connecting `trail`'s consecutive entries
// into one continuous fading tube -- the shared logic behind both the ego and
// projectile 2D trails (and matching the 3D streaks). `trail` is chronological
// (oldest first); each segment is colored/faded by its older (trailing)
// endpoint's age, so the path fades from head (newest, `head_alpha_of`) to the
// window's oldest edge (0). `radius_of`/`color_of` derive the swept-capsule
// width and tint per segment; `z_offset_mm` lifts the tube off the entry's
// stored point (the ego anchors at the capsule center, projectiles at 0).
// `window_of` gives the per-entry time window (per projectile kind, or a fixed
// ego window); `head_alpha_of` its own head brightness (the shared muted
// k_trail_start_alpha for the ego and every projectile kind but the railgun's
// beam, full bright for that one -- render/visuals.hpp's
// trailHeadAlphaForProjectile). An entry whose kind is a beam trail
// (isBeamTrailProjectile) fades by render/visuals.hpp's own beamTrailAlpha
// (hold-then-fade) instead of the linear ramp every other entry uses.
template <typename RadiusOf, typename ColorOf, typename WindowOf, typename HeadAlphaOf>
void drawTrailTube(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                   std::deque<TrailEntry> const& trail, std::int64_t now_ns, double z_offset_mm,
                   RadiusOf radius_of, ColorOf color_of, WindowOf window_of,
                   HeadAlphaOf head_alpha_of) {
    for (std::size_t i = 0; i + 1 < trail.size(); ++i) {
        TrailEntry const& from_entry = trail[i];
        TrailEntry const& to_entry = trail[i + 1];
        std::int64_t const window_ns = window_of(from_entry);
        std::int64_t const age_ns = now_ns - from_entry.timestamp_ns;
        if (age_ns < 0 || age_ns >= window_ns) continue;

        float const alpha =
            isBeamTrailProjectile(weapon::projectile(from_entry.weapon))
                ? beamTrailAlpha(weapon::projectile(from_entry.weapon), age_ns)
                : head_alpha_of(from_entry) * trail.back().out_of_map_fade *
                      (1.0f - static_cast<float>(age_ns) / static_cast<float>(window_ns));
        double const from_s = sliceCoordinate(slice, static_cast<double>(from_entry.position.x),
                                              static_cast<double>(from_entry.position.y));
        double const to_s = sliceCoordinate(slice, static_cast<double>(to_entry.position.x),
                                            static_cast<double>(to_entry.position.y));
        SDL_FColor color = color_of(from_entry);
        color.a = alpha;
        drawSweptCapsule(renderer, camera, from_s,
                         static_cast<double>(from_entry.position.z) + z_offset_mm, to_s,
                         static_cast<double>(to_entry.position.z) + z_offset_mm,
                         radius_of(from_entry), color);
    }
}

void drawTrail(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
               std::deque<TrailEntry> const& trail, std::int64_t now_ns, suit::SuitType suit_type,
               SDL_FColor const& color) {
    Capsule const capsule = suitCapsule(suit_type);
    // Center-anchored suit-radius tube (matching the 3D ego streak), one fixed
    // ego window for the whole trail.
    drawTrailTube(
        renderer, camera, slice, trail, now_ns, capsule.heightMm().numerical_value_in(mm) * 0.5,
        [&](TrailEntry const&) { return capsule.radiusMm().numerical_value_in(mm); },
        [&](TrailEntry const&) { return color; },
        [](TrailEntry const&) { return k_ego_trail_window_ns; },
        [](TrailEntry const&) { return k_trail_start_alpha; });
}

void drawProjectileTrail(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                         std::deque<TrailEntry> const& trail, std::int64_t now_ns,
                         ColorPalette const& palette) {
    drawTrailTube(
        renderer, camera, slice, trail, now_ns, 0.0,
        [&camera](TrailEntry const& e) {
            weapon::ProjectileType const kind = weapon::projectile(e.weapon);
            double const radius_mm = projectileHeadRenderRadiusMm(kind).numerical_value_in(mm);
            if (isBeamTrailProjectile(kind)) return radius_mm;
            return sliceProjectileDrawRadiusMm(radius_mm, camera.pixels_per_mm);
        },
        [&palette, &trail](TrailEntry const& e) {
            return roundColor(palette, trail.back().owner, trail.back().owner_team, e.weapon);
        },
        [](TrailEntry const& e) {
            return trailWindowNsForProjectile(weapon::projectile(e.weapon));
        },
        [](TrailEntry const& e) {
            return trailHeadAlphaForProjectile(weapon::projectile(e.weapon));
        });
}

void drawDebugVectors(Camera const& camera, Slice const& slice, PlayerState const& state,
                      PlayerDebugInfo const& debug, float ui_scale) {
    ImDrawList* draw_list = ImGui::GetBackgroundDrawList();

    Capsule const capsule = suitCapsule(state.spawn.suit_type);
    double const height_mm = capsule.heightMm().numerical_value_in(mm);
    double const center_s = sliceCoordinate(
        slice, static_cast<double>(state.live.body.position.x.numerical_value_in(mm)),
        static_cast<double>(state.live.body.position.y.numerical_value_in(mm)));
    double const center_z =
        static_cast<double>(state.live.body.position.z.numerical_value_in(mm)) + height_mm * 0.5;
    SDL_FPoint const origin_sdl = worldToScreen(camera, center_s, center_z);
    ImVec2 const origin(origin_sdl.x / ui_scale, origin_sdl.y / ui_scale);

    // Fixed screen-space scale (independent of camera zoom) so the
    // overlay stays legible at any zoom level: gravity always draws at
    // ~70px.
    constexpr double k_accel_pixels_per_unit = 70.0 / k_gravity.numerical_value_in(mm / (s * s));

    // Projects a world-space (x,y,z) vector onto the slice's horizontal
    // axis (for screen x) and keeps z as screen y, so an arrow lying
    // entirely along the slice direction draws as purely horizontal
    // regardless of the slice's actual world-space angle.
    auto const accel_point = [&](Vec3d const& a) {
        double const horizontal = dot(Vec3d{a.x, a.y, 0.0}, slice.direction);
        return ImVec2(origin.x + static_cast<float>(horizontal * k_accel_pixels_per_unit),
                      origin.y - static_cast<float>(a.z * k_accel_pixels_per_unit));
    };
    // Colors/labels/threshold are shared with the 3D corner force widget
    // (render/visuals.hpp).
    auto const im_color = [](SDL_Color c) { return IM_COL32(c.r, c.g, c.b, c.a); };

    drawArrow(draw_list, origin, accel_point(debug.gravity_accel),
              im_color(k_debug_gravity_style.color), k_debug_gravity_style.label);
    if (dot(debug.movement_accel, debug.movement_accel) >
        k_debug_vector_min_accel_mm_per_s2 * k_debug_vector_min_accel_mm_per_s2) {
        drawArrow(draw_list, origin, accel_point(debug.movement_accel),
                  im_color(k_debug_movement_style.color), k_debug_movement_style.label);
    }
    if (dot(debug.air_drag_accel, debug.air_drag_accel) >
        k_debug_vector_min_accel_mm_per_s2 * k_debug_vector_min_accel_mm_per_s2) {
        drawArrow(draw_list, origin, accel_point(debug.air_drag_accel),
                  im_color(k_debug_air_drag_style.color), k_debug_air_drag_style.label);
    }
    if (state.live.body.jetting) {
        drawArrow(draw_list, origin, accel_point(debug.thrust_accel),
                  im_color(k_debug_thrust_style.color), k_debug_thrust_style.label);
    }
    drawArrow(draw_list, origin, accel_point(debug.net_accel), im_color(k_debug_net_style.color),
              k_debug_net_style.label);

    double const height_above_ground_mm =
        static_cast<double>(state.live.body.position.z.numerical_value_in(mm)) -
        debug.ground_height_mm;
    if (height_above_ground_mm < k_ground_normal_show_distance_mm) {
        double const line_length_mm = height_mm + k_ground_normal_extension_above_ego_mm;
        double const normal_horizontal =
            dot(Vec3d{debug.ground_normal.x, debug.ground_normal.y, 0.0}, slice.direction);
        SDL_FPoint const ground_point_sdl = worldToScreen(camera, center_s, debug.ground_height_mm);
        SDL_FPoint const line_end_sdl =
            worldToScreen(camera, center_s + normal_horizontal * line_length_mm,
                          debug.ground_height_mm + debug.ground_normal.z * line_length_mm);
        draw_list->AddLine(ImVec2(ground_point_sdl.x / ui_scale, ground_point_sdl.y / ui_scale),
                           ImVec2(line_end_sdl.x / ui_scale, line_end_sdl.y / ui_scale),
                           im_color(k_debug_ground_normal_color), 1.0f);
    }
}

double sliceProjectileDrawRadiusMm(double radius_mm, double pixels_per_mm) {
    return std::max(radius_mm, k_min_slice_projectile_radius_px / pixels_per_mm);
}

/// \brief One shockwave part in the slice: a filled circle of the sphere's section by the slice
///   plane (`sqrt(R^2 - d^2)`, `R = projectileRadius`, `d` its centre's distance off the slice
///   line; nothing when the sphere misses the plane) at alpha `k_shockwave_part_alpha *
///   shockwaveFade * outOfMapFade`, in the round's colour.
void drawShockwavePart(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                       ProjectileState const& p, std::int64_t now_ns, ColorPalette const& palette) {
    TickPoint const at = tickFromNanos(now_ns);
    double const x = static_cast<double>(p.live.position.x.numerical_value_in(mm));
    double const y = static_cast<double>(p.live.position.y.numerical_value_in(mm));
    double const along = sliceCoordinate(slice, x, y);
    double const off_x = x - (slice.origin.x + slice.direction.x * along);
    double const off_y = y - (slice.origin.y + slice.direction.y * along);
    double const radius = projectileRadius(p, at).numerical_value_in(mm);
    double const section_sq = (radius * radius) - (off_x * off_x) - (off_y * off_y);
    if (section_sq <= 0.0) return;
    SDL_FColor color = roundColor(palette, p.spawn.owner, p.spawn.owner_team, p.spawn.weapon);
    color.a = k_shockwave_part_alpha * static_cast<float>(shockwaveFade(p, at)) *
              static_cast<float>(outOfMapFade(p, at));
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    appendArcFan(&vertices, &indices, camera, along,
                 static_cast<double>(p.live.position.z.numerical_value_in(mm)),
                 std::sqrt(section_sq), 0.0, 2.0 * k_pi, color);
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       indices.data(), static_cast<int>(indices.size()));
}

void drawProjectiles(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                     std::vector<ProjectileState> const& projectiles, std::int64_t now_ns,
                     ColorPalette const& palette) {
    for (ProjectileState const& p : projectiles) {
        if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
        if (projectileBody(p) == weapon::ProjectileType::k_shockwave) {
            drawShockwavePart(renderer, camera, slice, p, now_ns, palette);
            continue;
        }
        // A capsule spanning this tick's actual swept path (prev ->
        // current), not just a circle at the current position -- a fast
        // ball can otherwise visibly "jump" between ticks instead of
        // reading as continuous motion.
        double const prev_s = sliceCoordinate(
            slice, static_cast<double>(p.live.prev_position.x.numerical_value_in(mm)),
            static_cast<double>(p.live.prev_position.y.numerical_value_in(mm)));
        double const s =
            sliceCoordinate(slice, static_cast<double>(p.live.position.x.numerical_value_in(mm)),
                            static_cast<double>(p.live.position.y.numerical_value_in(mm)));
        // A thrown k_mine-chassis grenade reads as the SAME object it becomes once it settles --
        // its payload-coloured body plus the vertical disc's own spin cue, drawn at
        // k_mine_radius_mm rather than this kind's own head radius so nothing jumps in size the
        // instant it settles.
        bool const is_hover_mine = projectileBehavior(p) == weapon::ImpactBehavior::k_hover;
        double const radius_mm =
            is_hover_mine
                ? toMillimetersF64(k_mine_radius_mm)
                : sliceProjectileDrawRadiusMm(
                      isDiscLikeProjectile(projectileBody(p))
                          ? MilliMeterF64{discDrawRadius(p.spawn.weapon)}.numerical_value_in(mm)
                          : projectileHeadRenderRadiusMm(projectileBody(p)).numerical_value_in(mm),
                      camera.pixels_per_mm);
        float const fade = static_cast<float>(outOfMapFade(p, tickFromNanos(now_ns)));
        SDL_FColor body_color =
            roundColor(palette, p.spawn.owner, p.spawn.owner_team, p.spawn.weapon);
        body_color.a *= fade;
        double const position_z_mm = static_cast<double>(p.live.position.z.numerical_value_in(mm));
        drawSweptCapsule(renderer, camera, prev_s,
                         static_cast<double>(p.live.prev_position.z.numerical_value_in(mm)), s,
                         position_z_mm, radius_mm, body_color);
        if (is_hover_mine) {
            render::HoverMinePose const pose = render::hoverMinePose(now_ns, p.spawn.id);
            SDL_FColor spin_color = mineCoreColor(projectilePayload(p));
            spin_color.a *= fade;
            drawHoverMineSpinLine(renderer, camera, slice, s, position_z_mm, radius_mm,
                                  pose.vertical_yaw_rad, spin_color);
        }
    }
}

void drawRubberPatches(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                       std::vector<RubberPatch> const& patches, std::int64_t now_ns) {
    Color const payload = weapon::describe(weapon::PayloadType::k_rubber).color.value_or(Color{});
    SDL_FColor const base{static_cast<float>(payload.r) / 255.0f,
                          static_cast<float>(payload.g) / 255.0f,
                          static_cast<float>(payload.b) / 255.0f, 1.0f};
    std::int64_t const lifetime = toNanos(k_rubber_patch_lifetime_ns);
    for (RubberPatch const& patch : patches) {
        std::int64_t const age_ns = now_ns - toNanos(patch.spawn_tick);
        if (age_ns < 0 || age_ns >= lifetime) continue;
        std::optional<render::RubberSliceCircle> const circle =
            render::rubberPatchSliceCircle(patch, slice);
        if (!circle.has_value()) continue;

        SDL_FColor fill = base;
        fill.a = render::k_rubber_2d_fill_alpha;
        std::vector<SDL_Vertex> vertices;
        std::vector<int> indices;
        appendArcFan(&vertices, &indices, camera, circle->along_mm, circle->z_mm, circle->radius_mm,
                     0.0, 2.0 * k_pi, fill);
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                           indices.data(), static_cast<int>(indices.size()));

        SDL_FColor rim = base;
        rim.a = render::k_rubber_2d_fill_alpha +
                (1.0f - render::k_rubber_2d_fill_alpha) * render::rubberPatchBlink(age_ns);
        SDL_FPoint const center = worldToScreen(camera, circle->along_mm, circle->z_mm);
        float const radius_px = static_cast<float>(circle->radius_mm * camera.pixels_per_mm);
        drawScreenCircleOutline(renderer, center, radius_px, rim);
        drawScreenCircleOutline(renderer, center, radius_px - 1.0f, rim);
    }
}

void drawExplosions(SDL_Renderer* renderer, Camera const& camera, Slice const& slice,
                    std::vector<Explosion> const& explosions, std::int64_t now_ns) {
    // k_explosion_visual_lifetime_ns (render/visuals.hpp): fast/punchy, distinct
    // from the per-kind projectile-trail windows.
    for (Explosion const& explosion : explosions) {
        std::int64_t const age_ns = now_ns - toNanos(explosion.spawn_timestamp);
        if (age_ns < 0 || age_ns >= k_explosion_visual_lifetime_ns) continue;

        float const age_fraction =
            static_cast<float>(age_ns) / static_cast<float>(k_explosion_visual_lifetime_ns);
        double const radius_mm =
            explosionRadius(explosion).numerical_value_in(mm) * static_cast<double>(age_fraction);
        SDL_FColor color = colorForProjectile(explosion.source_weapon);
        color.a = 1.0f - age_fraction;

        double const s =
            sliceCoordinate(slice, static_cast<double>(explosion.position.x.numerical_value_in(mm)),
                            static_cast<double>(explosion.position.y.numerical_value_in(mm)));
        std::vector<SDL_Vertex> vertices;
        std::vector<int> indices;
        appendArcFan(&vertices, &indices, camera, s,
                     static_cast<double>(explosion.position.z.numerical_value_in(mm)), radius_mm,
                     0.0, 2.0 * k_pi, color);
        SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                           indices.data(), static_cast<int>(indices.size()));
    }
}

BirdsEyeCamera makeBirdsEyeCamera(GameMap const& map, int window_width, int window_height,
                                  float ui_scale) {
    double const margin_px = 40.0;
    // The funnel's fixed panel column (view_tuning.hpp) reserves a right-hand strip: fit and center
    // the map in what's left instead of the full window, so the column never overlaps it. The 3D
    // counterpart is render/view_cameras.cpp's makeMapSelectCamera.
    double const reserved_px = static_cast<double>(render::k_funnel_dialog_reserved_width_px) *
                               static_cast<double>(ui_scale);
    double const usable_width = window_width - reserved_px - 2.0 * margin_px;
    double const usable_height = window_height - 2.0 * margin_px;
    double const pixels_per_mm =
        std::min(usable_width / (map.width_m * 1000.0), usable_height / (map.depth_m * 1000.0));

    BirdsEyeCamera camera;
    camera.pixels_per_mm = pixels_per_mm;
    camera.origin_screen_x = (window_width - reserved_px) / 2.0;
    camera.origin_screen_y = window_height / 2.0;
    return camera;
}

BirdsEyeCamera applyMapView(BirdsEyeCamera const& fit, render::MapViewState const& view) {
    BirdsEyeCamera cam;
    cam.pixels_per_mm = fit.pixels_per_mm * view.zoom;
    cam.origin_screen_x = fit.origin_screen_x - view.center_x_mm * cam.pixels_per_mm;
    cam.origin_screen_y = fit.origin_screen_y + view.center_y_mm * cam.pixels_per_mm;
    return cam;
}

render::OverviewView birdsEyeOverviewView(BirdsEyeCamera const& camera, double map_width_mm,
                                          double map_depth_mm) {
    render::OverviewView view;
    view.width = static_cast<float>(map_width_mm * camera.pixels_per_mm);
    view.height = static_cast<float>(map_depth_mm * camera.pixels_per_mm);
    view.left = static_cast<float>(camera.origin_screen_x) - view.width / 2.0f;
    view.top = static_cast<float>(camera.origin_screen_y) - view.height / 2.0f;
    view.pixels_per_mm = camera.pixels_per_mm;
    view.center_x_mm = 0.0;
    view.center_y_mm = 0.0;
    return view;
}

Vec3d birdsEyeScreenToWorld(BirdsEyeCamera const& camera, float screen_x, float screen_y) {
    return Vec3d{(screen_x - camera.origin_screen_x) / camera.pixels_per_mm,
                 (camera.origin_screen_y - screen_y) / camera.pixels_per_mm, 0.0};
}

void drawBirdsEyeView(SDL_Renderer* renderer, BirdsEyeCamera const& camera,
                      OverviewTerrain const& terrain, GameMap const& map, Vec3d const* spawn_point,
                      ColorPalette const& palette,
                      std::vector<render3d::SpawnZoneFill> const* zones, std::uint8_t viewer_team,
                      OverviewFrame const* overview, OverviewStructures const* structures,
                      std::span<std::uint8_t const> effective_teams, bool own_dimmed,
                      float veil_alpha) {
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    double const cell_w = (2.0 * half_width_mm) / terrain.cols;
    double const cell_h = (2.0 * half_depth_mm) / terrain.rows;
    render::OverviewView const view =
        birdsEyeOverviewView(camera, 2.0 * half_width_mm, 2.0 * half_depth_mm);

    // North-up: overviewToScreen(view, min_corner) and overviewToScreen(view, max_corner) do NOT
    // come out in (top-left, bottom-right) order (world +y flips to a SMALLER screen y), so every
    // rect below is built from the two projected corners' own min/max, not their input order.
    auto const rect_from_world_corners = [&](double min_x, double min_y, double max_x,
                                             double max_y) {
        render::OverviewScreenPoint const a = render::overviewToScreen(view, min_x, min_y);
        render::OverviewScreenPoint const b = render::overviewToScreen(view, max_x, max_y);
        float const x0 = std::min(a.x, b.x);
        float const y0 = std::min(a.y, b.y);
        return SDL_FRect{x0, y0, std::max(a.x, b.x) - x0, std::max(a.y, b.y) - y0};
    };

    for (std::uint32_t row = 0; row < terrain.rows; ++row) {
        double const world_y = -half_depth_mm + row * cell_h;
        for (std::uint32_t col = 0; col < terrain.cols; ++col) {
            double const world_x = -half_width_mm + col * cell_w;
            double const t =
                static_cast<double>(terrain.at(col, row)) / 255.0;  // 0=lowest, 1=highest
            Uint8 const shade =
                static_cast<Uint8>(k_overview_shade_floor + k_overview_shade_span * t);

            SDL_FRect const rect =
                rect_from_world_corners(world_x, world_y, world_x + cell_w, world_y + cell_h);
            SDL_SetRenderDrawColor(renderer, shade, shade, static_cast<Uint8>(shade * 0.9), 255);
            SDL_RenderFillRect(renderer, &rect);
        }
    }

    // Map boundary outline.
    SDL_SetRenderDrawColor(renderer, 220, 220, 220, 255);
    SDL_FRect const border =
        rect_from_world_corners(-half_width_mm, -half_depth_mm, half_width_mm, half_depth_mm);
    SDL_RenderRect(renderer, &border);

    // The play-area boundary, unfaded (this view has no distance/ego to fade against) -- absent
    // play_bounds strokes exactly over the extent border just drawn.
    PlayBoundsMm const play_bounds = effectivePlayBounds(map);
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(map.bounds_style.color.r * 255.0f),
                           static_cast<Uint8>(map.bounds_style.color.g * 255.0f),
                           static_cast<Uint8>(map.bounds_style.color.b * 255.0f), 255);
    if (play_bounds.shape == PlayBoundsShape::k_circle) {
        std::vector<SDL_FPoint> ring;
        ring.reserve(static_cast<std::size_t>(render::k_bounds_circle_segments) + 1);
        for (int i = 0; i <= render::k_bounds_circle_segments; ++i) {
            double const angle = 2.0 * k_pi *
                                 static_cast<double>(i % render::k_bounds_circle_segments) /
                                 render::k_bounds_circle_segments;
            render::OverviewScreenPoint const p = render::overviewToScreen(
                view, play_bounds.center_x_mm + play_bounds.radius_mm * std::cos(angle),
                play_bounds.center_y_mm + play_bounds.radius_mm * std::sin(angle));
            ring.push_back(SDL_FPoint{p.x, p.y});
        }
        SDL_RenderLines(renderer, ring.data(), static_cast<int>(ring.size()));
    } else {
        SDL_FRect const bounds_rect = rect_from_world_corners(
            play_bounds.min_x_mm, play_bounds.min_y_mm, play_bounds.max_x_mm, play_bounds.max_y_mm);
        SDL_RenderRect(renderer, &bounds_rect);
    }

    if (structures != nullptr) {
        for (OverviewStructure const& structure : *structures) {
            drawFootprintBirdsEye(renderer, view, structure);
        }
    }

    if (veil_alpha > 0.0F) {
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColorFloat(renderer, k_spawn_veil_rgb.r, k_spawn_veil_rgb.g,
                                    k_spawn_veil_rgb.b, veil_alpha);
        SDL_RenderFillRect(renderer, &border);
    }

    if (zones != nullptr) {
        drawSpawnZonesBirdsEye(renderer, view, *zones, palette, viewer_team, effective_teams,
                               own_dimmed);
    }

    if (overview != nullptr) drawOverviewSymbolsBirdsEye(renderer, view, palette, *overview);

    if (spawn_point != nullptr) {
        render::OverviewScreenPoint const p =
            render::overviewToScreen(view, spawn_point->x, spawn_point->y);
        float const px = p.x;
        float const py = p.y;

        // Live pick: a yellow crosshair (the heading arrow out to the cursor is an ImGui overlay
        // the 2D backend submits before ImGui::Render, see k_birds_eye_live_pick_arm_px).
        SDL_SetRenderDrawColor(renderer, 255, 220, 60, 255);
        SDL_RenderLine(renderer, px - k_birds_eye_live_pick_arm_px, py,
                       px + k_birds_eye_live_pick_arm_px, py);
        SDL_RenderLine(renderer, px, py - k_birds_eye_live_pick_arm_px, px,
                       py + k_birds_eye_live_pick_arm_px);
    }
}

void drawSpawnZonesBirdsEye(SDL_Renderer* renderer, render::OverviewView const& view,
                            std::vector<render3d::SpawnZoneFill> const& fills,
                            ColorPalette const& palette, std::uint8_t viewer_team,
                            std::span<std::uint8_t const> effective_teams, bool own_dimmed) {
    auto const to_screen = [&](double x_mm, double y_mm) {
        render::OverviewScreenPoint const p = render::overviewToScreen(view, x_mm, y_mm);
        return SDL_FPoint{p.x, p.y};
    };

    struct ZoneLook {
        SDL_FColor effect;
        bool serves_viewer;
    };
    auto const look_of = [&](render3d::SpawnZoneFill const& fill) {
        std::uint8_t const dim_team =
            render3d::teamOfFill(fill.team_id, effective_teams, fill.zone_index);
        return ZoneLook{opaqueSdlColor(paletteTeam(palette, dim_team).effect),
                        !own_dimmed && zoneTeamServes(dim_team, viewer_team)};
    };

    SDL_BlendMode previous_blend_mode = SDL_BLENDMODE_NONE;
    SDL_GetRenderDrawBlendMode(renderer, &previous_blend_mode);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_MUL);
    for (render3d::SpawnZoneFill const& fill : fills) {
        ZoneLook const look = look_of(fill);
        SDL_FColor const color = spawnZoneTint(look.effect, look.serves_viewer);

        // The 3D path's own draped triangles, flattened: the fill's z is the
        // ground it lies on, which a top-down view has no room for.
        std::vector<SDL_Vertex> vertices;
        vertices.reserve(fill.vertices.size());
        for (render3d::TerrainVertex const& v : fill.vertices) {
            SDL_Vertex out;
            out.position = to_screen(v.position[0], v.position[1]);
            out.color = color;
            out.tex_coord = SDL_FPoint{0.0f, 0.0f};
            vertices.push_back(out);
        }
        std::vector<int> indices;
        indices.reserve(fill.indices.size());
        for (std::uint32_t const i : fill.indices) indices.push_back(static_cast<int>(i));
        if (!vertices.empty() && !indices.empty()) {
            SDL_RenderGeometry(renderer, nullptr, vertices.data(),
                               static_cast<int>(vertices.size()), indices.data(),
                               static_cast<int>(indices.size()));
        }
    }
    SDL_SetRenderDrawBlendMode(renderer, previous_blend_mode);

    for (render3d::SpawnZoneFill const& fill : fills) {
        ZoneLook const look = look_of(fill);
        SDL_FColor const outline = spawnZoneOutlineColor(look.effect, look.serves_viewer);
        SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(outline.r * 255.0f),
                               static_cast<Uint8>(outline.g * 255.0f),
                               static_cast<Uint8>(outline.b * 255.0f), 255);
        std::vector<SDL_FPoint> boundary;
        boundary.reserve(fill.boundary_xy_mm.size());
        for (std::array<double, 2> const& point : fill.boundary_xy_mm) {
            boundary.push_back(to_screen(point[0], point[1]));
        }
        if (boundary.size() >= 2) {
            SDL_RenderLines(renderer, boundary.data(), static_cast<int>(boundary.size()));
        }
    }
}

}  // namespace unbound
