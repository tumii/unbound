/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_follow.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/flag_pose.hpp"
#include "src/unbound/animation/hand_follow.hpp"
#include "src/unbound/animation/hand_pose.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/animation/speed_lance_pose.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/overview/beams.hpp"
#include "src/unbound/render/agent_cull.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/arm_mesh.hpp"
#include "src/unbound/render/bolt_pose.hpp"
#include "src/unbound/render/bounds_grid_renderer.hpp"
#include "src/unbound/render/bounds_grid_tuning.hpp"
#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/contact_shadow.hpp"
#include "src/unbound/render/core_beard.hpp"
#include "src/unbound/render/crosshair_gate.hpp"
#include "src/unbound/render/crosshair_tilt.hpp"
#include "src/unbound/render/cutaway.hpp"
#include "src/unbound/render/debris.hpp"
#include "src/unbound/render/debris_worker.hpp"
#include "src/unbound/render/disc_pose.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_renderer.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/feature_mesh.hpp"
#include "src/unbound/render/first_person_subject.hpp"
#include "src/unbound/render/flag_mesh.hpp"
#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/glow.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/gpu_context.hpp"
#include "src/unbound/render/heightfield_pick.hpp"
#include "src/unbound/render/helmet_style_mesh.hpp"
#include "src/unbound/render/hover_mine_pose.hpp"
#include "src/unbound/render/hud.hpp"
#include "src/unbound/render/hud_common.hpp"
#include "src/unbound/render/hud_overlay_tuning.hpp"
#include "src/unbound/render/hud_overlays_3d.hpp"
#include "src/unbound/render/imgui_ui_scale.hpp"
#include "src/unbound/render/jet_trail.hpp"
#include "src/unbound/render/landing_approach.hpp"
#include "src/unbound/render/local_light.hpp"
#include "src/unbound/render/local_lights.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/minimap_layout.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/pose_fraction.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/rubber_patch_visual.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/screen_edge_beam.hpp"
#include "src/unbound/render/self_view.hpp"
#include "src/unbound/render/shadow_fit.hpp"
#include "src/unbound/render/shadow_map.hpp"
#include "src/unbound/render/shield_flash.hpp"
#include "src/unbound/render/sign_mesh.hpp"
#include "src/unbound/render/ski_dish.hpp"
#include "src/unbound/render/sky.hpp"
#include "src/unbound/render/skybox_renderer.hpp"
#include "src/unbound/render/spawn_zone_renderer.hpp"
#include "src/unbound/render/star_renderer.hpp"
#include "src/unbound/render/step_dip_view.hpp"
#include "src/unbound/render/structure_renderer.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/render/suit_render.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/terrain_renderer.hpp"
#include "src/unbound/render/ui_scale.hpp"
#include "src/unbound/render/view_cameras.hpp"
#include "src/unbound/render/view_cull.hpp"
#include "src/unbound/render/view_tuning.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/ui/flag_highlight.hpp"
#include "src/unbound/ui/projectile_tracer.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/game/sign_text.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/debug.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/jet_ground_effect.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/step_dip.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rules.hpp"

// The 3D (SDL_GPU) backend behind the render:api Renderer seam: the star/
// terrain/structure/entity passes, the gameplay/mouselook/fly/map cameras, the
// 3D HUD overlays, and the sub-tick projectile streaks -- everything the shell
// delegates to it. Owns the GpuContext (which also cycles the ImGui SDLGPU3 + platform backends in
// its ctor/dtor).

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

// The protector's own shield shell reuses the medium suit's capsule mesh outright rather than
// deriving its own: one seamless shell reproducing the tower+dome silhouette, where a cylinder +
// full-sphere pair would double-draw the dome's lower hemisphere as an orb bulge at the tower/dome
// seam. The capsule is anchored so its top pole lands on the dome's own top; its excess length
// below sinks underground, never seen. Only exact because the two radii happen to agree; this
// catches either one being retuned in isolation before the shell silently stops matching the
// tower/dome silhouette (render::addDeployableModel draws the tower and dome).
static_assert(
    weapon::k_protector_spec.radius == suit::describe(suit::SuitType::k_medium).radius,
    "the protector shield shell reuses the medium suit's own capsule mesh -- see its call site");

// A tutorial checkpoint's own translucent alpha: never solid, so it never reads as a spawn zone
// (opaque) or a deployable's own hitpoint tint.
constexpr float k_course_marker_alpha = 0.28f;
// The square cross-section of a tutorial checkpoint's glowing edges.
constexpr double k_course_marker_edge_mm = 60.0;
// A course glow disc's half height: a 0.1 m flat cylinder.
constexpr double k_course_glow_half_height_mm = 50.0;

// unbound::Vec3<double> (the flag pose layer's own untyped vector) -> render3d::Vec3.
Vec3 toVec3(unbound::Vec3<double> const& v) { return Vec3{v.x, v.y, v.z}; }

/// \brief An agent's own translucent shield shell colour at `state`'s own timestamp, or
///   `std::nullopt` while it has nothing to show.
/// \detail `effect`'s rgb (the agent's resolved effect colour) at `render::k_shield_shell_alpha`,
///   the shell's 3D-only translucency, scaled by `render::shieldFlashAlpha(state, presentation) /
///   render::k_shield_flash_peak_alpha`
///   -- 0 (nullopt) when the shield hasn't blocked anything in the last
///   `render::k_shield_flash_duration_ns`, at the shell's ordinary alpha the instant it does,
///   fading in between. `std::nullopt` (never `alpha == 0`'s SDL_FColor) so a caller's `if` skips
///   the draw call outright rather than submitting an invisible one.
[[nodiscard]] std::optional<SDL_FColor> agentShieldShellColor(
    unbound::PlayerState const& state, unbound::AgentPresentation const& presentation,
    unbound::TickPoint now, SDL_FColor effect) {
    float const flash_alpha = render::shieldFlashAlpha(state, presentation, now);
    if (flash_alpha <= 0.0f) return std::nullopt;
    SDL_FColor color{effect.r, effect.g, effect.b, render::k_shield_shell_alpha};
    color.a *= flash_alpha / render::k_shield_flash_peak_alpha;
    return color;
}

/// \brief The shield flash shell's per-draw glow: `k_glow_shield_flash` at the shell's peak alpha,
///   `render::k_shield_shell_alpha` (the alpha agentShieldShellColor draws the shell at while the
///   flash is at its own peak), so the halo has the level's size at the flash peak and fades with
///   the flash.
[[nodiscard]] float shieldFlashGlow() {
    return render::glowForAlpha(render::k_glow_shield_flash, render::k_shield_shell_alpha);
}

/// \brief The overcharge rim's per-draw glow: `k_glow_overcharge_rim` at the rim's nominal alpha
///   `render::k_overcharge_outline_alpha`.
[[nodiscard]] float overchargeRimGlow() {
    return render::glowForAlpha(render::k_glow_overcharge_rim, render::k_overcharge_outline_alpha);
}

/// \brief Every suit's generated meshes in one list for the `EntityRenderer`, and per faction the
///   table that finds each part's mesh in it.
struct SuitMeshUpload {
    std::vector<render3d::EntityMeshData> meshes;
    std::array<render::SuitMeshTable, render::k_faction_count> tables;
    /// \brief Per faction the table of the female body (`Faction` order).
    std::array<render::SuitMeshTable, render::k_faction_count> female_tables;
    /// \brief Each faction's `buildFlagMesh` index in `meshes`, `Faction` order.
    std::array<std::size_t, render::k_faction_count> flag_mesh{};
};

/// \brief Per suit (light, medium, heavy, in that order) and per faction (`Faction` order), unless
///   an earlier faction has an equal `factionStyle(f).mesh` and its indices are copied: the base
///   layers of `buildSuitMeshes(suit, factionStyle(f).mesh, quality)` in part order, then its
///   non-empty armour layers in part order, then its non-empty shell layers in part order, then the
///   non-empty `buildHelmetStyleMeshes(suit, style.helmet, quality). optics` (`optics_mesh[s]`),
///   then, for a `k_twin_domes` helmet, one call of `coreBeardStrands(suit, 0)` (its result
///   unused), so the suit's beard table is built here and not on the first drawn frame;
///   then, once per suit, its seven `buildHandPartMesh` boxes in `HandPart` order
///   (`hand_mesh[s][p]`), its `armMeshSet(suit, quality)` segments, balls and blocks in order
///   (`arm[s]`, keyed as the set), its `buildMannequinMeshes` part by part, then its
///   `buildThrusterOrb` (the radius of its first pod, at `quality`). `base_mesh[s][i]`,
///   `armor_mesh[s][i]` and `shell_mesh[s][i]` (each empty for a part without that layer),
///   `mannequin_mesh[s][i]` and `pod_mesh[s]` are their indices in `meshes`; `clearance[s][n]` is
///   `buildThrusterClearance(suit, n, k_thruster_flame_length_mm)` for every tuck step `n`. Every
///   member but `base_mesh`, `armor_mesh`, `shell_mesh`, `optics_mesh` and `faction` is equal
///   across `tables`; `tables[i].faction` is `Faction(i)`.
///   After the male suit loop, and before the flags, each `female_tables[f]` starts as a copy of
///   `tables[f]`. Then, per suit `s` and faction `f` that is not a twin of an earlier faction (the
///   twin rule of the male loop), whatever its armour style: one call of
///   `buildSuitMeshes(suit, k_female, style, quality, SuitPackBuild::k_skipped)`; for every part
///   `i` whose kind is not `k_backpack`, in the part order of `suitCoreBody(suit)` (which the
///   female body shares),
///   append its base and set `female_tables[f].base_mesh[s][i]`, then its armour and its shell
///   when non-empty and set `armor_mesh[s][i]` and `shell_mesh[s][i]`. The `k_backpack` indices
///   stay the male table's (the pack is equal for both genders), as does the armour or shell
///   index of a part whose female layer is empty (the female armour and shell are non-empty
///   exactly where the male's are).
///   A twin copies `base_mesh[s]`, `armor_mesh[s]` and `shell_mesh[s]` of the female table of the
///   faction it twins. Then append the 30 meshes of `buildMannequinMeshes(suit, k_female)` and set
///   `mannequin_mesh[s][i]` in every `female_tables[f]`. All other members of a female table
///   (`optics_mesh`, hands, arm, pod, clearance, faction) are the male table's.
///   Last, `buildFlagMesh(Faction(f), quality)` per faction in `Faction` order, `flag_mesh[f]` its
///   index.
[[nodiscard]] SuitMeshUpload buildSuitMeshUpload(render::MeshQuality quality) {
    SuitMeshUpload upload;
    render::SuitMeshTable& first = upload.tables[0];
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; f < render::k_faction_count; ++f) {
            render::SuitMeshTable& table = upload.tables[f];
            render::SuitMeshStyle const style =
                render::factionStyle(static_cast<render::Faction>(f)).mesh;
            std::size_t twin = 0;
            while (render::factionStyle(static_cast<render::Faction>(twin)).mesh != style) ++twin;
            if (twin != f) {
                table.base_mesh[s] = upload.tables[twin].base_mesh[s];
                table.armor_mesh[s] = upload.tables[twin].armor_mesh[s];
                table.shell_mesh[s] = upload.tables[twin].shell_mesh[s];
                table.optics_mesh[s] = upload.tables[twin].optics_mesh[s];
                continue;
            }
            std::array<render3d::SuitPartMeshes, k_body_part_max> parts =
                render3d::buildSuitMeshes(suit, style, quality);
            for (std::size_t i = 0; i < parts.size(); ++i) {
                table.base_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].base));
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].armor.vertices.empty()) continue;
                table.armor_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].armor));
            }
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (parts[i].shell.vertices.empty()) continue;
                table.shell_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].shell));
            }
            render3d::EntityMeshData optics =
                render3d::buildHelmetStyleMeshes(suit, style.helmet, quality).optics;
            if (!optics.vertices.empty()) {
                table.optics_mesh[s] = upload.meshes.size();
                upload.meshes.push_back(std::move(optics));
            }
            if (style.helmet == render::HelmetStyle::k_twin_domes) {
                static_cast<void>(render::coreBeardStrands(suit, 0.0));
            }
        }
        for (std::size_t p = 0; p < k_hand_part_count; ++p) {
            first.hand_mesh[s][p] = upload.meshes.size();
            upload.meshes.push_back(render3d::buildHandPartMesh(suit, static_cast<HandPart>(p)));
        }
        render3d::ArmMeshSet arm = render3d::armMeshSet(suit, quality);
        for (render3d::ArmSegmentMesh& segment : arm.segments) {
            first.arm[s].segments.emplace_back(segment.length_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(segment.mesh));
        }
        for (render3d::ArmBallMesh& ball : arm.balls) {
            first.arm[s].balls.emplace_back(ball.radius_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(ball.mesh));
        }
        for (render3d::ArmBlockMesh& block : arm.blocks) {
            first.arm[s].blocks.emplace_back(block.half_mm, upload.meshes.size());
            upload.meshes.push_back(std::move(block.mesh));
        }
        std::array<render3d::EntityMeshData, k_body_part_max> mannequin =
            render3d::buildMannequinMeshes(suit);
        for (std::size_t i = 0; i < mannequin.size(); ++i) {
            first.mannequin_mesh[s][i] = upload.meshes.size();
            upload.meshes.push_back(std::move(mannequin[i]));
        }
        for (std::size_t n = 0; n < k_thruster_tuck_steps; ++n) {
            first.clearance[s][n] =
                buildThrusterClearance(suit, n, render::k_thruster_flame_length_mm * mm);
        }
        first.pod_mesh[s] = upload.meshes.size();
        upload.meshes.push_back(render3d::buildThrusterOrb(
            static_cast<float>(suitThrusters(suit).front().radius.numerical_value_in(mm)),
            quality));
    }
    for (std::size_t f = 0; f < render::k_faction_count; ++f) {
        render::SuitMeshTable& table = upload.tables[f];
        table.hand_mesh = first.hand_mesh;
        table.mannequin_mesh = first.mannequin_mesh;
        table.pod_mesh = first.pod_mesh;
        table.clearance = first.clearance;
        table.arm = first.arm;
        table.faction = static_cast<render::Faction>(f);
    }
    upload.female_tables = upload.tables;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        auto const s = static_cast<std::size_t>(suit);
        for (std::size_t f = 0; f < render::k_faction_count; ++f) {
            render::SuitMeshStyle const style =
                render::factionStyle(static_cast<render::Faction>(f)).mesh;
            std::size_t twin = 0;
            while (render::factionStyle(static_cast<render::Faction>(twin)).mesh != style) ++twin;
            render::SuitMeshTable& table = upload.female_tables[f];
            if (twin != f) {
                table.base_mesh[s] = upload.female_tables[twin].base_mesh[s];
                table.armor_mesh[s] = upload.female_tables[twin].armor_mesh[s];
                table.shell_mesh[s] = upload.female_tables[twin].shell_mesh[s];
                continue;
            }
            std::span<BodyPart const> const body = suitCoreBody(suit);
            std::array<render3d::SuitPartMeshes, k_body_part_max> parts = render3d::buildSuitMeshes(
                suit, Gender::k_female, style, quality, render3d::SuitPackBuild::k_skipped);
            for (std::size_t i = 0; i < body.size() && i < parts.size(); ++i) {
                if (body[i].kind == BodyPartKind::k_backpack) continue;
                table.base_mesh[s][i] = upload.meshes.size();
                upload.meshes.push_back(std::move(parts[i].base));
                if (!parts[i].armor.vertices.empty()) {
                    table.armor_mesh[s][i] = upload.meshes.size();
                    upload.meshes.push_back(std::move(parts[i].armor));
                }
                if (!parts[i].shell.vertices.empty()) {
                    table.shell_mesh[s][i] = upload.meshes.size();
                    upload.meshes.push_back(std::move(parts[i].shell));
                }
            }
        }
        std::array<render3d::EntityMeshData, k_body_part_max> mannequin =
            render3d::buildMannequinMeshes(suit, Gender::k_female);
        for (std::size_t i = 0; i < mannequin.size(); ++i) {
            for (render::SuitMeshTable& table : upload.female_tables) {
                table.mannequin_mesh[s][i] = upload.meshes.size();
            }
            upload.meshes.push_back(std::move(mannequin[i]));
        }
    }
    for (std::size_t f = 0; f < render::k_faction_count; ++f) {
        upload.flag_mesh[f] = upload.meshes.size();
        upload.meshes.push_back(render3d::buildFlagMesh(static_cast<render::Faction>(f), quality));
    }
    return upload;
}

// The PlayerState carrying `agent_id`, or nullptr: the ego (if it has a body) or one of the other
// drawn agents -- the only two places a flag's holder can be found in a FrameScene.
PlayerState const* findHolder(FrameScene const& s, std::uint64_t agent_id) {
    if (s.ego_has_body && s.ego.spawn.agent_id == agent_id) return &s.ego;
    for (RenderAgent const& other : s.agents) {
        if (other.state.spawn.agent_id == agent_id) return &other.state;
    }
    return nullptr;
}

class Renderer3d final : public Renderer {
   public:
    Renderer3d(SDL_Window* window, int width, int height, int ui_scale_percent,
               render::MeshQuality mesh_quality)
        : m_width(width),
          m_height(height),
          m_ui(render::uiViewport(width, height, ui_scale_percent)) {
        m_gpu.emplace(window);
        SuitMeshUpload suit_meshes = buildSuitMeshUpload(mesh_quality);
        m_suit_meshes = suit_meshes.tables;
        m_female_suit_meshes = suit_meshes.female_tables;
        m_flag_meshes = suit_meshes.flag_mesh;
        m_entity.emplace(m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format,
                         std::array<render3d::EntityRenderer::CapsuleDims,
                                    render3d::EntityRenderer::k_suit_mesh_count>{
                             render::capsuleDimsForSuit(suit::SuitType::k_light),
                             render::capsuleDimsForSuit(suit::SuitType::k_medium),
                             render::capsuleDimsForSuit(suit::SuitType::k_heavy)},
                         suit_meshes.meshes);
        m_star.emplace(m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format);
        m_override.far_mm = render::k_free_camera_far_mm;
    }

    ~Renderer3d() override {
        // GpuContext's dtor waits for GPU idle and shuts down the ImGui SDLGPU3
        // + platform backends; reset the passes first (order mirrors teardown).
        m_debris_worker.reset();
        m_skybox.reset();
        m_star.reset();
        m_bounds_grid.reset();
        m_spawn_zones.reset();
        m_entity.reset();
        m_shadow.reset();
        m_structure.reset();
        m_terrain.reset();
        m_gpu.reset();
    }

    Renderer3d(Renderer3d const&) = delete;
    Renderer3d& operator=(Renderer3d const&) = delete;

    /// \brief Joins the debris worker, drops the map's sub-renderers, forgets the map, then
    ///   resets every per-session member (resetMapState).
    void releaseMap() override {
        m_debris_worker.reset();
        m_bounds_grid.reset();
        m_spawn_zones.reset();
        m_skybox.reset();
        m_shadow.reset();
        m_structure.reset();
        m_terrain.reset();
        m_map = nullptr;
        resetMapState();
    }

    /// \brief The 3D stage names: terrain mesh, structure mesh, sun shadow, sky zones and signs.
    [[nodiscard]] std::vector<std::string_view> mapStageNames() const override {
        return {k_stage_terrain, k_stage_structure, k_stage_shadow, k_stage_sky};
    }

    /// \brief The four 3D stages onto `map`, in mapStageNames() order.
    /// \detail The shadow stage builds a new ShadowMap every run, so a map without a sun shadow
    ///   never shows an earlier map's texture. The last stage seeds the gameplay cameras and held
    ///   aim at the map-centre ground and only then sets the map.
    [[nodiscard]] std::vector<RendererMapStage> mapStages(GameMap const& map) override {
        return {
            {k_stage_terrain, [this, &map] { buildTerrainStage(map); }},
            {k_stage_structure, [this, &map] { buildStructureStage(map); }},
            {k_stage_shadow, [this, &map] { buildShadowStage(map); }},
            {k_stage_sky, [this, &map] { buildSkyStage(map); }},
        };
    }

