/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/scene_viewer/scene_runner.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <numbers>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <variant>

#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/physics/ballistic_aim.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/rules/spawn_state.hpp"
#include "src/unbound/shell/color_settings.hpp"
#include "src/unbound/shell/spawn_hold.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/projectile.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::tools {

namespace {

// The loadout one agent spec spawns with; see resolveLoadout.
Loadout resolveAgentLoadout(SceneAgentSpec const& spec, GameConfig const& config) {
    Loadout loadout = spec.loadout_index == 0 ? defaultLoadout(spec.suit)
                                              : loadoutFromConfig(config, spec.loadout_index);
    ArmItem const arm_item = spec.arm_item.value_or(armItem(loadout));
    if (spec.weapons.has_value()) loadout.weapons = *spec.weapons;
    weapon::WeaponType const loadout_arm = armWeapon(loadout);
    weapon::WeaponType const throwable = spec.grenade.value_or(
        weapon::isArmThrowable(loadout_arm) ? loadout_arm : weapon::k_default_arm_throw);
    setArmChoices(loadout, arm_item, weapon::behavior(throwable), weapon::payload(throwable),
                  loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)]);
    return sanitizeLoadout(loadout);
}

std::string deployableKindToken(DeployableKind kind) {
    switch (kind) {
        case DeployableKind::k_box:
            return "box";
        case DeployableKind::k_mine:
            return "mine";
        case DeployableKind::k_protector_turret:
            return "protector";
        case DeployableKind::k_marker_turret:
            return "marker";
    }
    return "box";
}

std::string flagPhaseToken(FlagPhase phase) {
    switch (phase) {
        case FlagPhase::k_home:
            return "home";
        case FlagPhase::k_carried:
            return "carried";
        case FlagPhase::k_flying:
            return "flying";
        case FlagPhase::k_dropped:
            return "dropped";
    }
    return "home";
}

std::string damageSourceToken(DamageSource source) {
    switch (source) {
        case DamageSource::k_projectile:
            return "projectile";
        case DamageSource::k_explosion:
            return "explosion";
        case DamageSource::k_melee:
            return "melee";
        case DamageSource::k_environment:
            return "environment";
    }
    return "environment";
}

std::string flagEventKindToken(FlagEventKind kind) {
    switch (kind) {
        case FlagEventKind::k_grabbed:
            return "grabbed";
        case FlagEventKind::k_dropped:
            return "dropped";
        case FlagEventKind::k_thrown:
            return "thrown";
        case FlagEventKind::k_returned:
            return "returned";
        case FlagEventKind::k_captured:
            return "captured";
    }
    return "grabbed";
}

void appendLine(std::string* out, std::string const& line) {
    *out += line;
    *out += '\n';
}

/// \brief Copies every `color_` key's value (`color_scheme`, each override colour and percent) of
///   `from` into `to`; every other field of `to` is left as it was.
void copyColorKeys(GameConfig const& from, GameConfig& to) {
    for (FieldDescriptor const& field : fieldDescriptors()) {
        if (!field.key.starts_with("color_")) continue;
        std::visit(
            [&](auto const& spec) {
                using Spec = std::decay_t<decltype(spec)>;
                if constexpr (std::is_same_v<Spec, ColorField>) {
                    to.*spec.r = from.*spec.r;
                    to.*spec.g = from.*spec.g;
                    to.*spec.b = from.*spec.b;
                } else if constexpr (!std::is_same_v<Spec, BindingField>) {
                    to.*spec.member = from.*spec.member;
                }
            },
            field.spec);
    }
}

}  // namespace

std::string sceneConfigDir() {
    if (char const* env_dir = std::getenv("UNBOUND_CONFIG_DIR");
        env_dir != nullptr && env_dir[0] != '\0') {
        return env_dir;
    }
    return platform::resolveRuntimePath("configs");
}

GameConfig loadSceneConfig(SceneScript const& script) {
    bool const any_saved_loadout = std::ranges::any_of(
        script.agents, [](SceneAgentSpec const& agent) { return agent.loadout_index != 0; });
    GameConfig const saved_set = loadGameConfigNamedSet(sceneConfigDir(), "default");
    if (any_saved_loadout) return saved_set;
    GameConfig config;
    copyColorKeys(saved_set, config);
    return config;
}

