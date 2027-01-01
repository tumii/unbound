/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/model_shot.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <ostream>
#include <string>
#include <utility>
#include <variant>

#include "src/unbound/app/offscreen_renderer.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/render/suit_model.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/shell/frame_scene.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/viewer_stage.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::app {

namespace {

constexpr int k_exit_bad_spec = 2;
constexpr int k_exit_no_render = 3;
constexpr std::int64_t k_ns_per_ms = 1'000'000;

/// \brief Degrees to radians.
double radiansOf(double degrees) { return degrees * std::numbers::pi / 180.0; }

/// \brief The inventory slot `in_hand` names.
/// \pre `in_hand` is not `ModelInHand::k_default`.
InventorySlot inHandSlot(ModelInHand in_hand) {
    return static_cast<InventorySlot>(static_cast<std::uint8_t>(in_hand) - 1);
}

/// \brief The spec's loadout: its tokens with every "default" taken from the suit default's
///   tokens, the suit `spec.suit`, through loadoutFromTokens.
Loadout resolvedLoadout(ModelShotSpec const& spec) {
    LoadoutTokens tokens = loadoutTokens(defaultLoadout(spec.suit));
    std::array<std::string*, 9> const fields{
        &tokens.melee,           &tokens.weapon_1,        &tokens.weapon_2,
        &tokens.weapon_3,        &tokens.weapon_4,        &tokens.arm_item,
        &tokens.grenade_chassis, &tokens.grenade_payload, &tokens.arm_weapon};
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (spec.loadout_tokens[i] != "default") *fields[i] = spec.loadout_tokens[i];
    }
    return loadoutFromTokens(tokens);
}

/// \brief A spec channel triple as an opaque Color.
Color colorOf(std::array<int, 3> const& rgb) {
    return Color{static_cast<U8>(rgb[0]), static_cast<U8>(rgb[1]), static_cast<U8>(rgb[2]), 255};
}

}  // namespace

/// \brief The aim point along the quantised look; see the header.
Vec3Point<ExactLength> modelShotAimTarget(PlayerState const& agent, std::uint16_t view_yaw,
                                          std::int16_t view_pitch) {
    PlayerState looking = agent;
    looking.live.look.view_yaw = view_yaw;
    looking.live.look.view_pitch = view_pitch;
    return effectiveAimTarget(looking, std::nullopt);
}

/// \brief The tick-0 world of a model shot; see the header.
WorldState buildModelShotWorld(ModelShotSpec const& spec, std::uint64_t agent_id) {
    GameMap const stage = viewerStageMap();
    double const surface_mm = spawnSurfaceHeight(stage, 0.0 * mm, 0.0 * mm).numerical_value_in(mm);
    PlayerState agent =
        makeSpawnStateOnSurface(0.0, 0.0, surface_mm, resolvedLoadout(spec), 0 * ns);
    agent.spawn.agent_id = agent_id;
    agent.spawn.team_id = spec.team;
    agent.live.body.position.z = exactLengthFromMm(std::llround(surface_mm));
    agent.live.vitals.spawn_hold_remaining_ns = 0 * ns;
    if (spec.in_hand != ModelInHand::k_default) {
        agent.live.slots.current = static_cast<std::uint8_t>(inHandSlot(spec.in_hand));
    }
    agent.live.look.view_yaw = yawToQuantum(radiansOf(spec.look_yaw_deg));
    agent.live.look.view_pitch = pitchToQuantum(radiansOf(spec.look_pitch_deg));
    agent.live.look.aim_target =
        modelShotAimTarget(agent, agent.live.look.view_yaw, agent.live.look.view_pitch);

    WorldState world;
    world.tick = tickFromNanos(0);
    world.rules.constraint = freeHeading();
    if (spec.flag_team != 0) {
        agent.live.arm.item = ArmItem::k_flag;
        agent.live.arm.items_ready = 1;
        FlagState flag;
        flag.spawn.team_id = static_cast<std::uint8_t>(spec.flag_team);
        flag.spawn.stand = agent.live.body.position;
        flag.live.phase = FlagPhase::k_carried;
        flag.live.holder = agent.spawn.agent_id;
        flag.live.position = agent.live.body.position;
        world.flags.push_back(flag);
    }
    world.agents.push_back(agent);
    return world;
}

/// \brief The spec's in-hand conflicts; see the header.
std::string modelShotSpecError(ModelShotSpec const& spec) {
    Loadout const loadout = resolvedLoadout(spec);
    if (spec.in_hand == ModelInHand::k_arm &&
        (armItem(loadout) != ArmItem::k_weapon || spec.flag_team != 0)) {
        return "in_hand arm needs an arm weapon and no flag";
    }
    if (spec.in_hand != ModelInHand::k_default &&
        loadout.weapons[static_cast<std::size_t>(inHandSlot(spec.in_hand))] ==
            weapon::WeaponType::k_none) {
        return "in_hand names an empty slot";
    }
    return {};
}

/// \brief The look-holding input; see the header.
PlayerInputState modelShotHoldInput(PlayerState const& agent) {
    PlayerInputState input;
    input.controls.view_yaw = agent.live.look.view_yaw;
    input.controls.view_pitch = agent.live.look.view_pitch;
    input.controls.aim_target =
        modelShotAimTarget(agent, agent.live.look.view_yaw, agent.live.look.view_pitch);
    return input;
}