    /// \brief Renders the ImGui draw data over black, with no scene and no bloom.
    void drawLoadingFrame() override {
        ImGui::Render();
        m_gpu->renderFrame(SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f}, 0.0f);
    }

    [[nodiscard]] bool supportsMouselook() const override { return true; }

    void setVsync(bool vsync) override { m_gpu->setVsync(vsync); }

    void beginFrame() override {
        m_gpu->newFrame();
        ImGui_ImplSDL3_NewFrame();
        render::applyUiViewport(m_ui);
        if (m_ui_mouse_override) {
            ImGui::GetIO().AddMousePosEvent(m_ui_mouse_override->first,
                                            m_ui_mouse_override->second);
        }
        ImGui::NewFrame();
    }

    void setUiMouseOverride(std::optional<std::pair<float, float>> ui_mouse) override {
        m_ui_mouse_override = ui_mouse;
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
            Camera3D const& cam = fly_active ? m_override : m_chase;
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
        if (std::optional<Vec3d> const hit = render::pickMapWorld(
                m_map_camera, *m_map, mouse_x, mouse_y, m_width, m_height, m_pick_ground_top_mm)) {
            point = *hit;
        } else {
            render3d::Ray const ray =
                render3d::screenRay(m_map_camera, mouse_x, mouse_y, static_cast<double>(m_width),
                                    static_cast<double>(m_height));
            point = Vec3d{ray.origin.x, ray.origin.y, 0.0};
        }
        return clampToMap(point);
    }

    [[nodiscard]] std::optional<Ray3d> cursorRay(float x, float y) const override {
        render3d::Ray const ray = render3d::screenRay(m_active, x, y, static_cast<double>(m_width),
                                                      static_cast<double>(m_height));
        return Ray3d{Vec3d{ray.origin.x, ray.origin.y, ray.origin.z},
                     Vec3d{ray.direction.x, ray.direction.y, ray.direction.z}};
    }

    [[nodiscard]] double thirdPersonDistanceScale() const override { return m_third_dolly_scale; }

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
                ? static_cast<double>(m_height) / (2.0 * mapCameraFit().ortho_half_height_mm)
                : 0.0;
        render::panMapView(&m_map_view, dx_px, dy_px, fit_pixels_per_mm, m_map->width_m * 500.0,
                           m_map->depth_m * 500.0);
    }

    void resetMapView() override { m_map_view = render::MapViewState{}; }

    /// \brief The whole-map fit the last frame drew with: m_map_camera_fit, or
    ///   m_map_camera_fit_unreserved while connecting.
    [[nodiscard]] Camera3D const& mapCameraFit() const {
        return m_map_fit_reserves_funnel ? m_map_camera_fit : m_map_camera_fit_unreserved;
    }

    void onSliceChanged(Slice const& /*slice*/) override {}  // no slice-dependent camera clamp

    [[nodiscard]] std::vector<std::shared_ptr<profile::LiveProfile const>> workerProfiles()
        const override {
        std::vector<std::shared_ptr<profile::LiveProfile const>> profiles;
        if (m_debris_worker.has_value() && m_debris_worker->liveProfile() != nullptr) {
            profiles.push_back(m_debris_worker->liveProfile());
        }
        return profiles;
    }

    [[nodiscard]] std::vector<profile::ThreadCapture> captureWorkers() override {
        std::vector<profile::ThreadCapture> captures;
        if (m_debris_worker.has_value()) captures.push_back(m_debris_worker->capture());
        return captures;
    }

    void clearTrails() override {
        m_projectile_trails.clear();
        render::clearJetTrails(m_jet_trails);
        m_last_projectile_trail_tick_ns = -1;
    }

    void drawFrame(FrameScene const& s, HudState const& hud, ColorPalette const& palette) override {
        {
            std::vector<unbound::CaptureFramePtr> ready;
            m_gpu->collectCaptureFrames(false, &ready);
            for (unbound::CaptureFramePtr& frame : ready)
                m_capture_ready.push_back(std::move(frame));
        }
        std::optional<profile::Scope> phase;
        phase.emplace("render.cameras");
        // Re-derived every frame from the whole-map fit and the current zoom/pan state, so both
        // this frame's drawing and the NEXT call to pickSpawnWorld agree on the exact same camera
        // (render/renderer_api.hpp's one-frame-lag contract).
        m_map_fit_reserves_funnel = hud.app_mode != AppMode::k_connecting;
        m_map_camera = render::applyMapView(mapCameraFit(), m_map_view);
        PlayerState const& snapshot = s.ego;
        bool const playing = sceneShowsWorldState(s);
        Vec3 const ego_pos = toRenderVec3(snapshot.live.body.position);
        SDL_FColor const player_color = toFColor(s.ego_colors.player);
        SDL_FColor const player_effect_color = toFColor(s.ego_colors.effect);
        SDL_FColor const player_armor_color = toFColor(s.ego_colors.team);

        // --- Cameras this frame ---
        // A spectator following an agent anchors the mouselook cameras on that
        // agent instead of its own (absent) body; everything else is unchanged.
        // The first- and third-person cameras sink with the anchor's drawn step dip
        // (`drawnStepDip` of `stepDipAt` of the anchor's presentation at `s.pose_ns`, whatever
        // `s.body_motion`); the chase camera keeps the ego's simulated feet.
        suit::SuitType const anchor_suit =
            s.follow_active ? s.follow_state.spawn.suit_type : snapshot.spawn.suit_type;
        double const camera_dip_mm =
            render::drawnStepDip(
                anchor_suit, stepDipAt(s.follow_active ? s.follow_presentation : s.ego_presentation,
                                       unbound::tickFromNanos(s.pose_ns)))
                .numerical_value_in(mm);
        Vec3 const anchor_pos =
            (s.follow_active ? toRenderVec3(s.follow_state.live.body.position) : ego_pos) -
            Vec3{0.0, 0.0, camera_dip_mm};
        render::updateChaseCamera(&m_chase, ego_pos, s.slice, m_chase_distance, *m_map);
        double third_person_distance = m_third_distance;
        double third_person_height = render::k_third_height_mm;
        double third_person_side = 0.0;
        if (s.third_person_rig.has_value()) {
            third_person_distance = s.third_person_rig->distance_mm * m_third_dolly_scale;
            third_person_height = toMillimetersF64(suit::describe(anchor_suit).height) +
                                  s.third_person_rig->height_above_head_mm;
            third_person_side = s.third_person_rig->side_mm;
        }
        render::updateThirdPersonCamera(&m_third, anchor_pos, s.look_heading_yaw, s.look_view_pitch,
                                        third_person_distance, third_person_height,
                                        third_person_side, *m_map);
        render::updateFirstPersonCamera(&m_first, anchor_pos, anchor_suit, s.look_heading_yaw,
                                        s.look_view_pitch, *m_map);

        // FOV: one glide, applied to every perspective camera this frame (the
        // map-select camera stays orthographic and is never touched here).
        double const fov_deg =
            render::advanceFovTransition(&m_fov, s.fov_target_deg, s.fov_transition_ms, s.now_ns);
        double const vertical_fov =
            render::verticalFovRad(fov_deg, static_cast<double>(m_width) / m_height);
        m_chase.vertical_fov = vertical_fov;
        m_third.vertical_fov = vertical_fov;
        m_first.vertical_fov = vertical_fov;
        if (s.camera_override.has_value()) {
            m_override.position =
                Vec3{s.camera_override->position_mm.x, s.camera_override->position_mm.y,
                     s.camera_override->position_mm.z};
            m_override.yaw = s.camera_override->yaw_rad;
            m_override.pitch = s.camera_override->pitch_rad;
        }
        m_override.vertical_fov = vertical_fov;
        m_ego_look_aim = egoLookAim(s);

        // ISSUE 26-10-27-07 Map-select view: frame and overhang differ by map
        bool const map_select = !playing;
        // A follow camera outranks the view mode: a spectator's own view_mode has no body to
        // frame. There is no separate spawn-preview camera: confirming a pick spawns
        // immediately in the player's own last view, held body and all.
        Camera3D const& cam = map_select                      ? m_map_camera
                              : s.camera_override.has_value() ? m_override
                              : s.follow_active ? (s.follow_first_person ? m_first : m_third)
                              : s.view_mode == ViewMode::k_first ? m_first
                              : s.view_mode == ViewMode::k_third ? m_third
                                                                 : m_chase;
        m_active = cam;

        phase.emplace("render.trails");
        updateTrails(s);
        render::FirstPersonSubject const subject = render::firstPersonSubject(s, map_select);
        phase.emplace("render.body_motion");
        resolveBodyMotions(s);
        resolveArmFollows(s, subject);
        resolveHandFollows(s, subject);
        phase.reset();
        m_first.roll = render::firstPersonTiltRad(
            heldBodyMotion(m_body_motion_hold, s.ego.spawn.agent_id).board_roll,
            s.first_person_tilt_percent);
        if (subject == render::FirstPersonSubject::k_ego) m_active.roll = m_first.roll;

        // --- ImGui HUD overlays (composited over the world below) ---
        phase.emplace("render.hud");
        if (hud.show_debug_panel) drawPlayerDebugPanel(hud);
        int const ui_w = static_cast<int>(m_ui.width);
        int const ui_h = static_cast<int>(m_ui.height);
        drawProfilePanel(hud, ui_w, ui_h);
        // World-anchored marks first: the debug vectors, nameplates, knowledge markers and flag
        // markers go into the ImGui background draw list before drawHudLayout, so the HUD covers
        // them and every ImGui window covers both. Gated on `!hudOverlaysHidden(hud)` so a modal
        // or an overlay-free picture hides them along with the gameplay HUD. The ego's own
        // nameplate is never drawn: the status box shows the same vitals. A clean picture (a
        // layout with no enabled element, HudState::layout) draws none of them.
        bool const clean_picture = hud.layout != nullptr && !render::hasEnabledElement(*hud.layout);
        bool const overlays_hidden = hudOverlaysHidden(hud);
        if (!clean_picture && !overlays_hidden && playing && s.ego_has_body && s.debug_overlay) {
            render::drawDebugVectors3d(cam, ui_w, ui_h, snapshot,
                                       agentDebugOf(s.agent_debug, snapshot.spawn.agent_id),
                                       hud.layout);
        }
        if (!clean_picture && !overlays_hidden && playing) {
            for (RenderAgent const& agent : s.agents) {
                if (isFollowedSubject(subject, s, agent.state)) continue;
                int const quarters =
                    agent.info.has_value() ? agent.info->quarters : k_info_quarters;
                if (quarters >= k_info_quarters) {
                    render::drawNameplate3d(cam, ui_w, ui_h, agent.state, agent.name.c_str(),
                                            toFColor(agent.colors.player),
                                            toFColor(agent.colors.effect));
                }
                if (agent.info.has_value() && quarters > 0) {
                    render3d::EntityRenderer::CapsuleDims const dims =
                        render::capsuleDimsForSuit(agent.state.spawn.suit_type);
                    Vec3 const feet = toRenderVec3(agent.state.live.body.position);
                    Vec3 const top{feet.x, feet.y,
                                   feet.z + static_cast<double>(dims.cylinder_height_mm) +
                                       2.0 * static_cast<double>(dims.radius_mm)};
                    SDL_FColor effect = toFColor(agent.colors.effect);
                    effect.a = 1.0f;
                    render::drawKnowledgeMarker3d(cam, ui_w, ui_h, feet, top, effect, quarters);
                }
            }
            // World-anchored CAPTURE/RETURN markers, gated like the nameplates above. A bodiless
            // spectator reads as agent 0 on k_spectator_team (flagHighlights' own rules: every
            // off-stand numbered flag and every neutral flag not carried by the viewer gets a
            // marker, never a return one).
            std::uint64_t const flag_viewer_agent_id = s.ego_has_body ? s.ego.spawn.agent_id : 0;
            std::uint8_t const flag_viewer_team =
                s.ego_has_body ? s.ego.spawn.team_id : k_spectator_team;
            std::vector<ui::FlagHighlight> const flag_highlights =
                s.show_flag_markers
                    ? ui::flagHighlights(s.flags, flag_viewer_agent_id, flag_viewer_team)
                    : std::vector<ui::FlagHighlight>{};
            for (ui::FlagHighlight const& highlight : flag_highlights) {
                FlagState const& flag = s.flags[highlight.flag_index];
                FlagPresentation const flag_presentation =
                    sceneFlagPresentationOf(s, highlight.flag_index);
                FlagPose pose;
                if (highlight.at_stand) {
                    pose = flagPoseAt(unbound::Vec3<double>{
                        static_cast<double>(toMillimeters(flag.spawn.stand.x)),
                        static_cast<double>(toMillimeters(flag.spawn.stand.y)),
                        static_cast<double>(toMillimeters(flag.spawn.stand.z))});
                } else if (flag.live.phase == FlagPhase::k_carried) {
                    PlayerState const* holder = findHolder(s, flag.live.holder);
                    if (holder == nullptr) continue;
                    pose =
                        heldFlagPose(*holder, flag, flag_presentation, agentAim(s, *holder).frame,
                                     tickFromNanos(s.pose_ns), agentMotion(s, subject, *holder));
                } else {
                    pose = flagPoseAt(unbound::Vec3<double>{
                        static_cast<double>(toMillimeters(flag.live.position.x)),
                        static_cast<double>(toMillimeters(flag.live.position.y)),
                        static_cast<double>(toMillimeters(flag.live.position.z))});
                }
                SDL_FColor const marker_color =
                    opaqueSdlColor(paletteTeam(palette, flag.spawn.team_id).effect);
                char const* label =
                    highlight.word == ui::FlagHighlightWord::k_capture ? "CAPTURE" : "RETURN";
                render::drawFlagMarker3d(cam, ui_w, ui_h, toVec3(pose.pole_bottom),
                                         toVec3(pose.pole_top), marker_color, label);
            }
            if (s.grapple_aim.has_value() && !s.grapple_aim->orb.has_value() &&
                s.grapple_aim->path_mm.size() >= 2) {
                Vec3d const& end = s.grapple_aim->path_mm.back();
                render::drawGrappleNoAttachMark3d(cam, ui_w, ui_h, Vec3{end.x, end.y, end.z});
            }
        }
        if (!playing) drawOverviewSymbols3d(hud, palette, cam);
        if (!playing) drawSpawnMarkerRings(s, cam);
        if (!playing) drawMapSelectPreviewOverlay(s, cam);
        // The three scene gates drawHudLayout reads (HudState::gameplay_hud/::aim_hud/::world_hud):
        // gameplay_hud/aim_hud are the conditions the status bars/weapons/the speed bar and the
        // crosshair draw under. aim_hud is the crosshair's own gate (the drawAttachIndicator3d
        // condition below), which unlike gameplay_hud needs the ego's own body; crosshair_hud
        // widens it to a first-person follow, where the crosshair shows the followed player's aim.
        // world_hud is the minimap's own gate, wider than gameplay_hud: a free-flying spectator has
        // no body yet still watches the world. `hud` is `const&`, so a local copy carries them in
        // -- see view_state.hpp's HudState for what each one means. All three are additionally
        // ANDed with `!hudOverlaysHidden(hud)`: with a modal window up (settings/loadout/
        // connecting), the gameplay HUD hides under it rather than draw through it, and an
        // overlay-free picture (HudState::overlays_hidden) draws none of it.
        HudState hud_for_layout = hud;
        hud_for_layout.gameplay_hud =
            !overlays_hidden && playing && (s.ego_has_body || s.follow_active);
        render::AimHudGates const aim_gates = render::aimHudGates3d(s, overlays_hidden, playing);
        hud_for_layout.aim_hud = aim_gates.aim_hud;
        hud_for_layout.crosshair_hud = aim_gates.crosshair_hud;
        hud_for_layout.world_hud = !overlays_hidden && playing;
        hud_for_layout.crosshair_offset_y_px =
            hud_for_layout.crosshair_hud && s.crosshair_launch_elevation_rad.has_value()
                ? static_cast<float>(render::crosshairOffsetYPx(*s.crosshair_launch_elevation_rad,
                                                                cam.pitch, cam.vertical_fov,
                                                                static_cast<double>(m_ui.height)))
                : 0.0f;
        hud_for_layout.crosshair_tilted =
            hud_for_layout.crosshair_hud && s.crosshair_launch_elevation_rad.has_value();
        hud_for_layout.crosshair_out_of_reach =
            hud_for_layout.crosshair_tilted && s.crosshair_out_of_reach;
        hud_for_layout.crosshair_reach_drop_px =
            hud_for_layout.crosshair_hud && s.crosshair_max_range_elevation_rad.has_value()
                ? std::optional{static_cast<float>(render::crosshairReachDropPx(
                      s.crosshair_launch_elevation_rad.value_or(cam.pitch),
                      *s.crosshair_max_range_elevation_rad, cam.pitch, cam.vertical_fov,
                      static_cast<double>(m_ui.height)))}
                : std::nullopt;
        hud_for_layout.slice_view = s.view_mode == ViewMode::k_side && !s.follow_active;
        // The minimap heading tick's viewer override (HudState::viewer_heading_yaw_override): the
        // ego's own mouselook yaw while the ego itself is the overview's viewer row (has a body,
        // not following another agent), else the followed agent's replicated view yaw. The FOV
        // rays stay on the ego's own view.
        std::optional<double> const own_heading_yaw =
            (playing && s.ego_has_body && !s.follow_active)
                ? std::optional<double>(s.look_heading_yaw)
                : std::nullopt;
        std::optional<std::uint16_t> const followed_view_yaw =
            (playing && s.follow_active)
                ? std::optional<std::uint16_t>(s.follow_state.live.look.view_yaw)
                : std::nullopt;
        hud_for_layout.viewer_heading_yaw_override =
            render::minimapViewerHeadingYaw(own_heading_yaw, followed_view_yaw);
        hud_for_layout.viewer_fov_deg =
            (own_heading_yaw.has_value() && s.view_mode != ViewMode::k_side && !s.fly_active)
                ? std::optional<double>(fov_deg)
                : std::nullopt;
        drawHudLayout(hud_for_layout, palette, m_ui.width, m_ui.height);

        if (!overlays_hidden && s.view_mode != ViewMode::k_side && playing && s.ego_has_body &&
            !s.fly_active) {
            render::drawAttachIndicator3d(cam, ui_w, ui_h, s.ego_attach_face);
        }
        float const hit_marker_x =
            s.view_mode == ViewMode::k_side ? s.mouse_x / m_ui.scale : m_ui.width * 0.5f;
        float const hit_marker_y =
            s.view_mode == ViewMode::k_side ? s.mouse_y / m_ui.scale : m_ui.height * 0.5f;
        if (s.show_predicted_hit_marker) render::drawPredictedHitMarker(hit_marker_x, hit_marker_y);
        if (s.show_hit_marker) {
            render::drawHitMarker(hit_marker_x, hit_marker_y,
                                  render::hitMarkerColor(s.hit_marker_blocked));
        }
        if (s.show_scoreboard)
            render::drawScoreboard(s.scoreboard, s.match.mode, palette, ui_w, ui_h);

        phase.emplace("render.imgui");
        ImGui::Render();

        // --- World submission + GPU pass ---
        phase.emplace("render.world");
        drawWorld(s, palette, cam, playing, map_select, subject, ego_pos, player_color,
                  player_armor_color, player_effect_color);
        phase.reset();
        pruneBodyMotionHold(m_body_motion_hold);
        pruneArmFollowHold(m_arm_follow_hold);
        pruneHandFollowHold(m_hand_follow_hold);
        pruneThrusterAimHold(m_thruster_aim_hold);
    }

   private:
    /// \brief Resolves this frame's body motion of every drawn suit into `m_body_motion_hold`: when
    ///   `s.body_motion`, `resolveBodyMotion` at `s.pose_ns` once for the ego (when
    ///   `s.ego_has_body`, with `egoAim(s)`) and once for every `s.agents` entry (with `agentAim`),
    ///   each with `LegSwingInput{steeredJetDirection(state, constraint),
    ///   render::landingApproach(state, *m_map)}`, `constraint` being `clampedTo(*s.aim_clamp)`
    ///   when `s.aim_clamp` is set and `freeHeading()` otherwise (the thruster pre-aim's steering);
    ///   otherwise the hold is emptied, so `motionOf` gives every suit the zero motion. First, for
    ///   the same suits whatever `s.body_motion`, the frame's ski disc (`resolveSkiDish` over
    ///   `m_ski_dish_hold` at `s.pose_ns`) goes to `m_ski_dish_draws`, so the board's lift is known
    ///   before any suit is posed. Without `s.body_motion` the feet cannot follow a lift, so every
    ///   stored disc is lowered back by its `lift_mm` and its `lift_mm` set to 0 (the lens keeps
    ///   its top at the feet; the fitted radii stay). Also whatever `s.body_motion`, each of those
    ///   suits' drawn step dip (`drawnStepDip` of `stepDipAt` of its presentation at
    ///   `s.pose_ns`) goes to `m_step_dips`, cleared first.
    /// \pre `drawFrame` has refreshed `m_ego_look_aim` for `s`.
    /// \todo ISSUE 26-07-19-03 Fix ski dish geometry and terrain lift
    void resolveBodyMotions(FrameScene const& s) {
        m_ski_dish_draws.clear();
        m_step_dips.clear();
        unbound::TickPoint const dish_tick = unbound::tickFromNanos(s.pose_ns);
        if (s.ego_has_body) {
            m_ski_dish_draws[s.ego.spawn.agent_id] = render::resolveSkiDish(
                m_ski_dish_hold, s.ego, *m_map, dish_tick, s.ego_presentation);
            m_step_dips[s.ego.spawn.agent_id] = render::drawnStepDip(
                s.ego.spawn.suit_type, stepDipAt(s.ego_presentation, dish_tick));
        }
        for (RenderAgent const& agent : s.agents) {
            m_ski_dish_draws[agent.state.spawn.agent_id] = render::resolveSkiDish(
                m_ski_dish_hold, agent.state, *m_map, dish_tick, agent.presentation);
            m_step_dips[agent.state.spawn.agent_id] = render::drawnStepDip(
                agent.state.spawn.suit_type, stepDipAt(agent.presentation, dish_tick));
        }
        if (!s.body_motion) {
            for (auto& [agent_id, draw] : m_ski_dish_draws) {
                if (!draw.has_value()) continue;
                draw->pose.bottom_mm.z -= draw->lift_mm;
                draw->lift_mm = 0.0;
            }
            m_body_motion_hold.clear();
            return;
        }
        unbound::MovementConstraint const steer_constraint =
            s.aim_clamp ? unbound::clampedTo(*s.aim_clamp) : unbound::freeHeading();
        auto const leg_swing = [&](unbound::PlayerState const& state) {
            return unbound::LegSwingInput{
                .steer = unbound::steeredJetDirection(state, steer_constraint),
                .near_surface = render::landingApproach(state, *m_map)};
        };
        if (s.ego_has_body) {
            static_cast<void>(resolveBodyMotion(m_body_motion_hold, s.ego, egoAim(s), s.pose_ns,
                                                s.ego_presentation, leg_swing(s.ego)));
        }
        for (RenderAgent const& agent : s.agents) {
            static_cast<void>(resolveBodyMotion(m_body_motion_hold, agent.state,
                                                agentAim(s, agent.state), s.pose_ns,
                                                agent.presentation, leg_swing(agent.state)));
        }
    }

    /// \brief Resolves this frame's drawn utility arm of every drawn suit into `m_arm_follow_hold`
    ///   (whatever `s.body_motion`): `resolveArmFollow` at `s.pose_ns` once for the ego (when
    ///   `s.ego_has_body`, with `egoAim(s)` and `egoMotion(s, subject)`) and once for every
    ///   `s.agents` entry (with `agentAim` and `subjectMotion(s, subject, ·)`), with `s.flags` and
    ///   `s.flag_presentation`.
    /// \pre `resolveBodyMotions(s)` ran this frame.
    void resolveArmFollows(FrameScene const& s, render::FirstPersonSubject subject) {
        unbound::TickPoint const now = unbound::tickFromNanos(s.pose_ns);
        if (s.ego_has_body) {
            static_cast<void>(resolveArmFollow(m_arm_follow_hold, s.ego, egoAim(s), now, s.flags,
                                               egoMotion(s, subject), s.ego_presentation,
                                               s.flag_presentation, s.pose_ns));
        }
        for (RenderAgent const& agent : s.agents) {
            static_cast<void>(resolveArmFollow(m_arm_follow_hold, agent.state,
                                               agentAim(s, agent.state), now, s.flags,
                                               subjectMotion(s, subject, agent.state),
                                               agent.presentation, s.flag_presentation, s.pose_ns));
        }
    }

    /// \brief Resolves this frame's drawn hands of every drawn suit into `m_hand_follow_hold`
    ///   (whatever `s.body_motion`): `resolveHandFollow` at `s.pose_ns` once for the ego (when
    ///   `s.ego_has_body`, with `egoAim(s)` and `egoMotion(s, subject)`) and once for every
    ///   `s.agents` entry (with `agentAim` and `subjectMotion(s, subject, ·)`), the same suits,
    ///   aims and motions as `resolveArmFollows`.
    /// \pre `resolveBodyMotions(s)` ran this frame.
    void resolveHandFollows(FrameScene const& s, render::FirstPersonSubject subject) {
        unbound::TickPoint const now = unbound::tickFromNanos(s.pose_ns);
        if (s.ego_has_body) {
            static_cast<void>(resolveHandFollow(m_hand_follow_hold, s.ego, egoAim(s), now,
                                                egoMotion(s, subject), s.ego_presentation,
                                                s.pose_ns));
        }
        for (RenderAgent const& agent : s.agents) {
            static_cast<void>(resolveHandFollow(
                m_hand_follow_hold, agent.state, agentAim(s, agent.state), now,
                subjectMotion(s, subject, agent.state), agent.presentation, s.pose_ns));
        }
    }

    /// \brief Feeds the firing pods of `poses` (pod index and drawn centre, `firing` only) to the
    ///   jet trails as agent `agent_id`'s observation this frame, in effect colour `effect`, then
    ///   appends to `m_local_lights` the `thrusterLight` of the centres of those pods in `effect`
    ///   with dash flash `dash` (nothing when no pod fires).
    void observeThrusters(std::uint64_t agent_id, SDL_FColor effect,
                          render::ThrusterPodPoses const& poses, bool dash) {
        std::array<render::JetPodSample, unbound::k_max_thrusters> samples{};
        std::array<Vec3d, unbound::k_max_thrusters> centres{};
        std::size_t firing = 0;
        for (std::size_t i = 0; i < poses.count; ++i) {
            if (!poses.pods[i].firing) continue;
            samples[firing] = {i, poses.pods[i].center_mm};
            auto const& c = poses.pods[i].center_mm;
            centres[firing] = Vec3d{c.x, c.y, c.z};
            ++firing;
        }
        render::observeJetPods(m_jet_trails, agent_id, effect,
                               std::span<render::JetPodSample const>(samples).first(firing));
        if (std::optional<render::LocalLight> const light =
                render::thrusterLight(std::span<Vec3d const>(centres).first(firing),
                                      {effect.r, effect.g, effect.b}, dash)) {
            m_local_lights.push_back(*light);
        }
    }

    /// \brief The jet trail observation of an agent whose thrusters are not drawn this frame
    ///   (culled, or the first-person self, ego or followed agent, without body effects):
    ///   nothing unless `thrusterDemand(state, presentation, {0, 0, 1}, constraint).lit`, else
    ///   `observeThrusters` of `drawnThrusterPodPoses` with the arguments `addThrusters` would take
    ///   (`constraint` included) and the dash flash at `now`. So an agent that does not jet costs
    ///   no pose.
    void observeUndrawnThrusters(PlayerState const& state, Gender gender,
                                 AgentPresentation const& presentation, WeaponAim const& aim,
                                 BodyMotion const& motion, SDL_FColor effect, std::int64_t pose_ns,
                                 unbound::TickPoint now,
                                 unbound::MovementConstraint const& constraint) {
        if (!render::thrusterDemand(state, presentation, {0.0, 0.0, 1.0}, constraint).lit) return;
        observeThrusters(state.spawn.agent_id, effect,
                         render::drawnThrusterPodPoses(state, presentation, aim, motion,
                                                       meshesFor(state, gender),
                                                       m_thruster_aim_hold, pose_ns, constraint),
                         unbound::dashFlashActive(presentation, now));
    }

    /// \brief The mesh table `state` is drawn with: the one of `factionOfTeam` of its team, from
    ///   the female tables when `gender` is `k_female`, else from the male ones.
    [[nodiscard]] render::SuitMeshTable const& meshesFor(PlayerState const& state,
                                                         Gender gender) const {
        return (
            gender == Gender::k_female
                ? m_female_suit_meshes
                : m_suit_meshes)[render::factionIndex(render::factionOfTeam(state.spawn.team_id))];
    }

    /// \brief Advances the debris to this frame and draws its pieces.
    /// \detail Debris is active when `s.death_debris` and `s.suit_model` is `k_body` or `k_mesh`.
    ///   Then the suits of this frame (the ego when `s.ego_has_body`, with `ego_aim` and the ego
    ///   colours; every `s.agents` entry with the aim and the resolved player, team and effect
    ///   colours it is drawn with; each with `motionOf`) go with `s.explosions`, `s.pose_ns` and
    ///   `s.round_epoch` to `m_debris_worker->update` (created on first need with settings
    ///   {"debris", no retention limit, no warm-up, k_main_frame_budget_ns}; `m_debris` cleared)
    ///   when `!s.debris_synchronous`, or to `updateDebrisField` on `m_debris` (the worker joined
    ///   and dropped) when `s.debris_synchronous`; then `addDebris` draws the pieces with
    ///   `s.suit_model` and each piece's faction's table of its gender, suit-lit
    ///   (`beginSuitLighting`) and flat again afterwards. Inactive: the worker is joined and
    ///   dropped and the field cleared, so switching back on spawns nothing for the suits standing
    ///   then.
    void updateDebris(FrameScene const& s, WeaponAim const& ego_aim, SDL_FColor ego_color,
                      SDL_FColor ego_armor_color, SDL_FColor ego_effect_color) {
        if (!s.death_debris || s.suit_model == render::SuitModel::k_capsule) {
            m_debris_worker.reset();
            render::clearDebrisField(m_debris);
            return;
        }
        auto const to_render = [](SDL_FColor c) { return RenderColor{c.r, c.g, c.b, c.a}; };
        std::vector<render::DebrisSuit> suits;
        suits.reserve(s.agents.size() + 1);
        if (s.ego_has_body) {
            suits.push_back(render::DebrisSuit{.state = s.ego,
                                               .presentation = s.ego_presentation,
                                               .aim = ego_aim,
                                               .motion = motionOf(s.ego.spawn.agent_id),
                                               .body_color = to_render(ego_color),
                                               .armor_color = to_render(ego_armor_color),
                                               .effect_color = to_render(ego_effect_color),
                                               .gender = s.ego_gender});
        }
        for (RenderAgent const& agent : s.agents) {
            suits.push_back(render::DebrisSuit{
                .state = agent.state,
                .presentation = agent.presentation,
                .aim = withBallisticTilt(s, agent.state, weaponAimOf(agent.state, s.aim_clamp)),
                .motion = motionOf(agent.state.spawn.agent_id),
                .body_color = agent.colors.player,
                .armor_color = agent.colors.team,
                .effect_color = agent.colors.effect,
                .gender = agent.gender});
        }
        std::vector<render::DebrisPiece> const* pieces = &m_debris.pieces;
        if (s.debris_synchronous) {
            m_debris_worker.reset();
            render::updateDebrisField(m_debris, suits, s.explosions, *m_map, s.pose_ns,
                                      s.round_epoch);
        } else {
            if (!m_debris_worker.has_value()) {
                render::clearDebrisField(m_debris);
                m_debris_worker.emplace(
                    *m_map, profile::ThreadProfileSettings{"debris", std::nullopt, 0,
                                                           profile::k_main_frame_budget_ns});
            }
            pieces = &m_debris_worker->update(suits, s.explosions, s.pose_ns, s.round_epoch);
        }
        beginSuitLighting(s.suit_model);
        render::addDebris(*m_entity, *pieces, s.pose_ns, s.suit_model, m_suit_meshes,
                          m_female_suit_meshes);
        endSuitLighting();
    }

    /// \brief The motion `agent_id`'s suit is drawn with this frame: `heldBodyMotion` of
    ///   `m_body_motion_hold` (the zero motion when it has no entry, as always with
    ///   `s.body_motion` off), with `foot_lift` set to `lift_mm` of the agent's disc in
    ///   `m_ski_dish_draws` when it has a hold entry and a disc (otherwise 0), with its drawn step
    ///   dip in `m_step_dips` added to `drop` under the same hold-entry gate, and with
    ///   `utility_arm` set to `heldArmFollow(m_arm_follow_hold, agent_id)` (unset while the drawn
    ///   arm is on its authored pose), and with `hand_follow` set to
    ///   `heldHandFollow(m_hand_follow_hold, agent_id)` (unset while both drawn hands are on their
    ///   authored targets or not followed).
    [[nodiscard]] BodyMotion motionOf(std::uint64_t agent_id) const {
        BodyMotion motion = heldBodyMotion(m_body_motion_hold, agent_id);
        if (std::optional<std::array<unbound::Vec3<double>, 3>> const arm =
                heldArmFollow(m_arm_follow_hold, agent_id)) {
            motion.utility_arm = UtilityArmDirections{*arm};
        }
        motion.hand_follow = heldHandFollow(m_hand_follow_hold, agent_id);
        if (m_body_motion_hold.contains(agent_id)) {
            std::optional<render::SkiDishDraw> const draw = skiDishDrawOf(agent_id);
            if (draw.has_value()) motion.foot_lift = Length{draw->lift_mm * mm};
            if (auto const dip = m_step_dips.find(agent_id); dip != m_step_dips.end()) {
                motion.drop += dip->second;
            }
        }
        return motion;
    }

    /// \brief The motion `agent` is drawn with this frame: `motionOf(agent.agent_id)`, and when
    ///   `agent` is the first-person self (`subject` k_ego and `agent` is `s.ego`, or k_followed
    ///   and `agent` is `s.follow_state`'s) with `s.body_motion` on, that with its look fields
    ///   replaced by `applyLookPose(·, s.look_view_pitch)`: the pitch the first-person camera is
    ///   built from this frame, unsmoothed, so the first-person arms and guns never lag the
    ///   camera. Every other suit keeps the smoothed motion.
    [[nodiscard]] BodyMotion subjectMotion(FrameScene const& s, render::FirstPersonSubject subject,
                                           PlayerState const& agent) const {
        BodyMotion const motion = motionOf(agent.spawn.agent_id);
        if (!s.body_motion) return motion;
        bool const is_subject = (subject == render::FirstPersonSubject::k_ego &&
                                 agent.spawn.agent_id == s.ego.spawn.agent_id) ||
                                (subject == render::FirstPersonSubject::k_followed &&
                                 agent.spawn.agent_id == s.follow_state.spawn.agent_id);
        if (!is_subject) return motion;
        return applyLookPose(motion, s.look_view_pitch);
    }

    /// \brief The motion the ego is drawn with this frame: `subjectMotion(s, subject, s.ego)`, so
    ///   the unsmoothed look pose only while the ego is the first-person subject (not in third
    ///   person, chase, side or under a camera override).
    [[nodiscard]] BodyMotion egoMotion(FrameScene const& s,
                                       render::FirstPersonSubject subject) const {
        return subjectMotion(s, subject, s.ego);
    }

    /// \brief `agent_id`'s ski disc of this frame (`m_ski_dish_draws`), or nullopt.
    [[nodiscard]] std::optional<render::SkiDishDraw> skiDishDrawOf(std::uint64_t agent_id) const {
        auto const it = m_ski_dish_draws.find(agent_id);
        if (it == m_ski_dish_draws.end()) return std::nullopt;
        return it->second;
    }

    /// \brief Where `state`'s ski disc stands when its body leans: the origin and `up` of
    ///   `bodySoleFrame(state, aim.frame, motion)` when `s.body_motion` and
    ///   `state.live.body.ski_locked`, else nullopt (the disc keeps its cushion pose).
    [[nodiscard]] static std::optional<render::SkiDiscLean> skiDiscLeanOf(
        FrameScene const& s, PlayerState const& state, WeaponAim const& aim,
        BodyMotion const& motion) {
        if (!s.body_motion || !state.live.body.ski_locked) return std::nullopt;
        BoneFrame const sole = bodySoleFrame(state, aim.frame, motion);
        return render::SkiDiscLean{.sole_mm = Vec3d{sole.origin.x.numerical_value_in(mm),
                                                    sole.origin.y.numerical_value_in(mm),
                                                    sole.origin.z.numerical_value_in(mm)},
                                   .up = Vec3d{sole.up.x, sole.up.y, sole.up.z}};
    }

    /// \brief The ego's aim this frame. Side view: `weaponAim` of `s.ego` toward
    ///   `s.ego_aim_point`, else `m_ego_look_aim` (the cursor's point on the slice plane picked on
    ///   this frame's side camera, `egoLookAim`), rounded to whole mm, with the view angles'
    ///   direction (their slice-direction placeholder). First and third person:
    ///   `weaponAimForLook(s.ego, roundedAimPoint(p), s.look_heading_yaw, s.look_view_pitch,
    ///   s.aim_clamp)` with `p` = `s.ego_aim_point`, else `m_ego_look_aim` -- the crosshair point
    ///   picked on this frame's camera, which sits at this frame's blended eye, so the drawn gun
    ///   and arms stay still relative to the camera. `m_last_aim` would lag one frame behind the
    ///   eye and the look. The first- and third-person aim then goes through `withBallisticTilt`
    ///   with `stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch)`, the same eye and
    ///   look the aim's frame is measured from.
    /// \pre `drawFrame` has refreshed `m_ego_look_aim` for `s`.
    [[nodiscard]] WeaponAim egoAim(FrameScene const& s) const {
        if (s.view_mode == ViewMode::k_side) {
            return weaponAim(s.ego, roundedAimPoint(s.ego_aim_point.value_or(m_ego_look_aim)),
                             aimDirFromViewAngles(s.ego), s.aim_clamp);
        }
        return withBallisticTilt(
            s, stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch),
            weaponAimForLook(s.ego, roundedAimPoint(s.ego_aim_point.value_or(m_ego_look_aim)),
                             s.look_heading_yaw, s.look_view_pitch, s.aim_clamp));
    }

    /// \brief `aim` with `launch_frame` set by `withLaunchFrame(aim, look_state, T, s.aim_clamp)`
    ///   for the first entry of `s.ballistic_tilts` whose `agent_id` is `look_state`'s, `T`
    ///   `ballisticTiltDrawnAimPointMm(tilt, look_state.live.body.position)` (the drawn sub-tick
    ///   blend) rounded to whole mm (`roundedAimPoint`); `aim` unchanged when it has
    ///   none. `frame` and `target` are kept, so only the large carrier's gun, its muzzle and its
    ///   arm's elbow tilt onto the launch.
    [[nodiscard]] static WeaponAim withBallisticTilt(FrameScene const& s,
                                                     PlayerState const& look_state, WeaponAim aim) {
        for (BallisticTilt const& tilt : s.ballistic_tilts) {
            if (tilt.agent_id != look_state.spawn.agent_id) continue;
            unbound::Vec3<Length> const feet = toLength(look_state.live.body.position);
            Vec3d const drawn_feet_mm{feet.x.numerical_value_in(mm), feet.y.numerical_value_in(mm),
                                      feet.z.numerical_value_in(mm)};
            return withLaunchFrame(
                aim, look_state, roundedAimPoint(ballisticTiltDrawnAimPointMm(tilt, drawn_feet_mm)),
                s.aim_clamp);
        }
        return aim;
    }

    /// \brief The world point (mm) under the centre crosshair of `look`: the first terrain hit of
    ///   its centre ray within `render::k_third_aim_max_distance_mm`, else the point that far
    ///   along the ray.
    /// \detail A call whose centre ray equals the previous call's exactly (origin and direction,
    ///   on the same map) returns the previous result without marching again, so
    ///   `aimWorldPosition` and `drawFrame` on an unchanged camera share one march.
    [[nodiscard]] Vec3d crosshairPick(Camera3D const& look) const {
        double const w = static_cast<double>(m_width);
        double const h = static_cast<double>(m_height);
        render3d::Ray const ray = render3d::screenRay(look, w * 0.5, h * 0.5, w, h);
        if (m_crosshair_pick_memo.has_value() && sameRay(m_crosshair_pick_memo->ray, ray)) {
            return m_crosshair_pick_memo->point;
        }
        Vec3 const aim =
            render3d::heightfieldHitOrFarPoint(ray, *m_map, render::k_third_aim_max_distance_mm,
                                               render::k_third_aim_step_mm, m_pick_ground_top_mm);
        Vec3d const point{aim.x, aim.y, aim.z};
        m_crosshair_pick_memo = CrosshairPickMemo{.ray = ray, .point = point};
        return point;
    }

    /// \brief Whether `a` and `b` have exactly the same origin and direction.
    [[nodiscard]] static bool sameRay(render3d::Ray const& a, render3d::Ray const& b) {
        return a.origin.x == b.origin.x && a.origin.y == b.origin.y && a.origin.z == b.origin.z &&
               a.direction.x == b.direction.x && a.direction.y == b.direction.y &&
               a.direction.z == b.direction.z;
    }

    /// \brief The point the ego's drawn aim looks at this frame when `s.ego_aim_point` is unset
    ///   (`m_ego_look_aim`). First and third person with a body: `crosshairPick` on this frame's
    ///   first- or third-person camera. Side view: the ray through (`s.mouse_x`, `s.mouse_y`) on
    ///   this frame's active side camera (`m_override` when `s.fly_active`, else `m_chase`)
    ///   crossing the vertical slice plane of `s.slice`, the same pick `aimWorldPosition` makes on
    ///   last frame's camera. `m_last_aim` when the side ray misses the plane, when
    ///   `s.ego_aim_point` is set, or when the ego has no body.
    /// \pre `drawFrame` has updated this frame's chase, first-person, third-person and override
    ///   cameras, their field of view included.
    [[nodiscard]] Vec3d egoLookAim(FrameScene const& s) const {
        if (s.ego_aim_point.has_value() || !s.ego_has_body) return m_last_aim;
        if (s.view_mode != ViewMode::k_side) {
            return crosshairPick(s.view_mode == ViewMode::k_first ? m_first : m_third);
        }
        Camera3D const& side_cam = s.fly_active ? m_override : m_chase;
        render3d::Ray const ray =
            render3d::screenRay(side_cam, s.mouse_x, s.mouse_y, static_cast<double>(m_width),
                                static_cast<double>(m_height));
        render3d::PlaneHit const hit = render3d::intersectRayWithVerticalPlane(
            ray, {s.slice.origin.x, s.slice.origin.y, s.slice.origin.z},
            {s.slice.direction.x, s.slice.direction.y, s.slice.direction.z});
        return hit.hit ? Vec3d{hit.point.x, hit.point.y, hit.point.z} : m_last_aim;
    }

    /// \brief The motion `agent` is drawn with: `egoMotion(s, subject)` when it is the ego with a
    ///   body, `subjectMotion(s, subject, agent)` for every other agent (the unsmoothed look pose
    ///   only for the agent followed in first person). Pairs with `agentAim`.
    [[nodiscard]] BodyMotion agentMotion(FrameScene const& s, render::FirstPersonSubject subject,
                                         PlayerState const& agent) const {
        if (s.ego_has_body && agent.spawn.agent_id == s.ego.spawn.agent_id) {
            return egoMotion(s, subject);
        }
        return subjectMotion(s, subject, agent);
    }

    /// \brief The aim `agent` is drawn with: `egoAim(s)` when it is the ego with a body,
    ///   `weaponAimOf(agent, s.aim_clamp)` (its replicated look) for every other agent, tilted by
    ///   `withBallisticTilt`.
    [[nodiscard]] WeaponAim agentAim(FrameScene const& s, PlayerState const& agent) const {
        if (s.ego_has_body && agent.spawn.agent_id == s.ego.spawn.agent_id) return egoAim(s);
        return withBallisticTilt(s, agent, weaponAimOf(agent, s.aim_clamp));
    }

    /// \brief Whether `agent` is the agent a spectator camera follows in first person this frame
    ///   (`subject` is k_followed and `agent` is `s.follow_state`'s): the camera sits inside its
    ///   head, so it draws only its first-person self and gets no nameplate.
    [[nodiscard]] static bool isFollowedSubject(render::FirstPersonSubject subject,
                                                FrameScene const& s, PlayerState const& agent) {
        return subject == render::FirstPersonSubject::k_followed &&
               agent.spawn.agent_id == s.follow_state.spawn.agent_id;
    }

    /// \brief Whether `camera_mm` lies inside `agent`'s capsule as render::cameraInsideSuit
    ///   counts it, so its body mesh, shield and overcharge shells and thruster hardware are
    ///   skipped (its thruster flames still draw).
    [[nodiscard]] static bool cameraInsideAgent(render3d::Vec3 const& camera_mm,
                                                PlayerState const& agent) {
        suit::SuitDescription const& stats = suit::describe(agent.spawn.suit_type);
        return render::cameraInsideSuit(camera_mm, toRenderVec3(agent.live.body.position),
                                        toMillimetersF64(stats.radius),
                                        toMillimetersF64(stats.height));
    }

    [[nodiscard]] Vec3d clampToMap(Vec3d p) const {
        double const half_w = m_map->width_m * 1000.0 / 2.0;
        double const half_d = m_map->depth_m * 1000.0 / 2.0;
        p.x = std::clamp(p.x, -half_w, half_w);
        p.y = std::clamp(p.y, -half_d, half_d);
        return p;
    }

    /// \brief Advances the projectile trail histories to `s`: clears them on a new round epoch,
    ///   appends one sample per live non-flag, non-beam projectile once per new snapshot tick,
    ///   merges non-beam ended rounds, then drops samples older than
    ///   `k_trail_history_retention_ns`. Beam-kind rounds keep no history: `drawBeamTrail` draws
    ///   them each frame from `roundBeams`.
    void updateTrails(FrameScene const& s) {
        if (s.round_epoch != m_round_epoch) {
            m_projectile_trails.clear();
            render::clearJetTrails(m_jet_trails);
            m_round_epoch = s.round_epoch;
        }
        if (s.snapshot_ns != m_last_projectile_trail_tick_ns) {
            for (ProjectileState const& p : s.projectiles) {
                if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
                if (isBeamTrailProjectile(projectileBody(p))) continue;
                auto& trail = m_projectile_trails[p.spawn.id];
                if (trail.empty()) seedTrail(p, s.snapshot_ns);
                trail.push_back(
                    TrailEntry{s.snapshot_ns, toTrailVec3i(p.live.position), p.spawn.weapon,
                               static_cast<float>(outOfMapFade(p, tickFromNanos(s.snapshot_ns))),
                               p.spawn.owner, p.spawn.owner_team});
            }
            for (EndedRound const& r : s.ended_rounds) {
                if (isBeamTrailProjectile(weapon::projectile(r.weapon))) continue;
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
    }

    /// \brief Seeds a just-first-seen projectile's (empty) trail so its streak always starts at
    ///   the true muzzle rather than only from the tick a viewer first draws it.
    /// \detail `p.live.prev_position` is the round's own pre-step position for whichever tick this
    ///   is the first one rendered on -- exactly the muzzle for a freshly-fired LOCAL round
    ///   (spawnFiredProjectile/spawnThrownProjectile place a round AT the muzzle, then step()
    ///   advances it the same tick; the protector turret's own rounds work the same way), and the
    ///   best available anchor for a round that already arrived mid-flight (a remote shooter's fire
    ///   event, delayed by RTT) -- so it is always pushed, unconditionally. For the mid-flight
    ///   case, back-extrapolating along the round's own (constant) velocity additionally fills in
    ///   the ticks between the true muzzle and this first rendered tick, up to this kind's own
    ///   trailWindowNsForProjectile, so the streak's fade-in still reads as continuous instead of
    ///   snapping in from `prev_position`.
    // ISSUE 26-11-05-03 the trail starts partway along the drawn barrel, not at its tip
    void seedTrail(ProjectileState const& p, std::int64_t now_ns) {
        std::int64_t const age_ns = now_ns - toNanos(p.spawn.spawn_timestamp);
        std::int64_t const window_ns = trailWindowNsForProjectile(projectileBody(p));
        int const seed_ticks =
            std::clamp(static_cast<int>(std::min(age_ns, window_ns) / k_physics_tick_ns), 0, 50);

        Vec3i const prev = toTrailVec3i(p.live.prev_position);
        double const vx = static_cast<double>(p.live.velocity.x.numerical_value_in(mm / s));
        double const vy = static_cast<double>(p.live.velocity.y.numerical_value_in(mm / s));
        double const vz = static_cast<double>(p.live.velocity.z.numerical_value_in(mm / s));
        double const tick_s = static_cast<double>(k_physics_tick_ns) / 1e9;

        auto& trail = m_projectile_trails[p.spawn.id];
        for (int i = seed_ticks; i >= 1; --i) {
            double const back_s = static_cast<double>(i) * tick_s;
            trail.push_back(
                TrailEntry{now_ns - (i + 1) * k_physics_tick_ns,
                           Vec3i{prev.x - static_cast<Millimeters>(std::llround(vx * back_s)),
                                 prev.y - static_cast<Millimeters>(std::llround(vy * back_s)),
                                 prev.z - static_cast<Millimeters>(std::llround(vz * back_s))},
                           p.spawn.weapon});
        }
        trail.push_back(TrailEntry{now_ns - k_physics_tick_ns, prev, p.spawn.weapon});
    }

    // `p`'s plan point on the surface a spawn there stands on (spawnSurfaceHeight), lifted by
    // the map preview's marker offset.
    [[nodiscard]] Vec3 groundLift(Vec3d const& p) const {
        double const surface_mm =
            toMillimetersF64(spawnSurfaceHeight(*m_map, milliMetersF64(p.x), milliMetersF64(p.y)));
        return Vec3{p.x, p.y, surface_mm + render::k_map_preview_z_offset_mm};
    }

    void drawSpawnMarkerRings(FrameScene const& s, Camera3D const& cam) {
        for (SpawnMarker const& m : s.spawn_markers) {
            render::drawSpawnMarker3d(cam, static_cast<int>(m_ui.width),
                                      static_cast<int>(m_ui.height), groundLift(m.origin),
                                      Vec3{m.direction.x, m.direction.y, m.direction.z},
                                      render::k_map_marker_radius_mm, toColorU8(m.fill),
                                      toColorU8(m.ring), m.name.c_str());
            if (m.exclusion_radius_mm > 0.0) drawSpawnExclusionRing(m, cam);
        }
    }

    // A thin unfilled circle of `m.exclusion_radius_mm` world radius around `m.origin`, so a
    // same-side reservation nearby (rules/spawn_select.hpp's sameSide) is never a surprise.
    // Assumes `cam` is the fixed orthographic top-down map camera (m_map_camera): the single
    // world-right offset measured below gives the true on-screen radius only because that view
    // has no perspective foreshortening -- a tilted/perspective camera would need the ellipse a
    // ground-plane circle actually projects to, not one radius.
    void drawSpawnExclusionRing(SpawnMarker const& m, Camera3D const& cam) {
        Vec3 const origin = groundLift(m.origin);
        render3d::ScreenPoint const origin_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_ui.width), static_cast<double>(m_ui.height), origin);
        if (origin_sp.behind) return;
        render3d::CameraBasis const basis = render3d::cameraBasis(cam);
        Vec3 const edge = origin + basis.right * m.exclusion_radius_mm;
        render3d::ScreenPoint const edge_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_ui.width), static_cast<double>(m_ui.height), edge);
        if (edge_sp.behind) return;
        double const dx = edge_sp.x - origin_sp.x;
        double const dy = edge_sp.y - origin_sp.y;
        float const radius_px = static_cast<float>(std::sqrt(dx * dx + dy * dy));
        SDL_Color const ring = toColorU8(m.ring);
        ImU32 const ring_col = IM_COL32(
            ring.r, ring.g, ring.b, static_cast<int>(render::k_spawn_ghost_sphere_alpha * 255.0f));
        ImGui::GetBackgroundDrawList()->AddCircle(
            ImVec2(static_cast<float>(origin_sp.x), static_cast<float>(origin_sp.y)), radius_px,
            ring_col);
    }

    // Live spawn-pick preview during the two-click birds-eye direction choice:
    // screen-space (ImGui foreground draw list, drawn after the whole GPU pass)
    // so an upper terrain slab on a multi-layer map can never bury it -- the
    // same depth-test-exempt reasoning that already covers the zone overlay
    // (spawn_zone_renderer.cpp's "no depth test/write" pipeline), applied here
    // to the marker instead of the paint.
    // ISSUE 26-09-21-02 Fix 3D picker zone fill and visual taste leftovers
    void drawMapSelectPreviewOverlay(FrameScene const& s, Camera3D const& cam) {
        if (!s.have_live_pick) return;
        Vec3 const origin = groundLift(s.live_pick_point);
        render3d::ScreenPoint const origin_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_ui.width), static_cast<double>(m_ui.height), origin);
        if (origin_sp.behind) return;

        // On-screen marker radius: project a point one world-radius to the
        // camera's right and measure the pixel gap (same technique as
        // drawSpawnMarker3d, hud_overlays.cpp). The map-select camera is a
        // fixed orthographic top-down view, so this one measurement holds for
        // the heading arrow below too.
        render3d::CameraBasis const basis = render3d::cameraBasis(cam);
        Vec3 const edge = origin + basis.right * render::k_map_marker_radius_mm;
        render3d::ScreenPoint const edge_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_ui.width), static_cast<double>(m_ui.height), edge);
        float marker_radius_px = render::k_spawn_marker_min_radius_px;
        if (!edge_sp.behind) {
            double const dx = edge_sp.x - origin_sp.x;
            double const dy = edge_sp.y - origin_sp.y;
            marker_radius_px = static_cast<float>(std::sqrt(dx * dx + dy * dy));
        }

        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();
        auto const im_color = [](SDL_FColor c) {
            return IM_COL32(static_cast<int>(c.r * 255.0f), static_cast<int>(c.g * 255.0f),
                            static_cast<int>(c.b * 255.0f), static_cast<int>(c.a * 255.0f));
        };
        draw_list->AddCircleFilled(
            ImVec2(static_cast<float>(origin_sp.x), static_cast<float>(origin_sp.y)),
            marker_radius_px, im_color(render::k_map_spawn_marker_color));

        std::optional<Vec3d> const cursor = pickSpawnWorld(s.mouse_x, s.mouse_y);
        if (!cursor) return;
        render3d::ScreenPoint const cursor_sp = render3d::worldToScreen(
            cam, static_cast<double>(m_ui.width), static_cast<double>(m_ui.height),
            groundLift(Vec3d{cursor->x, cursor->y, 0.0}));
        if (cursor_sp.behind) return;
        render::drawSpawnDragArrow(static_cast<float>(origin_sp.x), static_cast<float>(origin_sp.y),
                                   static_cast<float>(cursor_sp.x), static_cast<float>(cursor_sp.y),
                                   marker_radius_px);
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
    // there -- `view.pixels_per_mm` left at its default 0 -- never contributes).
    void drawOverviewSymbols3d(HudState const& hud_state, ColorPalette const& palette,
                               Camera3D const& cam) {
        if (hud_state.overview == nullptr) return;
        OverviewFrame const& frame = *hud_state.overview;
        ImDrawList* draw_list = ImGui::GetBackgroundDrawList();

        render::OverviewView scale_view;
        scale_view.width = m_ui.width;
        scale_view.height = m_ui.height;
        float const scale = render::overviewSymbolScale(scale_view);

        render3d::CameraBasis const basis = render3d::cameraBasis(cam);
        auto const project = [&](std::int32_t x_mm, std::int32_t y_mm) -> std::optional<ImVec2> {
            Vec3 const world =
                groundLift(Vec3d{static_cast<double>(x_mm), static_cast<double>(y_mm), 0.0});
            render3d::ScreenPoint const p = render3d::worldToScreen(
                cam, static_cast<double>(m_ui.width), static_cast<double>(m_ui.height), world);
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
            SDL_FColor const color =
                roundKindColor(palette, shot.owner, shot.owner_team, shot.kind);
            drawOverviewShotSymbol(
                draw_list, *p, render::k_overview_shot_radius_px * scale,
                ImGui::ColorConvertFloat4ToU32(ImVec4(color.r, color.g, color.b, 1.0f)));
        }

        // Every stand's contour first, then every flag's filled pennant -- at home the two
        // coincide and the filled pennant covers the contour (render/hud.cpp's drawMinimapElement
        // order).
        for (OverviewFlag const& flag : frame.flags) {
            if (std::optional<ImVec2> const p = project(flag.stand_x_mm, flag.stand_y_mm)) {
                drawOverviewFlagSymbol(draw_list, *p, render::k_overview_flag_height_px * scale,
                                       scale, paletteTeam(palette, flag.team_id).effect,
                                       /*filled=*/false);
            }
        }
        for (OverviewFlag const& flag : frame.flags) {
            if (std::optional<ImVec2> const p = project(flag.x_mm, flag.y_mm)) {
                drawOverviewFlagSymbol(draw_list, *p, render::k_overview_flag_height_px * scale,
                                       scale, paletteTeam(palette, flag.team_id).effect,
                                       /*filled=*/true);
            }
        }

        auto const draw_agent = [&](OverviewAgent const& agent) {
            std::optional<ImVec2> const p = project(agent.x_mm, agent.y_mm);
            if (!p) return;
            float const radius_px =
                render::overviewAgentRadiusPx(agent.suit, scale_view, ImGui::GetFontSize());
            float heading_dx = 0.0f;
            float heading_dy = 0.0f;
            Vec3 const heading_world{static_cast<double>(agent.heading_milli_x) / 1000.0,
                                     static_cast<double>(agent.heading_milli_y) / 1000.0, 0.0};
            double const screen_dx = render3d::dot(basis.right, heading_world);
            double const screen_dy = -render3d::dot(basis.up, heading_world);
            if (agent.is_viewer && (agent.heading_milli_x != 0 || agent.heading_milli_y != 0)) {
                float const len = render::k_overview_heading_tick_factor * radius_px;
                heading_dx = static_cast<float>(screen_dx) * len;
                heading_dy = static_cast<float>(screen_dy) * len;
            }
            drawOverviewAgentSymbol(draw_list, *p, radius_px, scale, agent.suit,
                                    paletteTeam(palette, agent.team_id).effect, agent.is_viewer,
                                    heading_dx, heading_dy, static_cast<float>(screen_dx),
                                    static_cast<float>(screen_dy), agent.sparse);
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

    /// \brief Lights the entity draws recorded from now on as suit-owned, in the frame's scene
    ///   light: `k_suit_lighting` when `model` is `k_mesh`, `k_lit_entity_lighting` for `k_body`
    ///   and `k_capsule`.
    /// \todo ISSUE 26-10-01-04 Fix thruster pod lighting and tone
    void beginSuitLighting(render::SuitModel model) {
        m_entity->setLighting(model == render::SuitModel::k_mesh ? render3d::k_suit_lighting
                                                                 : render3d::k_lit_entity_lighting);
    }

    /// \brief Lights the entity draws recorded from now on as a suit-owned effect that keeps its
    ///   brightness in every scene light (the buckler's projector and dome): `k_suit_lighting`
    ///   with `scene_lit` false when `model` is `k_mesh`, `k_flat_entity_lighting` for `k_body`
    ///   and `k_capsule`.
    void beginSuitEffectLighting(render::SuitModel model) {
        render3d::EntityLighting effect_lighting = render3d::k_flat_entity_lighting;
        if (model == render::SuitModel::k_mesh) {
            effect_lighting = render3d::k_suit_lighting;
            effect_lighting.scene_lit = false;
        }
        m_entity->setLighting(effect_lighting);
    }

    /// \brief Lights the entity draws recorded from now on as a prop standing in the scene
    ///   (`k_lit_entity_lighting`): deployable models, flag stands, flag poles and course props.
    void beginPropLighting() { m_entity->setLighting(render3d::k_lit_entity_lighting); }

    /// \brief Lights the entity draws recorded from now on flat (`k_flat_entity_lighting`), as
    ///   every draw that is neither suit-owned nor a prop; ends `beginSuitLighting` and
    ///   `beginPropLighting`.
    void endSuitLighting() { m_entity->setLighting(render3d::k_flat_entity_lighting); }

    /// \brief Draws `state`'s contact shadow (render/contact_shadow.hpp) when `model` is `k_mesh`
    ///   or `k_body`: a black translucent cylinder of the shadow's radius and alpha, 2 mm thick
    ///   about a vertical axis through its centre, with the lighting current at the call (the
    ///   caller keeps it flat) and no glow. Nothing for `k_capsule`, in the wireframe mesh view, or
    ///   when `contactShadow` is `nullopt`.
    /// \todo ISSUE 26-09-07-06 Fix contact shadow under suits
    void addContactShadow(PlayerState const& state, render::SuitModel model) {
        if (model == render::SuitModel::k_capsule) return;
        if (m_entity->meshView() == render::MeshView::k_wireframe) return;
        std::optional<render::ContactShadow> const shadow = render::contactShadow(state, *m_map);
        if (!shadow.has_value()) return;
        constexpr double k_half_thickness_mm = 1.0;
        m_entity->addTranslucentOrientedCylinder(
            Vec3{shadow->center_mm.x, shadow->center_mm.y, shadow->center_mm.z},
            Vec3{0.0, 0.0, 1.0}, shadow->radius_mm, k_half_thickness_mm,
            SDL_FColor{0.0f, 0.0f, 0.0f, shadow->alpha});
    }

    // The materialising shell: a translucent capsule at `feet` plus an enclosing ghost sphere
    // (render/suit_render.hpp), sized/centered from `suit` -- never a fixed guess.
    // `capsule_color`/`shell_color`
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

    /// \brief The inputs one first-person-self draw reads: the ego's own, or those of the agent a
    ///   spectator camera follows in first person. `motion` is the subject's unsmoothed look pose
    ///   (`subjectMotion`) in first person, the smoothed one for the ego outside it.
    struct FirstPersonDraw {
        PlayerState const& state;
        PlayerState const& look_state;
        AgentPresentation const& presentation;
        WeaponAim aim;
        BodyMotion motion;
        SDL_FColor color;
        SDL_FColor armor;
        SDL_FColor effect;
        Gender gender;
    };

    /// \brief The first-person-self inputs of `agent`, the agent a spectator camera follows in
    ///   first person: its own state as both state and look, `agentAim`,
    ///   `subjectMotion(s, k_followed, agent.state)` (the unsmoothed look pose at the camera's
    ///   pitch, as the ego's) and its player, team and effect colours.
    [[nodiscard]] FirstPersonDraw followedDraw(FrameScene const& s,
                                               RenderAgent const& agent) const {
        return FirstPersonDraw{
            agent.state,
            agent.state,
            agent.presentation,
            agentAim(s, agent.state),
            subjectMotion(s, render::FirstPersonSubject::k_followed, agent.state),
            toFColor(agent.colors.player),
            toFColor(agent.colors.team),
            toFColor(agent.colors.effect),
            agent.gender};
    }

    /// \brief The body part of `d`'s first-person self, drawn before the jet-trail flush: the
    ///   buckler view dome, then by `selfViewDraws(s.self_view, s.suit_model)` the headless body
    ///   (`body`) and the contact shadow, ski dish, thrusters and melee swing (`body_effects`;
    ///   without them the thrusters are only observed, undrawn).
    void drawFirstPersonBody(FrameScene const& s, FirstPersonDraw const& d, Camera3D const& cam,
                             unbound::TickPoint frame_tick,
                             unbound::MovementConstraint const& steer_constraint) {
        render::SelfViewDraws const fp = render::selfViewDraws(s.self_view, s.suit_model);
        render::addBucklerViewDome(*m_entity, d.state, d.presentation, frame_tick, cam, d.effect);
        if (fp.body) {
            beginSuitLighting(s.suit_model);
            render::addFirstPersonBody(*m_entity, d.state, d.presentation, d.aim, frame_tick,
                                       s.suit_model, meshesFor(d.state, d.gender), d.color, d.armor,
                                       d.effect, d.motion, s.mesh_armor);
            endSuitLighting();
        }
        if (fp.body_effects) {
            addContactShadow(d.state, s.suit_model);
            render::addSkiDish(*m_entity, skiDishDrawOf(d.state.spawn.agent_id), *m_map, d.effect,
                               skiDiscLeanOf(s, d.state, d.aim, d.motion));
            observeThrusters(
                d.state.spawn.agent_id, d.effect,
                render::addThrusters(*m_entity, *m_map, d.state, d.presentation, frame_tick, d.aim,
                                     d.color, d.armor, d.effect, d.motion, s.suit_model,
                                     meshesFor(d.state, d.gender), m_thruster_aim_hold, s.pose_ns,
                                     steer_constraint),
                unbound::dashFlashActive(d.presentation, frame_tick));
            render::addMeleeSwing(*m_entity, d.state, d.effect);
        } else {
            observeUndrawnThrusters(d.state, d.gender, d.presentation, d.aim, d.motion, d.effect,
                                    s.pose_ns, frame_tick, steer_constraint);
        }
    }

    /// \brief The held part of `d`'s self, drawn after the jet-trail flush: weapon boxes, speed
    ///   lance (from `d.look_state`), buckler projector, arm weapon box, arm, held placeable,
    ///   throwable and carrier arms, then the grapple cord.
    /// \detail Outside first person (`first_person` false, the ego only) every held item draws.
    ///   In first person the held items draw when `selfViewDraws(...).held_items`, the
    ///   first-person arms when `.arms`, and a spawn-holding suit draws its shell without the
    ///   capsule (the eye sits inside it).
    void drawSelfHeld(FrameScene const& s, FirstPersonDraw const& d, bool first_person,
                      Camera3D const& cam, unbound::TickPoint frame_tick,
                      double grapple_line_viewport_px_per_radian) {
        render::SelfViewDraws const fp = render::selfViewDraws(s.self_view, s.suit_model);
        // ISSUE 26-09-28-03 Reduce first-person viewmodel and overlay clutter
        bool const draw_held = !first_person || fp.held_items;
        std::optional<render::SuitPoseFrame> const poses =
            draw_held ? std::optional<render::SuitPoseFrame>{render::suitPoseFrame(
                            d.state, d.presentation, d.aim, frame_tick, d.motion)}
                      : std::nullopt;
        beginSuitLighting(s.suit_model);
        if (draw_held) {
            // ISSUE 26-10-18-05 Capsule suit model: held items float outside the capsule
            render::addWeaponBoxes(*m_entity, d.state, d.presentation, d.aim, frame_tick,
                                   weaponColor, d.motion, *poses);
            // ISSUE 26-11-03-12 The ego's arms are posed from the tick's look, its lance from the
            // frame's look
            render::addSpeedLance(*m_entity, d.look_state, d.color);
            beginSuitEffectLighting(s.suit_model);
            render::addBucklerProjector(*m_entity, d.state, d.presentation, frame_tick, d.aim,
                                        d.effect, d.motion);
            beginSuitLighting(s.suit_model);
        }
        if (first_person && fp.arms) {
            // ISSUE 26-09-07-00 Polish ego first-person beam, ports and arms
            render::addFirstPersonArms(*m_entity, d.state, d.presentation, d.aim, frame_tick,
                                       s.suit_model, meshesFor(d.state, d.gender), d.color, d.armor,
                                       d.effect, d.motion, s.mesh_armor);
        }
        if (draw_held) {
            render::addArmWeaponBox(*m_entity, d.state, d.presentation, d.aim, frame_tick,
                                    weaponColor, d.motion);
            // ISSUE 26-09-19-01 Fix held weapon and pose art defects
            render::addArm(*m_entity, d.state, d.presentation, d.aim, frame_tick, s.flags,
                           s.flag_presentation, d.color, d.effect, d.motion, s.suit_model,
                           meshesFor(d.state, d.gender), d.armor);
        }
        endSuitLighting();
        if (draw_held) {
            render::addHeldPlaceable(*m_entity, d.state, d.aim, frame_tick, d.motion, d.armor,
                                     d.color);
            render::addHeldThrowable(*m_entity, d.state, d.aim, frame_tick, colorForProjectile,
                                     d.motion);
            beginSuitLighting(s.suit_model);
            render::addCarrierArms(*m_entity, d.state, d.presentation, d.aim, frame_tick, d.color,
                                   d.motion, s.suit_model, meshesFor(d.state, d.gender), d.armor,
                                   d.effect, *poses);
            endSuitLighting();
        }
        // ISSUE 26-09-13-01 Fix grapple cord visibility, origin and colour
        render::addGrappleLine(*m_entity, d.state, *m_map, d.presentation, d.aim, frame_tick,
                               d.motion, cam.position, grapple_line_viewport_px_per_radian);
        if (first_person && toNanos(d.state.live.vitals.spawn_hold_remaining_ns) > 0) {
            addSpawnHoldShell(d.state.spawn.suit_type, toRenderVec3(d.state.live.body.position),
                              d.color, d.effect,
                              /*draw_capsule=*/false);
        }
    }

    void drawWorld(FrameScene const& s, ColorPalette const& palette, Camera3D const& cam,
                   bool playing, bool map_select, render::FirstPersonSubject subject,
                   Vec3 const& ego_pos, SDL_FColor player_color, SDL_FColor player_armor_color,
                   SDL_FColor player_effect_color) {
        m_local_lights.clear();
        // The ceiling cutaway: the map-select camera, or a free camera above the highest terrain;
        // the player's own cameras never cut.
        bool const cutaway =
            render3d::cutawayActive(map_select,
                                    playing && s.camera_override.has_value()
                                        ? std::optional<double>(s.camera_override->position_mm.z)
                                        : std::nullopt,
                                    m_terrain_top_mm);
        // The pose time (FrameScene::pose_ns): the clock every sim-timed agent cue below reads.
        unbound::TickPoint const frame_tick = unbound::tickFromNanos(s.pose_ns);
        double const aspect = static_cast<double>(m_width) / static_cast<double>(m_height);
        // The grapple cord's own screen-space width bound (entity_effects.cpp's addGrappleLine)
        // needs pixels-per-radian to convert its target pixel width into a world-space radius at
        // any distance.
        double const grapple_line_viewport_px_per_radian =
            static_cast<double>(m_height) / cam.vertical_fov;
        render3d::Mat4 const view = render3d::viewMatrix(cam);
        render3d::Mat4 const proj = render3d::projectionMatrix(cam, aspect);
        render3d::Mat4 const mvp = proj * view;
        render3d::ViewFrustum const view_frustum = render3d::viewFrustum(mvp);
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
        render::RubberPatchFragUniforms const rubber = render::makeRubberPatchFragUniforms(
            s.rubber_patches, Vec3d{cam.position.x, cam.position.y, cam.position.z}, s.pose_ns,
            map_select);
        render::SceneLight const scene_light = render::sceneLight(*m_map);
        render3d::ShadowBinding const shadow{
            m_shadow->texture(), m_shadow->sampler(),
            (map_select || cutaway) ? render::noShadow() : m_shadow_uniforms};
        // The boundary grid's fade centre: the ego when it has a body, else the followed agent
        // (today's spectator rule), else the camera itself.
        Vec3 const bounds_focus = s.ego_has_body ? ego_pos
                                  : s.follow_active
                                      ? toRenderVec3(s.follow_state.live.body.position)
                                      : cam.position;
        float const bounds_focus_x = static_cast<float>(bounds_focus.x);
        float const bounds_focus_y = static_cast<float>(bounds_focus.y);
        float const bounds_focus_z = static_cast<float>(bounds_focus.z);

        m_entity->begin(mvp, cam.position, render3d::cameraBasis(cam).forward, s.glow_percent > 0);
        m_entity->setMeshView(s.mesh_view);
        render3d::DetailScale const detail_scale{
            .px_per_radian =
                cam.orthographic ? 0.0 : static_cast<double>(m_height) / cam.vertical_fov,
            .ortho_px_per_mm =
                cam.orthographic ? static_cast<double>(m_height) / (2.0 * cam.ortho_half_height_mm)
                                 : 0.0};
        m_entity->setDetailScale(detail_scale);
        std::optional<profile::Scope> phase;
        if (playing) {
            // ISSUE 26-12-08-15 a thrown protector vanishes for a few frames and jumps on landing
            phase.emplace("render.deployables_flags");
            TickPoint const deployable_now = tickFromNanos(s.pose_ns);
            for (DeployableState const& deployable : s.deployables) {
                double const yaw_rad = yawFromQuantum(deployable.spawn.yaw);
                render3d::Vec3 const center = toRenderVec3(deployable.live.center);
                WeaponBoxPose const frame{
                    unbound::Vec3<Length>{deployable.live.center.x, deployable.live.center.y,
                                          deployable.live.center.z},
                    unbound::Vec3<double>{std::cos(yaw_rad), std::sin(yaw_rad), 0.0},
                    unbound::Vec3<double>{-std::sin(yaw_rad), std::cos(yaw_rad), 0.0},
                    unbound::Vec3<double>{0.0, 0.0, 1.0},
                    unbound::Vec3<Length>{deployable.spawn.half_extents.x,
                                          deployable.spawn.half_extents.z,
                                          deployable.spawn.half_extents.y}};
                RenderAgentColors const owner =
                    sceneAgentColors(s, palette, deployable.spawn.owner, deployable.spawn.team_id);
                beginPropLighting();
                render::addDeployableModel(*m_entity, deployable, frame, s.pose_ns,
                                           toFColor(owner.team), toFColor(owner.player));
                endSuitLighting();
                render3d::Vec3 const forward{std::cos(yaw_rad), std::sin(yaw_rad), 0.0};
                render3d::Vec3 const right{-std::sin(yaw_rad), std::cos(yaw_rad), 0.0};
                render3d::Vec3 const up{0.0, 0.0, 1.0};
                if (deployable.live.shield > 0 &&
                    render::shieldDrawBorder(deployable.live.shield, deployable.spawn.shield_max,
                                             deployable.live.last_damage, deployable_now)) {
                    SDL_FColor shell_color = toFColor(owner.effect);
                    shell_color.a = k_deployable_shield_shell_alpha;
                    if (deployable.spawn.kind == DeployableKind::k_protector_turret) {
                        double const capsule_top_mm = center.z + render::k_protector_dome_radius_mm;
                        double const capsule_feet_z_mm =
                            capsule_top_mm -
                            2.0 * render::capsuleCenterUpMm(suit::SuitType::k_medium);
                        Vec3 const capsule_feet{center.x, center.y, capsule_feet_z_mm};
                        m_entity->addTranslucentCapsule(
                            render::suitMeshIndex(suit::SuitType::k_medium), capsule_feet,
                            render::k_shield_shell_inflate_scale, shell_color);
                    } else {
                        render::ShieldShellBox const shell =
                            render::deployableShieldShellBox(deployable);
                        m_entity->addTranslucentOrientedBox(shell.center_mm, shell.half_extents_mm,
                                                            forward, right, up, shell_color);
                    }
                }
            }
            // Flag stands: static map data, drawn every tick alongside the flags themselves -- a
            // disc plus a smaller socket cylinder centred on it.
            for (MapObjective const& stand : s.flag_stands) {
                Vec3 const base{stand.x_mm, stand.y_mm, stand.z_mm};
                Vec3 const up{0.0, 0.0, 1.0};
                beginPropLighting();
                m_entity->addOrientedCylinder(Vec3{base.x, base.y, base.z + 25.0}, up,
                                              toMillimetersF64(k_flag_stand_radius_mm),
                                              toMillimetersF64(k_flag_stand_thickness_mm) * 0.5,
                                              k_flag_stand_color);
                m_entity->addOrientedCylinder(Vec3{base.x, base.y, base.z + 150.0}, up,
                                              toMillimetersF64(k_flag_socket_radius_mm),
                                              toMillimetersF64(k_flag_socket_height_mm) * 0.5,
                                              k_flag_stand_color);
                endSuitLighting();
            }
            // ISSUE 26-09-15-00 Fix flag banner, patch and wall clipping
            // The flags themselves: home/dropped/flying draw at the pole base (flagPoseAt); a
            // carried one draws at its holder's held pose (heldFlagPose), ego included -- in first
            // person the patch is what the player sees. A holder not found among the drawn agents
            // (a stale snapshot mid-transition) skips that one flag. The patch is self-lit in its
            // team's effect hue below the bloom threshold (flagPatchColor): it never clips or
            // blooms. The pole and T-bar are one rigid draw of the team's faction flag mesh
            // (buildFlagMesh) on the pose's frame: body in the team colour, marks glowing in the
            // player colour.
            for (std::size_t flag_index = 0; flag_index < s.flags.size(); ++flag_index) {
                FlagState const& flag = s.flags[flag_index];
                FlagPose pose;
                if (flag.live.phase == FlagPhase::k_carried) {
                    PlayerState const* holder = findHolder(s, flag.live.holder);
                    if (holder == nullptr) continue;
                    pose = heldFlagPose(*holder, flag, sceneFlagPresentationOf(s, flag_index),
                                        agentAim(s, *holder).frame, frame_tick,
                                        agentMotion(s, subject, *holder));
                } else {
                    pose = flagPoseAt(unbound::Vec3<double>{
                        static_cast<double>(toMillimeters(flag.live.position.x)),
                        static_cast<double>(toMillimeters(flag.live.position.y)),
                        static_cast<double>(toMillimeters(flag.live.position.z))});
                }
                Vec3 const pole_bottom = toVec3(pose.pole_bottom);
                Vec3 const up{0.0, 0.0, 1.0};
                Vec3 const pole_axis = normalized(toVec3(pose.pole_top) - pole_bottom);
                Vec3 const tbar_axis = toVec3(pose.tbar_axis);
                ResolvedColors const team = paletteTeam(palette, flag.spawn.team_id);
                render::Faction const faction = render::factionOfTeam(flag.spawn.team_id);
                beginPropLighting();
                m_entity->addRigidMesh(
                    m_flag_meshes[render::factionIndex(faction)], pole_bottom, tbar_axis, pole_axis,
                    toVec3(pose.patch_normal),
                    render::suitMeshPalette(opaqueSdlColor(team.team), opaqueSdlColor(team.player),
                                            opaqueSdlColor(team.effect)),
                    render3d::flagMarkGlow(faction), render3d::flagSkinPattern(faction));
                endSuitLighting();
                SDL_FColor const patch_color =
                    render3d::flagPatchColor(opaqueSdlColor(team.effect));
                // addOrientedBox pairs half_extents_mm with (right, up, forward) -- the patch is a
                // vertical square hanging from the T-bar, so `forward` (tbar_axis) and `up` each
                // get the full half-width and only `right` (patch_normal, the thin axis) gets the
                // half-thickness.
                Vec3 const patch_half_extents{toMillimetersF64(k_flag_patch_half_thickness_mm),
                                              toMillimetersF64(k_flag_patch_mm) * 0.5,
                                              toMillimetersF64(k_flag_patch_mm) * 0.5};
                m_entity->addOrientedBox(toVec3(pose.patch_center), patch_half_extents, tbar_axis,
                                         toVec3(pose.patch_normal), up, patch_color,
                                         render3d::k_glow_peak_flag_patch);
            }
            // The tutorial course's own active checkpoint: a translucent, world-axis-aligned box.
            // addOrientedBox/addTranslucentOrientedBox pair half_extents_mm's (x, y, z) with
            // (right, up, forward) respectively -- with a world-axis basis (forward = world X,
            // right = world Y, up = world Z) that means the half extent along world X must be
            // passed as .z (paired with forward), world Y as .x (paired with right) and world Z as
            // .y (paired with up).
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
                double const half[3] = {marker.half_extents_mm.x, marker.half_extents_mm.y,
                                        marker.half_extents_mm.z};
                double const center[3] = {marker.center_mm.x, marker.center_mm.y,
                                          marker.center_mm.z};
                double const edge_half = 0.5 * k_course_marker_edge_mm;
                SDL_FColor const edge_color{marker.color.r, marker.color.g, marker.color.b, 1.0F};
                float const edge_glow = render::glowForAlpha(render::GlowLevel::k_bright, 1.0F);
                for (int axis = 0; axis < 3; ++axis) {
                    int const u = (axis + 1) % 3;
                    int const v = (axis + 2) % 3;
                    for (int corner = 0; corner < 4; ++corner) {
                        double c[3] = {center[0], center[1], center[2]};
                        c[u] += (corner & 1) != 0 ? half[u] : -half[u];
                        c[v] += (corner & 2) != 0 ? half[v] : -half[v];
                        double h[3] = {edge_half, edge_half, edge_half};
                        h[axis] = half[axis] + edge_half;
                        m_entity->addOrientedBox(Vec3{c[0], c[1], c[2]}, Vec3{h[1], h[2], h[0]},
                                                 world_forward, world_right, world_up, edge_color,
                                                 edge_glow);
                    }
                }
            }
            for (CourseProp const& prop : s.course_props) {
                beginPropLighting();
                render::addCourseProp(*m_entity, prop, std::max<std::int64_t>(s.now_ns, 0),
                                      weaponColor);
                endSuitLighting();
            }
            for (CourseGlow const& glow : s.course_glows) {
                Vec3 const glow_center{glow.center_mm.x, glow.center_mm.y, glow.center_mm.z};
                SDL_FColor const glow_color{glow.color.r, glow.color.g, glow.color.b, 1.0F};
                m_entity->addOrientedCylinder(
                    glow_center, Vec3{0.0, 0.0, 1.0}, glow.radius_mm, k_course_glow_half_height_mm,
                    glow_color, render::glowForAlpha(render::GlowLevel::k_bright, 1.0F));
            }
            drawSigns(s, cam.position);
            phase.emplace("render.agents");
            unbound::MovementConstraint const steer_constraint =
                s.aim_clamp ? unbound::clampedTo(*s.aim_clamp) : unbound::freeHeading();
            render::beginJetTrailFrame(m_jet_trails, s.pose_ns);
            RenderAgent const* followed = nullptr;
            for (RenderAgent const& agent : s.agents) {
                if (isFollowedSubject(subject, s, agent.state)) {
                    followed = &agent;
                    drawFirstPersonBody(s, followedDraw(s, agent), cam, frame_tick,
                                        steer_constraint);
                    continue;
                }
                Vec3 agent_center = toRenderVec3(agent.state.live.body.position);
                agent_center.z += render::capsuleCenterUpMm(agent.state.spawn.suit_type);
                if (render3d::agentOutsideView(view_frustum, agent_center)) {
                    observeUndrawnThrusters(
                        agent.state, agent.gender, agent.presentation,
                        withBallisticTilt(s, agent.state, weaponAimOf(agent.state, s.aim_clamp)),
                        motionOf(agent.state.spawn.agent_id), toFColor(agent.colors.effect),
                        s.pose_ns, frame_tick, steer_constraint);
                    addContactShadow(agent.state, s.suit_model);
                    if (grappleCordVisible(agent.state)) {
                        render::addGrappleLine(
                            *m_entity, agent.state, *m_map, agent.presentation,
                            withBallisticTilt(s, agent.state,
                                              weaponAimOf(agent.state, s.aim_clamp)),
                            frame_tick, motionOf(agent.state.spawn.agent_id), cam.position,
                            grapple_line_viewport_px_per_radian);
                    }
                    continue;
                }
                SDL_FColor const color = toFColor(agent.colors.player);
                SDL_FColor const effect = toFColor(agent.colors.effect);
                SDL_FColor const armor = toFColor(agent.colors.team);
                WeaponAim const remote_aim =
                    withBallisticTilt(s, agent.state, weaponAimOf(agent.state, s.aim_clamp));
                BodyMotion const motion = motionOf(agent.state.spawn.agent_id);
                render::SuitPoseFrame const poses = render::suitPoseFrame(
                    agent.state, agent.presentation, remote_aim, frame_tick, motion);
                bool const hide_body = cameraInsideAgent(cam.position, agent.state);
                if (!hide_body) {
                    beginSuitLighting(s.suit_model);
                    render::addSuitBody(*m_entity, agent.state, agent.presentation, remote_aim,
                                        frame_tick, s.suit_model,
                                        meshesFor(agent.state, agent.gender), color, armor, effect,
                                        motion, s.mesh_armor, poses);
                    endSuitLighting();
                }
                addContactShadow(agent.state, s.suit_model);
                if (!hide_body) {
                    if (std::optional<SDL_FColor> const shell_color = agentShieldShellColor(
                            agent.state, agent.presentation, frame_tick, effect)) {
                        m_entity->addTranslucentCapsule(
                            render::suitMeshIndex(agent.state.spawn.suit_type),
                            toRenderVec3(agent.state.live.body.position),
                            render::k_shield_shell_inflate_scale, *shell_color, shieldFlashGlow(),
                            render::k_glow_rim_exponent);
                    }
                }
                if (!hide_body &&
                    render::overchargeBlinkOn(isOvercharged(agent.state), frame_tick)) {
                    m_entity->addOutlineCapsule(render::suitMeshIndex(agent.state.spawn.suit_type),
                                                toRenderVec3(agent.state.live.body.position),
                                                render::k_shield_shell_inflate_scale,
                                                render::k_overcharge_shell_color,
                                                overchargeRimGlow(), render::k_glow_rim_exponent);
                }
                render::addSkiDish(*m_entity, skiDishDrawOf(agent.state.spawn.agent_id), *m_map,
                                   effect, skiDiscLeanOf(s, agent.state, remote_aim, motion));
                observeThrusters(
                    agent.state.spawn.agent_id, effect,
                    render::addThrusters(*m_entity, *m_map, agent.state, agent.presentation,
                                         frame_tick, remote_aim, color, armor, effect, motion,
                                         s.suit_model, meshesFor(agent.state, agent.gender),
                                         m_thruster_aim_hold, s.pose_ns, steer_constraint,
                                         hide_body ? render::ThrusterParts::k_flames_only
                                                   : render::ThrusterParts::k_all),
                    unbound::dashFlashActive(agent.presentation, frame_tick));
                render::addMeleeSwing(*m_entity, agent.state, effect);
                beginSuitLighting(s.suit_model);
                render::addWeaponBoxes(*m_entity, agent.state, agent.presentation, remote_aim,
                                       frame_tick, weaponColor, motion, poses);
                render::addSpeedLance(*m_entity, agent.state, color);
                beginSuitEffectLighting(s.suit_model);
                render::addBucklerProjector(*m_entity, agent.state, agent.presentation, frame_tick,
                                            remote_aim, effect, motion);
                if (!hide_body) {
                    render::addBucklerDome(*m_entity, agent.state, agent.presentation, frame_tick,
                                           effect);
                }
                beginSuitLighting(s.suit_model);
                render::addArmWeaponBox(*m_entity, agent.state, agent.presentation, remote_aim,
                                        frame_tick, weaponColor, motion);
                render::addArm(*m_entity, agent.state, agent.presentation, remote_aim, frame_tick,
                               s.flags, s.flag_presentation, color, effect, motion, s.suit_model,
                               meshesFor(agent.state, agent.gender), armor);
                endSuitLighting();
                render::addHeldPlaceable(*m_entity, agent.state, remote_aim, frame_tick, motion,
                                         armor, color);
                render::addHeldThrowable(*m_entity, agent.state, remote_aim, frame_tick,
                                         colorForProjectile, motion);
                beginSuitLighting(s.suit_model);
                render::addCarrierArms(*m_entity, agent.state, agent.presentation, remote_aim,
                                       frame_tick, color, motion, s.suit_model,
                                       meshesFor(agent.state, agent.gender), armor, effect, poses);
                endSuitLighting();
                render::addGrappleLine(*m_entity, agent.state, *m_map, agent.presentation,
                                       remote_aim, frame_tick, motion, cam.position,
                                       grapple_line_viewport_px_per_radian);
                // Materialising peer: the shell + translucent capsule overlay draw regardless of
                // view mode (a peer's own first-person view is irrelevant here).
                if (toNanos(agent.state.live.vitals.spawn_hold_remaining_ns) > 0) {
                    addSpawnHoldShell(agent.state.spawn.suit_type,
                                      toRenderVec3(agent.state.live.body.position), color, effect,
                                      /*draw_capsule=*/true);
                }
            }
            // A spectator (or a dead/unspawned ego) has no capsule to draw. A held ego is still a
            // live body (the body exists in the world from the moment of confirm) -- it draws
            // exactly like any other, plus the materialising overlay below.
            phase.emplace("render.ego");
            WeaponAim const ego_aim = egoAim(s);
            BodyMotion const ego_motion = egoMotion(s, subject);
            bool const ego_first = subject == render::FirstPersonSubject::k_ego;
            render::SelfViewDraws const fp = render::selfViewDraws(s.self_view, s.suit_model);
            PlayerState const ego_look =
                s.view_mode == ViewMode::k_side
                    ? s.ego
                    : stateWithLook(s.ego, s.look_heading_yaw, s.look_view_pitch);
            FirstPersonDraw const ego_draw{
                s.ego,        ego_look,           s.ego_presentation,  ego_aim,     ego_motion,
                player_color, player_armor_color, player_effect_color, s.ego_gender};
            if (!ego_first && s.ego_has_body) {
                bool const hide_body = cameraInsideAgent(cam.position, s.ego);
                if (!hide_body) {
                    beginSuitLighting(s.suit_model);
                    render::addSuitBody(*m_entity, s.ego, s.ego_presentation, ego_aim, frame_tick,
                                        s.suit_model, meshesFor(s.ego, s.ego_gender), player_color,
                                        player_armor_color, player_effect_color, ego_motion,
                                        s.mesh_armor,
                                        render::suitPoseFrame(s.ego, s.ego_presentation, ego_aim,
                                                              frame_tick, ego_motion));
                    endSuitLighting();
                }
                addContactShadow(s.ego, s.suit_model);
                if (!hide_body) {
                    if (std::optional<SDL_FColor> const shell_color = agentShieldShellColor(
                            s.ego, s.ego_presentation, frame_tick, player_effect_color)) {
                        m_entity->addTranslucentCapsule(
                            render::suitMeshIndex(s.ego.spawn.suit_type), ego_pos,
                            render::k_shield_shell_inflate_scale, *shell_color, shieldFlashGlow(),
                            render::k_glow_rim_exponent);
                    }
                }
                if (!hide_body && render::overchargeBlinkOn(isOvercharged(s.ego), frame_tick)) {
                    m_entity->addOutlineCapsule(render::suitMeshIndex(s.ego.spawn.suit_type),
                                                ego_pos, render::k_shield_shell_inflate_scale,
                                                render::k_overcharge_shell_color,
                                                overchargeRimGlow(), render::k_glow_rim_exponent);
                }
                render::addSkiDish(*m_entity, skiDishDrawOf(s.ego.spawn.agent_id), *m_map,
                                   player_effect_color,
                                   skiDiscLeanOf(s, s.ego, ego_aim, ego_motion));
                observeThrusters(s.ego.spawn.agent_id, player_effect_color,
                                 render::addThrusters(
                                     *m_entity, *m_map, s.ego, s.ego_presentation, frame_tick,
                                     ego_aim, player_color, player_armor_color, player_effect_color,
                                     ego_motion, s.suit_model, meshesFor(s.ego, s.ego_gender),
                                     m_thruster_aim_hold, s.pose_ns, steer_constraint,
                                     hide_body ? render::ThrusterParts::k_flames_only
                                               : render::ThrusterParts::k_all),
                                 unbound::dashFlashActive(s.ego_presentation, frame_tick));
                render::addMeleeSwing(*m_entity, s.ego, player_effect_color);
                if (!hide_body) {
                    render::addBucklerDome(*m_entity, ego_look, s.ego_presentation, frame_tick,
                                           player_effect_color);
                }
                if (toNanos(s.ego.live.vitals.spawn_hold_remaining_ns) > 0) {
                    addSpawnHoldShell(s.ego.spawn.suit_type, ego_pos, player_color,
                                      player_effect_color,
                                      /*draw_capsule=*/true);
                }
            } else if (s.ego_has_body) {
                drawFirstPersonBody(s, ego_draw, cam, frame_tick, steer_constraint);
            }
            render::pruneSkiDishHold(m_ski_dish_hold);
            phase.emplace("render.debris");
            updateDebris(s, ego_aim, player_color, player_armor_color, player_effect_color);
            phase.emplace("render.jet_trails");
            endSuitLighting();
            render::finishJetTrailFrame(m_jet_trails);
            for (render::JetTrailSegment const& g : render::jetTrailSegments(m_jet_trails)) {
                Vec3 const start{g.start_mm.x, g.start_mm.y, g.start_mm.z};
                Vec3 const end{g.end_mm.x, g.end_mm.y, g.end_mm.z};
                Vec3 const half = (end - start) * 0.5;
                double const bound_mm =
                    std::sqrt(dot(half, half)) + std::max(g.start_radius_mm, g.end_radius_mm);
                if (render3d::sphereOutside(view_frustum, start + half, bound_mm)) continue;
                m_entity->addTranslucentFrustumSide(start, end, g.start_radius_mm, g.end_radius_mm,
                                                    g.color);
            }
            phase.emplace("render.ego");
            if (s.ego_has_body) {
                drawSelfHeld(s, ego_draw, ego_first, cam, frame_tick,
                             grapple_line_viewport_px_per_radian);
            }
            if (followed != nullptr) {
                drawSelfHeld(s, followedDraw(s, *followed), true, cam, frame_tick,
                             grapple_line_viewport_px_per_radian);
            }

            phase.emplace("render.overlays");
            for (TrajectoryTube const& tube : s.trajectory_tubes) {
                render::addTrajectoryTube(*m_entity, tube);
            }
            bool const wrist_hidden = ego_first && !(fp.arms || fp.body) && s.ego_has_body;
            for (MarkerBeam const& beam : s.marker_beams) {
                MarkerBeam drawn = render::wristAnchoredBeam(beam, s, ego_aim, m_body_motion_hold);
                if (wrist_hidden && beam.wrist_agent == s.ego.spawn.agent_id) {
                    Vec3 const start = render::screenEdgeBeamStart(
                        Vec3{drawn.start_mm.x, drawn.start_mm.y, drawn.start_mm.z},
                        Vec3{drawn.end_mm.x, drawn.end_mm.y, drawn.end_mm.z}, cam,
                        static_cast<double>(m_width), static_cast<double>(m_height));
                    drawn.start_mm = Vec3d{start.x, start.y, start.z};
                }
                render::addMarkerBeam(*m_entity, drawn, cam.position,
                                      grapple_line_viewport_px_per_radian);
                render::addLaserHitDot(*m_entity, drawn, cam.position,
                                       grapple_line_viewport_px_per_radian);
            }
            if (s.grapple_aim.has_value() && !s.grapple_aim->path_mm.empty()) {
                Vec3 start_mm{s.grapple_aim->path_mm[0].x, s.grapple_aim->path_mm[0].y,
                              s.grapple_aim->path_mm[0].z};
                RenderAgent const* followed = nullptr;
                if (subject == render::FirstPersonSubject::k_followed) {
                    for (RenderAgent const& agent : s.agents) {
                        if (isFollowedSubject(subject, s, agent.state)) {
                            followed = &agent;
                            break;
                        }
                    }
                }
                if (followed != nullptr && followed->state.live.arm.item == ArmItem::k_grapple) {
                    start_mm = render::grappleLauncherFront(
                        followed->state, followed->presentation, agentAim(s, followed->state),
                        frame_tick, agentMotion(s, subject, followed->state));
                } else if (s.ego_has_body && s.ego.live.arm.item == ArmItem::k_grapple) {
                    start_mm = render::grappleLauncherFront(s.ego, s.ego_presentation, ego_aim,
                                                            frame_tick, ego_motion);
                }
                render::addGrappleAim(*m_entity, *s.grapple_aim, start_mm, cam.position,
                                      grapple_line_viewport_px_per_radian);
            }

            phase.emplace("render.projectiles");
            drawProjectiles(s, palette, cam.position, render3d::cameraBasis(cam).forward,
                            grapple_line_viewport_px_per_radian);
            phase.emplace("render.explosions");
            drawExplosions(s);
            phase.emplace("render.test_lights");
            if (m_test_light_count > 0) {
                std::vector<render::LocalLight> const grid = render::testLightGrid(
                    m_test_light_count, Vec3d{bounds_focus.x, bounds_focus.y, bounds_focus.z});
                m_local_lights.insert(m_local_lights.end(), grid.begin(), grid.end());
            }
            phase.reset();
        }
        phase.emplace("render.local_lights");
        m_local_lights.insert(m_local_lights.end(), m_feature_lights.begin(),
                              m_feature_lights.end());
        // A light reaches nothing past its radius, so one whose sphere lies outside the view
        // cannot light a visible fragment: dropping it before packing leaves its slot to a light
        // the view shows.
        std::erase_if(m_local_lights, [&](render::LocalLight const& light) {
            return render3d::sphereOutside(
                view_frustum, Vec3{light.position_mm.x, light.position_mm.y, light.position_mm.z},
                light.radius_mm);
        });
        render::LocalLightFragUniforms const lights = render::packLocalLights(
            m_local_lights, Vec3d{cam.position.x, cam.position.y, cam.position.z}, s.local_lights,
            map_select);
        phase.reset();
        // Map-select's own live-pick preview is screen-space (drawn earlier by
        // drawMapSelectPreviewOverlay, alongside the other spawn markers) -- see that function's
        // comment for why.

        float const star_level = render::starLevel(*m_map);
        std::vector<std::uint8_t> screenshot_buf;
        bool const want_screenshot = m_screenshot_requested;
        m_screenshot_requested = false;
        std::optional<std::uint64_t> const capture_tag = m_capture_tag;
        m_capture_tag.reset();
        phase.emplace("render.gpu");
        bool const captured = m_gpu->renderFrame(
            render::skyClearColor(*m_map), render::glowStrength(s.glow_percent),
            [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
                // An orthographic top-down view has no sky; drawn stars land under the funnel
                // panels.
                if (!map_select && render::drawsSkybox(*m_map) && m_skybox) {
                    m_skybox->render(cmd, pass, skybox_view, proj, render::sunDisc(*m_map));
                }
                if (!map_select && star_level > 0.0f) {
                    m_star->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, star_level);
                }
                m_terrain->render(cmd, pass, mvp_f, view_frustum, cam_x, cam_y, cam_z, map_select,
                                  rubber, lights, scene_light, shadow, cutaway);
                m_structure->render(cmd, pass, mvp_f, cam_x, cam_y, cam_z, map_select, rubber,
                                    lights, scene_light, shadow, cutaway);
                if (map_select && s.show_spawn_zones) {
                    m_spawn_zones->render(cmd, pass);
                }
                m_entity->render(cmd, pass, scene_light);
                m_bounds_grid->render(
                    cmd, pass, mvp_f, bounds_focus_x, bounds_focus_y, bounds_focus_z, map_select,
                    cam_x, cam_y, cam_z,
                    static_cast<float>(render::boundsGridDrawDistanceMm(s.bounds_grid_distance_m)));
            },
            want_screenshot ? &screenshot_buf : nullptr,
            [&](SDL_GPUCommandBuffer* cmd) {
                if (map_select && s.show_spawn_zones) {
                    m_spawn_zones->prepare(cmd, mvp_f, palette, s.spawn_zone_team,
                                           s.spawn_zone_effective_teams, s.spawn_zone_own_dimmed,
                                           s.spawn_zone_veil);
                }
                m_structure->renderOutlineSurfaces(cmd, mvp_f, cam_x, cam_y, cam_z, map_select,
                                                   static_cast<std::uint32_t>(m_width),
                                                   static_cast<std::uint32_t>(m_height),
                                                   detail_scale, cutaway);
                m_entity->prepare(cmd);
            },
            want_screenshot ? std::nullopt : capture_tag);
        if (capture_tag && !captured) ++m_capture_skipped;
        if (m_capture_finish) {
            std::vector<unbound::CaptureFramePtr> ready;
            m_gpu->collectCaptureFrames(true, &ready);
            m_capture_finish = false;
            for (unbound::CaptureFramePtr& frame : ready)
                m_capture_ready.push_back(std::move(frame));
        }
        if (!screenshot_buf.empty()) {
            m_screenshot_result = std::make_unique<unbound::ScreenshotPixels>(
                unbound::ScreenshotPixels{std::move(screenshot_buf), m_width, m_height});
        }
    }

    /// \brief Draws one beam (`overview/beams.hpp`'s `RoundBeam`) as ONE cylinder from
    ///   `beam.start` to `beam.end` (world mm, the same segment in every camera -- no eye-frame
    ///   transform), at `beamTrailAlpha(beam.kind, sim_now_ns - beam.spawn_tick)`, radius
    ///   `describe(beam.kind).radius` and the `roundKindColor` of its owner and team -- instead of
    ///   the general dotted streak `drawProjectiles` otherwise builds, which reads as an invisible
    ///   smudge along the railgun slug's long, perfectly straight near-hitscan path. A no-op once
    ///   its alpha has reached 0 or its two endpoints coincide.
    /// \todo ISSUE 26-09-07-04 Fix bounds grid and beam overlay draw/readability issues
    void drawBeamTrail(RoundBeam const& beam, ColorPalette const& palette,
                       std::int64_t sim_now_ns) {
        std::int64_t const age_ns = sim_now_ns - toNanos(beam.spawn_tick);
        float const alpha = beamTrailAlpha(beam.kind, age_ns);
        if (alpha <= 0.0f) return;

        Vec3 const start = toRenderVec3(beam.start);
        Vec3 const diff = toRenderVec3(beam.end) - start;
        double const length_mm = render3d::length(diff);
        if (length_mm <= 0.0) return;

        SDL_FColor color = roundKindColor(palette, beam.owner, beam.owner_team, beam.kind);
        color.a = alpha;
        m_entity->addTranslucentOrientedCylinder(
            start + diff * 0.5, diff * (1.0 / length_mm),
            weapon::describe(beam.kind).radius.numerical_value_in(mm), length_mm * 0.5, color,
            render::glowForAlpha(render::k_glow_beam_trail, 1.0f));
    }

    // ISSUE 26-10-18-11 Own tracers barely visible in first person
    /// \brief Draws `kind`'s own tracer along `path_head_first` (newest first, `render::visuals`'
    ///   `TrailEntry`/`ui::TracerPathPoint` head-first convention) at `sim_now_ns`, `radius_mm` the
    ///   kind's own head/streak radius (already resolved by the caller -- `discDrawRadius` for
    ///   a disc-like kind, `projectileHeadRenderRadiusMm` otherwise), in `color`.
    /// \detail `render::usesConeTracer(kind)` (the bullet bodies, `weapon::isBullet`: pistol,
    ///   revolver, shotgun pellets, chaingun and the protector turret's own rounds) submits
    ///   contiguous truncated cones (`ui::buildTracerCones`, `addTranslucentOrientedCone`'s
    ///   6-argument overload) instead of the general translucent sphere streak
    ///   (`ui::buildTracerStreak`, `addTranslucentSphere`) every other kind still draws. Every
    ///   alpha is multiplied by `fade` (the round's `outOfMapFade`, 1 inside the map). Every cone
    ///   end and streak sample is drawn at `projectileTrailSampleRadiusMm` of its own radius, its
    ///   distance from `camera_pos_mm` and its depth along `camera_forward` (a unit vector;
    ///   `viewport_px_per_radian` converts pixels to angle): at least `k_projectile_trail_min_px`
    ///   on axis and at most `k_projectile_trail_max_px` anywhere on screen. Streak samples the cap
    ///   narrows are not drawn as spheres: each pair of consecutive samples of which at least one
    ///   is narrowed is joined by one translucent cone (radii and alphas of its two samples), and a
    ///   narrowed first sample is joined to the head `path_head_first[0]` (the head end taking the
    ///   sample's radius and alpha), so a near trail reads as one continuous line however far
    ///   apart its samples land on screen. A
    ///   disc-like kind's tracer glows at `k_glow_disc_tracer` with every alpha also scaled by
    ///   `k_disc_tracer_alpha_scale`; every other kind's at `k_glow_projectile_tracer`.
    /// \pre `radius_mm >= 0`; `fade` in [0, 1]; `camera_forward` unit length;
    ///   `viewport_px_per_radian > 0`.
    /// \todo ISSUE 26-09-07-01 Fix tracer readability (thickness, contrast, defects)
    /// \todo ISSUE 26-09-19-09 Projectile, tracer and rail-beam doc/test nits
    void drawTracer(std::span<ui::TracerPathPoint const> path_head_first,
                    weapon::ProjectileType kind, double radius_mm, std::int64_t sim_now_ns,
                    SDL_FColor const& color, float fade, Vec3 const& camera_pos_mm,
                    Vec3 const& camera_forward, double viewport_px_per_radian) {
        auto const floored = [&](Vec3 const& at, double r) {
            Vec3 const offset = at - camera_pos_mm;
            return projectileTrailSampleRadiusMm(r, render3d::length(offset),
                                                 render3d::dot(offset, camera_forward),
                                                 viewport_px_per_radian)
                .numerical_value_in(mm);
        };
        auto const narrowed = [&](Vec3 const& at, double r, double drawn) {
            double const floor_mm =
                projectileTrailFloorRadiusMm(render3d::length(at - camera_pos_mm),
                                             viewport_px_per_radian)
                    .numerical_value_in(mm);
            return drawn < std::max(r, floor_mm);
        };
        ui::TracerParams const params{
            radius_mm, radius_mm * render::k_tracer_fill_step_radius_factor,
            render::k_tracer_max_fill_per_segment, render::tracerHeadAlphaForProjectile(kind),
            render::tracerTailRadiusScaleForProjectile(kind)};
        std::int64_t const window_ns = trailWindowNsForProjectile(kind);
        float const alpha_scale =
            isDiscLikeProjectile(kind) ? render::k_disc_tracer_alpha_scale : 1.0f;
        float const tracer_glow =
            render::glowForAlpha(isDiscLikeProjectile(kind) ? render::k_glow_disc_tracer
                                                            : render::k_glow_projectile_tracer,
                                 1.0f);
        if (render::usesConeTracer(kind)) {
            for (ui::TracerCone const& cone :
                 ui::buildTracerCones(path_head_first, params, window_ns, sim_now_ns)) {
                SDL_FColor start_color = color;
                start_color.a = cone.start_alpha * fade * alpha_scale;
                SDL_FColor end_color = color;
                end_color.a = cone.end_alpha * fade * alpha_scale;
                m_entity->addTranslucentOrientedCone(
                    cone.start, cone.end, floored(cone.start, cone.start_radius_mm),
                    floored(cone.end, cone.end_radius_mm), start_color, end_color, tracer_glow);
            }
            return;
        }
        std::vector<ui::TracerSample> const samples =
            ui::buildTracerStreak(path_head_first, params, window_ns, sim_now_ns);
        std::vector<double>& drawn = m_tracer_drawn;
        std::vector<std::uint8_t>& capped = m_tracer_capped;
        drawn.resize(samples.size());
        capped.resize(samples.size());
        for (std::size_t i = 0; i < samples.size(); ++i) {
            drawn[i] = floored(samples[i].center, samples[i].radius_mm);
            capped[i] = narrowed(samples[i].center, samples[i].radius_mm, drawn[i]) ? 1 : 0;
        }
        auto const sample_color = [&](std::size_t i) {
            SDL_FColor c = color;
            c.a = samples[i].alpha * fade * alpha_scale;
            return c;
        };
        if (!samples.empty() && capped[0] != 0 && !path_head_first.empty()) {
            m_entity->addTranslucentOrientedCone(path_head_first[0].position, samples[0].center,
                                                 drawn[0], drawn[0], sample_color(0),
                                                 sample_color(0), tracer_glow);
        }
        for (std::size_t i = 0; i < samples.size(); ++i) {
            if (capped[i] == 0) {
                m_entity->addTranslucentSphere(samples[i].center, drawn[i], sample_color(i),
                                               tracer_glow);
            }
            if (i + 1 < samples.size() && (capped[i] != 0 || capped[i + 1] != 0)) {
                m_entity->addTranslucentOrientedCone(samples[i].center, samples[i + 1].center,
                                                     drawn[i], drawn[i + 1], sample_color(i),
                                                     sample_color(i + 1), tracer_glow);
            }
        }
    }

    /// \brief Draws the map's signs as stroke text: each stroke one opaque oriented box in the
    ///   sign's colour standing on a black edge box. A sign whose index is in `s.sign_tints` (last
    ///   entry wins) is drawn in SignTint::color, glowing (GlowLevel::k_bright) when
    ///   SignTint::glow; any other sign in its own colour, unlit. The rim stays black either way.
    /// \detail A sign is skipped when its max_distance_mm > 0 and `camera_pos_mm` is farther than
    ///   that from its centre, or when it has a yaw and the camera lies behind its face
    ///   (`dot(camera - centre, facing) <= 0`). A sign without a yaw faces the camera's
    ///   horizontal direction from its centre (world +x when the camera is straight above). The
    ///   face's right is `(-facing.y, facing.x, 0)`, its up world +z. Along the stroke, a
    ///   horizontal or vertical stroke's box spans its length plus its width (square caps that
    ///   close the corners); a diagonal or zero-length stroke's spans max(length, width), so a
    ///   diagonal ends inside the bars it meets and a dot is a square. Across, each box is the
    ///   stroke's width. Along the facing the coloured box spans [-signReliefMm(height), 0] from
    ///   the sign's plane; the edge box is the same box grown by k_sign_edge_ratio * height on
    ///   every in-plane side and spans [-signDepthMm(height), -signReliefMm(height)], so the rim is
    ///   even on all sides and only the relief's thin side faces can show beside a stroke at a
    ///   grazing angle. Signs draw with `k_unlit_entity_lighting`: every face shows the sign's RGB
    ///   exactly, and the colour's alpha is ignored (opaque draw). The lighting is reset to
    ///   `k_flat_entity_lighting` afterwards.
    /// \todo ISSUE 26-10-27-10 Map signs: rim at a slant, bevel joins, regression sheet, contract
    /// gaps
    void drawSigns(FrameScene const& s, Vec3 const& camera_pos_mm) {
        std::vector<MapSign> const& signs = m_map->signs;
        m_entity->setLighting(render3d::k_unlit_entity_lighting);
        for (std::size_t i = 0; i < signs.size() && i < m_sign_strokes.size(); ++i) {
            MapSign const& sign = signs[i];
            Vec3 const centre{sign.x_mm, sign.y_mm, sign.z_mm};
            Vec3 const to_camera = camera_pos_mm - centre;
            if (sign.max_distance_mm > 0.0 && render3d::length(to_camera) > sign.max_distance_mm) {
                continue;
            }
            Vec3 facing{1.0, 0.0, 0.0};
            if (sign.yaw_rad.has_value()) {
                facing = Vec3{std::cos(*sign.yaw_rad), std::sin(*sign.yaw_rad), 0.0};
                if (render3d::dot(to_camera, facing) <= 0.0) continue;
            } else {
                double const horizontal = std::hypot(to_camera.x, to_camera.y);
                if (horizontal > 0.0) {
                    facing = Vec3{to_camera.x / horizontal, to_camera.y / horizontal, 0.0};
                }
            }
            Vec3 const face_right{-facing.y, facing.x, 0.0};
            Vec3 const face_up{0.0, 0.0, 1.0};
            RenderColor tint{sign.color.r, sign.color.g, sign.color.b, 1.0F};
            bool lit = false;
            for (SignTint const& entry : s.sign_tints) {
                if (entry.sign_index == i) {
                    tint = entry.color;
                    lit = entry.glow;
                }
            }
            float const glow = lit ? render::glowForAlpha(render::GlowLevel::k_bright, 1.0F) : 0.0F;
            SDL_FColor const color{tint.r, tint.g, tint.b, 1.0F};
            SDL_FColor const edge_color{0.0F, 0.0F, 0.0F, 1.0F};
            double const edge = render::k_sign_edge_ratio * sign.height_mm;
            double const relief = render::signReliefMm(sign.height_mm);
            double const edge_depth = render::signDepthMm(sign.height_mm) - relief;
            for (render::SignStroke const& stroke : m_sign_strokes[i]) {
                double const du = stroke.u1 - stroke.u0;
                double const dv = stroke.v1 - stroke.v0;
                double const stroke_length = std::hypot(du, dv);
                Vec3 along = face_right;
                Vec3 across = face_up;
                if (stroke_length > 0.0) {
                    along = face_right * (du / stroke_length) + face_up * (dv / stroke_length);
                    across = face_right * (-dv / stroke_length) + face_up * (du / stroke_length);
                }
                bool const diagonal = du != 0.0 && dv != 0.0;
                double const box_length = diagonal || stroke_length == 0.0
                                              ? std::max(stroke_length, stroke.width)
                                              : stroke_length + stroke.width;
                Vec3 const mid = centre + face_right * ((stroke.u0 + stroke.u1) / 2.0) +
                                 face_up * ((stroke.v0 + stroke.v1) / 2.0);
                Vec3 const half_extents{box_length / 2.0, stroke.width / 2.0, relief / 2.0};
                m_entity->addOrientedBox(mid - facing * (relief / 2.0), half_extents, facing, along,
                                         across, color, glow);
                Vec3 const edge_half_extents{box_length / 2.0 + edge, stroke.width / 2.0 + edge,
                                             edge_depth / 2.0};
                m_entity->addOrientedBox(mid - facing * (relief + edge_depth / 2.0),
                                         edge_half_extents, facing, along, across, edge_color);
            }
        }
        m_entity->setLighting(render3d::k_flat_entity_lighting);
    }

    /// \brief Appends to `*path` the first `count` entries of `entries` newest first (index
    ///   `count - 1` down to 0), stopping after the first one at least `window_ns` old at
    ///   `sim_now_ns`.
    /// \detail The tracer builders (ui::buildTracerStreak, ui::buildTracerCones) stop at the first
    ///   path point past the window, so the points after it change nothing they draw.
    static void appendTracerPath(std::vector<ui::TracerPathPoint>* path,
                                 std::deque<TrailEntry> const& entries, std::size_t count,
                                 std::int64_t sim_now_ns, std::int64_t window_ns) {
        for (std::size_t n = count; n > 0; --n) {
            TrailEntry const& entry = entries[n - 1];
            path->push_back({toRenderVec3(entry.position), entry.timestamp_ns});
            if (sim_now_ns - entry.timestamp_ns >= window_ns) return;
        }
    }

    // ISSUE 26-12-06-05 a midair disc in a replay capture is not drawn for a stretch and shows no
    // blast
    /// \brief Draws every live round's head and tracer, then the trails of rounds no longer live
    ///   and every beam trail. A sphere head is drawn at `projectileTrailRadiusMm(kind, distance
    ///   to camera_pos_mm, viewport_px_per_radian)`; a disc or bolt head keeps its pose size, its
    ///   radius raised to `projectileTrailFloorRadiusMm` at that distance; a hover-mine head keeps
    ///   the settled mine's size. A disc body (its colour's RGB scaled by
    ///   `k_disc_body_shade`) glows at `k_glow_disc_body` and gets a translucent
    ///   halo plate (`discHaloPose` of the floored disc, alpha `k_disc_halo_alpha` times the
    ///   round's fade, glow `k_glow_disc_halo`); every other head glows at
    ///   `k_glow_projectile_head`. A shockwave part is one ghost shell (`addGhostShell`: visible
    ///   from inside, where a camera inside a growing part ends up) of `projectileRadius` at the
    ///   interpolated head, alpha `k_shockwave_part_alpha * shockwaveFade * outOfMapFade`, no
    ///   tracer. Every round whose head is drawn appends its `projectileLight` (head, round colour,
    ///   drawn radius, out-of-map fade) to `m_local_lights`; flags, shockwave parts and beam-trail
    ///   rounds append none. Heads and trails are drawn at `render::poseFraction(s)` of the
    ///   current tick and at time `s.pose_ns`; a trail sample is held to the on-screen band of
    ///   `projectileTrailSampleRadiusMm` (`drawTracer`, with `camera_forward` the camera's unit
    ///   view direction).
    void drawProjectiles(FrameScene const& s, ColorPalette const& palette,
                         Vec3 const& camera_pos_mm, Vec3 const& camera_forward,
                         double viewport_px_per_radian) {
        double const frac = render::poseFraction(s);
        std::int64_t const sim_now_ns = s.pose_ns;
        float const head_glow = render::glowForAlpha(render::k_glow_projectile_head, 1.0f);
        std::vector<std::uint64_t>& live_ids = m_live_round_ids;
        live_ids.clear();
        for (ProjectileState const& p : s.projectiles) {
            if (projectileBody(p) == weapon::ProjectileType::k_flag) continue;
            live_ids.push_back(p.spawn.id);
            if (projectileBody(p) == weapon::ProjectileType::k_shockwave) {
                TickPoint const at = tickFromNanos(sim_now_ns);
                SDL_FColor part_color =
                    roundColor(palette, p.spawn.owner, p.spawn.owner_team, p.spawn.weapon);
                part_color.a = k_shockwave_part_alpha * static_cast<float>(shockwaveFade(p, at)) *
                               static_cast<float>(outOfMapFade(p, at));
                // ISSUE 26-10-19-09 Boom blaster readability
                m_entity->addGhostShell(ui::lerpVec3(toRenderVec3(p.live.prev_position),
                                                     toRenderVec3(p.live.position), frac),
                                        projectileRadius(p, at).numerical_value_in(mm), part_color);
                continue;
            }
            if (isBeamTrailProjectile(projectileBody(p))) continue;
            bool const is_disc = isDiscLikeProjectile(projectileBody(p));
            // ISSUE 26-09-19-00 Fix hover mine readability and animation
            bool const is_hover_mine = projectileBehavior(p) == weapon::ImpactBehavior::k_hover;
            double const radius_mm =
                is_disc ? MilliMeterF64{discDrawRadius(p.spawn.weapon)}.numerical_value_in(mm)
                        : projectileHeadRenderRadiusMm(projectileBody(p)).numerical_value_in(mm);
            float const fade = static_cast<float>(outOfMapFade(p, tickFromNanos(s.snapshot_ns)));
            bool const faded = fade < 1.0f;
            SDL_FColor color =
                roundColor(palette, p.spawn.owner, p.spawn.owner_team, p.spawn.weapon);
            Vec3 const head = ui::lerpVec3(toRenderVec3(p.live.prev_position),
                                           toRenderVec3(p.live.position), frac);
            if (std::optional<render::LocalLight> const light = render::projectileLight(
                    Vec3d{head.x, head.y, head.z}, {color.r, color.g, color.b}, radius_mm, fade)) {
                m_local_lights.push_back(*light);
            }

            std::vector<ui::TracerPathPoint>& path = m_tracer_path;
            path.clear();
            path.push_back({head, sim_now_ns});
            if (auto const it = m_projectile_trails.find(p.spawn.id);
                it != m_projectile_trails.end() && it->second.size() > 1) {
                appendTracerPath(&path, it->second, it->second.size() - 1, sim_now_ns,
                                 trailWindowNsForProjectile(projectileBody(p)));
            }

            drawTracer(path, projectileBody(p), radius_mm, sim_now_ns, color, fade, camera_pos_mm,
                       camera_forward, viewport_px_per_radian);
            color.a *= fade;
            double const head_floor_mm =
                projectileTrailFloorRadiusMm(render3d::length(head - camera_pos_mm),
                                             viewport_px_per_radian)
                    .numerical_value_in(mm);
            auto const add_cylinder = [&](Vec3 const& center, Vec3 const& axis, double radius,
                                          double half_length, SDL_FColor const& c, float glow) {
                if (faded) {
                    m_entity->addTranslucentOrientedCylinder(center, axis, radius, half_length, c,
                                                             glow);
                } else {
                    m_entity->addOrientedCylinder(center, axis, radius, half_length, c, glow);
                }
            };
            if (is_disc) {
                // ISSUE 26-09-07-08 Fix disc bead streak and trail art
                render::DiscPose disc = render::discPose(p);
                disc.radius_mm = std::max(disc.radius_mm, head_floor_mm);
                Vec3 const axis{disc.axis.x, disc.axis.y, disc.axis.z};
                SDL_FColor body_color = color;
                body_color.r *= render::k_disc_body_shade;
                body_color.g *= render::k_disc_body_shade;
                body_color.b *= render::k_disc_body_shade;
                add_cylinder(head, axis, disc.radius_mm, disc.half_thickness_mm, body_color,
                             render::glowForAlpha(render::k_glow_disc_body, 1.0f));
                render::DiscPose const halo = render::discHaloPose(disc);
                SDL_FColor halo_color = color;
                halo_color.a = render::k_disc_halo_alpha * fade;
                m_entity->addTranslucentOrientedCylinder(
                    head, axis, halo.radius_mm, halo.half_thickness_mm, halo_color,
                    render::glowForAlpha(render::k_glow_disc_halo, render::k_disc_halo_alpha));
            } else if (render::isBoltProjectile(projectileBody(p))) {
                // ISSUE 26-09-16-00 Fix impaler bolt, trail, viewmodel and blast visuals
                render::BoltPose const bolt = render::boltPose(p);
                Vec3 const axis{bolt.axis.x, bolt.axis.y, bolt.axis.z};
                add_cylinder(head, axis, std::max(bolt.radius_mm, head_floor_mm),
                             bolt.half_length_mm, color, head_glow);
            } else if (projectileBody(p) == weapon::ProjectileType::k_launcher_grenade) {
                render::BoltPose const shell = render::launcherGrenadePose(p);
                Vec3 const axis{shell.axis.x, shell.axis.y, shell.axis.z};
                add_cylinder(head, axis, std::max(shell.radius_mm, head_floor_mm),
                             shell.half_length_mm, color, head_glow);
            } else if (is_hover_mine) {
                // A thrown k_mine-chassis grenade draws the SAME two-disc figure (same
                // k_mine_radius_mm/half_thickness the settled deployable uses, not the grenade's
                // own head radius above -- so nothing jumps in size the instant it settles) at the
                // same payload colour as the settled mine (no blink state in flight). The tracer
                // streak above is unaffected ("Its trail stays as is").
                render::HoverMinePose const pose = render::hoverMinePose(sim_now_ns, p.spawn.id);
                render::HoverMineDiscAxes const axes = render::hoverMineDiscAxes(pose);
                double const mine_radius_mm = toMillimetersF64(k_mine_radius_mm);
                double const mine_half_thickness_mm = toMillimetersF64(k_mine_half_thickness_mm);
                SDL_FColor mine_color = mineCoreColor(projectilePayload(p));
                mine_color.a *= fade;
                add_cylinder(head, toVec3(axes.horizontal), mine_radius_mm,
                             mine_half_thickness_mm * 0.5, mine_color, head_glow);
                add_cylinder(head, toVec3(axes.vertical), mine_radius_mm,
                             mine_half_thickness_mm * 0.5, mine_color, head_glow);
            } else {
                // ISSUE 26-12-06-13 a thrown grenade's head fills the first-person corner at
                // release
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
        std::ranges::sort(live_ids);
        for (auto const& [id, entries] : m_projectile_trails) {
            if (entries.empty() || std::ranges::binary_search(live_ids, id)) continue;
            weapon::ProjectileType const kind = weapon::projectile(entries.back().weapon);
            std::int64_t const window_ns = trailWindowNsForProjectile(kind);
            // Both tracer builders draw nothing once the newest point is past the window.
            if (sim_now_ns - entries.back().timestamp_ns >= window_ns) continue;
            weapon::WeaponType const fired_by = entries.back().weapon;
            double const radius_mm = projectileHeadRenderRadiusMm(kind).numerical_value_in(mm);
            SDL_FColor const color =
                roundColor(palette, entries.back().owner, entries.back().owner_team, fired_by);

            std::vector<ui::TracerPathPoint>& path = m_tracer_path;
            path.clear();
            appendTracerPath(&path, entries, entries.size(), sim_now_ns, window_ns);

            drawTracer(path, kind, radius_mm, sim_now_ns, color, entries.back().out_of_map_fade,
                       camera_pos_mm, camera_forward, viewport_px_per_radian);
        }

        for (RoundBeam const& beam : roundBeams(s.projectiles, s.ended_rounds)) {
            drawBeamTrail(beam, palette, sim_now_ns);
        }
    }

    /// \brief Draws every explosion inside its visual lifetime as a translucent sphere growing with
    ///   age and appends its `explosionLight` (centre, weapon colour, blast radius, age fraction)
    ///   to `m_local_lights`.
    // ISSUE 26-09-20-03 Fix overcharge flood, mortar trail ellipses, kill feed clip, blast cover
    void drawExplosions(FrameScene const& s) {
        for (Explosion const& explosion : s.explosions) {
            std::int64_t const age_ns = s.snapshot_ns - toNanos(explosion.spawn_timestamp);
            if (age_ns < 0 || age_ns >= k_explosion_visual_lifetime_ns) continue;
            float const age_fraction =
                static_cast<float>(age_ns) / static_cast<float>(k_explosion_visual_lifetime_ns);
            SDL_FColor color = colorForProjectile(explosion.source_weapon);
            Vec3 const centre = toRenderVec3(explosion.position);
            double const blast_radius_mm = explosionRadius(explosion).numerical_value_in(mm);
            if (std::optional<render::LocalLight> const light = render::explosionLight(
                    Vec3d{centre.x, centre.y, centre.z}, {color.r, color.g, color.b},
                    blast_radius_mm, age_fraction)) {
                m_local_lights.push_back(*light);
            }
            color.a = 1.0f - age_fraction;
            m_entity->addTranslucentSphere(
                centre, blast_radius_mm * static_cast<double>(age_fraction), color,
                render::glowForAlpha(render::k_glow_explosion, 1.0f));
        }
    }

    static constexpr std::string_view k_stage_terrain = "terrain mesh";
    static constexpr std::string_view k_stage_structure = "structure mesh";
    static constexpr std::string_view k_stage_shadow = "sun shadow";
    static constexpr std::string_view k_stage_sky = "sky, zones and signs";

    /// \brief Builds the terrain mesh of `map` and records its highest terrain height.
    void buildTerrainStage(GameMap const& map) {
        m_terrain.emplace(m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format,
                          map);
        m_terrain_top_mm = render3d::heightRangeMm(map).max_mm;
    }

    /// \brief Builds the structure mesh of `map`.
    void buildStructureStage(GameMap const& map) {
        m_structure.emplace(m_gpu->device(), render3d::k_scene_color_format,
                            render3d::k_depth_format, map);
    }

    /// \brief Creates a new sun shadow map and draws it once from the terrain and structure depth.
    /// \pre The terrain and structure stages ran.
    /// \detail Drawn only for a map whose light casts a shadow, with the environment switch off,
    ///   and not for a map without terrain or structure geometry; otherwise the uniforms stay
    ///   noShadow().
    void buildShadowStage(GameMap const& map) {
        m_shadow.emplace(m_gpu->device());
        render::ShadowBounds const shadow_bounds =
            render::unionBounds(m_terrain->boundsMm(), m_structure->boundsMm());
        if (render::castsSunShadow(map, false) &&
            !render::sunShadowsDisabled(std::getenv(render::k_no_sun_shadows_env)) &&
            shadow_bounds.min[0] <= shadow_bounds.max[0]) {
            render::ShadowFit const fit =
                render::shadowFit(shadow_bounds, render::sunDirection(*map.skybox.sun));
            m_shadow->render(fit.size, [&](SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
                m_terrain->renderDepth(cmd, pass, fit.matrix.data());
                m_structure->renderDepth(cmd, pass, fit.matrix.data());
            });
            m_shadow_uniforms = render::packShadow(fit);
        }
    }

    /// \brief Builds the feature lights, skybox, map camera fit, spawn zones, bounds grid and sign
    ///   strokes of `map`, seeds the gameplay cameras and held aim at the map-centre ground, then
    ///   sets `map` as this renderer's map.
    void buildSkyStage(GameMap const& map) {
        m_feature_lights = render3d::featureLights(map);
        if (map.skybox.face_size > 0) {
            m_skybox.emplace(m_gpu->device(), render3d::k_scene_color_format,
                             render3d::k_depth_format, map.skybox);
        }
        m_map_camera_fit = render::makeMapSelectCamera(map, m_height, m_ui.scale, m_width);
        m_map_camera_fit_unreserved =
            render::makeMapSelectCamera(map, m_height, m_ui.scale, m_width, false);
        m_map_camera = m_map_camera_fit;
        m_spawn_zones.emplace(m_gpu->device(), render3d::k_scene_color_format,
                              render3d::k_depth_format, map);
        m_bounds_grid.emplace(
            m_gpu->device(), render3d::k_scene_color_format, render3d::k_depth_format, map,
            render::overviewRingWidthMm(m_map_camera_fit.ortho_half_height_mm, m_height));
        m_sign_strokes.reserve(map.signs.size());
        for (MapSign const& sign : map.signs) {
            std::vector<std::string> const lines = signLines(sign.content);
            m_sign_strokes.push_back(render::signStrokes(lines, sign.height_mm));
        }
        double const seed_ground_mm =
            toMillimetersF64(sampleGround(map, milliMetersF64(0.0), milliMetersF64(0.0)).height_mm);
        Vec3 const seed_pos{0.0, 0.0, seed_ground_mm};
        render::updateChaseCamera(&m_chase, seed_pos, Slice{}, m_chase_distance, map);
        render::updateThirdPersonCamera(&m_third, seed_pos, 0.0, 0.0, m_third_distance,
                                        render::k_third_height_mm, 0.0, map);
        render::updateFirstPersonCamera(&m_first, seed_pos, suit::SuitType::k_light, 0.0, 0.0, map);
        m_last_aim = Vec3d{seed_pos.x, seed_pos.y, seed_pos.z};
        m_crosshair_pick_memo.reset();
        m_pick_ground_top_mm = render3d::heightfieldTopMm(map);
        m_active = m_chase;
        m_map = &map;
    }

    /// \brief Returns every member outside the kept set (device, size, UI viewport, suit and flag
    ///   meshes, entity and star renderers, test light count) and outside the map's sub-renderers
    ///   to the value a freshly constructed renderer gives it.
    void resetMapState() {
        m_ski_dish_hold = {};
        m_ski_dish_draws.clear();
        m_step_dips.clear();
        m_body_motion_hold = {};
        m_arm_follow_hold = {};
        m_hand_follow_hold = {};
        m_thruster_aim_hold = {};
        m_jet_trails = {};
        m_debris = {};
        m_shadow_uniforms = render::noShadow();
        m_terrain_top_mm = 0.0;
        m_sign_strokes.clear();
        m_chase = Camera3D{};
        m_third = Camera3D{};
        m_first = Camera3D{};
        m_override = Camera3D{};
        m_active = Camera3D{};
        m_map_camera_fit = Camera3D{};
        m_map_camera_fit_unreserved = Camera3D{};
        m_map_fit_reserves_funnel = true;
        m_map_camera = Camera3D{};
        m_map_view = {};
        m_fov = {};
        m_chase_distance = render::k_chase_distance_default_mm;
        m_third_distance = render::k_third_distance_default_mm;
        m_third_dolly_scale = 1.0;
        m_local_lights.clear();
        m_feature_lights.clear();
        m_last_aim = Vec3d{};
        m_ego_look_aim = Vec3d{};
        m_crosshair_pick_memo.reset();
        m_pick_ground_top_mm = std::numeric_limits<double>::infinity();
        m_projectile_trails.clear();
        m_last_projectile_trail_tick_ns = -1;
        m_round_epoch = 0;
        m_override.far_mm = render::k_free_camera_far_mm;
    }

    GameMap const* m_map = nullptr;
    render::SkiDishHold m_ski_dish_hold;
    std::unordered_map<std::uint64_t, std::optional<render::SkiDishDraw>> m_ski_dish_draws;
    std::unordered_map<std::uint64_t, Length> m_step_dips;
    BodyMotionHold m_body_motion_hold;
    ArmFollowHold m_arm_follow_hold;
    HandFollowHold m_hand_follow_hold;
    ThrusterAimHold m_thruster_aim_hold;
    render::JetTrailField m_jet_trails;
    render::DebrisField m_debris;
    std::array<render::SuitMeshTable, render::k_faction_count> m_suit_meshes;
    /// The female body's table per faction (`SuitMeshUpload::female_tables`).
    std::array<render::SuitMeshTable, render::k_faction_count> m_female_suit_meshes;
    /// \brief Each faction's `buildFlagMesh` index in the entity renderer's meshes, in
    ///   `Faction` order.
    std::array<std::size_t, render::k_faction_count> m_flag_meshes{};
    /// Declared after `m_map`, so it is destroyed (and its thread joined) first.
    std::optional<render::DebrisWorker> m_debris_worker;
    int m_width = 0;
    int m_height = 0;
    std::optional<std::pair<float, float>> m_ui_mouse_override;
    render::UiViewport m_ui;  // the logical UI viewport of the m_width x m_height drawable

    std::optional<render3d::GpuContext> m_gpu;
    std::optional<render3d::TerrainRenderer> m_terrain;
    // The map's highest terrain height in mm (heightRangeMm max): a free camera above it cuts.
    double m_terrain_top_mm = 0.0;
    std::optional<render3d::StructureRenderer> m_structure;
    std::optional<render3d::ShadowMap> m_shadow;  // the map's sun shadow map, drawn once
    render::ShadowFragUniforms m_shadow_uniforms = render::noShadow();
    std::optional<render3d::EntityRenderer> m_entity;
    std::optional<render3d::StarRenderer> m_star;
    std::optional<render3d::SkyboxRenderer> m_skybox;
    std::optional<render3d::SpawnZoneRenderer> m_spawn_zones;
    std::optional<render3d::BoundsGridRenderer> m_bounds_grid;
    /// \brief Per map sign, its stroke layout, worded and laid out once per map.
    std::vector<std::vector<render::SignStroke>> m_sign_strokes;

    Camera3D m_chase;
    Camera3D m_third;
    Camera3D m_first;
    Camera3D m_override;
    Camera3D m_active;
    Camera3D m_map_camera_fit;  // the whole-map fit, built once per map by its last stage
    Camera3D m_map_camera_fit_unreserved;   // the same fit with no funnel column reserved
    bool m_map_fit_reserves_funnel = true;  // false while connecting (no funnel column drawn)
    Camera3D m_map_camera;  // applyMapView(mapCameraFit(), m_map_view), refreshed per frame
    render::MapViewState m_map_view;
    render::FovTransition m_fov;
    double m_chase_distance = render::k_chase_distance_default_mm;
    double m_third_distance = render::k_third_distance_default_mm;
    double m_third_dolly_scale = 1.0;
    /// \brief The local lights this frame's explosions, rounds and test grid emit, filled only
    ///   while the world is played, and after them the map's crystal lights (`m_feature_lights`),
    ///   added every frame; those whose sphere lies outside the view are dropped before packing.
    ///   Cleared at the start of every `drawWorld`.
    std::vector<render::LocalLight> m_local_lights;
    /// \brief The static lights of the map's crystals (render/feature_mesh.hpp featureLights),
    ///   built once per map.
    std::vector<render::LocalLight> m_feature_lights;
    /// \brief How many test lights `k_test_lights_env` asks for, read once at construction.
    int m_test_light_count = render::testLightCount(std::getenv(render::k_test_lights_env));
    Vec3d m_last_aim;
    Vec3d m_ego_look_aim;
    /// \brief The last `crosshairPick`: its centre ray and the point it found.
    struct CrosshairPickMemo {
        render3d::Ray ray;
        Vec3d point;
    };
    /// \brief `crosshairPick`'s last march, reused on an identical ray; cleared with the map.
    mutable std::optional<CrosshairPickMemo> m_crosshair_pick_memo;
    // The map's layer-0 ground top (heightfieldTopMm), bounding the crosshair and map picks.
    double m_pick_ground_top_mm = std::numeric_limits<double>::infinity();

    std::map<std::uint64_t, std::deque<TrailEntry>> m_projectile_trails;
    // Per-frame scratch of drawProjectiles and drawTracer, cleared and refilled, never shrunk:
    // the ids of the live rounds, one tracer's head-first path, and its streak samples' drawn
    // radii and narrowed flags.
    std::vector<std::uint64_t> m_live_round_ids;
    std::vector<ui::TracerPathPoint> m_tracer_path;
    std::vector<double> m_tracer_drawn;
    std::vector<std::uint8_t> m_tracer_capped;
    std::int64_t m_last_projectile_trail_tick_ns = -1;
    std::uint64_t m_round_epoch = 0;
};

}  // namespace

std::unique_ptr<Renderer> create3dRenderer(void* window, int width, int height,
                                           int ui_scale_percent, render::MeshQuality mesh_quality) {
    return std::make_unique<Renderer3d>(static_cast<SDL_Window*>(window), width, height,
                                        ui_scale_percent, mesh_quality);
}

std::unique_ptr<Renderer> create3dRenderer(void* window, GameMap const& map, int width, int height,
                                           int ui_scale_percent, render::MeshQuality mesh_quality) {
    std::unique_ptr<Renderer> renderer =
        create3dRenderer(window, width, height, ui_scale_percent, mesh_quality);
    for (RendererMapStage const& stage : renderer->mapStages(map)) stage.run();
    return renderer;
}

}  // namespace unbound