ColorPalette scenePalette(GameConfig const& config, WorldState const& world) {
    ColorViewer viewer{std::nullopt, k_spectator_team};
    if (!world.agents.empty()) {
        viewer =
            ColorViewer{world.agents.front().spawn.agent_id, world.agents.front().spawn.team_id};
    }
    return buildColorPalette(shell::colorSettingsFromConfig(config), viewer);
}

Loadout resolveLoadout(SceneScript const& script, GameConfig const& config) {
    return resolveAgentLoadout(script.agents.front(), config);
}

PlayerState spawnOnSurface(GameMap const& map, PlayerState state) {
    MilliMeterF64 const x_mm =
        milliMetersF64(static_cast<double>(toMillimeters(state.live.body.position.x)));
    MilliMeterF64 const y_mm =
        milliMetersF64(static_cast<double>(toMillimeters(state.live.body.position.y)));
    MilliMeterF64 const surface = spawnSurfaceHeight(map, x_mm, y_mm);
    state.live.body.position.z = exactLengthFromMm(std::llround(toMillimetersF64(surface)));
    return state;
}

Vec3Point<ExactLength> aimTargetFor(PlayerState const& agent, std::uint16_t view_yaw,
                                    std::int16_t view_pitch) {
    double const yaw = yawFromQuantum(view_yaw);
    double const pitch = pitchFromQuantum(view_pitch);
    Vec3<Length> const eye = eyePoint(agent);
    double const fx = eye.x.numerical_value_in(mm);
    double const fy = eye.y.numerical_value_in(mm);
    double const fz = eye.z.numerical_value_in(mm);
    double const dx = std::cos(pitch) * std::cos(yaw);
    double const dy = std::cos(pitch) * std::sin(yaw);
    double const dz = std::sin(pitch);
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(fx + dx * k_aim_distance_mm)),
                                  exactLengthFromMm(std::llround(fy + dy * k_aim_distance_mm)),
                                  exactLengthFromMm(std::llround(fz + dz * k_aim_distance_mm))};
}