/// \brief The body-frame look-at camera where it is defined; see the header.
std::optional<CameraPose> modelShotCameraIfDefined(ModelShotSpec const& spec,
                                                   PlayerState const& agent) {
    Vec3d const origin{static_cast<double>(toMillimeters(agent.live.body.position.x)),
                       static_cast<double>(toMillimeters(agent.live.body.position.y)),
                       static_cast<double>(toMillimeters(agent.live.body.position.z))};
    double const yaw = yawFromQuantum(agent.live.look.view_yaw);
    Vec3d const eye = render::bodyFramePoint(
        origin, yaw, Vec3d{spec.camera_at[0], spec.camera_at[1], spec.camera_at[2]});
    Vec3d const target = render::bodyFramePoint(
        origin, yaw, Vec3d{spec.look_at[0], spec.look_at[1], spec.look_at[2]});
    return render::lookAtCameraPose(eye, target);
}

/// \brief The body-frame look-at camera; see the header.
CameraPose modelShotCamera(ModelShotSpec const& spec, PlayerState const& agent) {
    return modelShotCameraIfDefined(spec, agent).value();
}

/// \brief The scene of one model picture; see the header.
FrameScene modelShotScene(ModelShotSpec const& spec, WorldState const& world,
                          WorldPresentation const& presentation, std::int64_t now_ns,
                          CameraPose const& camera, ColorPalette const& palette) {
    PlayerState const& agent = world.agents.front();
    std::int64_t const snapshot_ns = toNanos(world.tick);

    FrameSceneInput scene_input;
    scene_input.now_ns = now_ns;
    scene_input.snapshot_ns = snapshot_ns;
    scene_input.slice = world.rules.slice;
    scene_input.app_mode = AppMode::k_playing;
    scene_input.view_mode = ViewMode::k_third;
    scene_input.fly_active = false;
    scene_input.camera_override = camera;
    scene_input.look_heading_yaw = yawFromQuantum(agent.live.look.view_yaw);
    scene_input.look_view_pitch = pitchFromQuantum(agent.live.look.view_pitch);
    scene_input.ego_has_body = true;
    scene_input.ego = agent;
    if (agent.live.look.aim_target) {
        scene_input.ego_aim_point =
            Vec3d{static_cast<double>(toMillimeters(agent.live.look.aim_target->x)),
                  static_cast<double>(toMillimeters(agent.live.look.aim_target->y)),
                  static_cast<double>(toMillimeters(agent.live.look.aim_target->z))};
    }
    scene_input.ego_player = colorOf(spec.body_color);
    scene_input.ego_effect = colorOf(spec.effect_color);
    scene_input.ego_gender = spec.gender;
    scene_input.flags = world.flags;
    scene_input.presentation = presentation;
    scene_input.agent_frac = 1.0;
    scene_input.pose_frac =
        static_cast<double>(now_ns - snapshot_ns) / static_cast<double>(k_physics_tick_ns);

    FrameScene scene = buildFrameScene(scene_input, palette);
    scene.suit_model =
        render::suitModelFromToken(spec.suit_model).value_or(render::SuitModel::k_mesh);
    scene.mesh_armor = spec.mesh_armor;
    scene.death_debris = false;
    return scene;
}

/// \brief Parses, steps, renders and writes one model shot; see the header.
int runModelShot(std::vector<std::string> const& args, std::ostream& err) {
    auto const parsed = parseModelShotArgs(args);
    if (std::string const* error = std::get_if<std::string>(&parsed)) {
        err << "model-shot: " << *error << '\n';
        return k_exit_bad_spec;
    }
    auto const& [spec, out_png] = std::get<std::pair<ModelShotSpec, std::string>>(parsed);
    if (std::string const conflict = modelShotSpecError(spec); !conflict.empty()) {
        err << "model-shot: " << conflict << '\n';
        return k_exit_bad_spec;
    }

    GameMap const map = viewerStageMap();
    WorldState world = buildModelShotWorld(spec);
    WorldPresentation presentation;
    std::int64_t const ticks =
        static_cast<std::int64_t>(spec.settle_ms) * k_ns_per_ms / k_physics_tick_ns;
    for (std::int64_t tick = 0; tick < ticks; ++tick) {
        WorldInput input;
        for (PlayerState const& agent : world.agents) {
            input.agent_inputs.emplace_back(modelShotHoldInput(agent));
        }
        WorldStepEvents events;
        WorldState const before = world;
        world = stepWorld(world, input, map, nullptr, &events);
        presentation = foldWorldPresentation(presentation, before, world, events);
    }

    PlayerState const& agent = world.agents.front();
    std::optional<CameraPose> const camera = modelShotCameraIfDefined(spec, agent);
    if (!camera) {
        err << "model-shot: camera_at and look_at coincide\n";
        return k_exit_bad_spec;
    }

    std::unique_ptr<OffscreenRenderer> offscreen =
        OffscreenRenderer::create("model-shot", map, k_model_shot_width_px, k_model_shot_height_px);
    if (!offscreen) return k_exit_no_render;

    ColorPalette const palette =
        buildColorPalette(ColorSettings{}, ColorViewer{std::nullopt, k_spectator_team});
    FrameScene const scene =
        modelShotScene(spec, world, presentation, toNanos(world.tick), *camera, palette);

    HudState hud;
    hud.show_debug_panel = false;
    hud.overlays_hidden = true;
    if (!offscreen->shoot(scene, hud, palette, out_png)) {
        err << "model-shot: failed to write '" << out_png << "'\n";
        return k_exit_no_render;
    }
    return 0;
}

}  // namespace unbound::app
