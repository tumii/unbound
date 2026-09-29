#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <unordered_set>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/deployable.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/pose/flag_pose.hpp"
#include "src/unbound/pose/weapon_parts.hpp"
#include "src/unbound/render/bolt_pose.hpp"
#include "src/unbound/render/bounds_grid_renderer.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/disc_pose.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_renderer.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/gpu_context.hpp"
#include "src/unbound/render/heightfield_pick.hpp"
#include "src/unbound/render/hover_mine_pose.hpp"
#include "src/unbound/render/hud.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/hud_overlays_3d.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/shield_flash.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/skybox_renderer.hpp"
#include "src/unbound/render/spawn_zone_renderer.hpp"
#include "src/unbound/render/star_renderer.hpp"
#include "src/unbound/render/structure_renderer.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/terrain_renderer.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/flag_highlight.hpp"
#include "src/unbound/ui/projectile_tracer.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/deployable.hpp"

// The 3D (SDL_GPU) backend behind the render:api Renderer seam: the star/
// terrain/structure/entity passes, the gameplay/mouselook/fly/map cameras, the
// 3D HUD overlays, and the sub-tick projectile streaks -- everything the shell
// used to drive inline. Owns the GpuContext (which also cycles the ImGui
// SDLGPU3 + platform backends in its ctor/dtor).