SceneSetup buildSceneSetup(SceneScript const& script, GameMap const& base_map,
                           GameConfig const& config) {
    SceneSetup setup;
    setup.map = base_map;
    WorldState& world = setup.world;
    world.tick = tickFromNanos(0);
    world.rules.constraint = freeHeading();

    auto const ego_relative_slot = static_cast<std::ptrdiff_t>(base_map.structures.size());
    for (SceneStructureSpec const& spec : script.structures) {
        StructurePrimitive structure;
        structure.kind =
            spec.kind == SceneStructureKind::k_box ? StructureKind::k_box : StructureKind::k_wedge;
        structure.center_x_mm = spec.center_mm.x;
        structure.center_y_mm = spec.center_mm.y;
        structure.center_z_mm = spec.center_mm.z;
        structure.half_x_mm = spec.half_extents_mm.x;
        structure.half_y_mm = spec.half_extents_mm.y;
        structure.half_z_mm = spec.half_extents_mm.z;
        structure.yaw_rad = spec.yaw_deg * std::numbers::pi / 180.0;
        structure.style = setup.map.structure_style;
        setup.map.structures.push_back(structure);
    }

    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        SceneAgentSpec const& spec = script.agents[i];
        Loadout const loadout = resolveAgentLoadout(spec, config);
        PlayerState state = makeSpawnState(setup.map, spec.x_mm, spec.y_mm, loadout,
                                           spawnHoldFromDelay(spec.hold_ms.value_or(0) / 1000.0));
        if (spec.armor_pct.has_value()) {
            state.live.vitals.armor = static_cast<decltype(state.live.vitals.armor)>(std::llround(
                static_cast<double>(state.live.vitals.armor) * *spec.armor_pct / 100.0));
        }
        if (spec.energy_pct.has_value()) {
            state.live.vitals.energy = static_cast<decltype(state.live.vitals.energy)>(std::llround(
                static_cast<double>(state.live.vitals.energy) * *spec.energy_pct / 100.0));
        }
        if (spec.shield_pct.has_value()) {
            state.live.vitals.shield = static_cast<decltype(state.live.vitals.shield)>(std::llround(
                static_cast<double>(state.live.vitals.shield) * *spec.shield_pct / 100.0));
            state.live.vitals.last_damage = world.tick;
        }
        state.spawn.agent_id = static_cast<std::uint64_t>(i);
        state.spawn.team_id = static_cast<std::uint8_t>(spec.team);
        state.live.look.view_yaw = yawToQuantum(spec.yaw_deg * std::numbers::pi / 180.0);
        state.live.look.view_pitch = pitchToQuantum(spec.pitch_deg * std::numbers::pi / 180.0);
        bool const skip_ground_clamp = i == 0 && script.spawn == SceneSpawn::k_air;
        if (spec.z_mm.has_value()) {
            state.live.body.position.z = exactLengthFromMm(std::llround(*spec.z_mm));
        } else if (!skip_ground_clamp) {
            state = spawnOnSurface(setup.map, state);
        }
        if (spec.slot.has_value() && loadout.weapons[*spec.slot] != weapon::WeaponType::k_none) {
            state.live.slots.current = *spec.slot;
        }
        world.agents.push_back(state);
    }

    if (script.flags) {
        PlayerState& ego = world.agents[0];
        ego.live.arm.item = ArmItem::k_flag;
        ego.live.arm.items_ready = 1;

        Vec3Point<ExactLength> const stand_point{ego.live.body.position.x + exactLengthFromMm(4000),
                                                 ego.live.body.position.y - exactLengthFromMm(2500),
                                                 ego.live.body.position.z};
        FlagState home_flag;
        home_flag.spawn.team_id = 2;
        home_flag.live.phase = FlagPhase::k_home;
        home_flag.spawn.stand = stand_point;
        home_flag.live.position = stand_point;
        world.flags.push_back(home_flag);

        FlagState carried_flag;
        carried_flag.spawn.team_id = 2;
        carried_flag.live.phase = FlagPhase::k_carried;
        carried_flag.live.holder = ego.spawn.agent_id;
        carried_flag.live.position = ego.live.body.position;
        carried_flag.spawn.stand = stand_point;
        world.flags.push_back(carried_flag);

        if (script.flag_dropped) {
            Vec3Point<ExactLength> const dropped_point{
                ego.live.body.position.x + exactLengthFromMm(6000),
                ego.live.body.position.y + exactLengthFromMm(2500), ego.live.body.position.z};
            FlagState dropped_flag;
            dropped_flag.spawn.team_id = 1;
            dropped_flag.live.phase = FlagPhase::k_dropped;
            dropped_flag.spawn.stand = dropped_point;
            dropped_flag.live.position = dropped_point;
            dropped_flag.live.return_remaining_ns = fromNanos(42LL * 1'000'000'000LL);
            world.flags.push_back(dropped_flag);
        }
    }

    if (script.flag_ahead_mm.has_value()) {
        PlayerState const& ego = world.agents[0];
        Vec3Point<ExactLength> const stand_point{
            ego.live.body.position.x + exactLengthFromMm(std::llround(*script.flag_ahead_mm)),
            ego.live.body.position.y, ego.live.body.position.z};
        FlagState ahead_flag;
        ahead_flag.spawn.team_id = 2;
        if (script.zone_owner.has_value()) {
            ahead_flag.spawn.team_id = k_merc_team;
            ahead_flag.spawn.zone_index = 0;
            ahead_flag.live.owner_team = static_cast<std::uint8_t>(*script.zone_owner);
        }
        ahead_flag.live.phase = FlagPhase::k_home;
        ahead_flag.spawn.stand = stand_point;
        ahead_flag.live.position = stand_point;
        world.flags.push_back(ahead_flag);
    }

    if (script.pole.has_value()) {
        PlayerState const& ego = world.agents[0];
        StructurePrimitive pole;
        pole.kind = StructureKind::k_frustum;
        pole.center_x_mm =
            static_cast<double>(toMillimeters(ego.live.body.position.x)) + script.pole->distance_mm;
        pole.center_y_mm = static_cast<double>(toMillimeters(ego.live.body.position.y));
        pole.half_z_mm = script.pole->height_mm * 0.5;
        pole.center_z_mm =
            static_cast<double>(toMillimeters(ego.live.body.position.z)) + pole.half_z_mm;
        pole.radius_mm = script.pole->radius_mm;
        pole.top_radius_mm = script.pole->radius_mm;
        pole.style = setup.map.structure_style;
        setup.map.structures.insert(setup.map.structures.begin() + ego_relative_slot, pole);
    }

    if (script.box_ahead_mm.has_value()) {
        PlayerState const& ego = world.agents[0];
        StructurePrimitive box;
        box.kind = StructureKind::k_box;
        box.center_x_mm =
            static_cast<double>(toMillimeters(ego.live.body.position.x)) + *script.box_ahead_mm;
        box.center_y_mm = static_cast<double>(toMillimeters(ego.live.body.position.y));
        box.half_x_mm = 1000.0;
        box.half_y_mm = 1000.0;
        box.half_z_mm = 1000.0;
        box.center_z_mm =
            static_cast<double>(toMillimeters(ego.live.body.position.z)) + box.half_z_mm;
        box.yaw_rad = script.box_yaw_deg * std::numbers::pi / 180.0;

        box.style = setup.map.structure_style;
        auto const to_layer_rgba = [](std::array<float, 4> const& c) {
            return LayerRgba{c[0], c[1], c[2], c[3]};
        };
        if (script.box_style.fill_color)
            box.style.fill_color = to_layer_rgba(*script.box_style.fill_color);
        if (script.box_style.grid_color)
            box.style.grid_color = to_layer_rgba(*script.box_style.grid_color);
        if (script.box_style.outline_color) {
            box.style.outline_color = to_layer_rgba(*script.box_style.outline_color);
        }
        std::ptrdiff_t const after_pole = ego_relative_slot + (script.pole.has_value() ? 1 : 0);
        setup.map.structures.insert(setup.map.structures.begin() + after_pole, box);
    }

    for (std::size_t i = 0; i < script.agents.size(); ++i) {
        SceneAgentSpec const& spec = script.agents[i];
        if (spec.flag_team == 0) continue;
        PlayerState& agent = world.agents[i];
        agent.live.arm.item = ArmItem::k_flag;
        agent.live.arm.items_ready = 1;

        FlagState flag;
        flag.spawn.team_id = static_cast<std::uint8_t>(spec.flag_team);
        flag.live.phase = FlagPhase::k_carried;
        flag.live.holder = agent.spawn.agent_id;
        flag.live.position = agent.live.body.position;
        flag.spawn.stand = agent.live.body.position;
        world.flags.push_back(flag);
    }

    for (Vec3d const& point : script.rubber_patches) {
        world.rubber_patches.push_back(
            RubberPatch{.center = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(point.x)),
                                                         exactLengthFromMm(std::llround(point.y)),
                                                         exactLengthFromMm(std::llround(point.z))},
                        .source_weapon = weapon::WeaponType::k_grenade_impact_rubber,
                        .spawn_tick = world.tick});
    }

    return setup;
}

