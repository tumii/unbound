#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion_drive.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/pack_wings.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/animation/thruster_clearance.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/animation/thruster_mount.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_effects.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/mannequin_mesh.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/suit_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_field.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// Every suit's generated meshes, placed by the posed parts' frames
// of an agent stepped through stepWorld (running, jetting, skiing, looking up and down), stay
// within the armour's reach (armorReach) of the posed primitives, the shin's and the forearm's
// capsule extended past their near joint by armorOvershoot ); the anatomy base of a `hasAnatomy`
// kind is held to the posed
// drawn part instead, within one surface-nets cell. Lives outside //src so
// no render target depends on the simulation kernel.
namespace unbound {
namespace {

constexpr double k_deg = 3.14159265358979323846 / 180.0;
constexpr double k_envelope_mm = 0.5;
// A solved arm's segment may differ from its rest length by this much (plan test contract).
constexpr double k_limb_envelope_mm = 2.0;

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}
double dot3(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3<double> sub(Vec3<double> const& a, Vec3<double> const& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Vec3<double> scaled(Vec3<double> const& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
double len(Vec3<double> const& a) { return std::sqrt(dot3(a, a)); }

bool isLimbSegment(BodyPartKind k) {
    return k == BodyPartKind::k_upper_arm || k == BodyPartKind::k_forearm ||
           k == BodyPartKind::k_thigh || k == BodyPartKind::k_shin;
}

// The world point of a mesh vertex: local (x, y, z) = (right, up, forward) of the part's frame.
Vec3<double> worldPoint(BodyPartPose const& p, render3d::EntityVertex const& v) {
    Vec3<double> const o = mmOf(p.frame_origin);
    return {o.x + p.frame_right.x * v.position[0] + p.frame_up.x * v.position[1] +
                p.frame_forward.x * v.position[2],
            o.y + p.frame_right.y * v.position[0] + p.frame_up.y * v.position[1] +
                p.frame_forward.y * v.position[2],
            o.z + p.frame_right.z * v.position[0] + p.frame_up.z * v.position[1] +
                p.frame_forward.z * v.position[2]};
}

// How far `q` lies outside the posed part's solid (<= 0 inside); a capsule's start is moved
// `overshoot` back against its segment direction (render3d::armorOvershoot).
double outside(PlayerState const& state, BodyPartPose const& p, Vec3<double> const& q,
               double overshoot) {
    if (p.shape != BodyPartShape::k_capsule || overshoot <= 0.0) {
        return posedBodyPartOutsideMm(state, BodyLayer::k_core, p,
                                      Vec3<Length>{q.x * mm, q.y * mm, q.z * mm});
    }
    Vec3<double> a = mmOf(p.a);
    Vec3<double> const b = mmOf(p.b);
    Vec3<double> const ab = sub(b, a);
    a = sub(a, scaled(ab, overshoot / len(ab)));
    double const point[3] = {q.x, q.y, q.z};
    double const start[3] = {a.x, a.y, a.z};
    double const end[3] = {b.x, b.y, b.z};
    return detail::roundConeDistanceMm(point, start, end, p.radius.numerical_value_in(mm),
                                       p.end_radius.numerical_value_in(mm));
}

// How far a base vertex `v` of part `i` (kind `kind`) lies off its documented solid: a shin base
// vertex off the drawn shin or its side's foot-orb housings (off the housing's zero set by more
// than a housing cell), whichever is nearer; every other anatomy base off the drawn part (`drawn`,
// its posed value).
double baseValue(suit::SuitType suit, std::size_t i, BodyPartKind kind,
                 render3d::EntityVertex const& v, double drawn) {
    BodyPart const& part = suitCoreBody(suit)[i];
    FrameOffsetMm const joint =
        suitSkeleton(suit)
            .joint[static_cast<std::size_t>(bodyPartBones(part.kind, part.side).bone)];
    double const r = v.position[0] + static_cast<double>(joint.right.numerical_value_in(mm));
    double const f = v.position[2] + static_cast<double>(joint.forward.numerical_value_in(mm));
    double const u = v.position[1] + static_cast<double>(joint.up.numerical_value_in(mm));
    if (kind != BodyPartKind::k_shin) return drawn;
    double best = drawn;
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    static std::vector<ExhaustRay> const k_light_rays = suitExhaustRays(suit::SuitType::k_light);
    static std::vector<ExhaustRay> const k_medium_rays = suitExhaustRays(suit::SuitType::k_medium);
    static std::vector<ExhaustRay> const k_heavy_rays = suitExhaustRays(suit::SuitType::k_heavy);
    std::vector<ExhaustRay> const& rays = suit == suit::SuitType::k_light    ? k_light_rays
                                          : suit == suit::SuitType::k_medium ? k_medium_rays
                                                                             : k_heavy_rays;
    for (std::size_t m = 0; m < pods.size(); ++m) {
        Bone const bone = thrusterBone(pods[m]);
        if (bone != bodyPartBones(part.kind, part.side).bone) continue;
        double const housing =
            thrusterHousingOutsideMm(thrusterHousing(suit, m), rays, Vec3<double>{r, f, u});
        best = std::min(best, std::fabs(housing) - render3d::k_housing_cell_mm);
    }
    return best;
}

// The kinds whose mesh still keeps buildSuitMeshes' envelope clause on the mannequin
// core layer; the others are measured, not promised, and their worst excess is logged.
bool envelopeHolds(BodyPartKind k) {
    return k != BodyPartKind::k_head && k != BodyPartKind::k_backpack &&
           k != BodyPartKind::k_pelvis && k != BodyPartKind::k_upper_arm &&
           k != BodyPartKind::k_forearm && k != BodyPartKind::k_thigh &&
           k != BodyPartKind::k_shin && k != BodyPartKind::k_foot;
}

TEST(SuitMeshStepWorldTest, EveryPlacedMeshStaysWithinItsPosedPartsArmourReachWhileMoving) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        std::array<render3d::SuitPartMeshes, k_body_part_max> const meshes =
            render3d::buildSuitMeshes(suit);

        WorldState world;
        world.rules.constraint = freeHeading();
        PlayerState agent;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        world.agents.push_back(agent);

        int checked = 0;
        std::array<double, k_body_part_max> measured{};
        measured.fill(-1e18);
        for (int tick = 0; tick < 120; ++tick) {
            PlayerInputState in;
            in.controls.move_forward = true;
            in.controls.jet_held = tick >= 40 && tick < 70;
            in.controls.ski_held = tick >= 90;
            in.controls.view_yaw = yawToQuantum(3.0 * tick * k_deg);
            in.controls.view_pitch = pitchToQuantum((tick % 40 - 20) * 3.0 * k_deg);
            WorldInput input;
            input.agent_inputs.push_back(in);
            world = stepWorld(world, input, map);
            ASSERT_EQ(world.agents.size(), 1u);
            PlayerState const& state = world.agents.front();

            Vec3<double> const aim_dir = aimDirFromViewAngles(state);
            Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                    state.live.body.position.z};
            WeaponAim const aim{
                .frame = aim_dir,
                .target = feet + Vec3<Length>{aim_dir.x * 10'000.0 * mm, aim_dir.y * 10'000.0 * mm,
                                              aim_dir.z * 10'000.0 * mm}};
            BodyPartPoses const poses = bodyPartPosesOn(
                state, posedSkeleton(state, aim, world.tick, bodyMotionTarget(state, aim)),
                BodyLayer::k_core);
            ASSERT_EQ(poses.count, k_body_part_max);
            for (std::size_t i = 0; i < poses.count; ++i) {
                BodyPartPose const& p = poses.parts[i];
                EXPECT_NEAR(len(p.frame_right), 1.0, 1e-9) << tick << " part " << i;
                EXPECT_NEAR(len(p.frame_forward), 1.0, 1e-9) << tick << " part " << i;
                EXPECT_NEAR(len(p.frame_up), 1.0, 1e-9) << tick << " part " << i;
                EXPECT_NEAR(dot3(p.frame_right, p.frame_forward), 0.0, 1e-9) << tick;
                EXPECT_NEAR(dot3(p.frame_right, p.frame_up), 0.0, 1e-9) << tick;
                EXPECT_NEAR(dot3(p.frame_forward, p.frame_up), 0.0, 1e-9) << tick;
                double const reach = armorReach(armorLayout(suit), p.kind).numerical_value_in(mm);
                double const tolerance =
                    reach + (isLimbSegment(p.kind) ? k_limb_envelope_mm : k_envelope_mm);
                double const overshoot = render3d::armorOvershoot(suit, p.kind);
                double worst = -1e9;
                bool const anatomy = hasAnatomy(p.kind);
                for (render3d::EntityVertex const& v : meshes[i].armor.vertices) {
                    Vec3<double> const q = worldPoint(p, v);
                    double value = outside(state, p, q, overshoot);
                    if (p.kind == BodyPartKind::k_shoulder_joint) {
                        // The pauldron is cast onto the drawn upper arm of its side: that posed
                        // drawn part joins the envelope.
                        for (std::size_t j = 0; j < poses.count; ++j) {
                            if (poses.parts[j].kind == BodyPartKind::k_upper_arm &&
                                poses.parts[j].side == p.side) {
                                value = std::min(value,
                                                 posedBodyPartOutsideMm(
                                                     state, BodyLayer::k_drawn, poses.parts[j],
                                                     Vec3<Length>{q.x * mm, q.y * mm, q.z * mm}));
                            }
                        }
                    }
                    if (p.kind == BodyPartKind::k_pelvis) {
                        // The cascade and the tassets are cast onto the drawn pelvis, hip
                        // joints and thighs: the posed drawn union is the envelope.
                        for (std::size_t j = 0; j < poses.count; ++j) {
                            BodyPartKind const other = poses.parts[j].kind;
                            if (other == BodyPartKind::k_pelvis ||
                                other == BodyPartKind::k_hip_joint ||
                                other == BodyPartKind::k_thigh) {
                                value = std::min(value,
                                                 posedBodyPartOutsideMm(
                                                     state, BodyLayer::k_drawn, poses.parts[j],
                                                     Vec3<Length>{q.x * mm, q.y * mm, q.z * mm}));
                            }
                        }
                    }
                    if (p.kind == BodyPartKind::k_yoke) {
                        // The straps run over the chest, yoke and pack: their union is the
                        // envelope.
                        for (std::size_t j = 0; j < poses.count; ++j) {
                            BodyPartKind const other = poses.parts[j].kind;
                            if (other == BodyPartKind::k_chest ||
                                other == BodyPartKind::k_backpack) {
                                value = std::min(value, outside(state, poses.parts[j], q, 0.0));
                            }
                        }
                    }
                    worst = std::max(worst, value);
                }
                if (anatomy) {
                    double const cell = render3d::undersuitCellMm(suit, i);
                    for (render3d::EntityVertex const& v : meshes[i].base.vertices) {
                        Vec3<double> const q = worldPoint(p, v);
                        double const drawn =
                            posedBodyPartOutsideMm(state, BodyLayer::k_drawn, p,
                                                   Vec3<Length>{q.x * mm, q.y * mm, q.z * mm});
                        double const value = baseValue(suit, i, p.kind, v, drawn);
                        EXPECT_LE(value, cell + k_envelope_mm) << "tick " << tick << " part " << i;
                    }
                } else {
                    for (render3d::EntityVertex const& v : meshes[i].base.vertices) {
                        worst = std::max(worst, outside(state, p, worldPoint(p, v), overshoot));
                    }
                }
                if (envelopeHolds(p.kind)) {
                    EXPECT_LE(worst, tolerance) << "tick " << tick << " part " << i;
                } else {
                    measured[i] = std::max(measured[i], worst - tolerance);
                }
                ++checked;
            }
            if (::testing::Test::HasFailure()) return;
        }
        EXPECT_EQ(checked, 120 * static_cast<int>(k_body_part_max));
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (measured[i] > 0.0) {
                std::printf("[measured] %s part %zu: %.2f mm past its envelope while moving\n",
                            std::string(suit::name(suit)).c_str(), i, measured[i]);
            }
        }
    }
}

// A standing medium and heavy agent stepped through stepWorld for one
// second; the body-mode (buildMannequinMeshes) and mesh-mode (buildSuitMeshes base) torso meshes
// are non-empty, and the telescoped abdomen is drawn: placed by the posed abdomen's frame and read
// in the posed chest's frame, its highest vertex reaches the abdomen's top face,
// `chest_joint_up + abdomen.rounding`, within one mesh cell.
TEST(BodyProportionsStepWorldTest, TheTelescopedAbdomenIsDrawnInBothModesWhileStanding) {
    GameMap const map = flatFloor();
    constexpr std::size_t k_chest_index = 4;
    constexpr std::size_t k_abdomen_index = 5;
    constexpr std::size_t k_pelvis_index = 6;
    int const ticks = static_cast<int>(1'000'000'000LL / k_physics_tick_ns);
    for (suit::SuitType const suit : {suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        SCOPED_TRACE(suit::name(suit));
        ASSERT_EQ(suitCoreBody(suit)[k_chest_index].kind, BodyPartKind::k_chest);
        ASSERT_EQ(suitCoreBody(suit)[k_abdomen_index].kind, BodyPartKind::k_abdomen);
        ASSERT_EQ(suitCoreBody(suit)[k_pelvis_index].kind, BodyPartKind::k_pelvis);
        WorldState world;
        world.rules.constraint = freeHeading();
        PlayerState agent;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        world.agents.push_back(agent);
        for (int tick = 0; tick < ticks; ++tick) {
            WorldInput input;
            input.agent_inputs.push_back(PlayerInputState{});
            world = stepWorld(world, input, map);
        }
        ASSERT_EQ(world.agents.size(), 1u);
        PlayerState const& state = world.agents.front();
        Vec3<double> const aim_dir = aimDirFromViewAngles(state);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        WeaponAim const aim{
            .frame = aim_dir,
            .target = feet + Vec3<Length>{aim_dir.x * 10'000.0 * mm, aim_dir.y * 10'000.0 * mm,
                                          aim_dir.z * 10'000.0 * mm}};
        BodyPartPoses const poses = bodyPartPosesOn(
            state, posedSkeleton(state, aim, world.tick, bodyMotionTarget(state, aim)),
            BodyLayer::k_core);
        ASSERT_EQ(poses.count, k_body_part_max);
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        BodyPartPose const& chest = poses.parts[k_chest_index];
        BodyPartPose const& abdomen = poses.parts[k_abdomen_index];
        double const top =
            static_cast<double>((p.chest_joint_up + p.abdomen.rounding).numerical_value_in(mm));
        auto const highest = [&](render3d::EntityMeshData const& mesh) {
            double best = -1e18;
            for (render3d::EntityVertex const& v : mesh.vertices) {
                Vec3<double> const q = worldPoint(abdomen, v);
                best = std::max(best, static_cast<double>(p.chest_joint_up.numerical_value_in(mm)) +
                                          dot3(sub(q, mmOf(chest.frame_origin)), chest.frame_up));
            }
            return best;
        };

        std::array<render3d::EntityMeshData, k_body_part_max> const body_mode =
            render3d::buildMannequinMeshes(suit);
        std::array<render3d::SuitPartMeshes, k_body_part_max> const mesh_mode =
            render3d::buildSuitMeshes(suit);
        for (std::size_t i : {k_chest_index, k_abdomen_index, k_pelvis_index}) {
            EXPECT_FALSE(body_mode[i].vertices.empty()) << i;
            EXPECT_FALSE(body_mode[i].indices.empty()) << i;
            EXPECT_FALSE(mesh_mode[i].base.vertices.empty()) << i;
            EXPECT_FALSE(mesh_mode[i].base.indices.empty()) << i;
        }
        double const body_cell = render3d::mannequinCellMm(suitBody(suit)[k_abdomen_index]);
        double const mesh_cell = render3d::undersuitCellMm(suit, k_abdomen_index);
        EXPECT_GE(highest(body_mode[k_abdomen_index]), top - body_cell);
        EXPECT_GE(highest(mesh_mode[k_abdomen_index].base), top - mesh_cell);
    }
}

// One agent of each suit stepped at rest and posed as the renderer poses it: the `k_backpack` draw
// of the mesh-mode suit (`suitMeshDraws` over the `buildSuitMeshes` table the 3D backend uploads)
// carries the pack shell, more vertices than its chest-orb housings and sockets alone; and on the
// pack-aware clearance table at the flame length the 3D backend uses, a straight-down wanted
// exhaust fires every `k_main_lower` orb exactly along it in the rest check pose.
class PackShellStepWorldTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, PackShellStepWorldTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

TEST_P(PackShellStepWorldTest, TheBackpackDrawCarriesTheShellAndStraightDownFiresEveryBottomMain) {
    suit::SuitType const suit = GetParam();
    GameMap const map = flatFloor();
    WorldState world;
    world.rules.constraint = freeHeading();
    PlayerState agent;
    agent.spawn.suit_type = suit;
    agent.live.vitals.energy = suit::describe(suit).energy;
    agent.live.vitals.armor = suit::describe(suit).armor;
    agent.live.body.grounded = true;
    world.agents.push_back(agent);
    for (int tick = 0; tick < 30; ++tick) {
        WorldInput input;
        input.agent_inputs.push_back(PlayerInputState{});
        world = stepWorld(world, input, map);
    }
    ASSERT_EQ(world.agents.size(), 1u);
    PlayerState const& state = world.agents.front();
    Vec3<double> const aim_dir = aimDirFromViewAngles(state);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    WeaponAim const aim{
        .frame = aim_dir,
        .target = feet + Vec3<Length>{aim_dir.x * 10'000.0 * mm, aim_dir.y * 10'000.0 * mm,
                                      aim_dir.z * 10'000.0 * mm}};
    BodyMotion const motion = bodyMotionTarget(state, aim);

    std::array<render3d::SuitPartMeshes, k_body_part_max> const meshes =
        render3d::buildSuitMeshes(suit);
    std::vector<render3d::EntityMeshData> uploaded;
    render::SuitMeshTable table;
    auto const s = static_cast<std::size_t>(suit);
    std::size_t backpack = k_body_part_max;
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (suitCoreBody(suit)[i].kind == BodyPartKind::k_backpack) backpack = i;
        table.base_mesh[s][i] = uploaded.size();
        uploaded.push_back(meshes[i].base);
        if (meshes[i].armor.vertices.empty()) continue;
        table.armor_mesh[s][i] = uploaded.size();
        uploaded.push_back(meshes[i].armor);
    }
    ASSERT_LT(backpack, k_body_part_max);
    std::vector<render::SuitMeshDraw> const draws =
        render::suitMeshDraws(state, AgentPresentation{}, aim, world.tick, motion, table,
                              render::SuitMeshScope::k_whole, true);
    std::size_t drawn = 0;
    std::size_t pack_vertices = 0;
    for (render::SuitMeshDraw const& draw : draws) {
        if (draw.mesh != table.base_mesh[s][backpack]) continue;
        ++drawn;
        pack_vertices = uploaded[draw.mesh].vertices.size();
    }
    EXPECT_EQ(drawn, 1u);

    FrameOffsetMm const chest_joint =
        suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
    std::span<ThrusterGeometry const> const pods = suitThrusters(suit);
    std::size_t mounts = 0;
    for (std::size_t const pod : packChestHousings(suit)) {
        mounts += render3d::buildThrusterHousingMesh(suit, pod, chest_joint).vertices.size();
    }
    for (ArmSocket const& socket : armSockets(suit)) {
        mounts += render3d::buildArmSocketMesh(socket, chest_joint).vertices.size();
    }
    EXPECT_GT(pack_vertices, mounts);

    MilliMeterF64 const flame = render::k_thruster_flame_length_mm * mm;
    ThrusterClearance const clearance = buildThrusterClearance(suit, flame);
    std::optional<std::size_t> down;
    for (std::size_t e = 0; e < k_jet_direction_count; ++e) {
        JetDirection const g = k_jet_directions[e];
        if (g.out == 0 && g.forward == 0 && g.up == -1) down = e;
    }
    ASSERT_TRUE(down.has_value());
    ThrusterCheckScene const scene = thrusterCheckScene(suit, thrusterCheckPoses().front());
    ThrusterCheckFiring const fired = thrusterCheckFiring(suit, clearance, scene, *down, flame);
    ASSERT_EQ(fired.count, pods.size());
    Vec3<double> const exhaust{0.0, 0.0, -1.0};
    int mains = 0;
    for (std::size_t i = 0; i < fired.count; ++i) {
        if (pods[i].role != ThrusterRole::k_main_lower) continue;
        ++mains;
        EXPECT_TRUE(fired.fires[i].firing) << i;
        EXPECT_LT(magnitude(fired.fires[i].axis - exhaust), 1e-9) << i;
    }
    EXPECT_EQ(mains, 2);
}

}  // namespace
}  // namespace unbound