namespace unbound {
namespace {

using render::toRenderVec3;
using render3d::Camera3D;
using render3d::Vec3;

[[nodiscard]] SDL_FColor toFColor(RenderColor c) { return SDL_FColor{c.r, c.g, c.b, c.a}; }
[[nodiscard]] SDL_Color toColorU8(RenderColor c) {
    return SDL_Color{static_cast<Uint8>(c.r * 255.0f), static_cast<Uint8>(c.g * 255.0f),
                     static_cast<Uint8>(c.b * 255.0f), 255};
}
[[nodiscard]] Vec3i toTrailVec3i(Vec3Point<ExactLength> const& p) {
    return Vec3i{toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
}

// The protector turret's tower/dome/barrel draw (PLAN-deployables' Render 3D section): the dome
// radius and half the tower height (the dome sits above it, centred on `center`) are
// weapon::Protector's radius and tower_height, the numbers the physics solid uses (derived here,
// not duplicated, per the mine disc's own toMillimetersF64(k_mine_radius_mm) call below). The
// barrel's own radius/span are presentation-only, not tied to the muzzle spawn point
// Protector::muzzle (unbound/common/weapon/protector.hpp) uses for the actual round.
constexpr double k_protector_dome_radius_mm =
    toMillimetersF64(extension<weapon::Protector>(weapon::WeaponType::k_protector)->radius);
// The protector's own shield shell (below) reuses the medium suit's capsule mesh outright rather
// than deriving its own -- only exact because the two radii happen to agree; catches either one
// being retuned in isolation before the shell silently stops matching the tower/dome silhouette.
static_assert(
    extension<weapon::Protector>(weapon::WeaponType::k_protector)->radius ==
        suit::describe(suit::SuitType::k_medium).radius,
    "the protector shield shell reuses the medium suit's own capsule mesh -- see its call site");
constexpr double k_turret_tower_half_height_mm =
    toMillimetersF64(extension<weapon::Protector>(weapon::WeaponType::k_protector)->tower_height) *
    0.5;
// Thick enough to read at 20-30m; sinks k_protector_barrel_embed_mm into the dome for a solid
// mount and protrudes about one dome radius past the dome's own silhouette (art-critic fix
// round 1: the previous 60mm/300mm-half-length rod cleared the dome by only 300mm and read as a
// nub against a 500mm dome).
constexpr double k_protector_barrel_radius_mm = 90.0;
constexpr double k_protector_barrel_embed_mm = 200.0;
constexpr double k_protector_barrel_start_mm =
    k_protector_dome_radius_mm - k_protector_barrel_embed_mm;
constexpr double k_protector_barrel_end_mm = 2.0 * k_protector_dome_radius_mm;
constexpr double k_protector_barrel_offset_mm =
    (k_protector_barrel_start_mm + k_protector_barrel_end_mm) * 0.5;
constexpr double k_protector_barrel_half_length_mm =
    (k_protector_barrel_end_mm - k_protector_barrel_start_mm) * 0.5;

// A tutorial checkpoint's own translucent alpha (PLAN-tutorial-3d-parcours): never solid, so it
// never reads as a spawn zone (opaque) or a deployable's own hitpoint tint.
constexpr float k_course_marker_alpha = 0.28f;

// The flag stand's pole/T-bar colour (PLAN-flag): the deployable grey at full hitpoints -- only
// the patch itself carries the team hue.
constexpr SDL_FColor k_flag_stand_color = deployableColor(1.0);

// unbound::Vec3<double> (the flag pose layer's own untyped vector) -> render3d::Vec3.
Vec3 toVec3(unbound::Vec3<double> const& v) { return Vec3{v.x, v.y, v.z}; }

/// \brief An agent's own translucent shield shell colour at `state`'s own timestamp
///   (PLAN-night9-shield-flash), or `std::nullopt` while it has nothing to show.
/// \detail `render::k_shield_shell_color`'s rgb and alpha, the shell's existing 3D-only
///   translucency, scaled by `render::shieldFlashAlpha(state) / render::k_shield_flash_peak_alpha`
///   -- 0 (nullopt) when the shield hasn't blocked anything in the last
///   `render::k_shield_flash_duration_ns`, at the shell's ordinary alpha the instant it does,
///   fading in between. `std::nullopt` (never `alpha == 0`'s SDL_FColor) so a caller's `if` skips
///   the draw call outright rather than submitting an invisible one.
[[nodiscard]] std::optional<SDL_FColor> agentShieldShellColor(unbound::PlayerState const& state,
                                                              unbound::TickPoint now) {
    float const flash_alpha = render::shieldFlashAlpha(state, now);
    if (flash_alpha <= 0.0f) return std::nullopt;
    SDL_FColor color = render::k_shield_shell_color;
    color.a *= flash_alpha / render::k_shield_flash_peak_alpha;
    return color;
}

/// \brief The shield flash shell's per-draw glow (PLAN-add-glow): `k_glow_shield_flash` at the
///   shell's peak alpha, `render::k_shield_shell_color.a` (the alpha agentShieldShellColor draws
///   the shell at while the flash is at its own peak), so the halo has the level's size at the
///   flash peak and fades with the flash.
[[nodiscard]] float shieldFlashGlow() {
    return render::glowForAlpha(render::k_glow_shield_flash, render::k_shield_shell_color.a);
}

/// \brief The overcharge rim's per-draw glow (PLAN-add-glow): `k_glow_overcharge_rim` at the rim's
///   nominal alpha `render::k_overcharge_outline_alpha`.
[[nodiscard]] float overchargeRimGlow() {
    return render::glowForAlpha(render::k_glow_overcharge_rim, render::k_overcharge_outline_alpha);
}

/// \brief PLAN-night6-hover-mine-model: rotates the unit vector `v` about the unit `axis` by
///   `angle_rad` (Rodrigues' rotation formula).
/// \detail Builds the hover mine's own two disc axes from hoverMinePose's angles
///   (`hoverMineDiscAxes`, right below). Pure.
/// \pre `v`/`axis` are unit length; `axis` is not required to be perpendicular to `v`.
unbound::Vec3<double> rotateAboutUnitAxis(unbound::Vec3<double> const& v,
                                          unbound::Vec3<double> const& axis, double angle_rad) {
    double const cos_a = std::cos(angle_rad);
    double const sin_a = std::sin(angle_rad);
    return v * cos_a + cross(axis, v) * sin_a + axis * (dot(axis, v) * (1.0 - cos_a));
}

/// \brief The hover mine's two drawn disc axes (PLAN-night6-hover-mine-model Design).
struct HoverMineDiscAxes {
    unbound::Vec3<double> horizontal;
    unbound::Vec3<double> vertical;
};

/// \brief `pose`'s two disc axes: `horizontal` is world +z rotated `pose.horizontal_pitch_rad`
///   about world +y; `vertical` is world +x rotated `pose.vertical_yaw_rad` about world +z. Pure.
HoverMineDiscAxes hoverMineDiscAxes(render::HoverMinePose const& pose) {
    unbound::Vec3<double> const world_x{1.0, 0.0, 0.0};
    unbound::Vec3<double> const world_y{0.0, 1.0, 0.0};
    unbound::Vec3<double> const world_z{0.0, 0.0, 1.0};
    return {rotateAboutUnitAxis(world_z, world_y, pose.horizontal_pitch_rad),
            rotateAboutUnitAxis(world_x, world_z, pose.vertical_yaw_rad)};
}

// The PlayerState carrying `agent_id`, or nullptr: the ego (if it has a body) or one of the other
// drawn agents -- the only two places a flag's holder can be found in a FrameScene.
PlayerState const* findHolder(FrameScene const& s, std::uint64_t agent_id) {
    if (s.ego_has_body && s.ego.agent_id == agent_id) return &s.ego;
    for (RenderAgent const& other : s.agents) {
        if (other.state.agent_id == agent_id) return &other.state;
    }
    return nullptr;
}

class Renderer3d final : public Renderer {
   public:
    Renderer3d(SDL_Window* window, GameMap const& map, int width, int height)
        : m_map(&map),
          m_width(width),
          m_height(height),
          m_map_camera_fit(render::makeMapSelectCamera(map, height, width)),
          m_map_camera(m_map_camera_fit) {
        m_gpu.emplace(window);
        m_terrain.emplace(m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format,
                          map);
        m_structure.emplace(m_gpu->device(), render3d::k_scene_color_format,
                            render3d::k_depth_format, map);
        m_entity.emplace(m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format,
                         std::array<render3d::EntityRenderer::CapsuleDims,
                                    render3d::EntityRenderer::k_suit_mesh_count>{
                             render::capsuleDimsForSuit(suit::SuitType::k_light),
                             render::capsuleDimsForSuit(suit::SuitType::k_medium),
                             render::capsuleDimsForSuit(suit::SuitType::k_heavy)});
        m_star.emplace(m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format);
        if (map.skybox.face_size > 0) {
            m_skybox.emplace(m_gpu->device(), render3d::k_scene_color_format,
                             render3d::k_depth_format, map.skybox);
        }
        // Zones are static map data: tessellated + uploaded once, here.
        m_spawn_zones.emplace(m_gpu->device(), render3d::k_scene_color_format,
                              render3d::k_depth_format, map);
        // The play-area boundary is static map data too: built + uploaded once, here.
        m_bounds_grid.emplace(m_gpu->device(), render3d::k_scene_color_format,
                              render3d::k_depth_format, map);

        // Debug free-fly camera defaults (south of + above center, tilted down).
        m_fly.position = {0.0, -200'000.0, 300'000.0};
        m_fly.yaw = 1.5707963267948966;  // +pi/2: face +y (map center)
        m_fly.pitch = -0.6;
        m_fly.far_mm = 3'000'000.0;

        // Seed the gameplay cameras + held aim at the map-center ground, so the
        // first frame's aim is sane before the shell's first drawFrame.
        double const seed_ground_mm =
            toMillimetersF64(sampleGround(map, milliMetersF64(0.0), milliMetersF64(0.0)).height_mm);
        Vec3 const seed_pos{0.0, 0.0, seed_ground_mm};
        render::updateChaseCamera(&m_chase, seed_pos, Slice{}, m_chase_distance, map);
        render::updateThirdPersonCamera(&m_third, seed_pos, 0.0, 0.0, 0.0, m_third_distance,
                                        render::k_third_height_mm, 0.0, map);
        render::updateFirstPersonCamera(
            &m_first, seed_pos, render::firstPersonEyeHeightMm(suit::SuitType::k_light), 0.0, 0.0);
        m_last_aim = Vec3d{seed_pos.x, seed_pos.y, seed_pos.z};
    }

    ~Renderer3d() override {
        // GpuContext's dtor waits for GPU idle and shuts down the ImGui SDLGPU3
        // + platform backends; reset the passes first (order mirrors teardown).
        m_skybox.reset();
        m_star.reset();
        m_bounds_grid.reset();
        m_spawn_zones.reset();
        m_entity.reset();
        m_structure.reset();
        m_terrain.reset();
        m_gpu.reset();
    }

    Renderer3d(Renderer3d const&) = delete;
    Renderer3d& operator=(Renderer3d const&) = delete;

    [[nodiscard]] bool supportsMouselook() const override { return true; }

    void beginFrame() override {
        m_gpu->newFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();
    }

    [[nodiscard]] Vec3d aimWorldPosition(ViewMode view_mode, bool fly_active, Slice const& slice,
                                         float mouse_x, float mouse_y) override {
        double const w = static_cast<double>(m_width);
        double const h = static_cast<double>(m_height);
        if (view_mode != ViewMode::k_side) {
            // Mouselook: down the center crosshair ray to the first terrain hit,
            // else a far point along it.
            m_last_aim = crosshairPick(view_mode == ViewMode::k_first ? m_first : m_third);
        } else {
            // Side view: the picking ray through the active camera crossing the
            // vertical slice plane -- the same world point 2D screenToWorld gives.
            Camera3D const& cam = fly_active ? m_fly : m_chase;
            render3d::Ray const ray = render3d::screenRay(cam, mouse_x, mouse_y, w, h);
            render3d::PlaneHit const hit = render3d::intersectRayWithVerticalPlane(
                ray, {slice.origin.x, slice.origin.y, slice.origin.z},
                {slice.direction.x, slice.direction.y, slice.direction.z});
            if (hit.hit) m_last_aim = Vec3d{hit.point.x, hit.point.y, hit.point.z};
        }
        return m_last_aim;
    }

    [[nodiscard]] std::optional<Vec3d> pickSpawnWorld(float mouse_x, float mouse_y) override {
        Vec3d point;
        if (std::optional<Vec3d> const hit =
                render::pickMapWorld(m_map_camera, *m_map, mouse_x, mouse_y, m_width, m_height)) {
            point = *hit;
        } else {
            render3d::Ray const ray =
                render3d::screenRay(m_map_camera, mouse_x, mouse_y, static_cast<double>(m_width),
                                    static_cast<double>(m_height));
            point = Vec3d{ray.origin.x, ray.origin.y, 0.0};
        }
        return clampToMap(point);
    }

    [[nodiscard]] Vec3d flyCameraPosition() const override {
        return Vec3d{m_fly.position.x, m_fly.position.y, m_fly.position.z};
    }
    [[nodiscard]] double flyCameraYaw() const override { return m_fly.yaw; }

    void onMouseWheel(float wheel_y, ViewMode view_mode) override {
        if (view_mode == ViewMode::k_first) return;  // fixed eye-height view
        double& dolly = view_mode == ViewMode::k_third ? m_third_distance : m_chase_distance;
        dolly *= std::pow(render::k_chase_dolly_step, -wheel_y);
        dolly = std::clamp(dolly, render::k_chase_distance_min_mm, render::k_chase_distance_max_mm);
        if (view_mode == ViewMode::k_third) {
            m_third_dolly_scale =
                std::clamp(m_third_dolly_scale * std::pow(render::k_chase_dolly_step, -wheel_y),
                           render::k_third_dolly_scale_min, render::k_third_dolly_scale_max);
        }
    }

    void onMapWheel(float wheel_y) override { render::zoomMapView(&m_map_view, wheel_y); }

    void onMapDrag(float dx_px, float dy_px) override {
        double const fit_pixels_per_mm =
            m_height > 0
                ? static_cast<double>(m_height) / (2.0 * m_map_camera_fit.ortho_half_height_mm)
                : 0.0;
        render::panMapView(&m_map_view, dx_px, dy_px, fit_pixels_per_mm, m_map->width_m * 500.0,
                           m_map->depth_m * 500.0);
    }

    void resetMapView() override { m_map_view = render::MapViewState{}; }

    void onSliceChanged(Slice const& /*slice*/) override {}  // no slice-dependent camera clamp

    void clearTrails() override {
        m_projectile_trails.clear();
        m_last_projectile_trail_tick_ns = -1;
    }

    void drawFrame(FrameScene const& s, HudState const& hud) override {
        // Re-derived every frame from the whole-map fit and the current zoom/pan state, so both
        // this frame's drawing and the NEXT call to pickSpawnWorld agree on the exact same camera
        // (render/renderer_api.hpp's one-frame-lag contract).
        m_map_camera = render::applyMapView(m_map_camera_fit, m_map_view);
        PlayerState const& snapshot = s.ego;
        bool const playing = sceneShowsWorldState(s);
        Vec3 const ego_pos = toRenderVec3(snapshot.body.position);
        // Identity color from the roster, pulled toward the team hue when the
        // agent is on one (render/visuals.hpp owns the palette and the blend).
        SDL_FColor const player_color = teamTinted(toFColor(s.ego_body_color), s.ego.team_id);
        SDL_FColor const player_effect_color = toFColor(s.ego_effect_color);

        // --- Cameras this frame ---
        // A spectator following an agent anchors the mouselook cameras on that
        // agent instead of its own (absent) body; everything else is unchanged.
        Vec3 const anchor_pos =
            s.follow_active ? toRenderVec3(s.follow_state.body.position) : ego_pos;
        suit::SuitType const anchor_suit =
            s.follow_active ? s.follow_state.suit_type : snapshot.suit_type;
        render::updateChaseCamera(&m_chase, ego_pos, s.slice, m_chase_distance, *m_map);
        double const third_person_yaw = s.third_person_camera_yaw.value_or(s.look_heading_yaw);
        double const third_person_position_pitch = s.third_person_camera_pitch.value_or(0.0);
        double third_person_distance = m_third_distance;
        double third_person_height = render::k_third_height_mm;
        double third_person_side = 0.0;
        if (s.third_person_rig.has_value()) {
            third_person_distance = s.third_person_rig->distance_mm * m_third_dolly_scale;
            third_person_height = toMillimetersF64(suit::describe(anchor_suit).height) +
                                  s.third_person_rig->height_above_head_mm;
            third_person_side = s.third_person_rig->side_mm;
        }
        render::updateThirdPersonCamera(&m_third, anchor_pos, third_person_yaw, s.look_view_pitch,
                                        third_person_position_pitch, third_person_distance,
                                        third_person_height, third_person_side, *m_map);
        render::updateFirstPersonCamera(&m_first, anchor_pos,
                                        render::firstPersonEyeHeightMm(anchor_suit),
                                        s.look_heading_yaw, s.look_view_pitch);
        m_ego_look_aim =
            s.view_mode == ViewMode::k_side || s.ego_aim_point.has_value() || !s.ego_has_body
                ? m_last_aim
                : crosshairPick(s.view_mode == ViewMode::k_first ? m_first : m_third);
        integrateFly(s);

        // FOV: one glide, applied to every perspective camera this frame (the
        // map-select camera stays orthographic and is never touched here).
        double const fov_deg =
            render::advanceFovTransition(&m_fov, s.fov_target_deg, s.fov_transition_ms, s.now_ns);
        double const vertical_fov =
            render::verticalFovRad(fov_deg, static_cast<double>(m_width) / m_height);
        m_chase.vertical_fov = vertical_fov;
        m_third.vertical_fov = vertical_fov;
        m_first.vertical_fov = vertical_fov;
        m_fly.vertical_fov = vertical_fov;

        bool const map_select = !playing;
        // A follow camera outranks the view mode: a spectator's own view_mode has no body to
        // frame. There is no separate spawn-preview camera any more: confirming a pick spawns
        // immediately in the player's own last view, held body and all (PLAN-spawn-funnel).
        Camera3D const& cam = map_select        ? m_map_camera
                              : s.follow_active ? (s.follow_first_person ? m_first : m_third)
                              : s.fly_active    ? m_fly
                              : s.view_mode == ViewMode::k_first ? m_first
                              : s.view_mode == ViewMode::k_third ? m_third
                                                                 : m_chase;

        updateTrails(s);

        // --- ImGui HUD overlays (composited over the world below) ---
        if (hud.show_debug_panel) drawPlayerDebugPanel(hud);
        // The three scene gates drawHudLayout reads (HudState::gameplay_hud/::aim_hud/::world_hud):
        // gameplay_hud/aim_hud are the same conditions status bars/weapons/the speed bar and the
        // crosshair used to draw under individually, before they became layout elements. aim_hud is
        // the crosshair's own gate (the drawAttachIndicator3d condition below), which unlike
        // gameplay_hud needs the ego's own body -- a spectator following a player gets no
        // crosshair. world_hud is the minimap's own gate, wider than gameplay_hud: a free-flying
        // spectator has no body yet still watches the world. `hud` is `const&`, so a local copy
        // carries them in -- see view_state.hpp's HudState for what each one means.
        // All three are additionally ANDed with `!hud.modal_open`: with a modal window up
        // (settings/loadout/connecting), the gameplay HUD hides under it rather than draw through
        // it (see HudState::modal_open's own doc).
        HudState hud_for_layout = hud;
        hud_for_layout.gameplay_hud =
            !hud.modal_open && playing && (s.ego_has_body || s.follow_active);
        hud_for_layout.aim_hud = !hud.modal_open && playing && s.ego_has_body &&
                                 s.view_mode != ViewMode::k_side && !s.fly_active;
        hud_for_layout.world_hud = !hud.modal_open && playing;
        hud_for_layout.slice_view = s.view_mode == ViewMode::k_side;
        // The minimap heading tick's viewer override (HudState::viewer_heading_yaw_override):
        // the ego's own mouselook yaw, only while the ego itself is the overview's viewer row (has
        // a body, not following another agent -- a followed remote has no view yaw on the wire, so
        // it keeps the velocity-derived heading regardless of this override).
        hud_for_layout.viewer_heading_yaw_override = (playing && s.ego_has_body && !s.follow_active)
                                                         ? std::optional<double>(s.look_heading_yaw)
                                                         : std::nullopt;
        hud_for_layout.viewer_fov_deg = (hud_for_layout.viewer_heading_yaw_override.has_value() &&
                                         s.view_mode != ViewMode::k_side && !s.fly_active)
                                            ? std::optional<double>(fov_deg)
                                            : std::nullopt;
        drawHudLayout(hud_for_layout, m_width, m_height);

        if (!hud.modal_open && s.view_mode != ViewMode::k_side && playing && s.ego_has_body &&
            !s.fly_active) {
            render::drawAttachIndicator3d(cam, m_width, m_height, snapshot, s.ego_attach_refused,
                                          *m_map);
        }
        if (s.show_hit_marker) {
            if (s.view_mode == ViewMode::k_side) {
                render::drawHitMarker(s.mouse_x, s.mouse_y);
            } else {
                render::drawHitMarker(static_cast<float>(m_width) * 0.5f,
                                      static_cast<float>(m_height) * 0.5f);
            }
        }
        if (s.show_scoreboard)
            render::drawScoreboard(s.scoreboard, s.match.mode, m_width, m_height);
        render::drawMatchHud(s.match, m_width, m_height);
        // drawDebugVectors3d (the force widget + ground-normal line) and the nameplate loop below
        // both draw to the ImGui foreground draw list, which paints over every ordinary window --
        // an opaque modal (settings/loadout/connecting) drawn earlier this frame would otherwise
        // never actually hide either. Both gated on `!hud.modal_open` alongside their existing
        // conditions (HudState::modal_open's own doc).
        if (!hud.modal_open && playing && s.ego_has_body && s.debug_overlay) {
            render::drawDebugVectors3d(cam, m_width, m_height, snapshot,
                                       agentDebugOf(s.agent_debug, snapshot.agent_id), hud.layout);
        }
        if (!hud.modal_open && playing) {
            for (RenderAgent const& agent : s.agents) {
                if (insideFollowCamera(s, agent.state)) continue;
                render::drawNameplate3d(cam, m_width, m_height, agent.state, agent.name.c_str());
            }
            if (s.view_mode != ViewMode::k_first && s.ego_has_body) {
                render::drawNameplate3d(cam, m_width, m_height, snapshot, s.ego_name.c_str());
            }
            // PLAN-ctf-hud: world-anchored CAPTURE/RETURN markers, gated like the nameplates
            // above. A bodiless spectator reads as agent 0 on k_spectator_team (flagHighlights'
            // own rule (a): every off-stand flag gets a marker, never a return one).
            std::uint64_t const flag_viewer_agent_id = s.ego_has_body ? s.ego.agent_id : 0;
            std::uint8_t const flag_viewer_team = s.ego_has_body ? s.ego.team_id : k_spectator_team;
            for (ui::FlagHighlight const& highlight :
                 ui::flagHighlights(s.flags, flag_viewer_agent_id, flag_viewer_team)) {
                FlagState const& flag = s.flags[highlight.flag_index];
                FlagPose pose;
                if (highlight.at_stand) {
                    pose = flagPoseAt(
                        unbound::Vec3<double>{static_cast<double>(toMillimeters(flag.stand.x)),
                                              static_cast<double>(toMillimeters(flag.stand.y)),
                                              static_cast<double>(toMillimeters(flag.stand.z))});
                } else if (flag.phase == FlagPhase::k_carried) {
                    PlayerState const* holder = findHolder(s, flag.holder);
                    if (holder == nullptr) continue;
                    pose = heldFlagPose(*holder, flag, agentAim(s, *holder).frame,
                                        tickFromNanos(s.pose_ns));
                } else {
                    pose = flagPoseAt(
                        unbound::Vec3<double>{static_cast<double>(toMillimeters(flag.position.x)),
                                              static_cast<double>(toMillimeters(flag.position.y)),
                                              static_cast<double>(toMillimeters(flag.position.z))});
                }
                SDL_FColor const marker_color =
                    teamColor(flag.team_id).value_or(k_spawn_zone_unbound_color);
                char const* label =
                    highlight.word == ui::FlagHighlightWord::k_capture ? "CAPTURE" : "RETURN";
                render::drawFlagMarker3d(cam, m_width, m_height, toVec3(pose.pole_bottom),
                                         toVec3(pose.pole_top), marker_color, label);
            }
        }
        if (!playing) drawOverviewSymbols3d(hud, cam);
        if (!playing) drawSpawnMarkerRings(s, cam);
        if (!playing) drawMapSelectPreviewOverlay(s, cam);

        ImGui::Render();

        // --- World submission + GPU pass ---
        drawWorld(s, cam, playing, map_select, ego_pos, player_color, player_effect_color);
    }

   private:
    /// \brief The ego's aim this frame. Side view: `weaponAim` of `s.ego` toward
    ///   `s.ego_aim_point`, else `m_last_aim` (`aimWorldPosition`'s cursor point, the point
    ///   `PlayerControls::aim_target` is built from), rounded to whole mm, with the view angles'
    ///   direction (their slice-direction placeholder). First and third person:
    ///   `weaponAimForLook(s.ego, roundedAimPoint(p), s.look_heading_yaw, s.look_view_pitch)` with
    ///   `p` = `s.ego_aim_point`, else `m_ego_look_aim` -- the crosshair point picked on this
    ///   frame's camera, which sits at this frame's blended eye, so the drawn gun and arms stay
    ///   still relative to the camera. `m_last_aim` would lag one frame behind the eye and the
    ///   look.
    /// \pre `drawFrame` has refreshed `m_ego_look_aim` for `s`.
    [[nodiscard]] WeaponAim egoAim(FrameScene const& s) const {
        if (s.view_mode == ViewMode::k_side) {
            return weaponAim(s.ego, roundedAimPoint(s.ego_aim_point.value_or(m_last_aim)),
                             aimDirFromViewAngles(s.ego));
        }
        return weaponAimForLook(s.ego, roundedAimPoint(s.ego_aim_point.value_or(m_ego_look_aim)),
                                s.look_heading_yaw, s.look_view_pitch);
    }

    /// \brief The world point (mm) under the centre crosshair of `look`: the first terrain hit of
    ///   its centre ray within `render::k_third_aim_max_distance_mm`, else the point that far
    ///   along the ray.
    [[nodiscard]] Vec3d crosshairPick(Camera3D const& look) const {
        double const w = static_cast<double>(m_width);
        double const h = static_cast<double>(m_height);
        render3d::Ray const ray = render3d::screenRay(look, w * 0.5, h * 0.5, w, h);
        render3d::HeightfieldHit const hit = render3d::intersectRayWithHeightfield(
            ray, *m_map, render::k_third_aim_max_distance_mm, render::k_third_aim_step_mm);
        Vec3 const aim =
            hit.hit ? hit.point : ray.origin + ray.direction * render::k_third_aim_max_distance_mm;
        return Vec3d{aim.x, aim.y, aim.z};
    }

    /// \brief The aim `agent` is drawn with: `egoAim(s)` when it is the ego with a body,
    ///   `weaponAimOf(agent)` (its replicated look) for every other agent.
    [[nodiscard]] WeaponAim agentAim(FrameScene const& s, PlayerState const& agent) const {
        if (s.ego_has_body && agent.agent_id == s.ego.agent_id) return egoAim(s);
        return weaponAimOf(agent);
    }

    // The camera sits inside this agent's head: a spectator following it in
    // first person, exactly as the ego's own capsule is skipped there.
    [[nodiscard]] static bool insideFollowCamera(FrameScene const& s, PlayerState const& agent) {
        return s.follow_active && s.follow_first_person &&
               agent.agent_id == s.follow_state.agent_id;
    }

    [[nodiscard]] Vec3d clampToMap(Vec3d p) const {
        double const half_w = m_map->width_m * 1000.0 / 2.0;
        double const half_d = m_map->depth_m * 1000.0 / 2.0;
        p.x = std::clamp(p.x, -half_w, half_w);
        p.y = std::clamp(p.y, -half_d, half_d);
        return p;
    }

    void integrateFly(FrameScene const& s) {
        if (s.fly_active && s.allow_camera_input) {
            double dt = 0.0;
            if (m_last_fly_ns >= 0)
                dt = std::min(0.1, static_cast<double>(s.now_ns - m_last_fly_ns) / 1e9);
            m_last_fly_ns = s.now_ns;

            float rel_dx = 0.0f;
            float rel_dy = 0.0f;
            SDL_GetRelativeMouseState(&rel_dx, &rel_dy);
            m_fly.yaw -= rel_dx * render::k_fly_mouse_sensitivity;
            m_fly.pitch -= rel_dy * render::k_fly_mouse_sensitivity;
            m_fly.pitch =
                std::clamp(m_fly.pitch, -render::k_fly_pitch_limit, render::k_fly_pitch_limit);

            bool const* keys = SDL_GetKeyboardState(nullptr);
            bool const boost = keys[SDL_SCANCODE_LSHIFT];
            double const speed =
                render::k_fly_speed_mm_per_s * dt * (boost ? render::k_fly_boost : 1.0);
            double const cy = std::cos(m_fly.yaw);
            double const sy = std::sin(m_fly.yaw);
            Vec3 const fwd{cy, sy, 0.0};
            Vec3 const right{sy, -cy, 0.0};
            if (keys[SDL_SCANCODE_W]) m_fly.position = m_fly.position + fwd * speed;
            if (keys[SDL_SCANCODE_S]) m_fly.position = m_fly.position - fwd * speed;
            if (keys[SDL_SCANCODE_D]) m_fly.position = m_fly.position + right * speed;
            if (keys[SDL_SCANCODE_A]) m_fly.position = m_fly.position - right * speed;
            if (keys[SDL_SCANCODE_SPACE] || keys[SDL_SCANCODE_E]) m_fly.position.z += speed;
            if (keys[SDL_SCANCODE_C] || keys[SDL_SCANCODE_Q]) m_fly.position.z -= speed;
        } else {
            m_last_fly_ns = s.now_ns;
        }
    }

    // One beam-kind round's (the railgun's slug) own drawn segment, both endpoints purely in world
    // mm (`render/visuals.hpp`'s `beamSegment`, 2026-09-08 art-critic fix round 3): `muzzle` is
    // fixed the tick the round is first seen (see updateBeamTrail's own doc) and never moves again;
    // `start`/`end` are rebuilt from it every tick this round is live (and once more, frozen, the
    // tick it despawns) rather than drawing straight to the round's own recorded `position` --
    // entirely independent of the general per-kind trail deque (m_projectile_trails), which a
    // beam-kind round never enters at all.
    struct BeamCache {
        unbound::Vec3<Length> muzzle{};
        Vec3 start{};
        Vec3 end{};
        std::int64_t spawn_ns = 0;
        weapon::ProjectileType kind = weapon::ProjectileType::k_rail_slug;
    };

    void updateTrails(FrameScene const& s) {
        if (s.round_epoch != m_round_epoch) {
            m_projectile_trails.clear();
            m_beam_trails.clear();
            m_round_epoch = s.round_epoch;
        }
        if (s.snapshot_ns != m_last_projectile_trail_tick_ns) {
            for (ProjectileState const& p : s.projectiles) {
                if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
                if (isBeamTrailProjectile(projectileBody(p))) {
                    updateBeamTrail(s, p);
                    continue;
                }
                auto& trail = m_projectile_trails[p.id];
                if (trail.empty()) seedTrail(p, s.snapshot_ns);
                trail.push_back(
                    TrailEntry{s.snapshot_ns, toTrailVec3i(p.position), p.weapon,
                               static_cast<float>(outOfMapFade(p, tickFromNanos(s.snapshot_ns)))});
            }
            for (EndedRound const& r : s.ended_rounds) {
                if (isBeamTrailProjectile(weapon::projectile(r.weapon))) {
                    addEndedBeamTrail(r);
                    continue;
                }
                mergeEndedRound(m_projectile_trails[r.id], r);
            }
            m_last_projectile_trail_tick_ns = s.snapshot_ns;
        }
        for (auto it = m_projectile_trails.begin(); it != m_projectile_trails.end();) {
            std::deque<TrailEntry>& entries = it->second;
            while (!entries.empty() &&
                   s.snapshot_ns - entries.front().timestamp_ns >= k_trail_history_retention_ns) {
                entries.pop_front();
            }
            if (entries.empty()) {
                it = m_projectile_trails.erase(it);
            } else {
                ++it;
            }
        }
        for (auto it = m_beam_trails.begin(); it != m_beam_trails.end();) {
            if (s.snapshot_ns - it->second.spawn_ns >= k_trail_history_retention_ns) {
                it = m_beam_trails.erase(it);
            } else {
                ++it;
            }
        }
    }

    /// \brief `Vec3Point<ExactLength>` (the wire-authoritative fixed-point position) -> the plain
    ///   double-mm `Vec3<Length>` `render/visuals.hpp`'s `beamSegment` takes.
    [[nodiscard]] static unbound::Vec3<Length> toPhysicsVec3(Vec3Point<ExactLength> const& p) {
        return {p.x.numerical_value_in(mm) * mm, p.y.numerical_value_in(mm) * mm,
                p.z.numerical_value_in(mm) * mm};
    }

    /// \brief First sight of a beam-kind round (`p`, still live this tick): caches its own muzzle,
    ///   then (every tick, first sight or not) rebuilds `start`/`end` purely in world mm via
    ///   `render/visuals.hpp`'s `beamSegment(muzzle, p.position, p.velocity)`.
    /// \detail `render/visuals.hpp`'s `beamMuzzleFromFlight(p.prev_position, p.velocity, age_ns)`
    ///   recovers the muzzle purely from the round's own recorded flight -- exact for a
    ///   freshly-fired LOCAL round (age 0: `prev_position` IS the muzzle) and, unlike the
    ///   firer-pose reconstruction this replaced (2026-09-07 art-critic fix round 1's
    ///   `beamMuzzlePoint`), independent of whether the firer is still on the field or has moved
    ///   since firing. `p` here may equally be a LOCAL round (from `WorldState::projectiles`) or a
    ///   RECONSTRUCTED REMOTE one (`client/remote_projectile_reconstructor.hpp`'s own output,
    ///   folded into the same `FrameScene::projectiles` upstream): both obey the one spawn-tick
    ///   convention `beamMuzzleFromFlight`'s own `\pre` names, the remote case by construction of
    ///   `RemoteProjectileReconstructor::ingest` (see that class's own doc for how), so this call
    ///   needs no kind of remote-vs-local branch here. 2026-09-08 art-critic fix round 3:
    ///   `beamSegment` itself, not this cache, is what now guarantees the
    ///   DRAWN direction is always exactly `normalize(p.velocity)` -- rebuilding `end` from `muzzle
    ///   + direction * distance` every tick instead of drawing straight to `p.position` means a
    ///   round whose own collision resolution left its recorded position off the true fired line
    ///   (round 2's own finding: `projectile.cpp`'s map-edge wall clamp used to clip one axis while
    ///   leaving the other two at their full, unclamped travel, which a "nigh-hitscan" round could
    ///   overshoot far enough to bend the segment noticeably -- fixed at the source, but this stays
    ///   defensive) never shows up as a drawn pitch/drift error, only ever as a (correct) length
    ///   one. Every later tick this same round is still live (a miss flying its own full lifetime)
    ///   only grows `end` further along that same fixed direction; the muzzle, once set, never
    ///   moves again.
    void updateBeamTrail(FrameScene const& s, ProjectileState const& p) {
        auto [it, inserted] = m_beam_trails.try_emplace(p.id);
        BeamCache& cache = it->second;
        if (inserted) {
            std::int64_t const age_ns = s.snapshot_ns - toNanos(p.spawn_timestamp);
            cache.muzzle = beamMuzzleFromFlight(toPhysicsVec3(p.prev_position), p.velocity, age_ns);
            cache.spawn_ns = toNanos(p.spawn_timestamp);
            cache.kind = projectileBody(p);
        }
        BeamSegment const segment =
            beamSegment(cache.muzzle, toPhysicsVec3(p.position), p.velocity);
        cache.start =
            Vec3{segment.start.x.numerical_value_in(mm), segment.start.y.numerical_value_in(mm),
                 segment.start.z.numerical_value_in(mm)};
        cache.end = Vec3{segment.end.x.numerical_value_in(mm), segment.end.y.numerical_value_in(mm),
                         segment.end.z.numerical_value_in(mm)};
    }

    /// \brief Creates a beam trail from an ended beam-kind round `r` (muzzle straight to where it
    ///   ended) when none exists for its id yet, so a slug that spawned and ended between two
    ///   rendered frames is still drawn; an existing beam trail for that id is left unchanged.
    void addEndedBeamTrail(EndedRound const& r) {
        auto [it, inserted] = m_beam_trails.try_emplace(r.id);
        if (!inserted) return;
        BeamCache& cache = it->second;
        cache.muzzle = toPhysicsVec3(r.muzzle);
        unbound::Vec3<Length> const end = toPhysicsVec3(r.end_position);
        cache.start =
            Vec3{cache.muzzle.x.numerical_value_in(mm), cache.muzzle.y.numerical_value_in(mm),
                 cache.muzzle.z.numerical_value_in(mm)};
        cache.end = Vec3{end.x.numerical_value_in(mm), end.y.numerical_value_in(mm),
                         end.z.numerical_value_in(mm)};
        cache.spawn_ns = toNanos(r.spawn_tick);
        cache.kind = weapon::projectile(r.weapon);
    }

    /// \brief Seeds a just-first-seen projectile's (empty) trail so its streak always starts at
    ///   the true muzzle rather than only from the tick a viewer first draws it (2026-09-07
    ///   developer finding "render projectile trails FROM THE MUZZLE").
    /// \detail `p.prev_position` is the round's own pre-step position for whichever tick this is
    ///   the first one rendered on -- exactly the muzzle for a freshly-fired LOCAL round
    ///   (spawnFiredProjectile/spawnThrownProjectile place a round AT the muzzle, then step()
    ///   advances it the same tick; the protector turret's own rounds work the same way), and the
    ///   best available anchor for a round that already arrived mid-flight (a remote shooter's fire
    ///   event, delayed by RTT) -- so it is always pushed, unconditionally. For the mid-flight
    ///   case, back-extrapolating along the round's own (constant) velocity additionally fills in
    ///   the ticks between the true muzzle and this first rendered tick, up to this kind's own
    ///   trailWindowNsForProjectile, so the streak's fade-in still reads as continuous instead of
    ///   snapping in from `prev_position`.
    void seedTrail(ProjectileState const& p, std::int64_t now_ns) {
        std::int64_t const age_ns = now_ns - toNanos(p.spawn_timestamp);
        std::int64_t const window_ns = trailWindowNsForProjectile(projectileBody(p));
        int const seed_ticks =
            std::clamp(static_cast<int>(std::min(age_ns, window_ns) / k_physics_tick_ns), 0, 50);

        Vec3i const prev = toTrailVec3i(p.prev_position);
        double const vx = static_cast<double>(p.velocity.x.numerical_value_in(mm / s));
        double const vy = static_cast<double>(p.velocity.y.numerical_value_in(mm / s));
        double const vz = static_cast<double>(p.velocity.z.numerical_value_in(mm / s));
        double const tick_s = static_cast<double>(k_physics_tick_ns) / 1e9;

        auto& trail = m_projectile_trails[p.id];
        for (int i = seed_ticks; i >= 1; --i) {
            double const back_s = static_cast<double>(i) * tick_s;
            trail.push_back(
                TrailEntry{now_ns - (i + 1) * k_physics_tick_ns,
                           Vec3i{prev.x - static_cast<Millimeters>(std::llround(vx * back_s)),
                                 prev.y - static_cast<Millimeters>(std::llround(vy * back_s)),
                                 prev.z - static_cast<Millimeters>(std::llround(vz * back_s))},
                           p.weapon});
        }
        trail.push_back(TrailEntry{now_ns - k_physics_tick_ns, prev, p.weapon});
    }

    [[nodiscard]] Vec3 groundLift(Vec3d const& p) const {
        double const ground_mm = toMillimetersF64(
            sampleGround(*m_map, milliMetersF64(p.x), milliMetersF64(p.y)).height_mm);
        return Vec3{p.x, p.y, ground_mm + render::k_map_preview_z_offset_mm};
    }

    void drawSpawnMarkerRings(FrameScene const& s, Camera3D const& cam) {
        for (SpawnMarker const& m : s.spawn_markers) {
            render::drawSpawnMarker3d(cam, m_width, m_height, groundLift(m.origin),
                                      Vec3{m.direction.x, m.direction.y, m.direction.z},
                                      render::k_map_marker_radius_mm, toColorU8(m.fill),
                                      toColorU8(m.ring), m.name.c_str());
            if (m.exclusion_radius_mm > 0.0) drawSpawnExclusionRing(m, cam);
        }
    }

    // A thin unfilled circle of `m.exclusion_radius_mm` world radius around `m.origin`, so a
    // same-side reservation nearby (server/spawn_select.hpp's sameSide) is never a surprise.
    // Assumes `cam` is the fixed orthographic top-down map camera (m_map_camera): the single
    // world-right offset measured below gives the true on-screen radius only because that view
    // has no perspective foreshortening -- a tilted/perspective camera would need the ellipse a
    // ground-plane circle actually projects to, not one radius.
    void drawSpawnExclusionRing(SpawnMarker const& m, Camera3D const& cam) {
        Vec3 const origin = groundLift(m.origin);
        render3d::ScreenPoint const origin_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_width), static_cast<double>(m_height), origin);
        if (origin_sp.behind) return;
        render3d::CameraBasis const basis = render3d::cameraBasis(cam);
        Vec3 const edge = origin + basis.right * m.exclusion_radius_mm;
        render3d::ScreenPoint const edge_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_width), static_cast<double>(m_height), edge);
        if (edge_sp.behind) return;
        double const dx = edge_sp.x - origin_sp.x;
        double const dy = edge_sp.y - origin_sp.y;
        float const radius_px = static_cast<float>(std::sqrt(dx * dx + dy * dy));
        SDL_Color const ring = toColorU8(m.ring);
        ImU32 const ring_col = IM_COL32(
            ring.r, ring.g, ring.b, static_cast<int>(render::k_spawn_ghost_sphere_alpha * 255.0f));
        ImGui::GetForegroundDrawList()->AddCircle(
            ImVec2(static_cast<float>(origin_sp.x), static_cast<float>(origin_sp.y)), radius_px,
            ring_col);
    }

    // Live spawn-pick preview during the two-click birds-eye direction choice:
    // screen-space (ImGui foreground draw list, drawn after the whole GPU pass)
    // so an upper terrain slab on a multi-layer map can never bury it -- the
    // same depth-test-exempt reasoning that already covers the zone overlay
    // (spawn_zone_renderer.cpp's "no depth test/write" pipeline), applied here
    // to the marker instead of the paint. Was previously a depth-tested
    // `m_entity` sphere (ISSUES.md, ship-gating playtest 2026-08-09).
    void drawMapSelectPreviewOverlay(FrameScene const& s, Camera3D const& cam) {
        if (!s.have_live_pick) return;
        Vec3 const origin = groundLift(s.live_pick_point);
        render3d::ScreenPoint const origin_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_width), static_cast<double>(m_height), origin);
        if (origin_sp.behind) return;

        // On-screen marker radius: project a point one world-radius to the
        // camera's right and measure the pixel gap (same technique as
        // drawSpawnMarker3d, hud_overlays.cpp). The map-select camera is a
        // fixed orthographic top-down view, so this one measurement holds for
        // every dot the direction trail below draws too.
        render3d::CameraBasis const basis = render3d::cameraBasis(cam);
        Vec3 const edge = origin + basis.right * render::k_map_marker_radius_mm;
        render3d::ScreenPoint const edge_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_width), static_cast<double>(m_height), edge);
        float marker_radius_px = render::k_spawn_marker_min_radius_px;
        if (!edge_sp.behind) {
            double const dx = edge_sp.x - origin_sp.x;
            double const dy = edge_sp.y - origin_sp.y;
            marker_radius_px = static_cast<float>(std::sqrt(dx * dx + dy * dy));
        }
        float const dot_radius_px =
            marker_radius_px *
            static_cast<float>(render::k_map_dir_dot_radius_mm / render::k_map_marker_radius_mm);

        ImDrawList* draw_list = ImGui::GetForegroundDrawList();
        auto const im_color = [](SDL_FColor c) {
            return IM_COL32(static_cast<int>(c.r * 255.0f), static_cast<int>(c.g * 255.0f),
                            static_cast<int>(c.b * 255.0f), static_cast<int>(c.a * 255.0f));
        };
        draw_list->AddCircleFilled(
            ImVec2(static_cast<float>(origin_sp.x), static_cast<float>(origin_sp.y)),
            marker_radius_px, im_color(render::k_map_spawn_marker_color));

        std::optional<Vec3d> const cursor = pickSpawnWorld(s.mouse_x, s.mouse_y);
        if (!cursor) return;
        for (int i = 1; i <= render::k_map_dir_dot_count; ++i) {
            double const t = static_cast<double>(i) / render::k_map_dir_dot_count;
            Vec3d const ground_xy{s.live_pick_point.x + (cursor->x - s.live_pick_point.x) * t,
                                  s.live_pick_point.y + (cursor->y - s.live_pick_point.y) * t, 0.0};
            render3d::ScreenPoint const dot_sp =
                render3d::worldToScreen(cam, static_cast<double>(m_width),
                                        static_cast<double>(m_height), groundLift(ground_xy));
            if (dot_sp.behind) continue;
            draw_list->AddCircleFilled(
                ImVec2(static_cast<float>(dot_sp.x), static_cast<float>(dot_sp.y)), dot_radius_px,
                im_color(render::k_map_dir_line_color));
        }
    }

    // The 3D map-select counterpart of render/hud.cpp's drawMinimapElement agent/shot/blast loop:
    // the SAME shared ImGui symbol drawers (render::drawOverviewAgentSymbol/ShotSymbol/
    // BlastSymbol) and the SAME fixed screen-pixel sizing for shots/blasts/flags (k_overview_* px
    // against a symbol scale from render::overviewSymbolScale), so those symbols read identically
    // to the HUD minimap and the 2D bird's-eye -- just placed by perspective-projecting each
    // symbol's world point (at terrain height, groundLift) through the map-select camera instead
    // of the flat affine math those two use, since this camera is a real 3D view. A blast's ring
    // stays at the fixed floor radius rather than growing with explosionRadius the way the
    // flat views do: this camera has no single mm -> px ratio to convert through, and at the scale
    // a whole map is viewed from, a real blast radius is well under that floor almost always
    // anyway. Agent discs read at `render::overviewAgentRadiusPx`'s readable floor only (this
    // camera's perspective gives no single mm -> px ratio either, so the true-occupancy term
    // there -- `view.pixels_per_mm` left at its default 0 -- never contributes): they no longer
    // read at the flat views' fixed 3.5/4.5/5.5 px-at-scale-1 table, which PLAN-minimap-symbols
    // deleted.
    void drawOverviewSymbols3d(HudState const& hud_state, Camera3D const& cam) {
        if (hud_state.overview == nullptr) return;
        OverviewFrame const& frame = *hud_state.overview;
        ImDrawList* draw_list = ImGui::GetForegroundDrawList();

        render::OverviewView scale_view;
        scale_view.width = static_cast<float>(m_width);
        scale_view.height = static_cast<float>(m_height);
        float const scale = render::overviewSymbolScale(scale_view);

        render3d::CameraBasis const basis = render3d::cameraBasis(cam);
        auto const project = [&](std::int32_t x_mm, std::int32_t y_mm) -> std::optional<ImVec2> {
            Vec3 const world =
                groundLift(Vec3d{static_cast<double>(x_mm), static_cast<double>(y_mm), 0.0});
            render3d::ScreenPoint const p = render3d::worldToScreen(
                cam, static_cast<double>(m_width), static_cast<double>(m_height), world);
            if (p.behind) return std::nullopt;
            return ImVec2(static_cast<float>(p.x), static_cast<float>(p.y));
        };

        for (OverviewBlast const& blast : frame.blasts) {
            std::int64_t const age_ns = std::max<std::int64_t>(blast.age_ns, 0);
            if (age_ns >= k_explosion_visual_lifetime_ns) continue;
            std::optional<ImVec2> const p = project(blast.x_mm, blast.y_mm);
            if (!p) continue;
            float const alpha = 1.0f - static_cast<float>(age_ns) /
                                           static_cast<float>(k_explosion_visual_lifetime_ns);
            drawOverviewBlastSymbol(draw_list, *p, render::k_overview_blast_min_radius_px * scale,
                                    blast.kind, alpha);
        }

        for (OverviewShot const& shot : frame.shots) {
            std::optional<ImVec2> const p = project(shot.x_mm, shot.y_mm);
            if (!p) continue;
            drawOverviewShotSymbol(draw_list, *p, render::k_overview_shot_radius_px * scale,
                                   shot.kind);
        }

        // Every stand's contour first, then every flag's filled pennant -- at home the two
        // coincide and the filled pennant covers the contour (render/hud.cpp's drawMinimapElement
        // order).
        for (OverviewFlag const& flag : frame.flags) {
            if (std::optional<ImVec2> const p = project(flag.stand_x_mm, flag.stand_y_mm)) {
                drawOverviewFlagSymbol(draw_list, *p, render::k_overview_flag_height_px * scale,
                                       scale, flag.team_id, /*filled=*/false);
            }
        }
        for (OverviewFlag const& flag : frame.flags) {
            if (std::optional<ImVec2> const p = project(flag.x_mm, flag.y_mm)) {
                drawOverviewFlagSymbol(draw_list, *p, render::k_overview_flag_height_px * scale,
                                       scale, flag.team_id, /*filled=*/true);
            }
        }

        auto const draw_agent = [&](OverviewAgent const& agent) {
            std::optional<ImVec2> const p = project(agent.x_mm, agent.y_mm);
            if (!p) return;
            float const radius_px =
                render::overviewAgentRadiusPx(agent.suit, scale_view, ImGui::GetFontSize());
            float heading_dx = 0.0f;
            float heading_dy = 0.0f;
            if (agent.is_viewer && (agent.heading_milli_x != 0 || agent.heading_milli_y != 0)) {
                Vec3 const heading_world{static_cast<double>(agent.heading_milli_x) / 1000.0,
                                         static_cast<double>(agent.heading_milli_y) / 1000.0, 0.0};
                double const screen_dx = render3d::dot(basis.right, heading_world);
                double const screen_dy = -render3d::dot(basis.up, heading_world);
                float const len = render::k_overview_heading_tick_factor * radius_px;
                heading_dx = static_cast<float>(screen_dx) * len;
                heading_dy = static_cast<float>(screen_dy) * len;
            }
            drawOverviewAgentSymbol(draw_list, *p, radius_px, scale, agent.suit, agent.team_id,
                                    agent.is_viewer, heading_dx, heading_dy);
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

    // The materialising shell: a translucent capsule at `feet` plus an enclosing ghost sphere
    // (render/suit_render.hpp), sized/centered from `suit` -- never a fixed guess (ISSUES.md
    // "Spawn sphere must ENCLOSE the capsule, not sit next to it"). `capsule_color`/`shell_color`
    // are the agent's own body/effect colors, alpha already the caller's to set.
    void addSpawnHoldShell(suit::SuitType suit, Vec3 const& feet, SDL_FColor capsule_color,
                           SDL_FColor shell_color, bool draw_capsule) {
        if (draw_capsule) {
            int const suit_index = render::suitMeshIndex(suit);
            capsule_color.a = render::k_spawn_preview_capsule_alpha;
            m_entity->addTranslucentCapsule(suit_index, feet, /*inflate_scale=*/1.0, capsule_color);
        }
        shell_color.a = render::k_spawn_ghost_sphere_alpha;
        Vec3 center = feet;
        center.z += render::capsuleCenterUpMm(suit);
        double const radius =
            render::spawnGhostShellRadiusMm(suit, render::k_spawn_ghost_shell_margin_scale);
        m_entity->addGhostShell(center, radius, shell_color);
    }

    void drawWorld(FrameScene const& s, Camera3D const& cam, bool playing, bool map_select,
                   Vec3 const& ego_pos, SDL_FColor player_color, SDL_FColor player_effect_color) {
        // The pose time (FrameScene::pose_ns): the clock every sim-timed agent cue below reads.
        unbound::TickPoint const frame_tick = unbound::tickFromNanos(s.pose_ns);
        double const aspect = static_cast<double>(m_width) / static_cast<double>(m_height);
        // The grapple cord's own screen-space width bound (entity_effects.cpp's addGrappleLine,
        // PLAN-grapple-physics review round 1) needs pixels-per-radian to convert its target
        // pixel width into a world-space radius at any distance.
        double const grapple_line_viewport_px_per_radian =
            static_cast<double>(m_height) / cam.vertical_fov;
        render3d::Mat4 const view = render3d::viewMatrix(cam);
        render3d::Mat4 const proj = render3d::projectionMatrix(cam, aspect);
        render3d::Mat4 const mvp = proj * view;
        // The skybox's own view matrix: same camera orientation, translation
        // stripped (position at the world origin), so the cube around the
        // camera never appears to move except by rotating with it.
        Camera3D cam_no_translation = cam;
        cam_no_translation.position = Vec3{};
        render3d::Mat4 const skybox_view = render3d::viewMatrix(cam_no_translation);
        float mvp_f[16];
        for (int i = 0; i < 16; ++i) mvp_f[i] = static_cast<float>(mvp.data[i]);
        float const cam_x = static_cast<float>(cam.position.x);
        float const cam_y = static_cast<float>(cam.position.y);
        float const cam_z = static_cast<float>(cam.position.z);
        // The boundary grid's fade centre: the ego when it has a body, else the followed agent
        // (today's spectator rule), else the camera itself.
        Vec3 const bounds_focus = s.ego_has_body    ? ego_pos
                                  : s.follow_active ? toRenderVec3(s.follow_state.body.position)
                                                    : cam.position;
        float const bounds_focus_x = static_cast<float>(bounds_focus.x);
        float const bounds_focus_y = static_cast<float>(bounds_focus.y);
        float const bounds_focus_z = static_cast<float>(bounds_focus.z);

        m_entity->begin(mvp, cam.position, render3d::cameraBasis(cam).forward, s.glow_percent > 0);
        if (playing) {
            TickPoint const deployable_now = tickFromNanos(s.pose_ns);
            for (DeployableState const& deployable : s.deployables) {
                double const yaw_rad = yawFromQuantum(deployable.yaw);
                render3d::Vec3 const center = toRenderVec3(deployable.center);
                render3d::Vec3 const half_extents{
                    static_cast<double>(toMillimeters(deployable.half_extents.x)),
                    static_cast<double>(toMillimeters(deployable.half_extents.y)),
                    static_cast<double>(toMillimeters(deployable.half_extents.z))};
                render3d::Vec3 const forward{std::cos(yaw_rad), std::sin(yaw_rad), 0.0};
                render3d::Vec3 const right{-std::sin(yaw_rad), std::cos(yaw_rad), 0.0};
                render3d::Vec3 const up{0.0, 0.0, 1.0};
                double const hitpoint_fraction =
                    deployable.hitpoints_max > 0
                        ? static_cast<double>(deployable.hitpoints) / deployable.hitpoints_max
                        : 0.0;
                switch (deployable.kind) {
                    case DeployableKind::k_box:
                        m_entity->addOrientedBox(center, half_extents, forward, right, up,
                                                 deployableColor(hitpoint_fraction));
                        break;
                    case DeployableKind::k_marker_turret: {
                        m_entity->addOrientedBox(center, half_extents, forward, right, up,
                                                 deployableColor(hitpoint_fraction));
                        unbound::Vec3<Length> const emitter_point = markerEmitterPoint(deployable);
                        Vec3 const emitter{emitter_point.x.numerical_value_in(mm),
                                           emitter_point.y.numerical_value_in(mm),
                                           emitter_point.z.numerical_value_in(mm)};
                        m_entity->addSphere(emitter, render::k_marker_emitter_draw_radius_mm,
                                            markerTeamColor(deployable.team_id));
                        unbound::Vec3<double> const aim_dir = markerAimDirection(deployable);
                        Vec3 const barrel_forward{aim_dir.x, aim_dir.y, aim_dir.z};
                        Vec3 const barrel_right_raw = render3d::cross(barrel_forward, up);
                        double const barrel_right_length = render3d::length(barrel_right_raw);
                        Vec3 const barrel_right =
                            barrel_right_length > 1e-9
                                ? Vec3{barrel_right_raw.x / barrel_right_length,
                                       barrel_right_raw.y / barrel_right_length,
                                       barrel_right_raw.z / barrel_right_length}
                                : right;
                        Vec3 const barrel_up = render3d::cross(barrel_right, barrel_forward);
                        double const half_length_mm = render::k_marker_barrel_length_mm * 0.5;
                        Vec3 const barrel_center{emitter.x + aim_dir.x * half_length_mm,
                                                 emitter.y + aim_dir.y * half_length_mm,
                                                 emitter.z + aim_dir.z * half_length_mm};
                        m_entity->addOrientedBox(
                            barrel_center,
                            Vec3{render::k_marker_barrel_half_width_mm,
                                 render::k_marker_barrel_half_width_mm, half_length_mm},
                            barrel_forward, barrel_right, barrel_up,
                            deployableColor(hitpoint_fraction));
                        break;
                    }
                    case DeployableKind::k_mine: {
                        double const mine_radius_mm = toMillimetersF64(k_mine_radius_mm);
                        double const mine_half_thickness_mm =
                            toMillimetersF64(k_mine_half_thickness_mm);
                        if (deployable.mine_hovers) {
                            // PLAN-night6-hover-mine-model: the settled hover mine keeps the same
                            // two-spinning-disc figure a thrown k_mine-chassis grenade shows in
                            // flight (see drawProjectiles' own is_hover_mine branch below) -- the
                            // horizontal disc still carries mineDisplayColor's arm flash/alert
                            // blink, the vertical disc carries the payload hue as the "core"
                            // (night2), replacing the flat cap plate a ground mine still draws.
                            render::HoverMinePose const pose =
                                render::hoverMinePose(s.pose_ns, deployable.id);
                            HoverMineDiscAxes const axes = hoverMineDiscAxes(pose);
                            m_entity->addOrientedCylinder(center, toVec3(axes.horizontal),
                                                          mine_radius_mm,
                                                          mine_half_thickness_mm * 0.5,
                                                          mineDisplayColor(deployable, s.pose_ns));
                            m_entity->addOrientedCylinder(
                                center, toVec3(axes.vertical), mine_radius_mm,
                                mine_half_thickness_mm * 0.5, mineCoreColor(deployable.payload));
                            break;
                        }
                        m_entity->addOrientedCylinder(center, Vec3{0.0, 0.0, 1.0}, mine_radius_mm,
                                                      mine_half_thickness_mm,
                                                      mineDisplayColor(deployable, s.pose_ns));
                        // PLAN-night2-color-redesign: the payload core, a flat cap quad at
                        // k_mine_core_radius_scale of the mine's own radius sitting on top of the
                        // body -- a ground mine only (PLAN-night6-hover-mine-model's own two-disc
                        // model above replaces this for a settled hover mine).
                        // addOrientedBox maps half_extents.x along `right`, .y along `up`, .z
                        // along `forward` (entity_renderer.cpp's orientedBoxMatrices) -- the thin
                        // dimension must be .y (up, the mine's own up normal, never rotates with
                        // yaw) with BOTH .x/.z (right/forward, the two horizontal axes) at the
                        // full core radius, so the plate lies flat on the mine's top face and
                        // reads the same width from every yaw instead of standing upright as a
                        // yaw-rotating sliver (art-critic fix round 1).
                        double const core_half_extent_mm =
                            mine_radius_mm * k_mine_core_radius_scale;
                        Vec3 const core_center{
                            center.x, center.y,
                            center.z + mine_half_thickness_mm + k_mine_core_cap_half_thickness_mm};
                        m_entity->addOrientedBox(
                            core_center,
                            Vec3{core_half_extent_mm, k_mine_core_cap_half_thickness_mm,
                                 core_half_extent_mm},
                            forward, right, up, mineCoreColor(deployable.payload));
                        break;
                    }
                    case DeployableKind::k_protector_turret: {
                        Vec3 const tower_center{center.x, center.y,
                                                center.z - k_turret_tower_half_height_mm};
                        m_entity->addOrientedCylinder(
                            tower_center, Vec3{0.0, 0.0, 1.0}, k_protector_dome_radius_mm,
                            k_turret_tower_half_height_mm, deployableColor(hitpoint_fraction));
                        m_entity->addSphere(center, k_protector_dome_radius_mm,
                                            deployableColor(hitpoint_fraction));
                        unbound::Vec3<double> const aim_dir =
                            aimDirFromYawPitch(yawFromQuantum(deployable.aim_yaw),
                                               pitchFromQuantum(deployable.aim_pitch));
                        Vec3 const barrel_axis{aim_dir.x, aim_dir.y, aim_dir.z};
                        Vec3 const barrel_center{
                            center.x + aim_dir.x * k_protector_barrel_offset_mm,
                            center.y + aim_dir.y * k_protector_barrel_offset_mm,
                            center.z + aim_dir.z * k_protector_barrel_offset_mm};
                        m_entity->addOrientedCylinder(
                            barrel_center, barrel_axis, k_protector_barrel_radius_mm,
                            k_protector_barrel_half_length_mm,
                            weaponColor(weapon::WeaponType::k_chaingun_s));
                        break;
                    }
                }
                if (deployable.shield > 0 &&
                    render::shieldDrawBorder(deployable.shield, deployable.shield_max,
                                             deployable.last_damage, deployable_now)) {
                    SDL_FColor shell_color = k_shield_border_color;
                    shell_color.a = k_deployable_shield_shell_alpha;
                    if (deployable.kind == DeployableKind::k_protector_turret) {
                        // 2026-09-07 developer playtest ("reuse the suit's drawer, we do not see
                        // the shield in the ground anyway"): the previous cylinder + full-sphere
                        // pair double-drew the dome's lower hemisphere, showing as a visible orb
                        // bulge at the tower/dome seam. The medium suit's capsule mesh (see the
                        // static_assert above) is ONE seamless shell reproducing the tower+dome
                        // silhouette exactly, anchored so its top pole lands on the dome's own
                        // top; its excess length below that sinks well underground, never seen.
                        double const capsule_top_mm = center.z + k_protector_dome_radius_mm;
                        double const capsule_feet_z_mm =
                            capsule_top_mm -
                            2.0 * render::capsuleCenterUpMm(suit::SuitType::k_medium);
                        Vec3 const capsule_feet{center.x, center.y, capsule_feet_z_mm};
                        m_entity->addTranslucentCapsule(
                            render::suitMeshIndex(suit::SuitType::k_medium), capsule_feet,
                            render::k_shield_shell_inflate_scale, shell_color);
                    } else {
                        render3d::Vec3 const shell_half_extents{
                            half_extents.x + k_deployable_shield_shell_inflate_mm,
                            half_extents.y + k_deployable_shield_shell_inflate_mm,
                            half_extents.z + k_deployable_shield_shell_inflate_mm};
                        m_entity->addTranslucentOrientedBox(center, shell_half_extents, forward,
                                                            right, up, shell_color);
                    }
                }
            }
            // Flag stands (PLAN-flag): static map data, drawn every tick alongside the flags
            // themselves -- a disc plus a smaller socket cylinder centred on it.
            for (MapObjective const& stand : s.flag_stands) {
                Vec3 const base{stand.x_mm, stand.y_mm, stand.z_mm};
                Vec3 const up{0.0, 0.0, 1.0};
                m_entity->addOrientedCylinder(Vec3{base.x, base.y, base.z + 25.0}, up,
                                              toMillimetersF64(k_flag_stand_radius_mm),
                                              toMillimetersF64(k_flag_stand_thickness_mm) * 0.5,
                                              k_flag_stand_color);
                m_entity->addOrientedCylinder(Vec3{base.x, base.y, base.z + 150.0}, up,
                                              toMillimetersF64(k_flag_socket_radius_mm),
                                              toMillimetersF64(k_flag_socket_height_mm) * 0.5,
                                              k_flag_stand_color);
            }
            // The flags themselves (PLAN-flag): home/dropped/flying draw at the pole base
            // (flagPoseAt); a carried one draws at its holder's held pose (heldFlagPose), ego
            // included -- in first person the patch is what the player sees. A holder not found
            // among the drawn agents (a stale snapshot mid-transition) skips that one flag.
            for (FlagState const& flag : s.flags) {
                FlagPose pose;
                if (flag.phase == FlagPhase::k_carried) {
                    PlayerState const* holder = findHolder(s, flag.holder);
                    if (holder == nullptr) continue;
                    pose = heldFlagPose(*holder, flag, agentAim(s, *holder).frame, frame_tick);
                } else {
                    pose = flagPoseAt(
                        unbound::Vec3<double>{static_cast<double>(toMillimeters(flag.position.x)),
                                              static_cast<double>(toMillimeters(flag.position.y)),
                                              static_cast<double>(toMillimeters(flag.position.z))});
                }
                Vec3 const pole_bottom = toVec3(pose.pole_bottom);
                Vec3 const pole_top = toVec3(pose.pole_top);
                Vec3 const pole_center{(pole_bottom.x + pole_top.x) * 0.5,
                                       (pole_bottom.y + pole_top.y) * 0.5,
                                       (pole_bottom.z + pole_top.z) * 0.5};
                Vec3 const up{0.0, 0.0, 1.0};
                Vec3 const pole_axis = normalized(pole_top - pole_bottom);
                m_entity->addOrientedCylinder(
                    pole_center, pole_axis, toMillimetersF64(k_flag_pole_radius_mm),
                    toMillimetersF64(k_flag_pole_height_mm) * 0.5, k_flag_stand_color);
                Vec3 const tbar_axis = toVec3(pose.tbar_axis);
                m_entity->addOrientedCylinder(
                    pole_top, tbar_axis, toMillimetersF64(k_flag_pole_radius_mm),
                    toMillimetersF64(k_flag_tbar_width_mm) * 0.5, k_flag_stand_color);
                SDL_FColor const patch_color =
                    teamColor(flag.team_id).value_or(k_spawn_zone_unbound_color);
                // addOrientedBox pairs half_extents_mm with (right, up, forward) -- the patch is a
                // vertical square hanging from the T-bar, so `forward` (tbar_axis) and `up` each
                // get the full half-width and only `right` (patch_normal, the thin axis) gets the
                // half-thickness.
                Vec3 const patch_half_extents{toMillimetersF64(k_flag_patch_half_thickness_mm),
                                              toMillimetersF64(k_flag_patch_mm) * 0.5,
                                              toMillimetersF64(k_flag_patch_mm) * 0.5};
                m_entity->addOrientedBox(toVec3(pose.patch_center), patch_half_extents, tbar_axis,
                                         toVec3(pose.patch_normal), up, patch_color);
            }
            // The tutorial parcours' own active checkpoint (PLAN-tutorial-3d-parcours): a
            // translucent, world-axis-aligned box. addOrientedBox/addTranslucentOrientedBox pair
            // half_extents_mm's (x, y, z) with (right, up, forward) respectively -- with a
            // world-axis basis (forward = world X, right = world Y, up = world Z) that means the
            // half extent along world X must be passed as .z (paired with forward), world Y as .x
            // (paired with right) and world Z as .y (paired with up).
            for (CourseMarker const& marker : s.course_markers) {
                Vec3 const marker_center{marker.center_mm.x, marker.center_mm.y,
                                         marker.center_mm.z};
                Vec3 const marker_half_extents{marker.half_extents_mm.y, marker.half_extents_mm.z,
                                               marker.half_extents_mm.x};
                Vec3 const world_forward{1.0, 0.0, 0.0};
                Vec3 const world_right{0.0, 1.0, 0.0};
                Vec3 const world_up{0.0, 0.0, 1.0};
                SDL_FColor const marker_color{marker.color.r, marker.color.g, marker.color.b,
                                              k_course_marker_alpha};
                m_entity->addTranslucentOrientedBox(marker_center, marker_half_extents,
                                                    world_forward, world_right, world_up,
                                                    marker_color);
            }
            for (RenderAgent const& agent : s.agents) {
                if (insideFollowCamera(s, agent.state)) continue;
                SDL_FColor const color =
                    teamTinted(toFColor(agent.body_color), agent.state.team_id);
                SDL_FColor const effect = toFColor(agent.effect_color);
                WeaponAim const remote_aim = weaponAimOf(agent.state);
                render::addSuitBody(*m_entity, agent.state, remote_aim, frame_tick, s.suit_model,
                                    color, effect);
                if (std::optional<SDL_FColor> const shell_color =
                        agentShieldShellColor(agent.state, frame_tick)) {
                    m_entity->addTranslucentCapsule(render::suitMeshIndex(agent.state.suit_type),
                                                    toRenderVec3(agent.state.body.position),
                                                    render::k_shield_shell_inflate_scale,
                                                    *shell_color, shieldFlashGlow(),
                                                    render::k_glow_rim_exponent);
                }
                if (render::overchargeBlinkOn(agent.state, frame_tick)) {
                    m_entity->addOutlineCapsule(render::suitMeshIndex(agent.state.suit_type),
                                                toRenderVec3(agent.state.body.position),
                                                render::k_shield_shell_inflate_scale,
                                                render::k_overcharge_shell_color,
                                                overchargeRimGlow(), render::k_glow_rim_exponent);
                }
                render::addSkiDish(*m_entity, m_ski_dish_hold, agent.state, *m_map, frame_tick,
                                   effect);
                double const remote_yaw = std::atan2(remote_aim.frame.y, remote_aim.frame.x);
                render::addThrusters(*m_entity, *m_map, agent.state,
                                     agentDebugOf(s.agent_debug, agent.state.agent_id), frame_tick,
                                     remote_yaw, color, effect);
                render::addMeleeSwing(*m_entity, agent.state, effect);
                render::addWeaponBoxes(*m_entity, agent.state, remote_aim, frame_tick, weaponColor);
                render::addArmWeaponBox(*m_entity, agent.state, remote_aim, frame_tick,
                                        weaponColor);
                render::addArm(*m_entity, agent.state, remote_aim, frame_tick, s.flags, color,
                               effect);
                render::addHeldPlaceable(*m_entity, agent.state, remote_aim, frame_tick);
                render::addCarrierArms(*m_entity, agent.state, remote_aim, frame_tick, color);
                render::addGrappleLine(*m_entity, agent.state, remote_aim, cam.position,
                                       grapple_line_viewport_px_per_radian);
                // Materialising peer: the shell + translucent capsule overlay draw regardless of
                // view mode (a peer's own first-person view is irrelevant here).
                if (toNanos(agent.state.vitals.spawn_hold_remaining_ns) > 0) {
                    addSpawnHoldShell(agent.state.suit_type,
                                      toRenderVec3(agent.state.body.position), color, effect,
                                      /*draw_capsule=*/true);
                }
            }
            // A spectator (or a dead/unspawned ego) has no capsule to draw. A held ego is still a
            // live body (PLAN-spawn-funnel: the body exists in the world from the moment of
            // confirm) -- it draws exactly like any other, plus the materialising overlay below.
            WeaponAim const ego_aim = egoAim(s);
            if (s.view_mode != ViewMode::k_first && s.ego_has_body) {
                render::addSuitBody(*m_entity, s.ego, ego_aim, frame_tick, s.suit_model,
                                    player_color, player_effect_color);
                if (std::optional<SDL_FColor> const shell_color =
                        agentShieldShellColor(s.ego, frame_tick)) {
                    m_entity->addTranslucentCapsule(render::suitMeshIndex(s.ego.suit_type), ego_pos,
                                                    render::k_shield_shell_inflate_scale,
                                                    *shell_color, shieldFlashGlow(),
                                                    render::k_glow_rim_exponent);
                }
                if (render::overchargeBlinkOn(s.ego, frame_tick)) {
                    m_entity->addOutlineCapsule(render::suitMeshIndex(s.ego.suit_type), ego_pos,
                                                render::k_shield_shell_inflate_scale,
                                                render::k_overcharge_shell_color,
                                                overchargeRimGlow(), render::k_glow_rim_exponent);
                }
                render::addSkiDish(*m_entity, m_ski_dish_hold, s.ego, *m_map, frame_tick,
                                   player_effect_color);
                double const ego_thruster_yaw = s.view_mode == ViewMode::k_side
                                                    ? std::atan2(ego_aim.frame.y, ego_aim.frame.x)
                                                    : s.look_heading_yaw;
                render::addThrusters(*m_entity, *m_map, s.ego,
                                     agentDebugOf(s.agent_debug, s.ego.agent_id), frame_tick,
                                     ego_thruster_yaw, player_color, player_effect_color);
                render::addMeleeSwing(*m_entity, s.ego, player_effect_color);
                if (toNanos(s.ego.vitals.spawn_hold_remaining_ns) > 0) {
                    addSpawnHoldShell(s.ego.suit_type, ego_pos, player_color, player_effect_color,
                                      /*draw_capsule=*/true);
                }
            }
            render::pruneSkiDishHold(m_ski_dish_hold);
            // The ego's own held/holstered boxes draw in every view mode, including first person
            // (the held box sits inside the frustum by construction, PLAN-weapon-models.md) --
            // unlike the capsule body above, which the first-person view hides.
            if (s.ego_has_body) {
                render::addWeaponBoxes(*m_entity, s.ego, ego_aim, frame_tick, weaponColor);
                if (s.view_mode == ViewMode::k_first && s.suit_model == render::SuitModel::k_body) {
                    render::addFirstPersonArms(*m_entity, s.ego, ego_aim, frame_tick, player_color,
                                               player_effect_color);
                }
                render::addArmWeaponBox(*m_entity, s.ego, ego_aim, frame_tick, weaponColor);
                render::addArm(*m_entity, s.ego, ego_aim, frame_tick, s.flags, player_color,
                               player_effect_color);
                render::addHeldPlaceable(*m_entity, s.ego, ego_aim, frame_tick);
                render::addCarrierArms(*m_entity, s.ego, ego_aim, frame_tick, player_color);
                render::addGrappleLine(*m_entity, s.ego, ego_aim, cam.position,
                                       grapple_line_viewport_px_per_radian);
                // In first person the own capsule (and its translucent overlay) stays hidden as
                // today, but the shell still draws -- the cull-none pipeline handles the eye
                // sitting inside it.
                if (s.view_mode == ViewMode::k_first &&
                    toNanos(s.ego.vitals.spawn_hold_remaining_ns) > 0) {
                    addSpawnHoldShell(s.ego.suit_type, ego_pos, player_color, player_effect_color,
                                      /*draw_capsule=*/false);
                }
            }

            for (TrajectoryTube const& tube : s.trajectory_tubes) {
                render::addTrajectoryTube(*m_entity, tube);
            }
            for (MarkerBeam const& beam : s.marker_beams) {
                render::addMarkerBeam(*m_entity, beam, cam.position,
                                      grapple_line_viewport_px_per_radian);
            }
            if (s.grapple_aim.has_value()) render::addGrappleAim(*m_entity, *s.grapple_aim);

            drawProjectiles(s, cam.position, grapple_line_viewport_px_per_radian);
            drawExplosions(s);
        }
        // Map-select's own live-pick preview is screen-space now (drawn earlier
        // by drawMapSelectPreviewOverlay, alongside the other spawn markers) --
        // see that function's comment for why.

        std::vector<std::uint8_t> screenshot_buf;
        bool const want_screenshot = m_screenshot_requested;
        m_screenshot_requested = false;
        m_gpu->renderFrame(
            SDL_FColor{20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f},
            render::glowStrength(s.glow_percent),
            [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
                if (m_skybox) m_skybox->render(cmd, pass, skybox_view, proj);
                m_star->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z);
                m_terrain->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select);
                m_structure->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select);
                if (map_select && s.show_spawn_zones) {
                    m_spawn_zones->render(cmd, pass, mvp_f, s.spawn_zone_team,
                                          s.spawn_zone_effective_teams);
                }
                m_entity->render(cmd, pass);
                m_bounds_grid->render(cmd, pass, mvp_f, bounds_focus_x, bounds_focus_y,
                                      bounds_focus_z, map_select, cam_x, cam_y, cam_z);
            },
            want_screenshot ? &screenshot_buf : nullptr);
        if (!screenshot_buf.empty()) {
            m_screenshot_result = std::make_unique<unbound::ScreenshotPixels>(
                unbound::ScreenshotPixels{std::move(screenshot_buf), m_width, m_height});
        }
    }

    /// \brief Draws a beam-trail kind's (`isBeamTrailProjectile`) own ONE cylinder from
    ///   `cache.start` to `cache.end` (both already `render/visuals.hpp`'s `beamSegment`, pure
    ///   world mm, in every camera through this same call -- no eye-frame transform), full bright
    ///   at the fire tick and fading to nothing over its own `trailWindowNsForProjectile` --
    ///   instead of the general dotted streak `drawProjectiles` otherwise builds, which reads as an
    ///   invisible smudge along the railgun slug's long, perfectly straight near-hitscan path
    ///   (2026-09-07 developer finding, "draw the shot as one cylinder"). A no-op once its own
    ///   alpha has reached 0 or its two endpoints coincide.
    void drawBeamTrail(BeamCache const& cache, std::int64_t sim_now_ns) {
        std::int64_t const age_ns = sim_now_ns - cache.spawn_ns;
        float const alpha = beamTrailAlpha(cache.kind, age_ns);
        if (alpha <= 0.0f) return;

        Vec3 const diff = cache.end - cache.start;
        double const length_mm = render3d::length(diff);
        if (length_mm <= 0.0) return;

        SDL_FColor color = colorForProjectileKind(cache.kind);
        color.a = alpha;
        m_entity->addTranslucentOrientedCylinder(
            cache.start + diff * 0.5, diff * (1.0 / length_mm),
            weapon::describe(cache.kind).radius.numerical_value_in(mm), length_mm * 0.5, color,
            render::glowForAlpha(render::k_glow_beam_trail, 1.0f));
    }

    /// \brief Draws `kind`'s own tracer along `path_head_first` (newest first, `render::visuals`'
    ///   `TrailEntry`/`ui::TracerPathPoint` head-first convention) at `sim_now_ns`, `radius_mm` the
    ///   kind's own head/streak radius (already resolved by the caller -- `discRenderRadiusMm` for
    ///   a disc-like kind, `projectileHeadRenderRadiusMm` otherwise), in `color`.
    /// \detail `render::usesConeTracer(kind)` (currently only `k_bullet_light`, including its
    ///   shared kind with shotgun pellets and the protector turret's own rounds) submits contiguous
    ///   truncated cones (`ui::buildTracerCones`, `addTranslucentOrientedCone`'s 6-argument
    ///   overload) instead of the general translucent sphere streak (`ui::buildTracerStreak`,
    ///   `addTranslucentSphere`) every other kind still draws -- PLAN-chaingun-tracer. Every alpha
    ///   is multiplied by `fade` (the round's `outOfMapFade`, 1 inside the map). Every cone end and
    ///   streak sample is widened to at least `k_projectile_trail_min_px` on screen at its own
    ///   distance from `camera_pos_mm` (`viewport_px_per_radian` converts pixels to angle).
    void drawTracer(std::vector<ui::TracerPathPoint> const& path_head_first,
                    weapon::ProjectileType kind, double radius_mm, std::int64_t sim_now_ns,
                    SDL_FColor const& color, float fade, Vec3 const& camera_pos_mm,
                    double viewport_px_per_radian) {
        auto const floored = [&](Vec3 const& at, double r) {
            return std::max(r, projectileTrailFloorRadiusMm(render3d::length(at - camera_pos_mm),
                                                            viewport_px_per_radian)
                                   .numerical_value_in(mm));
        };
        ui::TracerParams const params{
            radius_mm, radius_mm * render::k_tracer_fill_step_radius_factor,
            render::k_tracer_max_fill_per_segment, render::tracerHeadAlphaForProjectile(kind),
            render::tracerTailRadiusScaleForProjectile(kind)};
        std::int64_t const window_ns = trailWindowNsForProjectile(kind);
        float const tracer_glow = render::glowForAlpha(render::k_glow_projectile_tracer, 1.0f);
        if (render::usesConeTracer(kind)) {
            for (ui::TracerCone const& cone :
                 ui::buildTracerCones(path_head_first, params, window_ns, sim_now_ns)) {
                SDL_FColor start_color = color;
                start_color.a = cone.start_alpha * fade;
                SDL_FColor end_color = color;
                end_color.a = cone.end_alpha * fade;
                m_entity->addTranslucentOrientedCone(
                    cone.start, cone.end, floored(cone.start, cone.start_radius_mm),
                    floored(cone.end, cone.end_radius_mm), start_color, end_color, tracer_glow);
            }
            return;
        }
        for (ui::TracerSample const& sample :
             ui::buildTracerStreak(path_head_first, params, window_ns, sim_now_ns)) {
            SDL_FColor streak_color = color;
            streak_color.a = sample.alpha * fade;
            m_entity->addTranslucentSphere(sample.center, floored(sample.center, sample.radius_mm),
                                           streak_color, tracer_glow);
        }
    }

    /// \brief Draws every live round's head and tracer, then the trails of rounds no longer live
    ///   and every beam trail. A sphere head is drawn at `projectileTrailRadiusMm(kind, distance
    ///   to camera_pos_mm, viewport_px_per_radian)`; a disc or bolt head keeps its pose size, its
    ///   radius raised to `projectileTrailFloorRadiusMm` at that distance; a hover-mine head keeps
    ///   the settled mine's size.
    void drawProjectiles(FrameScene const& s, Vec3 const& camera_pos_mm,
                         double viewport_px_per_radian) {
        // Sub-tick head interpolation: `frac` glides the head across the tick the
        // current snapshot spans; the streak fades by age within each kind's window.
        double const frac = s.snapshot_arrival_ns < 0
                                ? 1.0
                                : std::clamp(static_cast<double>(s.now_ns - s.snapshot_arrival_ns) /
                                                 static_cast<double>(s.tick_wall_ns),
                                             0.0, 1.0);
        std::int64_t const sim_now_ns =
            s.snapshot_ns + static_cast<std::int64_t>(frac * k_physics_tick_ns);
        float const head_glow = render::glowForAlpha(render::k_glow_projectile_head, 1.0f);
        std::unordered_set<std::uint64_t> live_ids;
        live_ids.reserve(s.projectiles.size());
        for (ProjectileState const& p : s.projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
            live_ids.insert(p.id);
            if (isBeamTrailProjectile(projectileBody(p))) {
                if (auto const it = m_beam_trails.find(p.id); it != m_beam_trails.end()) {
                    drawBeamTrail(it->second, sim_now_ns);
                }
                continue;
            }
            bool const is_disc = isDiscLikeProjectile(projectileBody(p));
            bool const is_hover_mine = projectileBehavior(p) == weapon::ImpactBehavior::k_hover;
            double const radius_mm =
                is_disc ? discRenderRadiusMm(p.weapon).numerical_value_in(mm)
                        : projectileHeadRenderRadiusMm(projectileBody(p)).numerical_value_in(mm);
            float const fade = static_cast<float>(outOfMapFade(p, tickFromNanos(s.snapshot_ns)));
            bool const faded = fade < 1.0f;
            SDL_FColor color = colorForProjectile(p.weapon);
            Vec3 const head =
                ui::lerpVec3(toRenderVec3(p.prev_position), toRenderVec3(p.position), frac);

            std::vector<ui::TracerPathPoint> path;
            path.push_back({head, sim_now_ns});
            if (auto const it = m_projectile_trails.find(p.id); it != m_projectile_trails.end()) {
                std::deque<TrailEntry> const& entries = it->second;
                for (std::size_t n = entries.size(); n > 1; --n) {
                    path.push_back(
                        {toRenderVec3(entries[n - 2].position), entries[n - 2].timestamp_ns});
                }
            }

            drawTracer(path, projectileBody(p), radius_mm, sim_now_ns, color, fade, camera_pos_mm,
                       viewport_px_per_radian);
            color.a *= fade;
            double const head_floor_mm =
                projectileTrailFloorRadiusMm(render3d::length(head - camera_pos_mm),
                                             viewport_px_per_radian)
                    .numerical_value_in(mm);
            auto const add_cylinder = [&](Vec3 const& center, Vec3 const& axis, double radius,
                                          double half_length, SDL_FColor const& c) {
                if (faded) {
                    m_entity->addTranslucentOrientedCylinder(center, axis, radius, half_length, c,
                                                             head_glow);
                } else {
                    m_entity->addOrientedCylinder(center, axis, radius, half_length, c, head_glow);
                }
            };
            if (is_disc) {
                render::DiscPose const disc = render::discPose(p);
                Vec3 const axis{disc.axis.x, disc.axis.y, disc.axis.z};
                add_cylinder(head, axis, std::max(disc.radius_mm, head_floor_mm),
                             disc.half_thickness_mm, color);
            } else if (render::isBoltProjectile(projectileBody(p))) {
                render::BoltPose const bolt = render::boltPose(p);
                Vec3 const axis{bolt.axis.x, bolt.axis.y, bolt.axis.z};
                add_cylinder(head, axis, std::max(bolt.radius_mm, head_floor_mm),
                             bolt.half_length_mm, color);
            } else if (is_hover_mine) {
                // PLAN-night6-hover-mine-model: a thrown k_mine-chassis grenade draws the SAME
                // two-disc figure (same k_mine_radius_mm/half_thickness the settled deployable
                // uses, not the grenade's own head radius above -- so nothing jumps in size the
                // instant it settles) at the same payload colour as the settled mine (no blink
                // state in flight). The tracer streak above is unaffected
                // ("Its trail stays as is").
                render::HoverMinePose const pose = render::hoverMinePose(sim_now_ns, p.id);
                HoverMineDiscAxes const axes = hoverMineDiscAxes(pose);
                double const mine_radius_mm = toMillimetersF64(k_mine_radius_mm);
                double const mine_half_thickness_mm = toMillimetersF64(k_mine_half_thickness_mm);
                SDL_FColor mine_color = mineCoreColor(projectilePayload(p));
                mine_color.a *= fade;
                add_cylinder(head, toVec3(axes.horizontal), mine_radius_mm,
                             mine_half_thickness_mm * 0.5, mine_color);
                add_cylinder(head, toVec3(axes.vertical), mine_radius_mm,
                             mine_half_thickness_mm * 0.5, mine_color);
            } else {
                double const head_radius_mm =
                    projectileTrailRadiusMm(projectileBody(p),
                                            render3d::length(head - camera_pos_mm),
                                            viewport_px_per_radian)
                        .numerical_value_in(mm);
                if (faded) {
                    m_entity->addTranslucentSphere(head, head_radius_mm, color, head_glow);
                } else {
                    m_entity->addSphere(head, head_radius_mm, color, head_glow);
                }
            }
        }

        // visuals.hpp's TrailEntry is explicitly documented to outlive its source projectile
        // (carries its own `kind` for exactly this reason) -- a projectile gone from
        // s.projectiles (despawned, or a one-tick-lived round, e.g. the railgun's slug, whose
        // entire flight/impact resolves within its own spawn tick and so is never live for more
        // than a single snapshot) must still fade here over its own trailWindowNsForProjectile, or
        // its streak vanishes the instant it stops being live instead of over its documented
        // window. No head sphere/disc is drawn for these -- there is no live position left to
        // anchor one, only the frozen last-known trail.
        for (auto const& [id, entries] : m_projectile_trails) {
            if (live_ids.contains(id) || entries.empty()) continue;
            weapon::ProjectileType const kind = weapon::projectile(entries.back().weapon);
            weapon::WeaponType const fired_by = entries.back().weapon;
            double const radius_mm = projectileHeadRenderRadiusMm(kind).numerical_value_in(mm);
            SDL_FColor const color = colorForProjectile(fired_by);

            std::vector<ui::TracerPathPoint> path;
            path.reserve(entries.size());
            for (std::size_t n = entries.size(); n > 0; --n) {
                path.push_back(
                    {toRenderVec3(entries[n - 1].position), entries[n - 1].timestamp_ns});
            }

            drawTracer(path, kind, radius_mm, sim_now_ns, color, entries.back().out_of_map_fade,
                       camera_pos_mm, viewport_px_per_radian);
        }

        // A beam-kind round gone from s.projectiles (despawned, or -- typically -- a one-tick-
        // lived round whose entire flight/impact resolved within its own spawn tick) still fades
        // here over its own trailWindowNsForProjectile, from its own frozen BeamCache.
        for (auto const& [id, cache] : m_beam_trails) {
            if (live_ids.contains(id)) continue;
            drawBeamTrail(cache, sim_now_ns);
        }
    }

    void drawExplosions(FrameScene const& s) {
        for (Explosion const& explosion : s.explosions) {
            std::int64_t const age_ns = s.snapshot_ns - toNanos(explosion.spawn_timestamp);
            if (age_ns < 0 || age_ns >= k_explosion_visual_lifetime_ns) continue;
            float const age_fraction =
                static_cast<float>(age_ns) / static_cast<float>(k_explosion_visual_lifetime_ns);
            SDL_FColor color = colorForProjectile(explosion.source_weapon);
            color.a = 1.0f - age_fraction;
            m_entity->addTranslucentSphere(toRenderVec3(explosion.position),
                                           explosionRadius(explosion).numerical_value_in(mm) *
                                               static_cast<double>(age_fraction),
                                           color,
                                           render::glowForAlpha(render::k_glow_explosion, 1.0f));
        }
    }

    GameMap const* m_map = nullptr;
    render::SkiDishHold m_ski_dish_hold;
    int m_width = 0;
    int m_height = 0;

    std::optional<render3d::GpuContext> m_gpu;
    std::optional<render3d::TerrainRenderer> m_terrain;
    std::optional<render3d::StructureRenderer> m_structure;
    std::optional<render3d::EntityRenderer> m_entity;
    std::optional<render3d::StarRenderer> m_star;
    std::optional<render3d::SkyboxRenderer> m_skybox;
    std::optional<render3d::SpawnZoneRenderer> m_spawn_zones;
    std::optional<render3d::BoundsGridRenderer> m_bounds_grid;

    Camera3D m_chase;
    Camera3D m_third;
    Camera3D m_first;
    Camera3D m_fly;
    Camera3D const m_map_camera_fit;  // the whole-map fit, built once at construction
    Camera3D m_map_camera;  // applyMapView(m_map_camera_fit, m_map_view), refreshed per frame
    render::MapViewState m_map_view;
    render::FovTransition m_fov;
    double m_chase_distance = render::k_chase_distance_default_mm;
    double m_third_distance = render::k_third_distance_default_mm;
    double m_third_dolly_scale = 1.0;
    Vec3d m_last_aim;
    Vec3d m_ego_look_aim;
    std::int64_t m_last_fly_ns = -1;

    std::map<std::uint64_t, std::deque<TrailEntry>> m_projectile_trails;
    std::int64_t m_last_projectile_trail_tick_ns = -1;
    std::map<std::uint64_t, BeamCache> m_beam_trails;
    std::uint64_t m_round_epoch = 0;
};

}  // namespace

std::unique_ptr<Renderer> create3dRenderer(void* window, GameMap const& map, int width,
                                           int height) {
    return std::make_unique<Renderer3d>(static_cast<SDL_Window*>(window), map, width, height);
}

}  // namespace unbound