namespace {

/// \brief The agent of `world` whose `agent_id` is `agent_id`, or nullptr when it is absent.
PlayerState const* liveAgent(WorldState const& world, std::int64_t agent_id) {
    for (PlayerState const& candidate : world.agents) {
        if (static_cast<std::int64_t>(candidate.spawn.agent_id) == agent_id) return &candidate;
    }
    return nullptr;
}

/// \brief `agent` facing `target`'s capsule centre from `eyePoint(agent)`: the aim target is the
///   capsule centre, the view `yawToQuantum(atan2(dy, dx))`, `pitchToQuantum(atan2(dz, hypot(dx,
///   dy)))` with `(dx, dy, dz)` the centre minus the eye in mm.
SceneAim facingCapsule(PlayerState const& agent, PlayerState const& target) {
    Vec3Point<ExactLength> const point = agentCapsuleCentre(target);
    Vec3<Length> const eye = eyePoint(agent);
    double const dx = static_cast<double>(toMillimeters(point.x)) - eye.x.numerical_value_in(mm);
    double const dy = static_cast<double>(toMillimeters(point.y)) - eye.y.numerical_value_in(mm);
    double const dz = static_cast<double>(toMillimeters(point.z)) - eye.z.numerical_value_in(mm);
    return SceneAim{.aim_target = point,
                    .view_yaw = yawToQuantum(std::atan2(dy, dx)),
                    .view_pitch = pitchToQuantum(std::atan2(dz, std::hypot(dx, dy)))};
}

}  // namespace

WorldInput sceneInputsForTick(SceneScript const& script, WorldState const& world,
                              std::int64_t tick) {
    WorldInput world_input;
    for (PlayerState const& agent : world.agents) {
        int const agent_index = static_cast<int>(agent.spawn.agent_id);
        PlayerInputState input =
            agent_index >= 0 && static_cast<std::size_t>(agent_index) < script.agents.size()
                ? inputForTick(script, agent_index, tick)
                : PlayerInputState{};
        if (script.laser && agent_index == 0) {
            PlayerState held_after_switch = agent;
            std::optional<std::uint8_t> const pending_slot = input.intents.select_slot;
            if (pending_slot.has_value()) held_after_switch.live.slots.current = *pending_slot;
            if (!guidedCarrierCurrent(held_after_switch)) input.controls.laser_held = true;
        }

        std::optional<SceneAimLead> const aim_lead = aimLeadForTick(script, agent_index, tick);
        PlayerState const* lead_target =
            aim_lead.has_value() ? liveAgent(world, aim_lead->target_agent) : nullptr;
        std::optional<int> const aim_target_agent = aimAtTargetForTick(script, agent_index, tick);
        PlayerState const* target =
            aim_target_agent.has_value() ? liveAgent(world, *aim_target_agent) : nullptr;

        std::optional<Vec3d> const aim_point = aimPointForTick(script, agent_index, tick);
        if (lead_target != nullptr) {
            std::uint8_t const slot = input.intents.select_slot.value_or(agent.live.slots.current);
            std::optional<SceneAim> const solved = leadAim(agent, slot, *lead_target);
            SceneAim const aim = laggedAim(
                agent, solved.value_or(facingCapsule(agent, *lead_target)), aim_lead->lag_ms);
            input.controls.view_yaw = aim.view_yaw;
            input.controls.view_pitch = aim.view_pitch;
            input.controls.aim_target = aim.aim_target;
            PlayerState held = agent;
            held.live.slots.current = slot;
            if (solved.has_value() && ballisticAimApplies(held, slot, world.rules.constraint)) {
                input.controls.laser_held = !agent.live.look.laser_on;
            }
        } else if (aim_point.has_value()) {
            input.controls.aim_target =
                Vec3Point<ExactLength>{exactLengthFromMm(std::llround(aim_point->x)),
                                       exactLengthFromMm(std::llround(aim_point->y)),
                                       exactLengthFromMm(std::llround(aim_point->z))};
        } else if (target != nullptr) {
            SceneAim const aim = facingCapsule(agent, *target);
            input.controls.view_yaw = aim.view_yaw;
            input.controls.view_pitch = aim.view_pitch;
            input.controls.aim_target = aim.aim_target;
        } else if (aim_lead.has_value() || aim_target_agent.has_value()) {
            double const alpha = 10.0 / static_cast<double>(k_scene_aim_hold_level_ms + 10);
            std::int16_t const held_pitch = agent.live.look.view_pitch;
            std::int16_t const band_pitch =
                std::clamp(held_pitch, static_cast<std::int16_t>(-k_scene_aim_hold_pitch_band),
                           k_scene_aim_hold_pitch_band);
            input.controls.view_yaw = agent.live.look.view_yaw;
            input.controls.view_pitch = static_cast<std::int16_t>(
                held_pitch + std::llround(alpha * static_cast<double>(band_pitch - held_pitch)));
            input.controls.aim_target =
                aimTargetFor(agent, input.controls.view_yaw, input.controls.view_pitch);
        } else {
            input.controls.aim_target =
                aimTargetFor(agent, input.controls.view_yaw, input.controls.view_pitch);
        }
        world_input.agent_inputs.push_back(input);
    }
    return world_input;
}

std::optional<CameraPose> sceneFreeCameraPose(SceneScript const& script, WorldState const& world) {
    if (script.camera != SceneCamera::k_free || !script.camera_at || !script.look_at) {
        return std::nullopt;
    }
    Vec3d eye = *script.camera_at;
    Vec3d target = *script.look_at;
    if (script.camera_frame == SceneCameraFrame::k_body) {
        PlayerState const* agent = nullptr;
        for (PlayerState const& candidate : world.agents) {
            if (static_cast<std::int64_t>(candidate.spawn.agent_id) == script.camera_agent) {
                agent = &candidate;
                break;
            }
        }
        if (agent == nullptr) return std::nullopt;
        Vec3d const origin{static_cast<double>(toMillimeters(agent->live.body.position.x)),
                           static_cast<double>(toMillimeters(agent->live.body.position.y)),
                           static_cast<double>(toMillimeters(agent->live.body.position.z))};
        double const yaw = yawFromQuantum(agent->live.look.view_yaw);
        eye = render::bodyFramePoint(origin, yaw, eye);
        target = render::bodyFramePoint(origin, yaw, target);
    }
    return render::lookAtCameraPose(eye, target);
}

std::optional<CameraPose> sceneOrbitCameraPose(SceneScript const& script, WorldState const& world) {
    if (script.camera != SceneCamera::k_front && script.camera != SceneCamera::k_back &&
        script.camera != SceneCamera::k_side && script.camera != SceneCamera::k_top) {
        return std::nullopt;
    }
    auto const agent = std::ranges::find_if(world.agents, [&script](PlayerState const& candidate) {
        return static_cast<std::int64_t>(candidate.spawn.agent_id) == script.camera_agent;
    });
    if (agent == world.agents.end()) return std::nullopt;

    Vec3Point<ExactLength> const centre = agentCapsuleCentre(*agent);
    Vec3d const pivot{static_cast<double>(toMillimeters(centre.x)),
                      static_cast<double>(toMillimeters(centre.y)),
                      static_cast<double>(toMillimeters(centre.z))};
    double const d = script.distance_mm;
    Vec3d offset_rfu;
    switch (script.camera) {
        case SceneCamera::k_front:
            offset_rfu = Vec3d{0.0, d, 0.0};
            break;
        case SceneCamera::k_back:
            offset_rfu = Vec3d{0.0, -d, 0.0};
            break;
        case SceneCamera::k_side:
            offset_rfu = Vec3d{d, 0.0, 0.0};
            break;
        default:
            offset_rfu = Vec3d{0.0, -d / std::tan(k_camera_pitch_limit_rad), d};
            break;
    }
    double const yaw = yawFromQuantum(agent->live.look.view_yaw);
    return render::lookAtCameraPose(render::bodyFramePoint(pivot, yaw, offset_rfu), pivot);
}

SceneTick stepScene(SceneScript const& script, WorldState const& world, GameMap const& map,
                    std::int64_t tick) {
    SceneTick result;
    WorldInput const input = sceneInputsForTick(script, world, tick);
    result.world = stepWorld(world, input, map, nullptr, &result.events);
    return result;
}

void appendTrace(std::string* out, WorldState const& world, WorldStepEvents const& events) {
    char line[512];
    std::snprintf(line, sizeof(line), "tick %lld", static_cast<long long>(toNanos(world.tick)));
    appendLine(out, line);

    for (PlayerState const& agent : world.agents) {
        PresentationSample sample;
        for (PresentationSample const& candidate : events.presentation) {
            if (candidate.agent_id == agent.spawn.agent_id) sample = candidate;
        }
        std::snprintf(
            line, sizeof(line),
            "agent %llu %d %lld %lld %lld %lld %lld %lld %d %d %d %d %s %d %s %d %d %d "
            "%d %ld %ld %ld",
            static_cast<unsigned long long>(agent.spawn.agent_id),
            static_cast<int>(agent.spawn.team_id),
            static_cast<long long>(toMillimeters(agent.live.body.position.x)),
            static_cast<long long>(toMillimeters(agent.live.body.position.y)),
            static_cast<long long>(toMillimeters(agent.live.body.position.z)),
            static_cast<long long>(agent.live.body.velocity.x.numerical_value_in(mm / s)),
            static_cast<long long>(agent.live.body.velocity.y.numerical_value_in(mm / s)),
            static_cast<long long>(agent.live.body.velocity.z.numerical_value_in(mm / s)),
            agent.live.vitals.armor, agent.live.vitals.shield, agent.live.vitals.energy,
            static_cast<int>(agent.live.slots.current),
            std::string(weapon::name(currentWeapon(agent))).c_str(),
            static_cast<int>(agent.live.arm.items_ready),
            std::string(armItemToken(agent.live.arm.item)).c_str(), agent.live.body.skiing ? 1 : 0,
            agent.live.body.ski_locked ? 1 : 0, sample.ski_lock_assisting ? 1 : 0,
            sample.ski_preparing ? 1 : 0, std::lround(sample.ski_axis.x * 1000.0),
            std::lround(sample.ski_axis.y * 1000.0), std::lround(sample.ski_axis.z * 1000.0));
        appendLine(out, line);
    }

    for (ProjectileState const& projectile : world.projectiles) {
        std::snprintf(
            line, sizeof(line), "projectile %llu %llu %s %lld %lld %lld %lld %lld %lld",
            static_cast<unsigned long long>(projectile.spawn.id),
            static_cast<unsigned long long>(projectile.spawn.owner),
            std::string(weapon::name(projectileBody(projectile))).c_str(),
            static_cast<long long>(toMillimeters(projectile.live.position.x)),
            static_cast<long long>(toMillimeters(projectile.live.position.y)),
            static_cast<long long>(toMillimeters(projectile.live.position.z)),
            static_cast<long long>(projectile.live.velocity.x.numerical_value_in(mm / s)),
            static_cast<long long>(projectile.live.velocity.y.numerical_value_in(mm / s)),
            static_cast<long long>(projectile.live.velocity.z.numerical_value_in(mm / s)));
        appendLine(out, line);
    }

    for (DeployableState const& deployable : world.deployables) {
        std::snprintf(line, sizeof(line), "deployable %llu %llu %s %lld %lld %lld %d %d",
                      static_cast<unsigned long long>(deployable.spawn.id),
                      static_cast<unsigned long long>(deployable.spawn.owner),
                      deployableKindToken(deployable.spawn.kind).c_str(),
                      static_cast<long long>(toMillimeters(deployable.live.center.x)),
                      static_cast<long long>(toMillimeters(deployable.live.center.y)),
                      static_cast<long long>(toMillimeters(deployable.live.center.z)),
                      deployable.live.hitpoints, deployable.live.mine_armed ? 1 : 0);
        appendLine(out, line);
    }

    for (std::size_t i = 0; i < world.flags.size(); ++i) {
        FlagState const& flag = world.flags[i];
        std::snprintf(line, sizeof(line), "flag %zu %d %s %llu %lld %lld %lld", i,
                      static_cast<int>(flag.spawn.team_id), flagPhaseToken(flag.live.phase).c_str(),
                      static_cast<unsigned long long>(flag.live.holder),
                      static_cast<long long>(toMillimeters(flag.live.position.x)),
                      static_cast<long long>(toMillimeters(flag.live.position.y)),
                      static_cast<long long>(toMillimeters(flag.live.position.z)));
        appendLine(out, line);
    }

    for (DamageEvent const& event : events.damage) {
        std::snprintf(line, sizeof(line), "event damage %llu %llu %d %s",
                      static_cast<unsigned long long>(event.source_owner),
                      static_cast<unsigned long long>(event.target_agent), event.amount,
                      damageSourceToken(event.source).c_str());
        appendLine(out, line);
    }
    for (DeathEvent const& event : events.deaths) {
        std::snprintf(line, sizeof(line), "event death %llu %llu",
                      static_cast<unsigned long long>(event.killer),
                      static_cast<unsigned long long>(event.victim));
        appendLine(out, line);
    }
    for (FireEvent const& event : events.fires) {
        std::snprintf(line, sizeof(line), "event fire %llu %llu %s",
                      static_cast<unsigned long long>(event.owner),
                      static_cast<unsigned long long>(event.projectile_id),
                      std::string(weapon::name(weapon::projectile(event.weapon))).c_str());
        appendLine(out, line);
    }
    for (ExplosionEvent const& event : events.explosions) {
        std::snprintf(line, sizeof(line), "event explosion %llu %llu %s %lld %lld %lld",
                      static_cast<unsigned long long>(event.owner),
                      static_cast<unsigned long long>(event.projectile_id),
                      std::string(weapon::name(weapon::projectile(event.weapon))).c_str(),
                      static_cast<long long>(toMillimeters(event.position.x)),
                      static_cast<long long>(toMillimeters(event.position.y)),
                      static_cast<long long>(toMillimeters(event.position.z)));
        appendLine(out, line);
    }
    for (DespawnEvent const& event : events.despawns) {
        std::snprintf(line, sizeof(line), "event despawn %llu %llu %s",
                      static_cast<unsigned long long>(event.owner),
                      static_cast<unsigned long long>(event.projectile_id),
                      std::string(weapon::name(weapon::projectile(event.weapon))).c_str());
        appendLine(out, line);
    }
    for (MeleeSwingEvent const& event : events.melee_swings) {
        std::snprintf(line, sizeof(line), "event melee %llu",
                      static_cast<unsigned long long>(event.owner));
        appendLine(out, line);
    }
    for (DeployableDamageEvent const& event : events.deployable_damage) {
        std::snprintf(line, sizeof(line), "event deployable_damage %llu %llu %d",
                      static_cast<unsigned long long>(event.source_owner),
                      static_cast<unsigned long long>(event.deployable_id), event.amount);
        appendLine(out, line);
    }
    for (DeployableDestroyedEvent const& event : events.deployable_destroyed) {
        std::snprintf(line, sizeof(line), "event deployable_destroyed %llu %llu",
                      static_cast<unsigned long long>(event.killer),
                      static_cast<unsigned long long>(event.deployable_id));
        appendLine(out, line);
    }
    for (FlagEvent const& event : events.flags) {
        std::snprintf(line, sizeof(line), "event flag %s %llu %d %d %d",
                      flagEventKindToken(event.kind).c_str(),
                      static_cast<unsigned long long>(event.agent),
                      static_cast<int>(event.flag_team), static_cast<int>(event.agent_team),
                      static_cast<int>(event.zone_index));
        appendLine(out, line);
    }
    for (BucklerBlockEvent const& event : events.buckler_blocks) {
        std::snprintf(line, sizeof(line), "event buckler_block %llu %llu %d %s %lld %lld %lld %d",
                      static_cast<unsigned long long>(event.source_owner),
                      static_cast<unsigned long long>(event.target_agent), event.absorbed,
                      std::string(weapon::name(event.weapon)).c_str(),
                      static_cast<long long>(toMillimeters(event.position.x)),
                      static_cast<long long>(toMillimeters(event.position.y)),
                      static_cast<long long>(toMillimeters(event.position.z)),
                      event.dropped ? 1 : 0);
        appendLine(out, line);
    }
}

bool writeSceneTrace(std::string const& tag, std::string const& path, std::string const& trace) {
    if (path == "-") {
        bool const written = std::fwrite(trace.data(), 1, trace.size(), stdout) == trace.size();
        if (std::fflush(stdout) == 0 && written) return true;
        std::fprintf(stderr, "%s: cannot write '%s'\n", tag.c_str(), path.c_str());
        return false;
    }
    std::filesystem::path const fs_path(path);
    if (fs_path.has_parent_path()) {
        std::error_code error_code;
        std::filesystem::create_directories(fs_path.parent_path(), error_code);
    }
    std::ofstream file(path, std::ios::binary);
    file.write(trace.data(), static_cast<std::streamsize>(trace.size()));
    file.flush();
    if (!file) {
        std::fprintf(stderr, "%s: cannot write '%s'\n", tag.c_str(), path.c_str());
        return false;
    }
    return true;
}

std::optional<std::int64_t> firstDivergingSignature(
    std::vector<std::vector<std::int64_t>> const& a,
    std::vector<std::vector<std::int64_t>> const& b) {
    std::size_t const n = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < n; ++i) {
        if (a[i] != b[i]) return static_cast<std::int64_t>(i);
    }
    if (a.size() != b.size()) return static_cast<std::int64_t>(n);
    return std::nullopt;
}

std::optional<std::int64_t> firstDivergingTick(SceneScript const& script, GameMap const& base_map,
                                               GameConfig const& config, std::int64_t last_tick) {
    auto const run = [&]() {
        std::vector<std::vector<std::int64_t>> signatures;
        SceneSetup setup = buildSceneSetup(script, base_map, config);
        signatures.push_back(worldSignature(setup.world));
        for (std::int64_t tick = 0; tick <= last_tick; ++tick) {
            SceneTick const stepped = stepScene(script, setup.world, setup.map, tick);
            setup.world = stepped.world;
            signatures.push_back(worldSignature(setup.world));
        }
        return signatures;
    };
    return firstDivergingSignature(run(), run());
}

std::vector<std::int64_t> sceneShotsInTick(SceneScript const& script, std::int64_t tick) {
    std::vector<std::int64_t> shots;
    for (std::int64_t const m : script.shots_ms) {
        if (m >= 0 && m / k_scene_tick_ms == tick) shots.push_back(m);
    }
    std::sort(shots.begin(), shots.end());
    return shots;
}

std::int64_t lastSceneTick(SceneScript const& script) {
    std::int64_t last_ms = script.shots_ms.empty() ? 0 : script.shots_ms.back();
    last_ms = std::max(last_ms, script.until_ms);
    for (SceneAction const& action : script.actions) {
        last_ms = std::max(last_ms, action.at_ms + action.duration_ms);
    }
    return last_ms / k_scene_tick_ms;
}

}  // namespace unbound::tools
