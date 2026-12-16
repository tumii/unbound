/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/director.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/server/game_server.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/tutorial/bots.hpp"
#include "src/unbound/tutorial/course.hpp"
#include "src/unbound/tutorial/steps.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

// TutorialDirector driven against the real baked maps/ubd_tutorial.map.ubd and its course zones
// through the same beforeTick/server.tick()/afterTick sequence session/local_session.hpp's
// runPhysicsThread uses. The ego is teleported (GameServer::resetAgent) into target zones, the jump
// and ski rules use real input, and event-gated phases are driven by synthetic WorldStepEvents fed
// to afterTick (only the event's presence matters to the director), except where a test says
// otherwise.
namespace unbound::tutorial {
namespace {

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.map.ubd");
    return k_map;
}

tutorial::CourseMap const& tutorialCourse() {
    static tutorial::CourseMap const k_course = tutorial::resolveCourseMap(tutorialMap());
    return k_course;
}

double xMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.x));
}
double yMm(PlayerState const& s) {
    return static_cast<double>(toMillimeters(s.live.body.position.y));
}

MapZone const& targetZone(tutorial::Phase phase) {
    return tutorialMap().zones[*tutorialCourse().target_zone[static_cast<std::size_t>(phase)]];
}

SpawnZone const& spawnZone(std::size_t index) { return tutorialMap().spawn_zones[index]; }

bool insideFootprint(PlanShape const& footprint, PlayerState const& s) {
    return pointInPlanShape(tutorialMap(), footprint, xMm(s), yMm(s));
}

PlayerState egoBodyAt(double x_mm, double y_mm, double z_mm, tutorial::Phase phase) {
    PlayerState s = freshAgent();
    s.spawn.agent_id = k_ego_agent_id;
    s.spawn.suit_type = suit::SuitType::k_light;
    s.spawn.team_id = 0;
    s.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                  exactLengthFromMm(std::llround(y_mm)),
                                                  exactLengthFromMm(std::llround(z_mm))};
    s.live.body.prev_position = s.live.body.position;
    s.spawn.loadout.weapons = tutorial::weaponsForPhase(phase);
    s.spawn.arm_weapon = armWeapon(Loadout{suit::SuitType::k_light, s.spawn.loadout.weapons});
    s.live.arm.item = armItemForWeapon(s.spawn.arm_weapon);
    s.live.slots.current = tutorial::spawnSlotForPhase(phase);
    return s;
}

// A body at `zone`'s footprint anchor, at height `z_mm`, not grounded.
PlayerState egoInZoneAtZ(MapZone const& zone, double z_mm, tutorial::Phase phase) {
    RegionPoint const anchor = planShapeAnchorMm(zone.footprint, tutorialMap().region_points);
    return egoBodyAt(anchor.x_mm, anchor.y_mm, z_mm, phase);
}

// A body at the middle of `zone`'s span, above its footprint anchor.
PlayerState egoInZone(MapZone const& zone, tutorial::Phase phase) {
    return egoInZoneAtZ(zone, 0.5 * (zone.z_span->min_mm + zone.z_span->max_mm), phase);
}

// A grounded body standing on the highest surface at (x, y).
PlayerState groundedEgoAt(double x_mm, double y_mm, tutorial::Phase phase) {
    double const surface_mm =
        spawnSurfaceHeight(tutorialMap(), x_mm * mm, y_mm * mm).numerical_value_in(mm);
    PlayerState s = egoBodyAt(x_mm, y_mm, surface_mm, phase);
    s.live.body.grounded = true;
    return s;
}

/// \brief A server on `map` running the tutorial session's rules, as the app builds it.
GameServer tutorialServer(GameMap const& map) {
    GameServer server(map, Slice{}, 64);
    server.setModeRules(tutorial::tutorialModeRules());
    return server;
}

struct Harness {
    GameMap map = tutorialMap();
    GameServer server = tutorialServer(map);
    TutorialDirector director{/*respawn_delay_s=*/0.0, &map};
    TutorialAppState app_state;
    std::vector<tutorial::Phase> visited;

    void record() {
        if (visited.empty() || visited.back() != director.phase()) {
            visited.push_back(director.phase());
        }
    }

    void tick(PlayerInputState const& ego_input = {}) {
        director.beforeTick(server, app_state);
        server.setInput(k_ego_agent_id, ego_input);
        server.tick();
        director.afterTick(server, server.events());
        record();
    }

    // A real tick whose events carry `extra` on top of what the server produced.
    void tickWithEvents(WorldStepEvents const& extra) {
        director.beforeTick(server, app_state);
        server.setInput(k_ego_agent_id, {});
        server.tick();
        WorldStepEvents events = server.events();
        events.fires.insert(events.fires.end(), extra.fires.begin(), extra.fires.end());
        events.deployable_damage.insert(events.deployable_damage.end(),
                                        extra.deployable_damage.begin(),
                                        extra.deployable_damage.end());
        events.deployable_destroyed.insert(events.deployable_destroyed.end(),
                                           extra.deployable_destroyed.begin(),
                                           extra.deployable_destroyed.end());
        events.melee_swings.insert(events.melee_swings.end(), extra.melee_swings.begin(),
                                   extra.melee_swings.end());
        events.damage.insert(events.damage.end(), extra.damage.begin(), extra.damage.end());
        events.flags.insert(events.flags.end(), extra.flags.begin(), extra.flags.end());
        director.afterTick(server, events);
        record();
    }

    // Drives the director with no physics step, so flags a test set on the body survive.
    void tickWithoutPhysics() {
        director.beforeTick(server, app_state);
        director.afterTick(server, WorldStepEvents{});
        record();
    }

    void answerName(std::string const& name = "Ben") {
        app_state.name_answered = true;
        app_state.player_name = name;
    }

    [[nodiscard]] std::optional<PlayerState> ego() const {
        for (PlayerState const& a : server.state().agents) {
            if (a.spawn.agent_id == k_ego_agent_id) return a;
        }
        return std::nullopt;
    }

    [[nodiscard]] std::optional<PlayerState> boss() const {
        for (PlayerState const& a : server.state().agents) {
            if (a.spawn.agent_id == tutorial::k_boss_agent_id) return a;
        }
        return std::nullopt;
    }
};

DeployableState const* findDeployable(Harness const& h, std::uint64_t id) {
    auto const it = std::ranges::find_if(
        h.server.state().deployables, [id](DeployableState const& d) { return d.spawn.id == id; });
    return it == h.server.state().deployables.end() ? nullptr : &*it;
}

// An ego melee swing whose light-suit capsule centre sits at the centre of the first block of
// `group`: meleeReachesBlock's overlap case, which reaches whatever the melee range.
MeleeSwingEvent swingReachingFirstBlock(Harness const& h, std::size_t group) {
    DeployableState const* block = findDeployable(h, h.director.blockerIds(group)[0]);
    MeleeSwingEvent swing;
    swing.owner = k_ego_agent_id;
    double const half_height_mm =
        suitCapsule(suit::SuitType::k_light).heightMm().numerical_value_in(mm) / 2.0;
    swing.position = Vec3Point<ExactLength>{
        block->live.center.x, block->live.center.y,
        block->live.center.z - exactLengthFromMm(std::llround(half_height_mm))};
    return swing;
}

// The leg A wall nearest the roof: the box structure whose lower face lies at pillar A's top
// (A's zone floor, 1 mm), whose x span touches A's rim band (the outer 0.5 m of A's footprint)
// east of A's centre and which runs from south of A's footprint into it, south-most of those.
StructurePrimitive const& firstLegWall() {
    MapZone const& a_zone = targetZone(tutorial::Phase::k_leg_a);
    double const a_top_mm = a_zone.z_span->min_mm;
    RegionAabbMm const a = planShapeAabbMm(a_zone.footprint, tutorialMap().region_points);
    double const a_cx = 0.5 * (a.min_x_mm + a.max_x_mm);
    StructurePrimitive const* best = nullptr;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        if (std::abs(st.center_z_mm - st.half_z_mm - a_top_mm) > 1.0) continue;
        if (st.center_x_mm <= a_cx || st.center_x_mm - st.half_x_mm > a.max_x_mm ||
            st.center_x_mm + st.half_x_mm < a.max_x_mm - 500.0) {
            continue;
        }
        if (st.center_y_mm - st.half_y_mm >= a.min_y_mm) continue;
        if (st.center_y_mm + st.half_y_mm <= a.min_y_mm) continue;
        if (best == nullptr || st.center_y_mm < best->center_y_mm) best = &st;
    }
    return *best;
}

// The leg E orb nearest pillar D's zone anchor.
StructurePrimitive const& firstOrb() {
    RegionPoint const d = planShapeAnchorMm(targetZone(tutorial::Phase::k_leg_d).footprint,
                                            tutorialMap().region_points);
    StructurePrimitive const* best = nullptr;
    double best_d = 0.0;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_sphere) continue;
        double const dist = std::hypot(st.center_x_mm - d.x_mm, st.center_y_mm - d.y_mm);
        if (best == nullptr || dist < best_d) {
            best = &st;
            best_d = dist;
        }
    }
    return *best;
}

// Wall ride: an airborne ego beside the first wall's east (rider) face, drifting into it, held
// on ski, attach and the side key toward the wall until it wall-locks.
void rideFirstWall(Harness& h, tutorial::Phase phase) {
    StructurePrimitive const& wall = firstLegWall();
    double const face_x = wall.center_x_mm + wall.half_x_mm;
    PlayerState body = egoBodyAt(face_x + 1000.0, wall.center_y_mm - wall.half_y_mm + 1000.0,
                                 wall.center_z_mm - wall.half_z_mm + 2000.0, phase);
    body.live.body.velocity = Vec3<ExactSpeed>{-2000 * (mm / s), 10000 * (mm / s), 0 * (mm / s)};
    h.server.resetAgent(k_ego_agent_id, body);
    for (int t = 0; t < 100; ++t) {
        PlayerInputState in;
        in.controls.view_yaw = yawToQuantum(std::numbers::pi / 2);
        in.controls.move_forward = true;
        in.controls.ski_held = true;
        in.controls.attach_held = true;
        in.controls.move_left = true;
        h.tick(in);
        std::optional<PlayerState> const ego = h.ego();
        if (ego.has_value() && ego->live.body.ski_locked) return;
    }
}

// Blast jump: one tick whose events carry a self-inflicted explosion on the ego.
void injectSelfBlast(Harness& h) {
    DamageEvent blast;
    blast.source_owner = k_ego_agent_id;
    blast.target_agent = k_ego_agent_id;
    blast.amount = 1;
    blast.source = DamageSource::k_explosion;
    h.tickWithEvents(WorldStepEvents{.damage = {blast}});
}

// Rubber bounce: from the flat band between C and D, throw a rubber grenade at the ground ahead,
// wait for its patch, then drop the ego onto the patch until it rises.
void bounceOnRubber(Harness& h, tutorial::Phase phase) {
    RegionPoint const c = planShapeAnchorMm(targetZone(tutorial::Phase::k_leg_c).footprint,
                                            tutorialMap().region_points);
    RegionPoint const d = planShapeAnchorMm(targetZone(tutorial::Phase::k_leg_d).footprint,
                                            tutorialMap().region_points);
    double const x = 0.5 * (c.x_mm + d.x_mm);
    double const y = 0.5 * (c.y_mm + d.y_mm);
    h.server.resetAgent(k_ego_agent_id, groundedEgoAt(x, y, phase));
    h.tick();
    double const target_x = x + 3000.0;
    double const target_z =
        spawnSurfaceHeight(tutorialMap(), target_x * mm, y * mm).numerical_value_in(mm);
    PlayerInputState aim;
    aim.controls.view_yaw = 0;
    aim.controls.aim_target = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(target_x)),
                                                     exactLengthFromMm(std::llround(y)),
                                                     exactLengthFromMm(std::llround(target_z))};
    PlayerInputState hold = aim;
    hold.intents.throw_held = true;
    for (int t = 0; t < 60; ++t) h.tick(hold);
    std::optional<RubberPatch> patch;
    for (int t = 0; t < 300 && !patch.has_value(); ++t) {
        h.tick(aim);
        for (RubberPatch const& p : h.server.state().rubber_patches) {
            if (rubberPatchActive(p, h.server.state().tick)) patch = p;
        }
    }
    if (!patch.has_value()) return;
    PlayerState drop =
        egoBodyAt(static_cast<double>(toMillimeters(patch->center.x)),
                  static_cast<double>(toMillimeters(patch->center.y)),
                  static_cast<double>(toMillimeters(patch->center.z)) + 6000.0, phase);
    drop.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), -8000 * (mm / s)};
    h.server.resetAgent(k_ego_agent_id, drop);
    for (int t = 0; t < 200; ++t) {
        h.tick();
        std::optional<PlayerState> const ego = h.ego();
        if (ego.has_value() && ego->live.body.velocity.z.numerical_value_in(mm / s) > 0) return;
    }
}

// Grapple: on D's top centre, hold throw aimed at the first orb, release and wait for the hook
// to attach.
void hookFirstOrb(Harness& h, tutorial::Phase phase) {
    MapZone const& d_zone = targetZone(tutorial::Phase::k_leg_d);
    RegionPoint const d = planShapeAnchorMm(d_zone.footprint, tutorialMap().region_points);
    h.server.resetAgent(k_ego_agent_id, groundedEgoAt(d.x_mm, d.y_mm, phase));
    h.tick();
    std::optional<PlayerState> const start = h.ego();
    StructurePrimitive const& orb = firstOrb();
    double const eye_z = static_cast<double>(toMillimeters(start->live.body.position.z)) + 1500.0;
    double const dx = orb.center_x_mm - xMm(*start);
    double const dy = orb.center_y_mm - yMm(*start);
    PlayerInputState aim;
    aim.controls.view_yaw = yawToQuantum(std::atan2(dy, dx));
    aim.controls.view_pitch =
        pitchToQuantum(std::atan2(orb.center_z_mm - eye_z, std::hypot(dx, dy)));
    aim.controls.aim_target =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(orb.center_x_mm)),
                               exactLengthFromMm(std::llround(orb.center_y_mm)),
                               exactLengthFromMm(std::llround(orb.center_z_mm))};
    PlayerInputState hold = aim;
    hold.intents.throw_held = true;
    for (int t = 0; t < 60; ++t) h.tick(hold);
    for (int t = 0; t < 300; ++t) {
        h.tick(aim);
        std::optional<PlayerState> const ego = h.ego();
        if (ego.has_value() && ego->live.grapple.phase == GrapplePhase::k_attached) return;
    }
}

// Dash: an airborne ego in the middle of the pipe_hole zone, holding forward and jet with the
// dash intent, until its overcharge rises.
void dashInPipeHole(Harness& h, tutorial::Phase phase) {
    h.server.resetAgent(k_ego_agent_id,
                        egoInZone(tutorialMap().zones[tutorialCourse().pipe_hole_zone], phase));
    h.tick();
    for (int t = 0; t < 20; ++t) {
        PlayerInputState in;
        in.controls.move_forward = true;
        in.controls.jet_held = true;
        in.intents.dash_pressed = true;
        h.tick(in);
        std::optional<PlayerState> const ego = h.ego();
        if (ego.has_value() && ego->live.vitals.overcharge_remaining_ns > 0 * ns) return;
    }
}

// Completes the director's active phase by the cheapest means its rule allows; a technique leg
// first performs its technique (a recipe above), then lands in the target zone.
void completeActivePhase(Harness& h) {
    using tutorial::Phase;
    Phase const phase = h.director.phase();
    switch (phase) {
        case Phase::k_leg_a:
            rideFirstWall(h, phase);
            break;
        case Phase::k_leg_b:
            injectSelfBlast(h);
            break;
        case Phase::k_leg_d:
            bounceOnRubber(h, phase);
            break;
        case Phase::k_leg_e:
            hookFirstOrb(h, phase);
            break;
        case Phase::k_armory:
            dashInPipeHole(h, phase);
            break;
        default:
            break;
    }
    if (tutorialCourse().target_zone[static_cast<std::size_t>(phase)].has_value()) {
        h.server.resetAgent(k_ego_agent_id, egoInZone(targetZone(phase), phase));
        h.tick();
        return;
    }
    switch (phase) {
        case Phase::k_name:
            h.answerName();
            h.tick();
            return;
        case Phase::k_jump: {
            std::optional<PlayerState> const ego = h.ego();
            h.server.resetAgent(k_ego_agent_id, groundedEgoAt(xMm(*ego), yMm(*ego), phase));
            h.tick();
            PlayerInputState in;
            in.intents.jump_pressed = true;
            h.tick(in);
            for (int t = 0; t < 50 && h.director.phase() == phase; ++t) h.tick();
            return;
        }
        case Phase::k_ski: {
            RegionPoint const start = planShapeAnchorMm(
                spawnZone(*tutorialCourse().respawn_after[static_cast<std::size_t>(Phase::k_step)])
                    .footprint,
                tutorialMap().region_points);
            h.server.resetAgent(k_ego_agent_id, groundedEgoAt(start.x_mm, start.y_mm, phase));
            for (int t = 0; t < 1500 && h.director.phase() == phase; ++t) {
                PlayerInputState in;
                in.controls.move_right = true;
                in.controls.ski_held = true;
                h.tick(in);
            }
            return;
        }
        case Phase::k_melee:
            h.tickWithEvents(WorldStepEvents{.melee_swings = {swingReachingFirstBlock(h, 0)}});
            h.tick();
            return;
        case Phase::k_fire:
            h.tickWithEvents(WorldStepEvents{.fires = {FireEvent{}}});
            return;
        case Phase::k_shoot_box:
        case Phase::k_disc:
        case Phase::k_grenades: {
            std::size_t const group = phase == Phase::k_shoot_box ? 1
                                      : phase == Phase::k_disc    ? 2
                                                                  : 3;
            std::vector<std::uint64_t> const ids(h.director.blockerIds(group).begin(),
                                                 h.director.blockerIds(group).end());
            for (std::uint64_t const id : ids) {
                h.tickWithEvents(
                    WorldStepEvents{.deployable_destroyed = {DeployableDestroyedEvent{0, id}}});
            }
            return;
        }
        case Phase::k_shielded: {
            WorldStepEvents extra;
            extra.deployable_damage.push_back(
                DeployableDamageEvent{0, h.director.blockerIds(2)[0], 1});
            h.tickWithEvents(extra);
            return;
        }
        case Phase::k_boss:
            h.tick();
            (void)h.server.killAgent(tutorial::k_boss_agent_id);
            for (int t = 0; t < 10 && h.director.phase() == phase; ++t) h.tick();
            return;
        case Phase::k_view_3d:
            h.app_state.view = TutorialViewKind::k_side_3d;
            h.server.setConstraint(freeHeading());
            h.tick();
            return;
        case Phase::k_view_third:
            h.app_state.view = TutorialViewKind::k_third;
            for (std::uint8_t port = 1; port <= 3; ++port) {
                h.app_state.third_port = port;
                h.tick();
            }
            h.app_state.third_port = 0;
            return;
        case Phase::k_view_first:
            h.app_state.view = TutorialViewKind::k_first;
            h.tick();
            return;
        case Phase::k_map: {
            RegionPoint const roof = planShapeAnchorMm(
                spawnZone(*tutorialCourse().respawn_after[static_cast<std::size_t>(Phase::k_leg_e)])
                    .footprint,
                tutorialMap().region_points);
            h.director.notePick(roof.x_mm, roof.y_mm, defaultLoadout(suit::SuitType::k_light));
            h.tick();
            return;
        }
        case Phase::k_booths: {
            MapZone const& booth = tutorialMap().zones[tutorialCourse().booth_zone[0]];
            h.server.resetAgent(k_ego_agent_id, egoInZone(booth, phase));
            for (int t = 0; t < 3 && h.director.phase() == phase; ++t) h.tick();
            return;
        }
        case Phase::k_bots:
            for (tutorial::ScriptedAgent const& bot : tutorial::k_scripted_agents) {
                if (bot.respawn == tutorial::RespawnPolicy::k_after_delay) {
                    (void)h.server.killAgent(bot.id);
                }
            }
            for (int t = 0; t < 3 && h.director.phase() == phase; ++t) h.tick();
            return;
        case Phase::k_loadout:
            h.app_state.loadout_screen_visited = true;
            h.tick();
            return;
        case Phase::k_grab:
            h.tickWithEvents(WorldStepEvents{
                .flags = {FlagEvent{FlagEventKind::k_grabbed, 0, tutorial::k_core_team, 0}}});
            return;
        case Phase::k_capture:
            h.tickWithEvents(
                WorldStepEvents{.flags = {FlagEvent{FlagEventKind::k_captured, 0, 0, 0}}});
            return;
        default:
            return;
    }
}

// Starts a fresh Harness (first tick) and completes phases until `target` is active.
void advanceTo(Harness& h, tutorial::Phase target) {
    h.tick();
    for (int guard = 0; guard < 64 && h.director.phase() != target; ++guard) {
        tutorial::Phase const before = h.director.phase();
        completeActivePhase(h);
        ASSERT_NE(h.director.phase(), before)
            << "test setup: phase " << static_cast<int>(before) << " never completed";
    }
    ASSERT_EQ(h.director.phase(), target);
}

// -- The course resolves on the baked map ---------------------------------------------------------

TEST(TutorialDirectorTest, TheBakedMapCarriesACompleteCourse) {
    EXPECT_TRUE(tutorialCourse().problems.empty());
}

// The documented roster tags: the tutor first, then the boss, then the six target bots.
void expectDocumentedRosterTags(std::vector<AgentIdentity> const& tags) {
    ASSERT_EQ(tags.size(), 1 + tutorial::k_scripted_agents.size());
    AgentIdentity const& tutor = tags[0];
    EXPECT_EQ(tutor.agent_id, tutorial::k_tutor_agent_id);
    EXPECT_EQ(tutor.name, "unbound-tutor");
    EXPECT_TRUE(tutor.body_color == (Color{200, 200, 200, 255}));
    EXPECT_TRUE(tutor.effect_color == (Color{200, 200, 200, 255}));
    EXPECT_EQ(tutor.uid, 0u);
    AgentIdentity const& boss = tags[1];
    EXPECT_EQ(boss.agent_id, tutorial::k_boss_agent_id);
    EXPECT_EQ(boss.name, std::string(tutorial::k_boss_name));
    EXPECT_TRUE(boss.body_color == (Color{200, 40, 40, 255}));
    EXPECT_TRUE(boss.effect_color == (Color{255, 90, 60, 255}));
    EXPECT_EQ(boss.uid, 0u);
    for (std::size_t i = 1; i < tutorial::k_scripted_agents.size(); ++i) {
        AgentIdentity const& bot = tags[1 + i];
        EXPECT_EQ(bot.agent_id, tutorial::k_scripted_agents[i].id);
        EXPECT_EQ(bot.name, std::string(tutorial::k_scripted_agents[i].name));
        EXPECT_TRUE(bot.body_color == (Color{200, 40, 40, 255}));
        EXPECT_TRUE(bot.effect_color == (Color{255, 90, 60, 255}));
        EXPECT_EQ(bot.uid, 0u);
    }
}

TEST(TutorialDirectorTest, RosterIdentitiesBeforeAnyTickAreTheTutorThenTheBoss) {
    Harness h;
    expectDocumentedRosterTags(h.director.rosterIdentities());
}

TEST(TutorialDirectorTest, RosterIdentitiesAreUnchangedAfterARunToTheBoss) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_boss);
    h.tick();
    expectDocumentedRosterTags(h.director.rosterIdentities());
}

// -- Before the first beforeTick
// -------------------------------------------------------------------

TEST(TutorialDirectorTest, BeforeAnyTickBlockerIdsAreEmptyAndPhaseIsKName) {
    Harness h;
    for (std::size_t g = 0; g < tutorial::k_blocker_group_count; ++g) {
        EXPECT_TRUE(h.director.blockerIds(g).empty()) << g;
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

TEST(TutorialDirectorTest, BeforeAnyTickViewIsAlreadyTheInitialKNameView) {
    Harness h;
    ui::TutorialView const& view = h.director.view();
    EXPECT_TRUE(view.active);
    ASSERT_EQ(view.tasks.size(), 1u);
    EXPECT_TRUE(view.tasks[0].active);
    EXPECT_FALSE(view.tasks[0].done);
    EXPECT_TRUE(view.awaiting_name);
    EXPECT_FALSE(view.completed);
    EXPECT_TRUE(view.hide_melee);
    EXPECT_TRUE(view.hide_arm);
    EXPECT_FALSE(view.marker.has_value());
    EXPECT_FALSE(view.popup.has_value());
}

// -- First beforeTick
// ---------------------------------------------------------------------------------

TEST(TutorialDirectorTest, FirstBeforeTickAssignsTheTutorToSpectatorWithNoBody) {
    Harness h;
    h.tick();
    EXPECT_EQ(h.server.teamOf(tutorial::k_tutor_agent_id), k_spectator_team);
    for (PlayerState const& a : h.server.state().agents) {
        EXPECT_NE(a.spawn.agent_id, tutorial::k_tutor_agent_id);
    }
}

TEST(TutorialDirectorTest, FirstBeforeTickSpawnsTheEgoInTheStartSpawnZoneOnDeep) {
    Harness h;
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_TRUE(insideFootprint(spawnZone(tutorialCourse().start_spawn).footprint, *ego));
    EXPECT_EQ(ego->spawn.team_id, tutorial::k_deep_team);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

TEST(TutorialDirectorTest, FirstBeforeTickAddsEveryBlockerGroupWithItsBlockerSetSize) {
    Harness h;
    h.tick();
    std::vector<std::uint64_t> all_ids;
    for (std::size_t g = 0; g < tutorial::k_blocker_group_count; ++g) {
        std::span<std::uint64_t const> const ids = h.director.blockerIds(g);
        EXPECT_EQ(ids.size(), tutorial::blockerSet(g).size()) << g;
        for (std::uint64_t const id : ids) {
            bool const present =
                std::ranges::any_of(h.server.state().deployables,
                                    [id](DeployableState const& d) { return d.spawn.id == id; });
            EXPECT_TRUE(present) << "id " << id;
            all_ids.push_back(id);
        }
    }
    std::ranges::sort(all_ids);
    EXPECT_EQ(std::ranges::adjacent_find(all_ids), all_ids.end()) << "ids must be distinct";
}

// -- The initial view and the name
// ------------------------------------------------------------------

TEST(TutorialDirectorTest, InitialViewHasOneTaskActiveAwaitingNameEveryGateFalse) {
    Harness h;
    h.tick();
    ui::TutorialView const& view = h.director.view();
    ASSERT_EQ(view.tasks.size(), 1u);
    EXPECT_TRUE(view.tasks[0].active);
    EXPECT_TRUE(view.awaiting_name);
    EXPECT_FALSE(view.show_energy_bar);
    EXPECT_FALSE(view.show_health_bars);
    EXPECT_FALSE(view.gates.move);
    EXPECT_FALSE(view.gates.jump);
    EXPECT_FALSE(view.gates.fire);
    EXPECT_FALSE(view.gates.throw_grenade);
    EXPECT_TRUE(view.hide_arm);
    EXPECT_TRUE(view.hide_melee);
}

TEST(TutorialDirectorTest, PhaseNeverLeavesKNameWithoutAnAnsweredName) {
    Harness h;
    for (int t = 0; t < 50; ++t) {
        PlayerInputState in;
        in.controls.move_left = (t % 2 == 0);
        in.controls.move_right = (t % 2 == 1);
        h.tick(in);
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_name);
}

TEST(TutorialDirectorTest, TheNameStepPostsNoChatLine) {
    Harness h;
    h.tick();
    EXPECT_TRUE(h.director.takeTutorLines().empty());
    h.tick();
    EXPECT_TRUE(h.director.takeTutorLines().empty());
}

TEST(TutorialDirectorTest, AnsweringTheNameAdvancesToKMoveLeftAndQueuesTheGreeting) {
    Harness h;
    h.tick();
    (void)h.director.takeTutorLines();
    h.answerName("Ben");
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_move_left);
    ASSERT_EQ(h.director.view().tasks.size(), 2u);
    EXPECT_TRUE(h.director.view().tasks[0].done);
    EXPECT_TRUE(h.director.view().tasks[1].active);
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "Nice to meet you, Ben!") << "the greeting comes first";
}

// -- Respawn anchors
// ------------------------------------------------------------------------------------

TEST(TutorialDirectorTest, DeathRespawnsInTheStartSpawnZoneAfterTheConfiguredDelay) {
    GameMap const& map = tutorialMap();
    GameServer server = tutorialServer(map);
    TutorialDirector director(/*respawn_delay_s=*/0.5, &map);
    TutorialAppState app_state;
    app_state.name_answered = true;
    auto const tick = [&]() {
        director.beforeTick(server, app_state);
        server.setInput(k_ego_agent_id, {});
        server.tick();
        director.afterTick(server, server.events());
    };
    auto const ego = [&]() -> std::optional<PlayerState> {
        for (PlayerState const& a : server.state().agents) {
            if (a.spawn.agent_id == k_ego_agent_id) return a;
        }
        return std::nullopt;
    };
    tick();
    ASSERT_EQ(director.phase(), tutorial::Phase::k_move_left);
    ASSERT_TRUE(server.killAgent(k_ego_agent_id));
    tick();
    ASSERT_FALSE(ego().has_value()) << "test setup: the ego must actually be dead here";
    int ticks_until_respawn = 0;
    while (!ego().has_value() && ticks_until_respawn < 200) {
        tick();
        ++ticks_until_respawn;
    }
    ASSERT_TRUE(ego().has_value()) << "never respawned";
    // A zero delay respawns on the very next tick (DeathDuringKMoveRight... below); a positive
    // delay must hold the body back longer than that.
    EXPECT_GT(ticks_until_respawn, 1) << "respawned before the delay elapsed";
    EXPECT_TRUE(insideFootprint(spawnZone(tutorialCourse().start_spawn).footprint, *ego()));
}

TEST(TutorialDirectorTest, DeathDuringKMoveRightRespawnsInTheStartSpawnZone) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_move_right);
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value());
    h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_TRUE(insideFootprint(spawnZone(tutorialCourse().start_spawn).footprint, *h.ego()));
}

TEST(TutorialDirectorTest, DeathAfterCompletingKStepRespawnsInTheSpawnZoneLinkedToStep) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_ski);
    std::size_t const step_spawn =
        *tutorialCourse().respawn_after[static_cast<std::size_t>(tutorial::Phase::k_step)];
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value());
    h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_TRUE(insideFootprint(spawnZone(step_spawn).footprint, *h.ego()));
}

// -- Target zones: complete inside the zone, not outside its footprint or its span
// ---------------------

TEST(TutorialDirectorTest, EachTwoDTargetPhaseCompletesInsideItsZoneAndNotOutsideIt) {
    using tutorial::Phase;
    for (Phase const target :
         {Phase::k_move_left, Phase::k_move_right, Phase::k_step, Phase::k_bowl_exit,
          Phase::k_building, Phase::k_gap, Phase::k_arena}) {
        Harness h;
        advanceTo(h, target);
        if (HasFatalFailure()) return;
        MapZone const& zone = targetZone(target);

        h.server.resetAgent(k_ego_agent_id,
                            egoInZoneAtZ(zone, zone.z_span->max_mm + 2000.0, target));
        h.tickWithoutPhysics();
        EXPECT_EQ(h.director.phase(), target)
            << zone.name << ": inside the footprint but above the span must not complete";

        h.server.resetAgent(k_ego_agent_id,
                            egoInZoneAtZ(zone, zone.z_span->min_mm - 2000.0, target));
        h.tickWithoutPhysics();
        EXPECT_EQ(h.director.phase(), target)
            << zone.name << ": inside the footprint but below the span must not complete";

        RegionAabbMm const box = planShapeAabbMm(zone.footprint, tutorialMap().region_points);
        h.server.resetAgent(k_ego_agent_id,
                            egoBodyAt(box.min_x_mm - 1000.0, 0.0,
                                      0.5 * (zone.z_span->min_mm + zone.z_span->max_mm), target));
        h.tickWithoutPhysics();
        EXPECT_EQ(h.director.phase(), target)
            << zone.name << ": west of the footprint must not complete";

        h.server.resetAgent(k_ego_agent_id, egoInZone(zone, target));
        h.tickWithoutPhysics();
        EXPECT_NE(h.director.phase(), target) << zone.name << ": inside the zone must complete";
    }
}

// -- Blocks, shield and grenade phases
// ------------------------------------------------------------------

TEST(TutorialDirectorTest, ShieldedCompletesOnDamageToGroupTwoOnlyWhileActive) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_fire);
    std::uint64_t const shielded_id = h.director.blockerIds(2)[0];
    {
        WorldStepEvents extra;
        extra.deployable_damage.push_back(DeployableDamageEvent{0, shielded_id, 1});
        h.tickWithEvents(extra);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_shoot_box);
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_shielded)
        << "the stray hit earlier must not complete k_shielded on entry";
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_shielded);
    WorldStepEvents extra;
    extra.deployable_damage.push_back(DeployableDamageEvent{0, shielded_id, 1});
    h.tickWithEvents(extra);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_disc);
}

// Destroys every block of `group` while k_fire is active, then drives the course until `phase`
// has been passed.
void clearGroupEarlyThenPass(Harness& h, std::size_t group, tutorial::Phase phase) {
    advanceTo(h, tutorial::Phase::k_fire);
    if (::testing::Test::HasFatalFailure()) return;
    std::vector<std::uint64_t> const ids(h.director.blockerIds(group).begin(),
                                         h.director.blockerIds(group).end());
    for (std::uint64_t const id : ids) {
        h.tickWithEvents(
            WorldStepEvents{.deployable_destroyed = {DeployableDestroyedEvent{0, id}}});
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
    for (int guard = 0; guard < 16 && h.director.phase() < phase; ++guard) {
        completeActivePhase(h);
    }
    for (int t = 0; t < 5 && h.director.phase() == phase; ++t) h.tick();
}

TEST(TutorialDirectorTest, ShieldedCompletesWhenItsGroupWasAlreadyCleared) {
    Harness h;
    clearGroupEarlyThenPass(h, 2, tutorial::Phase::k_shielded);
    if (HasFatalFailure()) return;
    EXPECT_GT(h.director.phase(), tutorial::Phase::k_shielded) << "k_shielded stalled";
    EXPECT_NE(std::ranges::find(h.visited, tutorial::Phase::k_shielded), h.visited.end());
    h.tick();  // entry effects apply in the next beforeTick
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.loadout.weapons[2], weapon::WeaponType::k_disc_launcher_s)
        << "k_disc's grant still follows";
}

TEST(TutorialDirectorTest, AnEmptyNameIsGreetedAsFriend) {
    Harness h;
    h.tick();
    (void)h.director.takeTutorLines();
    h.answerName("");
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_move_left);
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines[0], "Nice to meet you, friend!");
}

// -- Gates and widget rows across the whole course
// -------------------------------------------------

TEST(TutorialDirectorTest, GatesOnlyOpenInPhaseOrder) {
    Harness h;
    h.tick();
    ui::TutorialGates prev = h.director.view().gates;
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        completeActivePhase(h);
        ui::TutorialGates const& g = h.director.view().gates;
        int const p = static_cast<int>(h.director.phase());
        EXPECT_TRUE(!prev.move || g.move) << p;
        EXPECT_TRUE(!prev.jump || g.jump) << p;
        EXPECT_TRUE(!prev.ski || g.ski) << p;
        EXPECT_TRUE(!prev.jet || g.jet) << p;
        EXPECT_TRUE(!prev.fire || g.fire) << p;
        EXPECT_TRUE(!prev.weapon_slot_1 || g.weapon_slot_1) << p;
        EXPECT_TRUE(!prev.weapon_select || g.weapon_select) << p;
        EXPECT_TRUE(!prev.view_toggle || g.view_toggle) << p;
        EXPECT_TRUE(!prev.throw_grenade || g.throw_grenade) << p;
        EXPECT_TRUE(!prev.attach || g.attach) << p;
        EXPECT_TRUE(!prev.melee || g.melee) << p;
        prev = g;
    }
    EXPECT_TRUE(h.director.view().completed);
}

TEST(TutorialDirectorTest, ThrowGateAndArmRowOpenTogetherAtKGrenades) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        ui::TutorialView const& view = h.director.view();
        bool const from_grenades = phase >= tutorial::Phase::k_grenades;
        EXPECT_EQ(view.gates.throw_grenade, from_grenades) << static_cast<int>(phase);
        EXPECT_EQ(!view.hide_arm, from_grenades) << static_cast<int>(phase);
        completeActivePhase(h);
    }
}

// Smoke: from k_melee's completion into k_fire the revolver arrives in slot 1, and one fire
// press through the server completes k_fire.
TEST(TutorialDirectorTest, FromMeleeIntoFireTheRevolverArrivesAndOnePressCompletesFire) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_melee);
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire);
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.loadout.weapons[1], weapon::WeaponType::k_revolver);
    // Let any equip settle before the single press.
    for (int t = 0; t < 120; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_fire) << "fire completed without a press";
    PlayerInputState press;
    press.intents.fire_pressed = true;
    press.controls.fire_held = true;
    h.tick(press);
    for (int t = 0; t < 10 && h.director.phase() == tutorial::Phase::k_fire; ++t) h.tick();
    EXPECT_NE(h.director.phase(), tutorial::Phase::k_fire);
}

TEST(TutorialDirectorTest, TheDiscLauncherIsInSlotTwoAndCurrentOnKDiscEntry) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_disc);
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.loadout.weapons[2], weapon::WeaponType::k_disc_launcher_s);
    EXPECT_EQ(ego->live.slots.current, 2);
}

TEST(TutorialDirectorTest, DiscAndGrenadesRaiseTheirPopupsUntilDismissed) {
    Harness h;
    h.app_state.key_names.slot2 = "2";
    h.app_state.key_names.throw_grenade = "F";
    h.tick();
    auto const dismissed = [&](ui::TutorialPopupKind kind) -> bool& {
        return h.app_state.popups_dismissed[static_cast<std::size_t>(kind)];
    };
    for (int guard = 0; guard < 64 && h.director.phase() != tutorial::Phase::k_view_3d; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        std::optional<ui::TutorialPopup> const& popup = h.director.view().popup;
        if (phase == tutorial::Phase::k_disc && !dismissed(ui::TutorialPopupKind::k_shield)) {
            ASSERT_TRUE(popup.has_value());
            EXPECT_EQ(popup->kind, ui::TutorialPopupKind::k_shield);
            EXPECT_EQ(popup->body.find('{'), std::string::npos);
            dismissed(ui::TutorialPopupKind::k_shield) = true;
        } else if (phase == tutorial::Phase::k_grenades &&
                   !dismissed(ui::TutorialPopupKind::k_grenades)) {
            ASSERT_TRUE(popup.has_value());
            EXPECT_EQ(popup->kind, ui::TutorialPopupKind::k_grenades);
            EXPECT_EQ(popup->body.find('{'), std::string::npos);
            dismissed(ui::TutorialPopupKind::k_grenades) = true;
        } else {
            EXPECT_FALSE(popup.has_value()) << "phase " << static_cast<int>(phase);
        }
        completeActivePhase(h);
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_3d);
}

TEST(TutorialDirectorTest, TheBossSpawnsInsideTheBossSpawnZone) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_boss);
    h.tick();
    std::optional<PlayerState> const boss = h.boss();
    ASSERT_TRUE(boss.has_value());
    EXPECT_TRUE(insideFootprint(spawnZone(tutorialCourse().boss_spawn).footprint, *boss));
}

// The player stands in front of the boss (smaller x, same y) -- the in-front volley runs
// k_boss_volley_slots, which holds no shotgun (the shotgun fires only at a target
// behind). Over three full boss cycles the boss fires, but never the shotgun.
TEST(TutorialDirectorTest, BossNeverFiresTheShotgunAtAnEgoInFront) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_boss);
    if (HasFatalFailure()) return;
    h.tick();
    std::optional<PlayerState> const boss = h.boss();
    ASSERT_TRUE(boss.has_value()) << "test setup: the boss never spawned";
    double const boss_x_mm = xMm(*boss);

    constexpr std::int32_t k_boss_volley_margin_ticks = 1000;
    std::int32_t const cycle_ticks = tutorial::k_boss_launch_ticks + k_boss_volley_margin_ticks;
    std::size_t boss_fires = 0;
    std::size_t boss_shotgun_rounds = 0;
    for (std::int32_t t = 0; t < 3 * cycle_ticks; ++t) {
        std::optional<PlayerState> const ego = h.ego();
        if (ego.has_value() && xMm(*ego) >= boss_x_mm) {
            ADD_FAILURE() << "the ego drifted behind the boss";
            break;
        }
        h.tick();
        for (FireEvent const& f : h.server.events().fires) {
            if (f.owner != tutorial::k_boss_agent_id) continue;
            ++boss_fires;
            if (f.weapon == weapon::WeaponType::k_shotgun) ++boss_shotgun_rounds;
        }
    }
    EXPECT_GT(boss_fires, 0u) << "test premise: the boss never fired at an ego in front of it";
    EXPECT_EQ(boss_shotgun_rounds, 0u) << "the boss fired the shotgun at an ego in front of it";
}

// -- Marker and tasks
// ------------------------------------------------------------------------------------

TEST(TutorialDirectorTest, MarkerIsTheActiveTargetZonesBoxAndAbsentOtherwise) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        std::optional<ui::TutorialMarker> const& marker = h.director.view().marker;
        auto const zone_index = tutorialCourse().target_zone[static_cast<std::size_t>(phase)];
        if (zone_index.has_value()) {
            MapZone const& zone = tutorialMap().zones[*zone_index];
            RegionAabbMm const box = planShapeAabbMm(zone.footprint, tutorialMap().region_points);
            ASSERT_TRUE(marker.has_value()) << zone.name;
            EXPECT_DOUBLE_EQ(marker->center_x_mm - marker->half_x_mm, box.min_x_mm) << zone.name;
            EXPECT_DOUBLE_EQ(marker->center_x_mm + marker->half_x_mm, box.max_x_mm) << zone.name;
            EXPECT_DOUBLE_EQ(marker->center_y_mm - marker->half_y_mm, box.min_y_mm) << zone.name;
            EXPECT_DOUBLE_EQ(marker->center_y_mm + marker->half_y_mm, box.max_y_mm) << zone.name;
            EXPECT_DOUBLE_EQ(marker->center_z_mm - marker->half_z_mm, zone.z_span->min_mm);
            EXPECT_DOUBLE_EQ(marker->center_z_mm + marker->half_z_mm, zone.z_span->max_mm);
        } else {
            EXPECT_FALSE(marker.has_value()) << "phase " << static_cast<int>(phase);
        }
        completeActivePhase(h);
    }
    EXPECT_TRUE(h.director.view().completed);
    EXPECT_FALSE(h.director.view().marker.has_value());
}

// ui::TutorialView::lit_sign is CourseMap::lit_sign of the active row; nullopt once completed.
TEST(TutorialDirectorTest, LitSignIsTheActiveRowsCourseSignAndNoneOnceCompleted) {
    Harness h;
    h.tick();
    std::vector<tutorial::Phase> lit_phases;
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        EXPECT_EQ(h.director.view().lit_sign,
                  tutorialCourse().lit_sign[static_cast<std::size_t>(phase)])
            << "phase " << static_cast<int>(phase);
        if (h.director.view().lit_sign.has_value()) lit_phases.push_back(phase);
        if (phase == tutorial::Phase::k_roof || phase == tutorial::Phase::k_map) {
            EXPECT_FALSE(h.director.view().lit_sign.has_value()) << static_cast<int>(phase);
        }
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    EXPECT_FALSE(h.director.view().lit_sign.has_value());
    EXPECT_EQ(lit_phases,
              (std::vector<tutorial::Phase>{tutorial::Phase::k_leg_a, tutorial::Phase::k_leg_b,
                                            tutorial::Phase::k_leg_c, tutorial::Phase::k_leg_d,
                                            tutorial::Phase::k_leg_e, tutorial::Phase::k_pipe,
                                            tutorial::Phase::k_armory}));
}

// The set of lit signs of rows [0, phase), minus `except`.
std::vector<std::size_t> litSignsBefore(std::size_t phase, std::optional<std::size_t> except) {
    std::set<std::size_t> out;
    for (std::size_t i = 0; i < phase && i < tutorialCourse().lit_sign.size(); ++i) {
        if (tutorialCourse().lit_sign[i].has_value()) out.insert(*tutorialCourse().lit_sign[i]);
    }
    if (except.has_value()) out.erase(*except);
    return {out.begin(), out.end()};
}

std::set<std::string> signTexts(std::vector<std::size_t> const& indices) {
    std::set<std::string> out;
    for (std::size_t i : indices) out.insert(tutorialMap().signs[i].content.text);
    return out;
}

// ui::TutorialView::done_signs: the earlier rows' lit signs minus the active one, ascending and
// unique; empty before leg A completes; every lettered row's sign once completed.
TEST(TutorialDirectorTest, DoneSignsAreTheEarlierRowsLitSignsExceptTheActiveOne) {
    Harness h;
    h.tick();
    bool leg_a_done = false;
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        ui::TutorialView const& v = h.director.view();
        std::vector<std::size_t> const expected =
            litSignsBefore(static_cast<std::size_t>(phase), v.lit_sign);
        EXPECT_EQ(v.done_signs, expected) << "phase " << static_cast<int>(phase);
        for (std::size_t i = 1; i < v.done_signs.size(); ++i) {
            EXPECT_LT(v.done_signs[i - 1], v.done_signs[i]) << "phase " << static_cast<int>(phase);
        }
        if (v.lit_sign.has_value()) {
            EXPECT_EQ(std::count(v.done_signs.begin(), v.done_signs.end(), *v.lit_sign), 0)
                << "phase " << static_cast<int>(phase);
        }
        if (!leg_a_done) EXPECT_TRUE(v.done_signs.empty()) << "phase " << static_cast<int>(phase);
        if (phase == tutorial::Phase::k_armory) {
            EXPECT_EQ(signTexts(v.done_signs), (std::set<std::string>{"A", "B", "C", "D", "E"}));
        }
        leg_a_done |= phase == tutorial::Phase::k_leg_a;
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    EXPECT_EQ(h.director.view().done_signs,
              litSignsBefore(tutorialCourse().lit_sign.size(), std::nullopt));
    EXPECT_EQ(signTexts(h.director.view().done_signs),
              (std::set<std::string>{"A", "B", "C", "D", "E", "F"}));
}

// Smoke: an idle ego on the roof sees no lit sign; once the roof row completes the letter "A"
// glows.
TEST(TutorialDirectorTest, SmokeIdleEgoFromTheRoofIntoLegALightsTheLetterA) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_roof);
    for (int i = 0; i < 10; ++i) {
        h.tick();
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_roof);
        EXPECT_FALSE(h.director.view().lit_sign.has_value());
    }
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_leg_a);
    for (int i = 0; i < 10; ++i) {
        h.tick();
        ASSERT_TRUE(h.director.view().lit_sign.has_value());
        MapSign const& sign = tutorialMap().signs[*h.director.view().lit_sign];
        EXPECT_EQ(sign.content.source, SignSource::k_text);
        EXPECT_EQ(sign.content.text, "A");
    }
}

TEST(TutorialDirectorTest, TasksRunFromTheGroupStartToTheActivePhase) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        std::vector<ui::TutorialTask> const& tasks = h.director.view().tasks;
        std::size_t const expected = static_cast<std::size_t>(phase) -
                                     static_cast<std::size_t>(tutorial::taskGroupStart(phase)) + 1;
        ASSERT_EQ(tasks.size(), expected) << "phase " << static_cast<int>(phase);
        for (std::size_t i = 0; i + 1 < tasks.size(); ++i) EXPECT_TRUE(tasks[i].done);
        EXPECT_TRUE(tasks.back().active);
        EXPECT_FALSE(tasks.back().done);
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    ASSERT_EQ(h.director.view().tasks.size(), tutorial::k_phase_count - 1);
    for (ui::TutorialTask const& task : h.director.view().tasks) EXPECT_TRUE(task.done);
}

// -- k_melee: the tutor removes a block an ego swing reaches
// ---------------------------------------

TEST(TutorialDirectorTest, AnotherAgentsSwingInReachLeavesTheMeleeBlock) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_melee);
    if (HasFatalFailure()) return;
    std::uint64_t const id = h.director.blockerIds(0)[0];
    MeleeSwingEvent swing = swingReachingFirstBlock(h, 0);
    swing.owner = tutorial::k_boss_agent_id;
    h.tickWithEvents(WorldStepEvents{.melee_swings = {swing}});
    h.tick();
    EXPECT_NE(findDeployable(h, id), nullptr);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_melee);
}

TEST(TutorialDirectorTest, AnEgoSwingOutOfReachLeavesTheMeleeBlock) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_melee);
    if (HasFatalFailure()) return;
    std::uint64_t const id = h.director.blockerIds(0)[0];
    MeleeSwingEvent swing = swingReachingFirstBlock(h, 0);
    // Far west of the block, facing it (yaw 0 = +x): beyond any melee reach.
    swing.position.x =
        swing.position.x -
        exactLengthFromMm(std::llround(
            meleeOf(weapon::WeaponType::k_sword).range.numerical_value_in(mm) + 20000.0));
    h.tickWithEvents(WorldStepEvents{.melee_swings = {swing}});
    h.tick();
    EXPECT_NE(findDeployable(h, id), nullptr);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_melee);
}

TEST(TutorialDirectorTest, AnEgoSwingInReachRemovesTheBlockByTheNextBeforeTickAndAdvances) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_melee);
    if (HasFatalFailure()) return;
    std::uint64_t const id = h.director.blockerIds(0)[0];
    h.tickWithEvents(WorldStepEvents{.melee_swings = {swingReachingFirstBlock(h, 0)}});
    h.tick();
    EXPECT_EQ(findDeployable(h, id), nullptr);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_fire);
}

TEST(TutorialDirectorTest, EnteringTheArenaRemovesTheLastDoorsBlocks) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grenades);
    if (HasFatalFailure()) return;
    std::vector<std::uint64_t> const ids(h.director.blockerIds(4).begin(),
                                         h.director.blockerIds(4).end());
    ASSERT_FALSE(ids.empty());
    for (std::uint64_t const id : ids) EXPECT_NE(findDeployable(h, id), nullptr) << "before";
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_arena);
    h.tick();  // the entry effect applies in the next beforeTick
    for (std::uint64_t const id : ids) EXPECT_EQ(findDeployable(h, id), nullptr) << id;
}

// -- Teams ------------------------------------------------------------------------------------

// beforeTick's doc: blocks stay team 0, also once the boss joins CORE.
void expectEveryBlockOnTeamZero(Harness const& h) {
    for (std::size_t g = 0; g < tutorial::k_blocker_group_count; ++g) {
        for (std::uint64_t const id : h.director.blockerIds(g)) {
            if (DeployableState const* d = findDeployable(h, id)) {
                EXPECT_EQ(d->spawn.team_id, 0) << "group " << g << " id " << id;
            }
        }
    }
}

TEST(TutorialDirectorTest, BlocksStayOnTeamZeroFromPlacementThroughTheBoss) {
    Harness h;
    h.tick();
    expectEveryBlockOnTeamZero(h);
    advanceTo(h, tutorial::Phase::k_boss);
    if (HasFatalFailure()) return;
    h.tick();
    expectEveryBlockOnTeamZero(h);
}

TEST(TutorialDirectorTest, TheBossPlaysForCore) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_boss);
    if (HasFatalFailure()) return;
    h.tick();
    std::optional<PlayerState> const boss = h.boss();
    ASSERT_TRUE(boss.has_value());
    EXPECT_EQ(boss->spawn.team_id, tutorial::k_core_team);
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.team_id, tutorial::k_deep_team);
}

TEST(TutorialDirectorTest, TeamsShowOnlyOnceCompletedAndTheSideViewNeverOpensBefore) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        int const p = static_cast<int>(h.director.phase());
        EXPECT_FALSE(h.director.view().show_teams) << p;
        EXPECT_FALSE(h.director.view().gates.side_view) << p;
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    EXPECT_TRUE(h.director.view().show_teams);
    EXPECT_TRUE(h.director.view().gates.side_view);
}

// -- The movement legs: technique latch, hints, grants, refill -------------------------------

// afterTick's hint when no row hint is latched, from k_gap on.
constexpr std::string_view k_stuck_line = "Stuck? {respawn} restarts the section.";

constexpr std::array<tutorial::Phase, 4> k_technique_legs = {
    tutorial::Phase::k_leg_a, tutorial::Phase::k_leg_b, tutorial::Phase::k_leg_d,
    tutorial::Phase::k_leg_e};

// The ego standing grounded at `zone`'s footprint anchor, one real tick later.
void landIn(Harness& h, MapZone const& zone, tutorial::Phase phase) {
    RegionPoint const anchor = planShapeAnchorMm(zone.footprint, tutorialMap().region_points);
    h.server.resetAgent(k_ego_agent_id, groundedEgoAt(anchor.x_mm, anchor.y_mm, phase));
    h.tick();
}

TEST(TutorialDirectorLegsTest, ALandingWithoutTheTechniqueStaysAndShowsTheRowHint) {
    for (tutorial::Phase const leg : k_technique_legs) {
        Harness h;
        advanceTo(h, leg);
        if (HasFatalFailure()) return;
        EXPECT_EQ(h.director.view().hint, std::string(k_stuck_line))
            << static_cast<int>(leg) << ": no row hint on entry";
        landIn(h, targetZone(leg), leg);
        EXPECT_EQ(h.director.phase(), leg) << static_cast<int>(leg);
        EXPECT_EQ(h.director.view().hint, std::string(tutorial::step(leg).hint))
            << static_cast<int>(leg);
    }
}

TEST(TutorialDirectorLegsTest, TheRowHintPersistsOnLaterTicksAndAfterLeavingTheZone) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    landIn(h, targetZone(tutorial::Phase::k_leg_b), tutorial::Phase::k_leg_b);
    std::string const hint(tutorial::step(tutorial::Phase::k_leg_b).hint);
    ASSERT_EQ(h.director.view().hint, hint);
    for (int t = 0; t < 10; ++t) h.tick();
    EXPECT_EQ(h.director.view().hint, hint) << "later ticks in the zone";
    landIn(h, targetZone(tutorial::Phase::k_leg_a), tutorial::Phase::k_leg_b);
    for (int t = 0; t < 10; ++t) h.tick();
    EXPECT_EQ(h.director.view().hint, hint) << "after leaving the zone";
}

// A real disc jump from A's west edge, flown through the server: the blast is the ego's own
// event, the ego is airborne after it, and the latch it sets survives the flight to B.
TEST(TutorialDirectorLegsTest, ARealDiscJumpFromAToBCompletesLegB) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    MapZone const& a = targetZone(tutorial::Phase::k_leg_a);
    RegionAabbMm const a_box = planShapeAabbMm(a.footprint, tutorialMap().region_points);
    RegionPoint const a_centre = planShapeAnchorMm(a.footprint, tutorialMap().region_points);
    std::uint16_t const yaw = yawToQuantum(std::numbers::pi);
    for (std::int32_t jump : {0, 5, 10, 20, 30}) {
        for (std::int32_t delay : {5, 10, 15, 20, 25, 30, 40}) {
            for (std::int64_t behind : {0, 500, 1000, 1500}) {
                for (std::int32_t jet : {100, 150, 200, 250, 300, -1}) {
                    PlayerState start = groundedEgoAt(a_box.min_x_mm + 2000.0, a_centre.y_mm,
                                                      tutorial::Phase::k_leg_b);
                    h.server.resetAgent(k_ego_agent_id, start);
                    h.tick();  // grounded outside B: the latch is clear before the flight
                    std::optional<PlayerState> const feet = h.ego();
                    ASSERT_TRUE(feet.has_value());
                    for (std::int32_t t = 0;
                         t < 900 && h.director.phase() == tutorial::Phase::k_leg_b; ++t) {
                        PlayerInputState in;
                        in.controls.view_yaw = yaw;
                        in.controls.move_forward = true;
                        in.intents.jump_pressed = t == jump;
                        bool const jetting = t > jump && (jet == -1 || t <= jump + jet);
                        in.controls.jet_held = jetting;
                        in.controls.thrust_z = jetting ? 1 : 0;
                        std::optional<PlayerState> const now = h.ego();
                        if (t == jump + delay && now.has_value()) {
                            in.intents.fire_pressed = true;
                            in.controls.fire_held = true;
                            in.controls.aim_target = Vec3Point<ExactLength>{
                                now->live.body.position.x + exactLengthFromMm(behind),
                                now->live.body.position.y, feet->live.body.position.z};
                        }
                        h.tick(in);
                        if (!h.ego().has_value()) break;
                    }
                    if (h.director.phase() != tutorial::Phase::k_leg_b) {
                        EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_c);
                        return;
                    }
                    if (!h.ego().has_value()) {
                        h.tick();
                        h.tick();
                    }
                }
            }
        }
    }
    ADD_FAILURE() << "no disc jump of the search completed leg B";
}

TEST(TutorialDirectorLegsTest, RespawnAnchorsFollowTheTableFromTheBossToDone) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_boss);
    if (HasFatalFailure()) return;
    completeActivePhase(h);
    for (int guard = 0; guard < 32; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        auto const previous = static_cast<tutorial::Phase>(static_cast<int>(phase) - 1);
        std::optional<std::size_t> anchor;
        for (int p = static_cast<int>(previous); p >= 0 && !anchor.has_value(); --p) {
            anchor = tutorialCourse().respawn_after[static_cast<std::size_t>(p)];
        }
        ASSERT_TRUE(anchor.has_value());
        ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
        h.tick();
        h.tick();
        ASSERT_TRUE(h.ego().has_value()) << static_cast<int>(phase);
        EXPECT_TRUE(insideFootprint(spawnZone(*anchor).footprint, *h.ego()))
            << "phase " << static_cast<int>(phase);
        if (h.director.view().completed) break;
        completeActivePhase(h);
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_done);
}

TEST(TutorialDirectorLegsTest, EachTechniqueRecipeThenTheZoneAdvances) {
    for (tutorial::Phase const leg : k_technique_legs) {
        Harness h;
        advanceTo(h, leg);
        if (HasFatalFailure()) return;
        completeActivePhase(h);
        EXPECT_EQ(static_cast<int>(h.director.phase()), static_cast<int>(leg) + 1)
            << static_cast<int>(leg);
    }
}

TEST(TutorialDirectorLegsTest, GroundOutsideTheZoneAfterTheTechniqueClearsIt) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    injectSelfBlast(h);
    landIn(h, targetZone(tutorial::Phase::k_leg_a), tutorial::Phase::k_leg_b);
    for (std::int32_t i = 0; i < tutorial::k_technique_clear_ground_ticks; ++i) h.tick();
    h.server.resetAgent(k_ego_agent_id,
                        egoInZone(targetZone(tutorial::Phase::k_leg_b), tutorial::Phase::k_leg_b));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_b);
}

TEST(TutorialDirectorLegsTest, ARespawnAfterTheTechniqueClearsIt) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    injectSelfBlast(h);
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "test setup: the director must respawn the ego";
    ASSERT_FALSE(h.ego()->live.body.grounded)
        << "test setup: a flying start, so only the respawn can have cleared the latch";
    h.server.resetAgent(k_ego_agent_id,
                        egoInZone(targetZone(tutorial::Phase::k_leg_b), tutorial::Phase::k_leg_b));
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_b);
}

// The ego standing grounded outside leg B's target (at leg A's anchor) for `ticks` real ticks.
void standOutsideLegB(Harness& h, std::int32_t ticks) {
    MapZone const& a = targetZone(tutorial::Phase::k_leg_a);
    landIn(h, a, tutorial::Phase::k_leg_b);
    for (std::int32_t i = 1; i < ticks; ++i) h.tick();
    ASSERT_TRUE(h.ego().has_value());
    ASSERT_TRUE(h.ego()->live.body.grounded) << "test setup: grounded outside the target";
    ASSERT_FALSE(insideFootprint(targetZone(tutorial::Phase::k_leg_b).footprint, *h.ego()))
        << "test setup: outside leg B's target";
}

// The ego arriving airborne in leg B's target zone for one tick.
void arriveInLegB(Harness& h) {
    h.server.resetAgent(k_ego_agent_id,
                        egoInZone(targetZone(tutorial::Phase::k_leg_b), tutorial::Phase::k_leg_b));
    h.tick();
}

TEST(TutorialDirectorLegsTest, GroundOutsideOneTickShortOfTheConstantKeepsTheLatch) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    injectSelfBlast(h);
    standOutsideLegB(h, tutorial::k_technique_clear_ground_ticks - 1);
    if (HasFatalFailure()) return;
    arriveInLegB(h);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_c);
}

TEST(TutorialDirectorLegsTest, GroundOutsideForTheConstantClearsTheLatch) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    injectSelfBlast(h);
    standOutsideLegB(h, tutorial::k_technique_clear_ground_ticks);
    if (HasFatalFailure()) return;
    arriveInLegB(h);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_b);
}

TEST(TutorialDirectorLegsTest, AnAirborneTickRestartsTheGroundCount) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    injectSelfBlast(h);
    standOutsideLegB(h, tutorial::k_technique_clear_ground_ticks - 1);
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    h.server.resetAgent(
        k_ego_agent_id,
        egoBodyAt(xMm(*ego), yMm(*ego),
                  static_cast<double>(toMillimeters(ego->live.body.position.z)) + 5000.0,
                  tutorial::Phase::k_leg_b));
    h.tick();
    ASSERT_TRUE(h.ego().has_value());
    ASSERT_FALSE(h.ego()->live.body.grounded) << "test setup: one airborne tick";
    standOutsideLegB(h, tutorial::k_technique_clear_ground_ticks - 1);
    if (HasFatalFailure()) return;
    arriveInLegB(h);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_c)
        << "the airborne tick restarted the count, so it never reached the constant";
}

// -- The armory row: a dash over the pipe hole -------------------------------------------------

MapZone const& pipeHole() { return tutorialMap().zones[tutorialCourse().pipe_hole_zone]; }

bool feetIn(MapZone const& zone, PlayerState const& s) {
    return mapZoneContains(tutorialMap(), zone, xMm(s), yMm(s),
                           static_cast<double>(s.live.body.position.z.numerical_value_in(mm)));
}

// Places the ego at `start` and holds forward + jet with the dash intent until its overcharge
// rises (a real dash through the server's input); returns the ego on that tick.
std::optional<PlayerState> dashFrom(Harness& h, PlayerState const& start) {
    h.server.resetAgent(k_ego_agent_id, start);
    h.tick();
    for (int t = 0; t < 20; ++t) {
        std::optional<PlayerState> const before = h.ego();
        PlayerInputState in;
        in.controls.move_forward = true;
        in.controls.jet_held = true;
        in.intents.dash_pressed = true;
        h.tick(in);
        std::optional<PlayerState> const ego = h.ego();
        if (before.has_value() && ego.has_value() &&
            ego->live.vitals.overcharge_remaining_ns >
                before->live.vitals.overcharge_remaining_ns) {
            return ego;
        }
    }
    return std::nullopt;
}

// Dashes with the feet inside pipe_hole; fails the test when the setup does not hold.
void dashInTheHole(Harness& h) {
    std::optional<PlayerState> const ego = dashFrom(h, egoInZone(pipeHole(), Phase::k_armory));
    ASSERT_TRUE(ego.has_value()) << "test setup: the dash never fired";
    ASSERT_TRUE(feetIn(pipeHole(), *ego)) << "test setup: the dash left pipe_hole";
}

TEST(TutorialDirectorArmoryTest, ADashInThePipeHoleThenTheTopFloorCompletesTheArmory) {
    Harness h;
    advanceTo(h, Phase::k_armory);
    if (HasFatalFailure()) return;
    dashInTheHole(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.phase(), Phase::k_armory) << "the dash alone does not complete";
    landIn(h, targetZone(Phase::k_armory), Phase::k_armory);
    EXPECT_EQ(h.director.phase(), Phase::k_booths);
}

TEST(TutorialDirectorArmoryTest, ADashOutsideThePipeHoleThenTheTopFloorShowsTheHint) {
    Harness h;
    advanceTo(h, Phase::k_armory);
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego =
        dashFrom(h, egoInZone(targetZone(Phase::k_armory), Phase::k_armory));
    ASSERT_TRUE(ego.has_value()) << "test setup: the dash never fired";
    ASSERT_FALSE(feetIn(pipeHole(), *ego)) << "test setup: the dash must be outside pipe_hole";
    landIn(h, targetZone(Phase::k_armory), Phase::k_armory);
    EXPECT_EQ(h.director.phase(), Phase::k_armory);
    EXPECT_EQ(h.director.view().hint, std::string(step(Phase::k_armory).hint));
}

TEST(TutorialDirectorArmoryTest, NoDashThenTheTopFloorStaysAndShowsTheHint) {
    Harness h;
    advanceTo(h, Phase::k_armory);
    if (HasFatalFailure()) return;
    landIn(h, targetZone(Phase::k_armory), Phase::k_armory);
    EXPECT_EQ(h.director.phase(), Phase::k_armory);
    EXPECT_EQ(h.director.view().hint, std::string(step(Phase::k_armory).hint));
}

TEST(TutorialDirectorArmoryTest, GroundingOutsideTheTargetKeepsTheDashLatch) {
    Harness h;
    advanceTo(h, Phase::k_armory);
    if (HasFatalFailure()) return;
    dashInTheHole(h);
    if (HasFatalFailure()) return;
    MapZone const& elsewhere = targetZone(Phase::k_tunnel);
    landIn(h, elsewhere, Phase::k_armory);
    ASSERT_TRUE(h.ego().has_value());
    ASSERT_TRUE(h.ego()->live.body.grounded) << "test setup: grounded outside the target";
    ASSERT_FALSE(feetIn(targetZone(Phase::k_armory), *h.ego()));
    for (int t = 0; t < 5; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), Phase::k_armory);
    landIn(h, targetZone(Phase::k_armory), Phase::k_armory);
    EXPECT_EQ(h.director.phase(), Phase::k_booths);
}

TEST(TutorialDirectorArmoryTest, ARespawnAfterTheDashClearsTheLatch) {
    Harness h;
    advanceTo(h, Phase::k_armory);
    if (HasFatalFailure()) return;
    dashInTheHole(h);
    if (HasFatalFailure()) return;
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "test setup: the director must respawn the ego";
    landIn(h, targetZone(Phase::k_armory), Phase::k_armory);
    EXPECT_EQ(h.director.phase(), Phase::k_armory);
}

TEST(TutorialDirectorLegsTest, LegCCompletesInItsZoneWithoutATechnique) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_c);
    if (HasFatalFailure()) return;
    landIn(h, targetZone(tutorial::Phase::k_leg_c), tutorial::Phase::k_leg_c);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_leg_d);
}

// The ego grounded on the bowl's north slope (halfway from the zone's anchor to its footprint's
// north edge, clear of the valley floor at the bottom) with `energy`, one real tick later.
void standInTheBowl(Harness& h, std::int32_t energy) {
    MapZone const& bowl = tutorialMap().zones[tutorialCourse().bowl_zone];
    RegionPoint const anchor = planShapeAnchorMm(bowl.footprint, tutorialMap().region_points);
    RegionAabbMm const box = planShapeAabbMm(bowl.footprint, tutorialMap().region_points);
    double const y = 0.5 * (anchor.y_mm + box.max_y_mm);
    PlayerState s = groundedEgoAt(anchor.x_mm, y, tutorial::Phase::k_leg_c);
    s.live.vitals.energy = energy;
    h.server.resetAgent(k_ego_agent_id, s);
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    ASSERT_TRUE(ego->live.body.grounded) << "test setup: the ego must stand in the bowl";
    ASSERT_TRUE(mapZoneContains(tutorialMap(), bowl, xMm(*ego), yMm(*ego),
                                static_cast<double>(toMillimeters(ego->live.body.position.z))))
        << "test setup: the ego must stand inside the bowl zone";
}

TEST(TutorialDirectorLegsTest, AnEmptyPoolInTheBowlShowsLegCsHint) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_c);
    if (HasFatalFailure()) return;
    standInTheBowl(h, 0);
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_leg_c);
    ASSERT_FALSE(tutorial::step(tutorial::Phase::k_leg_c).hint.empty());
    EXPECT_EQ(h.director.view().hint, std::string(tutorial::step(tutorial::Phase::k_leg_c).hint));
}

TEST(TutorialDirectorLegsTest, AFullPoolInTheBowlShowsNoLegCHint) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_c);
    if (HasFatalFailure()) return;
    standInTheBowl(h, suit::describe(suit::SuitType::k_light).energy);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 5; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_leg_c);
    EXPECT_EQ(h.director.view().hint, std::string(k_stuck_line));
}

// The ego's arm after `phase`'s entry: the row's arm with a full pouch.
void expectRowArmWithFullPouch(Harness const& h, tutorial::Phase phase) {
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    weapon::WeaponType const arm =
        armWeapon(Loadout{suit::SuitType::k_light, tutorial::weaponsForPhase(phase)});
    EXPECT_EQ(ego->spawn.arm_weapon, arm) << static_cast<int>(phase);
    EXPECT_EQ(ego->live.arm.item, armItemForWeapon(arm)) << static_cast<int>(phase);
    EXPECT_EQ(ego->live.arm.items_ready, armCapacity(suit::SuitType::k_light, ego->live.arm.item))
        << static_cast<int>(phase);
}

TEST(TutorialDirectorLegsTest, LegsDAndEGrantTheirArmWithAFullPouch) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_d);
    if (HasFatalFailure()) return;
    h.tick();
    expectRowArmWithFullPouch(h, tutorial::Phase::k_leg_d);
    EXPECT_EQ(h.ego()->live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(h.ego()->spawn.arm_weapon, weapon::WeaponType::k_grenade_impact_rubber);
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_leg_e);
    h.tick();
    expectRowArmWithFullPouch(h, tutorial::Phase::k_leg_e);
    EXPECT_EQ(h.ego()->live.arm.item, ArmItem::k_grapple);
}

TEST(TutorialDirectorLegsTest, LegBPutsTheDiscLauncherInHand) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_b);
    if (HasFatalFailure()) return;
    h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->live.slots.current, 2);
}

TEST(TutorialDirectorLegsTest, ARespawnRefillsAnEmptiedPouch) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_d);
    if (HasFatalFailure()) return;
    h.tick();
    std::optional<PlayerState> ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    PlayerInputState aim;
    aim.controls.aim_target =
        Vec3Point<ExactLength>{ego->live.body.position.x + exactLengthFromMm(5000),
                               ego->live.body.position.y, ego->live.body.position.z};
    PlayerInputState hold = aim;
    hold.intents.throw_held = true;
    for (int i = 0; i < 20 && h.ego().has_value() && h.ego()->live.arm.items_ready > 0; ++i) {
        for (int t = 0; t < 60; ++t) h.tick(hold);
        for (int t = 0; t < 30; ++t) h.tick(aim);
    }
    ASSERT_TRUE(h.ego().has_value());
    ASSERT_EQ(h.ego()->live.arm.items_ready, 0) << "test setup: the pouch must be emptied";
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "never respawned";
    expectRowArmWithFullPouch(h, tutorial::Phase::k_leg_d);
}

TEST(TutorialDirectorLegsTest, AttachGateOpensFromLegAOn) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        EXPECT_EQ(h.director.view().gates.attach, phase >= tutorial::Phase::k_leg_a)
            << static_cast<int>(phase);
        completeActivePhase(h);
    }
    EXPECT_TRUE(h.director.view().gates.attach);
}

TEST(TutorialDirectorLegsTest, TheTaskListStartsAtBalconyThenAtLegA) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_roof);
    if (HasFatalFailure()) return;
    std::vector<ui::TutorialTask> const roof_tasks = h.director.view().tasks;
    ASSERT_EQ(roof_tasks.size(), 2U);
    EXPECT_EQ(roof_tasks[0].text, std::string(tutorial::step(tutorial::Phase::k_balcony).task));
    advanceTo(h, tutorial::Phase::k_leg_c);
    if (HasFatalFailure()) return;
    std::vector<ui::TutorialTask> const leg_tasks = h.director.view().tasks;
    ASSERT_EQ(leg_tasks.size(), 3U);
    EXPECT_EQ(leg_tasks[0].text, std::string(tutorial::step(tutorial::Phase::k_leg_a).task));
}

TEST(TutorialDirectorLegsTest, LegEThenTheMapStepThenThePipeLeavesTheCourseOpen) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_e);
    if (HasFatalFailure()) return;
    EXPECT_FALSE(h.director.view().completed);
    completeActivePhase(h);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_map);
    EXPECT_FALSE(h.director.view().completed);
    completeActivePhase(h);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_pipe);
    EXPECT_FALSE(h.director.view().completed);
}

// -- Smoke: k_view_first through k_done, a death on every leg -----------------------------------

TEST(TutorialDirectorLegsTest, FromViewFirstThroughDoneEachLegOnceWithItsAnchorAndArm) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_first);
    if (HasFatalFailure()) return;
    std::size_t const first_index = h.visited.size() - 1;
    for (int guard = 0; guard < 32 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        if (phase >= tutorial::Phase::k_leg_a && phase <= tutorial::Phase::k_leg_e) {
            h.tick();
            expectRowArmWithFullPouch(h, phase);
            auto const previous = static_cast<tutorial::Phase>(static_cast<int>(phase) - 1);
            std::optional<std::size_t> const anchor =
                tutorialCourse().respawn_after[static_cast<std::size_t>(previous)];
            ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
            h.tick();
            h.tick();
            ASSERT_TRUE(h.ego().has_value()) << static_cast<int>(phase);
            if (anchor.has_value()) {
                EXPECT_TRUE(insideFootprint(spawnZone(*anchor).footprint, *h.ego()))
                    << static_cast<int>(phase);
            }
            expectRowArmWithFullPouch(h, phase);
        }
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    std::vector<tutorial::Phase> const legs(
        h.visited.begin() + static_cast<std::ptrdiff_t>(first_index), h.visited.end());
    std::vector<tutorial::Phase> expected;
    for (int p = static_cast<int>(tutorial::Phase::k_view_first);
         p <= static_cast<int>(tutorial::Phase::k_done); ++p) {
        expected.push_back(static_cast<tutorial::Phase>(p));
    }
    EXPECT_EQ(legs, expected);
}

// -- The map step: pickable spawn zones, notePick, the respawn suit and tools ---------------------

std::size_t respawnAfter(tutorial::Phase phase) {
    return *tutorialCourse().respawn_after[static_cast<std::size_t>(phase)];
}

// notePick at `spawn_zone`'s footprint anchor.
void pickSpawnZone(Harness& h, std::size_t spawn_zone, suit::SuitType suit) {
    RegionPoint const at =
        planShapeAnchorMm(spawnZone(spawn_zone).footprint, tutorialMap().region_points);
    h.director.notePick(at.x_mm, at.y_mm, defaultLoadout(suit));
}

// Kills the ego and ticks until the director respawned it.
void dieAndRespawn(Harness& h) {
    ASSERT_TRUE(h.server.killAgent(k_ego_agent_id));
    h.tick();
    ASSERT_FALSE(h.ego().has_value()) << "test setup: the ego must actually be dead here";
    h.tick();
    ASSERT_TRUE(h.ego().has_value()) << "never respawned";
}

// The respawned ego wears `suit` inside `spawn_zone`, with `tools_row`'s weapons, spawn slot and
// arm, the pouch full for that suit.
void expectRespawn(Harness const& h, suit::SuitType suit, std::size_t spawn_zone,
                   tutorial::Phase tools_row) {
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.suit_type, suit);
    EXPECT_TRUE(insideFootprint(spawnZone(spawn_zone).footprint, *ego));
    auto const row = tutorial::weaponsForPhase(tools_row);
    for (std::size_t slot = 0; slot < row.size(); ++slot) {
        if (slot == static_cast<std::size_t>(InventorySlot::k_arm)) continue;  // arm_weapon below
        EXPECT_EQ(ego->spawn.loadout.weapons[slot], row[slot]) << slot;
    }
    EXPECT_EQ(ego->live.slots.current, tutorial::spawnSlotForPhase(tools_row));
    weapon::WeaponType const arm = armWeapon(Loadout{suit, tutorial::weaponsForPhase(tools_row)});
    EXPECT_EQ(ego->spawn.arm_weapon, arm);
    EXPECT_EQ(ego->live.arm.item, armItemForWeapon(arm));
    EXPECT_EQ(ego->live.arm.items_ready, armCapacity(suit, ego->live.arm.item));
}

std::size_t startSpawnZone() {
    for (std::size_t s = 0; s < tutorialMap().spawn_zones.size(); ++s) {
        std::int32_t const link = spawnZone(s).zone_index;
        if (link >= 0 && tutorialMap().zones[static_cast<std::size_t>(link)].name == "start") {
            return s;
        }
    }
    ADD_FAILURE() << "the baked map has no spawn zone linked to \"start\"";
    return 0;
}

TEST(TutorialDirectorMapTest, NoSpawnZoneIsPickableBeforeTheRoofCompletes) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_roof);
    if (HasFatalFailure()) return;
    EXPECT_TRUE(h.director.pickableSpawnZones().empty());
}

TEST(TutorialDirectorMapTest, AtTheMapStepTheRoofEdgePillarsAndRoofArePickableAndOpen) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    h.tick();
    std::vector<std::size_t> expected;
    for (tutorial::Phase const p :
         {tutorial::Phase::k_roof, tutorial::Phase::k_leg_a, tutorial::Phase::k_leg_b,
          tutorial::Phase::k_leg_c, tutorial::Phase::k_leg_d, tutorial::Phase::k_leg_e}) {
        expected.push_back(respawnAfter(p));
    }
    std::ranges::sort(expected);
    std::vector<std::size_t> const pickable(h.director.pickableSpawnZones().begin(),
                                            h.director.pickableSpawnZones().end());
    EXPECT_EQ(pickable, expected);
    EXPECT_EQ(h.server.zoneOwners(),
              tutorial::pickableZoneOwners(tutorialMap(), h.director.pickableSpawnZones()));
}

TEST(TutorialDirectorMapTest, APickInPillarCAsMediumRespawnsThereWithLegDsToolsEveryTime) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    std::size_t const pillar_c = respawnAfter(tutorial::Phase::k_leg_c);
    pickSpawnZone(h, pillar_c, suit::SuitType::k_medium);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectRespawn(h, suit::SuitType::k_medium, pillar_c, tutorial::Phase::k_leg_d);
    EXPECT_EQ(h.ego()->live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(h.ego()->spawn.arm_weapon, weapon::WeaponType::k_grenade_impact_rubber);
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectRespawn(h, suit::SuitType::k_medium, pillar_c, tutorial::Phase::k_leg_d);
}

TEST(TutorialDirectorMapTest, APickInPillarDAsHeavyRespawnsHeavyWithTheGrapple) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    std::size_t const pillar_d = respawnAfter(tutorial::Phase::k_leg_d);
    pickSpawnZone(h, pillar_d, suit::SuitType::k_heavy);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectRespawn(h, suit::SuitType::k_heavy, pillar_d, tutorial::Phase::k_leg_e);
    EXPECT_EQ(h.ego()->live.arm.item, ArmItem::k_grapple);
}

TEST(TutorialDirectorMapTest, APickAtTheRoofAnchorIsAcceptedAndTheNextRespawnLandsThere) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    std::size_t const roof = respawnAfter(tutorial::Phase::k_leg_e);
    ASSERT_NE(std::ranges::find(h.director.pickableSpawnZones(), roof),
              h.director.pickableSpawnZones().end());
    pickSpawnZone(h, roof, suit::SuitType::k_heavy);
    h.tick();
    EXPECT_NE(h.director.phase(), tutorial::Phase::k_map);
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectRespawn(h, suit::SuitType::k_heavy, roof, tutorial::Phase::k_leg_e);
}

// roof_edge's disc lies inside the roof's spawn zone too; the lowest spawn-zone index wins, and the
// respawn lands at roof_edge's anchor, not the roof's.
TEST(TutorialDirectorMapTest, APickAtTheRoofEdgeAnchorResolvesToTheRoofEdge) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    std::optional<std::size_t> edge;
    for (std::size_t s = 0; s < tutorialMap().spawn_zones.size(); ++s) {
        std::int32_t const z = spawnZone(s).zone_index;
        if (z >= 0 && tutorialMap().zones[static_cast<std::size_t>(z)].name == "roof_edge")
            edge = s;
    }
    ASSERT_TRUE(edge.has_value());
    std::size_t const roof = respawnAfter(tutorial::Phase::k_leg_e);
    ASSERT_NE(*edge, roof);
    ASSERT_NE(std::ranges::find(h.director.pickableSpawnZones(), *edge),
              h.director.pickableSpawnZones().end());
    ASSERT_NE(std::ranges::find(h.director.pickableSpawnZones(), roof),
              h.director.pickableSpawnZones().end());
    pickSpawnZone(h, *edge, suit::SuitType::k_light);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    RegionPoint const at =
        planShapeAnchorMm(spawnZone(*edge).footprint, tutorialMap().region_points);
    RegionPoint const roof_at =
        planShapeAnchorMm(spawnZone(roof).footprint, tutorialMap().region_points);
    double const to_edge = std::hypot(xMm(*h.ego()) - at.x_mm, yMm(*h.ego()) - at.y_mm);
    double const to_roof = std::hypot(xMm(*h.ego()) - roof_at.x_mm, yMm(*h.ego()) - roof_at.y_mm);
    EXPECT_LT(to_edge, to_roof);
    EXPECT_TRUE(insideFootprint(spawnZone(*edge).footprint, *h.ego()));
}

TEST(TutorialDirectorMapTest, APickAtTheVolcanoBottomAnchorIsAcceptedAfterTheTunnel) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    std::size_t const volcano_bottom = respawnAfter(tutorial::Phase::k_volcano);
    ASSERT_NE(std::ranges::find(h.director.pickableSpawnZones(), volcano_bottom),
              h.director.pickableSpawnZones().end());
    pickSpawnZone(h, volcano_bottom, suit::SuitType::k_medium);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_TRUE(insideFootprint(spawnZone(volcano_bottom).footprint, *h.ego()));
    EXPECT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_medium);
}

TEST(TutorialDirectorMapTest, APickOutsideEverySpawnZoneOrInALockedOneChangesNothing) {
    std::size_t const roof = respawnAfter(tutorial::Phase::k_leg_e);
    std::size_t const start = startSpawnZone();
    for (int variant = 0; variant < 2; ++variant) {
        Harness h;
        advanceTo(h, tutorial::Phase::k_map);
        if (HasFatalFailure()) return;
        if (variant == 0) {
            h.director.notePick(1.0e9, 1.0e9, defaultLoadout(suit::SuitType::k_heavy));
        } else {
            pickSpawnZone(h, start, suit::SuitType::k_heavy);
        }
        h.tick();
        EXPECT_EQ(h.director.phase(), tutorial::Phase::k_map) << variant;
        dieAndRespawn(h);
        if (HasFatalFailure()) return;
        expectRespawn(h, suit::SuitType::k_light, roof, tutorial::Phase::k_map);
    }
}

TEST(TutorialDirectorMapTest, TheFirstAcceptedPickCompletesTheMapStep) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 5; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_map) << "nothing but a pick completes it";
    EXPECT_FALSE(h.director.view().completed);
    pickSpawnZone(h, respawnAfter(tutorial::Phase::k_leg_b), suit::SuitType::k_light);
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_pipe);
    EXPECT_FALSE(h.director.view().completed);
}

TEST(TutorialDirectorMapTest, APickWhileDoneLeavesThePhaseAndChecklistUnchanged) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_done);
    if (HasFatalFailure()) return;
    h.tick();
    std::vector<ui::TutorialTask> const before = h.director.view().tasks;
    pickSpawnZone(h, respawnAfter(tutorial::Phase::k_leg_c), suit::SuitType::k_medium);
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_done);
    EXPECT_TRUE(h.director.view().completed);
    std::vector<ui::TutorialTask> const after = h.director.view().tasks;
    ASSERT_EQ(after.size(), before.size());
    for (std::size_t i = 0; i < after.size(); ++i) {
        EXPECT_EQ(after[i].text, before[i].text) << i;
        EXPECT_EQ(after[i].done, before[i].done) << i;
    }
}

TEST(TutorialDirectorMapTest, TheMapScreenGateOpensFromTheMapStepOn) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const phase = h.director.phase();
        EXPECT_EQ(h.director.view().gates.map_screen, phase >= tutorial::Phase::k_map)
            << static_cast<int>(phase);
        completeActivePhase(h);
    }
    EXPECT_TRUE(h.director.view().gates.map_screen);
}

// Smoke: the map step end to end -- pick pillar A as heavy, die, respawn heavy at A with the
// disc launcher in hand, then the course completes.
TEST(TutorialDirectorMapTest, SmokePickPillarAAsHeavyThenDieThenFinish) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    std::size_t const pillar_a = respawnAfter(tutorial::Phase::k_leg_a);
    pickSpawnZone(h, pillar_a, suit::SuitType::k_heavy);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectRespawn(h, suit::SuitType::k_heavy, pillar_a, tutorial::Phase::k_leg_b);
    std::optional<PlayerState> const ego = h.ego();
    EXPECT_EQ(ego->spawn.loadout.weapons[ego->live.slots.current],
              weapon::WeaponType::k_disc_launcher_s);
    advanceTo(h, tutorial::Phase::k_done);
    if (HasFatalFailure()) return;
    EXPECT_TRUE(h.director.view().completed);
}

// -- Smoke: every phase in order, from k_name to k_done
// ------------------------------------------------

TEST(TutorialDirectorTest, AdvancesEveryPhaseInOrderToCompletionWithEveryGateOpen) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_done);
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.visited.size(), tutorial::k_phase_count);
    for (std::size_t i = 0; i < h.visited.size(); ++i) {
        EXPECT_EQ(static_cast<std::size_t>(h.visited[i]), i);
    }
    EXPECT_TRUE(h.director.view().completed);
    ui::TutorialGates const& gates = h.director.view().gates;
    EXPECT_TRUE(gates.move && gates.jump && gates.ski && gates.jet && gates.fire &&
                gates.weapon_slot_1 && gates.weapon_select && gates.view_toggle &&
                gates.throw_grenade && gates.side_view && gates.attach && gates.melee);
}

TEST(TutorialDirectorTest, View3dCompletesOnAnyViewButTheFlatSideView) {
    for (TutorialViewKind kind :
         {TutorialViewKind::k_side_3d, TutorialViewKind::k_third, TutorialViewKind::k_first}) {
        Harness h;
        advanceTo(h, tutorial::Phase::k_view_3d);
        ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_3d);
        h.app_state.view = kind;
        h.tick();
        EXPECT_NE(h.director.phase(), tutorial::Phase::k_view_3d) << static_cast<int>(kind);
    }
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_3d);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_3d);
    h.app_state.view = TutorialViewKind::k_side_2d;
    for (int t = 0; t < 5; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_3d);
}

// -- The armory: booths, refusal lines, props and the booth respawn tools ----------------------

using W = weapon::WeaponType;

std::size_t boothIndexOf(BoothKind kind, W w, suit::SuitType s = suit::SuitType::k_light) {
    std::span<Booth const> const all = booths();
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].kind != kind) continue;
        if (kind != BoothKind::k_suit ? all[i].weapon == w : all[i].suit == s) return i;
    }
    ADD_FAILURE() << "no such booth";
    return 0;
}

std::size_t weaponBooth(W w) { return boothIndexOf(BoothKind::k_weapon, w); }
std::size_t armourBooth(suit::SuitType s) { return boothIndexOf(BoothKind::k_suit, W::k_none, s); }

MapZone const& boothZone(std::size_t booth) {
    return tutorialMap().zones[tutorialCourse().booth_zone[booth]];
}

// Moves the live ego, keeping its suit, inventory and arm, into the middle of `booth`'s zone at
// rest, then ticks twice: the entering tick queues the booth, the next beforeTick applies it.
void stepOntoBooth(Harness& h, std::size_t booth) {
    std::optional<PlayerState> ego = h.ego();
    ASSERT_TRUE(ego.has_value()) << "test setup: the ego needs a body";
    PlayerState const in_zone = egoInZone(boothZone(booth), h.director.phase());
    ego->live.body.position = in_zone.live.body.position;
    ego->live.body.prev_position = in_zone.live.body.position;
    ego->live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    h.server.resetAgent(k_ego_agent_id, *ego);
    h.tick();
    h.tick();
}

// Moves the ego far away from every booth (back to the course start) for one tick.
void leaveBooths(Harness& h) {
    std::optional<PlayerState> ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    PlayerState const away = egoInZone(targetZone(tutorial::Phase::k_pipe), h.director.phase());
    ego->live.body.position = away.live.body.position;
    ego->live.body.prev_position = away.live.body.position;
    h.server.resetAgent(k_ego_agent_id, *ego);
    h.tick();
}

W heldWeapon(PlayerState const& ego) { return ego.spawn.loadout.weapons[ego.live.slots.current]; }

constexpr auto k_w1_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
constexpr auto k_w3_index = static_cast<std::size_t>(InventorySlot::k_weapon_3);
constexpr auto k_w4_index = static_cast<std::size_t>(InventorySlot::k_weapon_4);

TEST(TutorialDirectorArmoryTest, ThePistolBoothEquipsThePistolInSlotOneAndCompletesTheBooths) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_pistol));
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->live.slots.current, k_w1_slot);
    EXPECT_EQ(ego->spawn.loadout.weapons[k_w1_slot], W::k_pistol);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_bots);
}

TEST(TutorialDirectorArmoryTest, AMediumWeaponAsLightIsRefusedWithOneLineNamingTheMediumArmour) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    h.tick();
    (void)h.director.takeTutorLines();
    PlayerState const before = *h.ego();
    stepOntoBooth(h, weaponBooth(W::k_chaingun_m));
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.suit_type, suit::SuitType::k_light);
    EXPECT_EQ(ego->spawn.loadout.weapons, before.spawn.loadout.weapons);
    EXPECT_EQ(ego->spawn.arm_weapon, before.spawn.arm_weapon);
    EXPECT_EQ(ego->live.slots.current, before.live.slots.current);
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_NE(lines[0].find("medium"), std::string::npos) << lines[0];
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_booths) << "a refusal is no booth used";
}

TEST(TutorialDirectorArmoryTest, TheProtectorAsLightIsRefusedWithOneLineNamingTheProtector) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    h.tick();
    (void)h.director.takeTutorLines();
    stepOntoBooth(h, weaponBooth(W::k_protector));
    if (HasFatalFailure()) return;
    std::vector<std::string> const lines = h.director.takeTutorLines();
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_NE(lines[0].find("protector"), std::string::npos) << lines[0];
    EXPECT_NE(h.ego()->spawn.arm_weapon, W::k_protector);
}

TEST(TutorialDirectorArmoryTest, TheMediumArmourThenTheMediumChaingunPutsItInPositionThree) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, armourBooth(suit::SuitType::k_medium));
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_medium);
    EXPECT_EQ(h.ego()->live.vitals.armor, suit::describe(suit::SuitType::k_medium).armor);
    stepOntoBooth(h, weaponBooth(W::k_chaingun_m));
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.suit_type, suit::SuitType::k_medium);
    EXPECT_EQ(ego->spawn.loadout.weapons[k_w3_index], W::k_chaingun_m);
    EXPECT_EQ(heldWeapon(*ego), W::k_chaingun_m);
}

TEST(TutorialDirectorArmoryTest, LeavingAndReenteringThePistolBoothAfterTheShotgunEquipsThePistol) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_pistol));
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_shotgun));
    if (HasFatalFailure()) return;
    ASSERT_EQ(heldWeapon(*h.ego()), W::k_shotgun);
    leaveBooths(h);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_pistol));
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.ego()->live.slots.current, k_w1_slot);
    EXPECT_EQ(heldWeapon(*h.ego()), W::k_pistol);
}

TEST(TutorialDirectorArmoryTest, AGrenadeBoothArmsThatGrenadeWithAFullPouch) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_grenade_bouncy_shock));
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.arm_weapon, W::k_grenade_bouncy_shock);
    EXPECT_EQ(ego->live.arm.item, ArmItem::k_grenade);
    EXPECT_EQ(ego->live.arm.items_ready, armCapacity(ego->spawn.suit_type, ArmItem::k_grenade));
}

TEST(TutorialDirectorArmoryTest, TheLightArmourBoothIsNotLiveWhileLight) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, armourBooth(suit::SuitType::k_light));
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_booths);
    EXPECT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_light);
}

std::size_t lightArmourProps(ui::TutorialView const& view) {
    return static_cast<std::size_t>(
        std::ranges::count_if(view.props, [](ui::TutorialProp const& p) {
            return p.is_suit && p.suit == static_cast<std::uint8_t>(suit::SuitType::k_light);
        }));
}

TEST(TutorialDirectorArmoryTest, PropsAreOnePerLiveBoothAndTheLightArmourAppearsAfterTheMedium) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_armory);
    if (HasFatalFailure()) return;
    EXPECT_TRUE(h.director.view().props.empty()) << "booths are not live before k_booths";
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_booths);
    EXPECT_EQ(h.director.view().props.size(), booths().size() - 1);
    EXPECT_EQ(lightArmourProps(h.director.view()), 0U);
    stepOntoBooth(h, armourBooth(suit::SuitType::k_medium));
    if (HasFatalFailure()) return;
    h.tick();
    EXPECT_EQ(h.director.view().props.size(), booths().size());
    EXPECT_EQ(lightArmourProps(h.director.view()), 1U);
}

TEST(TutorialDirectorArmoryTest, PropsFollowBoothOrderWithWeaponsAndSuits) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    h.tick();
    std::vector<ui::TutorialProp> const& props = h.director.view().props;
    std::vector<Booth> live;
    for (Booth const& b : booths()) {
        if (b.kind == BoothKind::k_suit && b.suit == suit::SuitType::k_light) continue;
        live.push_back(b);
    }
    ASSERT_EQ(props.size(), live.size());
    for (std::size_t i = 0; i < live.size(); ++i) {
        EXPECT_EQ(props[i].is_suit, live[i].kind == BoothKind::k_suit) << i;
        if (live[i].kind == BoothKind::k_weapon) {
            EXPECT_EQ(props[i].weapon, static_cast<std::uint8_t>(live[i].weapon)) << i;
        } else {
            EXPECT_EQ(props[i].suit, static_cast<std::uint8_t>(live[i].suit)) << i;
        }
    }
}

TEST(TutorialDirectorArmoryTest, ADeathAfterTheBoothsRespawnsOnTheTopFloorInTheLastSuitAndLoadout) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, armourBooth(suit::SuitType::k_medium));
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_chaingun_m));
    if (HasFatalFailure()) return;
    PlayerState const before = *h.ego();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.suit_type, suit::SuitType::k_medium);
    EXPECT_EQ(ego->spawn.loadout.weapons, before.spawn.loadout.weapons);
    EXPECT_EQ(ego->spawn.arm_weapon, before.spawn.arm_weapon);
    EXPECT_EQ(ego->live.slots.current, before.live.slots.current);
    EXPECT_EQ(ego->live.arm.items_ready, armCapacity(suit::SuitType::k_medium, ego->live.arm.item));
    EXPECT_TRUE(
        insideFootprint(spawnZone(respawnAfter(tutorial::Phase::k_armory)).footprint, *ego));
}

// Smoke: from the map step through the pipe and onto the top floor, the heavy armour and a large
// weapon, a death, and the respawn heavy on the top floor holding it.
TEST(TutorialDirectorArmoryTest, SmokeMapPipeArmoryHeavyArmourMortarDieRespawnHoldingIt) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_map);
    if (HasFatalFailure()) return;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, armourBooth(suit::SuitType::k_heavy));
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_heavy);
    stepOntoBooth(h, weaponBooth(W::k_mortar));
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.loadout.weapons[k_w4_index], W::k_mortar);
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.suit_type, suit::SuitType::k_heavy);
    EXPECT_EQ(ego->spawn.loadout.weapons[k_w4_index], W::k_mortar);
    EXPECT_EQ(heldWeapon(*ego), W::k_mortar);
    EXPECT_TRUE(
        insideFootprint(spawnZone(respawnAfter(tutorial::Phase::k_armory)).footprint, *ego));
}

TEST(TutorialDirectorArmoryTest, TheLightArmourTurningLiveUnderAMediumEgoCountsAsEntered) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, armourBooth(suit::SuitType::k_light));  // not live while light
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_light);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_booths);
    // Swap to medium in place (the server call an armour booth makes), staying on the light pad.
    PlayerState const ego = *h.ego();
    ASSERT_TRUE(h.server.setAgentSuit(k_ego_agent_id, suit::SuitType::k_medium,
                                      ego.spawn.loadout.weapons, ego.live.slots.current));
    h.tick();
    ASSERT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_medium) << "test premise";
    for (int t = 0; t < 4 && h.ego()->spawn.suit_type != suit::SuitType::k_light; ++t) h.tick();
    EXPECT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_light);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_bots);
}

// -- The target bots ------------------------------------------------------------------------------

constexpr std::size_t k_first_bot = 1;  // k_scripted_agents index of the heavy

std::optional<PlayerState> agentOf(Harness const& h, std::uint64_t id) {
    for (PlayerState const& a : h.server.state().agents) {
        if (a.spawn.agent_id == id) return a;
    }
    return std::nullopt;
}

MapZone const& botZone(std::size_t roster_index) {
    for (MapZone const& z : tutorialMap().zones) {
        if (z.name == tutorial::k_scripted_agents[roster_index].anchor_zone) return z;
    }
    ADD_FAILURE() << "no zone " << tutorial::k_scripted_agents[roster_index].anchor_zone;
    return tutorialMap().zones[0];
}

double horizontalToZoneAnchorMm(PlayerState const& s, MapZone const& zone) {
    RegionPoint const a = planShapeAnchorMm(zone.footprint, tutorialMap().region_points);
    return std::hypot(xMm(s) - a.x_mm, yMm(s) - a.y_mm);
}

bool isBot(std::uint64_t id) {
    for (std::size_t i = k_first_bot; i < tutorial::k_scripted_agents.size(); ++i) {
        if (tutorial::k_scripted_agents[i].id == id) return true;
    }
    return false;
}

// The bot sits where the director spawns it: the heavy and the mediums inside their zones'
// footprints, a light on the ring about the ring zone's anchor.
void expectAtItsAnchor(PlayerState const& bot, std::size_t roster_index) {
    MapZone const& zone = botZone(roster_index);
    if (tutorial::k_scripted_agents[roster_index].anchor_zone == tutorial::k_bot_ring_zone_name) {
        EXPECT_NEAR(horizontalToZoneAnchorMm(bot, zone),
                    static_cast<double>(tutorial::k_ring_radius_mm), 500.0)
            << roster_index;
    } else {
        EXPECT_TRUE(insideFootprint(zone.footprint, bot)) << roster_index;
    }
}

TEST(TutorialDirectorBotsTest, NoBotExistsBeforeTheBooths) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_armory);
    if (HasFatalFailure()) return;
    for (std::size_t i = k_first_bot; i < tutorial::k_scripted_agents.size(); ++i) {
        EXPECT_FALSE(agentOf(h, tutorial::k_scripted_agents[i].id).has_value()) << i;
    }
}

TEST(TutorialDirectorBotsTest, EnteringTheBoothsSpawnsSixCoreBotsAtTheirAnchorsInSpawnHold) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    h.tick();
    for (std::size_t i = k_first_bot; i < tutorial::k_scripted_agents.size(); ++i) {
        tutorial::ScriptedAgent const& roster = tutorial::k_scripted_agents[i];
        std::optional<PlayerState> const bot = agentOf(h, roster.id);
        ASSERT_TRUE(bot.has_value()) << roster.name;
        EXPECT_EQ(bot->spawn.team_id, tutorial::k_core_team) << roster.name;
        EXPECT_EQ(h.server.teamOf(roster.id), tutorial::k_core_team) << roster.name;
        EXPECT_EQ(bot->spawn.suit_type, roster.loadout.suit) << roster.name;
        EXPECT_GT(bot->live.vitals.spawn_hold_remaining_ns, 0 * ns) << roster.name;
        expectAtItsAnchor(*bot, i);
    }
}

TEST(TutorialDirectorBotsTest, KillingFiveBotsLeavesTheStepAndTheSixthCompletesIt) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    for (std::size_t i = k_first_bot; i + 1 < tutorial::k_scripted_agents.size(); ++i) {
        EXPECT_TRUE(h.server.killAgent(tutorial::k_scripted_agents[i].id)) << i;
    }
    for (int t = 0; t < 5; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_bots);
    EXPECT_FALSE(h.director.view().completed);
    EXPECT_TRUE(h.server.killAgent(tutorial::k_scripted_agents.back().id));
    for (int t = 0; t < 5 && h.director.phase() == tutorial::Phase::k_bots; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_loadout);
}

TEST(TutorialDirectorBotsTest, AKilledBotIsBackAtItsAnchorAfterTheDelayInSpawnHold) {
    std::int64_t const delay_ticks =
        std::llround(tutorial::k_bot_respawn_s * 1e9 / static_cast<double>(k_physics_tick_ns));
    for (std::size_t i : {std::size_t{1}, std::size_t{3}, std::size_t{5}}) {
        Harness h;
        advanceTo(h, tutorial::Phase::k_bots);
        if (HasFatalFailure()) return;
        std::uint64_t const id = tutorial::k_scripted_agents[i].id;
        ASSERT_TRUE(h.server.killAgent(id));
        std::int64_t gone_at = -1;
        std::int64_t back_at = -1;
        for (std::int64_t t = 0; t < 2 * delay_ticks && back_at < 0; ++t) {
            h.tick();
            bool const present = agentOf(h, id).has_value();
            if (!present && gone_at < 0) gone_at = t;
            if (present && gone_at >= 0) back_at = t;
        }
        ASSERT_GE(gone_at, 0) << i;
        ASSERT_GE(back_at, 0) << i << ": never came back";
        EXPECT_NEAR(static_cast<double>(back_at - gone_at), static_cast<double>(delay_ticks), 3.0)
            << i;
        std::optional<PlayerState> const bot = agentOf(h, id);
        EXPECT_GT(bot->live.vitals.spawn_hold_remaining_ns, 0 * ns) << i;
        EXPECT_EQ(bot->spawn.team_id, tutorial::k_core_team) << i;
        expectAtItsAnchor(*bot, i);
    }
}

bool heavyTurretExists(Harness const& h) {
    return std::ranges::any_of(h.server.state().deployables, [](DeployableState const& d) {
        return d.spawn.owner == tutorial::k_bot_heavy_id &&
               d.spawn.kind == DeployableKind::k_protector_turret;
    });
}

// Ticks until `pred(heavy)` holds for the live heavy (at most `limit` ticks); false if never.
template <typename Pred>
bool tickUntilHeavy(Harness& h, int limit, Pred pred) {
    for (int t = 0; t < limit; ++t) {
        std::optional<PlayerState> const heavy = agentOf(h, tutorial::k_bot_heavy_id);
        if (heavy && pred(*heavy)) return true;
        h.tick();
    }
    return false;
}

// The documented placement bound after a mid-flight request: about 650 ticks of flight, plus a
// short walk home and the booth's queue ticks.
constexpr int k_flight_placement_ticks = 650 + 300;

bool restingBelowFull(PlayerState const& heavy) {
    return heavy.live.body.grounded &&
           heavy.live.vitals.energy < suit::describe(heavy.spawn.suit_type).energy &&
           heavy.live.vitals.spawn_hold_remaining_ns == 0 * ns;
}

TEST(TutorialDirectorBotsTest, NoTurretWithoutAProtectorBoothEntry) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 2000; ++t) h.tick();
    EXPECT_FALSE(heavyTurretExists(h));
}

TEST(TutorialDirectorBotsTest, AProtectorRequestWhileTheHeavyRestsIsPlacedPromptly) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    // Resting: grounded for a while after a flight, regaining energy (a full heavy at rest
    // launches).
    int grounded_ticks = 0;
    ASSERT_TRUE(tickUntilHeavy(h, 3000, [&grounded_ticks](PlayerState const& heavy) {
        grounded_ticks = restingBelowFull(heavy) ? grounded_ticks + 1 : 0;
        return grounded_ticks >= 10;
    }));
    // A light ego is refused at the protector booth; the entry still counts.
    stepOntoBooth(h, weaponBooth(W::k_protector));
    if (HasFatalFailure()) return;
    bool placed = heavyTurretExists(h);
    // The throw is issued on the next tick; the arm's own throw timing follows it.
    for (int t = 0; t < 100 && !placed; ++t) {
        h.tick();
        placed = heavyTurretExists(h);
    }
    ASSERT_TRUE(placed);
    for (DeployableState const& d : h.server.state().deployables) {
        if (d.spawn.owner == tutorial::k_bot_heavy_id) {
            EXPECT_EQ(d.spawn.team_id, tutorial::k_core_team);
        }
    }
}

TEST(TutorialDirectorBotsTest, AProtectorRequestMidFlightIsPlacedAfterTheFlight) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    ASSERT_TRUE(tickUntilHeavy(h, 3000, [](PlayerState const& heavy) {
        return !heavy.live.body.grounded && heavy.live.vitals.spawn_hold_remaining_ns == 0 * ns;
    }));
    stepOntoBooth(h, weaponBooth(W::k_protector));
    if (HasFatalFailure()) return;
    bool placed = heavyTurretExists(h);
    for (int t = 0; t < k_flight_placement_ticks && !placed; ++t) {
        h.tick();
        placed = heavyTurretExists(h);
    }
    EXPECT_TRUE(placed);
}

TEST(TutorialDirectorBotsTest, APendingProtectorRequestIsDroppedWhenTheHeavyDies) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    ASSERT_TRUE(tickUntilHeavy(h, 3000, [](PlayerState const& heavy) {
        return !heavy.live.body.grounded && heavy.live.vitals.spawn_hold_remaining_ns == 0 * ns;
    }));
    stepOntoBooth(h, weaponBooth(W::k_protector));
    if (HasFatalFailure()) return;
    ASSERT_TRUE(h.server.killAgent(tutorial::k_bot_heavy_id));
    // Through the respawn delay and a full flight and rest after it.
    std::int64_t const delay_ticks =
        std::llround(tutorial::k_bot_respawn_s * 1e9 / static_cast<double>(k_physics_tick_ns));
    for (std::int64_t t = 0; t < delay_ticks + 2 * k_flight_placement_ticks; ++t) {
        h.tick();
        ASSERT_FALSE(heavyTurretExists(h)) << "tick " << t;
    }
}

TEST(TutorialDirectorBotsTest, SmokeIdleEgoBotsNeverAttackStayNearHomeThenDieOnceEachToFinish) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    h.tick();
    double farthest_mm = 0;
    double heavy_low_mm = 1e12;
    double heavy_high_mm = -1e12;
    for (int t = 0; t < 6000; ++t) {
        h.tick();
        for (FireEvent const& f : h.server.events().fires) {
            EXPECT_FALSE(isBot(f.owner)) << "tick " << t << " owner " << f.owner;
        }
        for (MeleeSwingEvent const& m : h.server.events().melee_swings) {
            EXPECT_FALSE(isBot(m.owner)) << "tick " << t << " owner " << m.owner;
        }
        for (DeathEvent const& d : h.server.events().deaths) {
            EXPECT_FALSE(isBot(d.victim)) << "tick " << t << ": bot " << d.victim << " died";
        }
        if (std::optional<PlayerState> const heavy = agentOf(h, tutorial::k_bot_heavy_id)) {
            double const z = static_cast<double>(toMillimeters(heavy->live.body.position.z));
            heavy_low_mm = std::min(heavy_low_mm, z);
            heavy_high_mm = std::max(heavy_high_mm, z);
        }
        for (std::size_t i = k_first_bot; i < tutorial::k_scripted_agents.size(); ++i) {
            std::optional<PlayerState> const bot = agentOf(h, tutorial::k_scripted_agents[i].id);
            if (bot)
                farthest_mm = std::max(farthest_mm, horizontalToZoneAnchorMm(*bot, botZone(i)));
        }
    }
    EXPECT_LE(farthest_mm, 30000.0);
    // The heavy launches from rest on the hall floor: its hover stays below 6 m above it.
    EXPECT_LT(heavy_high_mm - heavy_low_mm, 6000.0);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_booths) << "the bots never die on their own";
    if (h.director.phase() == tutorial::Phase::k_booths) {
        stepOntoBooth(h, weaponBooth(W::k_pistol));
        if (HasFatalFailure()) return;
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_bots);
    for (std::size_t i = k_first_bot; i < tutorial::k_scripted_agents.size(); ++i) {
        (void)h.server.killAgent(tutorial::k_scripted_agents[i].id);
    }
    for (int t = 0; t < 5 && h.director.phase() == tutorial::Phase::k_bots; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_loadout);
}

// -- k_loadout: the loadout screen step and loadout picks -----------------------------------------

// The respawned ego wears `loadout.suit` with `loadout`'s weapons outside the arm slot, in slot
// defaultSpawnSlot of them.
void expectLoadoutRespawn(Harness const& h, Loadout const& loadout) {
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.suit_type, loadout.suit);
    for (std::size_t slot = 0; slot < loadout.weapons.size(); ++slot) {
        if (slot == static_cast<std::size_t>(InventorySlot::k_arm)) continue;
        EXPECT_EQ(ego->spawn.loadout.weapons[slot], loadout.weapons[slot]) << slot;
    }
    EXPECT_EQ(ego->live.slots.current, defaultSpawnSlot(loadout.weapons));
}

// The app state of a screen pick: the funnel's count moved on and its pending loadout.
void screenPick(Harness& h, Loadout const& loadout) {
    ++h.app_state.loadout_picks;
    h.app_state.pending_loadout = loadout;
}

bool atTopFloor(Harness const& h) {
    return insideFootprint(spawnZone(respawnAfter(tutorial::Phase::k_armory)).footprint, *h.ego());
}

TEST(TutorialDirectorLoadoutTest, TheLoadoutGateIsClosedAtTheBotsAndOpenFromTheLoadoutStep) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    EXPECT_FALSE(h.director.view().gates.loadout_screen);
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    EXPECT_TRUE(h.director.view().gates.loadout_screen);
}

TEST(TutorialDirectorLoadoutTest, TheStepCompletesOnlyOnTheVisitAndThenTheTunnelStepIsActive) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 5; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_loadout);
    EXPECT_FALSE(h.director.view().completed);
    h.app_state.loadout_screen_visited = true;
    for (int t = 0; t < 3 && h.director.phase() == tutorial::Phase::k_loadout; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_tunnel);
    EXPECT_FALSE(h.director.view().completed);
}

TEST(TutorialDirectorLoadoutTest, APickWhileTheGateIsClosedHasNoEffectThenOrLater) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    screenPick(h, heavy);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_NE(h.ego()->spawn.suit_type, suit::SuitType::k_heavy);
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_NE(h.ego()->spawn.suit_type, suit::SuitType::k_heavy)
        << "a pick seen while closed must not apply once the gate opens";
}

TEST(TutorialDirectorLoadoutTest, AHeavyPickAtTheLoadoutStepRespawnsHeavyWithItsWeaponsEveryTime) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    screenPick(h, heavy);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectLoadoutRespawn(h, heavy);
    EXPECT_TRUE(atTopFloor(h));
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectLoadoutRespawn(h, heavy);
}

TEST(TutorialDirectorLoadoutTest, NothingMovesOnThePickItself) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    PlayerState const before = *h.ego();
    screenPick(h, defaultLoadout(suit::SuitType::k_heavy));
    h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_EQ(h.ego()->spawn.suit_type, before.spawn.suit_type);
    EXPECT_EQ(h.ego()->spawn.loadout.weapons, before.spawn.loadout.weapons);
}

TEST(TutorialDirectorLoadoutTest, ALaterPickReplacesTheEarlierOne) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    screenPick(h, defaultLoadout(suit::SuitType::k_heavy));
    h.tick();
    Loadout const medium = defaultLoadout(suit::SuitType::k_medium);
    screenPick(h, medium);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectLoadoutRespawn(h, medium);
}

TEST(TutorialDirectorLoadoutTest, ABoothAfterAPickWinsOnTheNextRespawn) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    screenPick(h, defaultLoadout(suit::SuitType::k_heavy));
    h.tick();
    stepOntoBooth(h, armourBooth(suit::SuitType::k_medium));
    if (HasFatalFailure()) return;
    PlayerState const after_booth = *h.ego();
    ASSERT_EQ(after_booth.spawn.suit_type, suit::SuitType::k_medium);
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_medium);
    EXPECT_EQ(h.ego()->spawn.loadout.weapons, after_booth.spawn.loadout.weapons);
}

// notePick before k_loadout (at k_map) gives the leg's tools; from k_loadout on, the loadout's
// own weapons.
TEST(TutorialDirectorLoadoutTest, AMapPickCarriesTheLoadoutsWeaponsOnlyFromTheLoadoutStep) {
    Loadout const medium = defaultLoadout(suit::SuitType::k_medium);
    {
        Harness h;
        advanceTo(h, tutorial::Phase::k_map);
        if (HasFatalFailure()) return;
        std::size_t const pillar_c = respawnAfter(tutorial::Phase::k_leg_c);
        RegionPoint const at =
            planShapeAnchorMm(spawnZone(pillar_c).footprint, tutorialMap().region_points);
        h.director.notePick(at.x_mm, at.y_mm, medium);
        h.tick();
        dieAndRespawn(h);
        if (HasFatalFailure()) return;
        expectRespawn(h, suit::SuitType::k_medium, pillar_c, tutorial::Phase::k_leg_d);
    }
    {
        Harness h;
        advanceTo(h, tutorial::Phase::k_loadout);
        if (HasFatalFailure()) return;
        h.tick();
        ASSERT_FALSE(h.director.pickableSpawnZones().empty());
        std::size_t const zone = h.director.pickableSpawnZones().front();
        RegionPoint const at =
            planShapeAnchorMm(spawnZone(zone).footprint, tutorialMap().region_points);
        h.director.notePick(at.x_mm, at.y_mm, medium);
        h.tick();
        dieAndRespawn(h);
        if (HasFatalFailure()) return;
        expectLoadoutRespawn(h, medium);
        EXPECT_TRUE(insideFootprint(spawnZone(zone).footprint, *h.ego()));
    }
}

// A screen pick published together with an M pick of the same loadout: the respawn is at the
// picked zone with that loadout.
TEST(TutorialDirectorLoadoutTest, AScreenPickAndAMapPickOfTheSameLoadoutAgree) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_loadout);
    if (HasFatalFailure()) return;
    h.tick();
    ASSERT_FALSE(h.director.pickableSpawnZones().empty());
    std::size_t const zone = h.director.pickableSpawnZones().front();
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    RegionPoint const at =
        planShapeAnchorMm(spawnZone(zone).footprint, tutorialMap().region_points);
    screenPick(h, heavy);
    h.director.notePick(at.x_mm, at.y_mm, heavy);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectLoadoutRespawn(h, heavy);
    EXPECT_TRUE(insideFootprint(spawnZone(zone).footprint, *h.ego()));
}

// Smoke: from the bots, kill all six, open and close the screen, pick a loadout, die, and get it
// back on the top floor.
TEST(TutorialDirectorLoadoutTest, SmokeBotsThenVisitThenPickThenDieRespawnsWithItOnTheTopFloor) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    h.tick();
    for (auto const& bot : tutorial::k_scripted_agents) {
        if (isBot(bot.id)) (void)h.server.killAgent(bot.id);
    }
    for (int t = 0; t < 5 && h.director.phase() == tutorial::Phase::k_bots; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_loadout);
    h.app_state.loadout_screen_visited = true;
    for (int t = 0; t < 3 && h.director.phase() == tutorial::Phase::k_loadout; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_tunnel);
    Loadout const heavy = defaultLoadout(suit::SuitType::k_heavy);
    screenPick(h, heavy);
    h.tick();
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    expectLoadoutRespawn(h, heavy);
    EXPECT_TRUE(atTopFloor(h));
}

// -- The finale: flag rules, flag markers, the crater glow -------------------------------------

WorldStepEvents flagEvent(FlagEventKind kind, std::uint64_t agent, std::uint8_t flag_team) {
    return WorldStepEvents{.flags = {FlagEvent{kind, agent, flag_team, 0}}};
}

TEST(TutorialDirectorFinaleTest, TheEgosGrabOfTheCoreFlagCompletesTheGrabStep) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    h.tickWithEvents(flagEvent(FlagEventKind::k_grabbed, k_ego_agent_id, tutorial::k_core_team));
    for (int t = 0; t < 3 && h.director.phase() == tutorial::Phase::k_grab; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_capture);
    EXPECT_FALSE(h.director.view().completed);
}

TEST(TutorialDirectorFinaleTest, AGrabOfTheOwnFlagAnotherAgentsGrabOrAnEgoReturnDoNotComplete) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    h.tickWithEvents(flagEvent(FlagEventKind::k_grabbed, k_ego_agent_id, tutorial::k_deep_team));
    h.tickWithEvents(flagEvent(FlagEventKind::k_grabbed, 102, tutorial::k_core_team));
    h.tickWithEvents(flagEvent(FlagEventKind::k_returned, k_ego_agent_id, tutorial::k_core_team));
    h.tickWithEvents(flagEvent(FlagEventKind::k_dropped, k_ego_agent_id, tutorial::k_core_team));
    h.tickWithEvents(flagEvent(FlagEventKind::k_captured, k_ego_agent_id, tutorial::k_core_team));
    for (int t = 0; t < 3; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_grab);
}

// The entering tick's events are excluded: a synthetic grab event on the tick k_volcano
// completes, with no flag actually carried, does not complete k_grab later.
TEST(TutorialDirectorFinaleTest, AGrabOnTheTickTheGrabStepIsEnteredDoesNotCount) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_volcano);
    if (HasFatalFailure()) return;
    h.server.resetAgent(k_ego_agent_id, egoInZone(targetZone(tutorial::Phase::k_volcano),
                                                  tutorial::Phase::k_volcano));
    h.tickWithEvents(flagEvent(FlagEventKind::k_grabbed, k_ego_agent_id, tutorial::k_core_team));
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_grab);
    for (int t = 0; t < 3; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_grab);
}

TEST(TutorialDirectorFinaleTest, TheEgosCaptureCompletesTheCourseAndAnotherAgentsDoesNot) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_capture);
    if (HasFatalFailure()) return;
    h.tickWithEvents(flagEvent(FlagEventKind::k_captured, 5, tutorial::k_core_team));
    h.tickWithEvents(flagEvent(FlagEventKind::k_grabbed, k_ego_agent_id, tutorial::k_core_team));
    h.tickWithEvents(flagEvent(FlagEventKind::k_returned, k_ego_agent_id, tutorial::k_core_team));
    for (int t = 0; t < 3; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_capture);
    EXPECT_FALSE(h.director.view().completed);
    h.tickWithEvents(flagEvent(FlagEventKind::k_captured, k_ego_agent_id, tutorial::k_core_team));
    for (int t = 0; t < 3 && !h.director.view().completed; ++t) h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_done);
    EXPECT_TRUE(h.director.view().completed);
}

TEST(TutorialDirectorFinaleTest, FlagMarkersShowFromTheGrabStepAndOnceCompleted) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        tutorial::Phase const p = h.director.phase();
        EXPECT_EQ(h.director.view().show_flags, p >= tutorial::Phase::k_grab)
            << static_cast<int>(p);
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    EXPECT_TRUE(h.director.view().show_flags);
}

void expectTheCraterGlow(ui::TutorialView const& view, char const* when) {
    MapZone const& zone = tutorialMap().zones[tutorialCourse().glow_zone];
    ASSERT_EQ(zone.name, tutorial::k_crater_glow_zone_name);
    ASSERT_TRUE(zone.z_span.has_value());
    RegionAabbMm const box = planShapeAabbMm(zone.footprint, tutorialMap().region_points);
    ASSERT_EQ(view.glows.size(), 1U) << when;
    ui::TutorialGlow const& g = view.glows[0];
    EXPECT_NEAR(g.center_x_mm, 0.5 * (box.min_x_mm + box.max_x_mm), 1.0) << when;
    EXPECT_NEAR(g.center_y_mm, 0.5 * (box.min_y_mm + box.max_y_mm), 1.0) << when;
    EXPECT_NEAR(g.center_z_mm, zone.z_span->min_mm + 50.0, 1.0) << when;
    EXPECT_NEAR(g.radius_mm,
                0.5 * std::max(box.max_x_mm - box.min_x_mm, box.max_y_mm - box.min_y_mm), 1.0)
        << when;
    EXPECT_FLOAT_EQ(g.red, tutorial::k_crater_glow_rgb[0]) << when;
    EXPECT_FLOAT_EQ(g.green, tutorial::k_crater_glow_rgb[1]) << when;
    EXPECT_FLOAT_EQ(g.blue, tutorial::k_crater_glow_rgb[2]) << when;
}

TEST(TutorialDirectorFinaleTest, TheCraterGlowIsInTheViewFromTheFirstViewThroughCompletion) {
    Harness h;
    expectTheCraterGlow(h.director.view(), "before any tick");
    h.tick();
    expectTheCraterGlow(h.director.view(), "after the first tick");
    advanceTo(h, tutorial::Phase::k_bots);
    if (HasFatalFailure()) return;
    expectTheCraterGlow(h.director.view(), "at k_bots");
    while (!h.director.view().completed && h.director.phase() != tutorial::Phase::k_done) {
        completeActivePhase(h);
    }
    expectTheCraterGlow(h.director.view(), "once completed");
}

/// \brief The flag stand of `team` on the tutorial map. \pre It exists.
MapObjective standOf(std::uint8_t team) {
    std::vector<MapObjective> const stands = flagStandObjectives(tutorialMap());
    return *std::ranges::find_if(stands,
                                 [team](MapObjective const& o) { return o.team_id == team; });
}

/// \brief Moves the ego's current body (the suit and tools the director gave it) onto the surface
///   at (x, y), grounded and at rest.
void moveEgoTo(Harness& h, double x_mm, double y_mm) {
    std::optional<PlayerState> ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    double const z_mm =
        spawnSurfaceHeight(tutorialMap(), x_mm * mm, y_mm * mm).numerical_value_in(mm);
    ego->live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x_mm)),
                                                     exactLengthFromMm(std::llround(y_mm)),
                                                     exactLengthFromMm(std::llround(z_mm))};
    ego->live.body.prev_position = ego->live.body.position;
    ego->live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    ego->live.body.grounded = true;
    h.server.resetAgent(k_ego_agent_id, *ego);
}

// End to end on real physics with the tools the director hands out at k_grab (a respawn there):
// standing on the CORE stand grabs the CORE flag, standing on the own (DEEP) stand with the own
// flag at home captures it, and the course completes.
TEST(TutorialDirectorFinaleTest, SmokeGrabOnTheCoreStandThenCaptureOnTheDeepStandCompletes) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    (void)h.server.killAgent(k_ego_agent_id);
    for (int t = 0; t < 50 && !h.ego().has_value(); ++t) h.tick();
    for (int t = 0; t < 400; ++t) h.tick();
    MapObjective const core = standOf(tutorial::k_core_team);
    moveEgoTo(h, core.x_mm, core.y_mm);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 200 && h.director.phase() == tutorial::Phase::k_grab; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_capture)
        << "arm item " << static_cast<int>(h.ego()->live.arm.item);
    MapObjective const deep = standOf(tutorial::k_deep_team);
    moveEgoTo(h, deep.x_mm, deep.y_mm);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 200 && !h.director.view().completed; ++t) h.tick();
    EXPECT_TRUE(h.director.view().completed);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_done);
}

// -- The finale: the flag arm --------------------------------------------------------------------

constexpr auto k_arm_slot = static_cast<std::size_t>(InventorySlot::k_arm);

/// \brief The ego's current body with the grapple in its arm (its other weapons kept), the arm
///   slot selected when `select_arm`.
PlayerState withGrappleArm(PlayerState body, bool select_arm) {
    body.spawn.loadout.weapons[k_arm_slot] = weapon::WeaponType::k_grapple;
    body.spawn.arm_weapon = weapon::WeaponType::k_grapple;
    body.live.arm.item = armItemForWeapon(weapon::WeaponType::k_grapple);
    if (select_arm) body.live.slots.current = static_cast<std::uint8_t>(k_arm_slot);
    return body;
}

bool egoCanHandleFlag(Harness const& h) {
    std::optional<PlayerState> const ego = h.ego();
    return ego.has_value() && armCanHandleFlag(ego->live.arm.item);
}

TEST(TutorialDirectorFinaleTest, AGrappleEgoInTheVolcanoStepGetsAFlagArmWithOneTutorLine) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_volcano);
    if (HasFatalFailure()) return;
    (void)h.director.takeTutorLines();
    h.server.resetAgent(k_ego_agent_id, withGrappleArm(*h.ego(), false));
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_volcano);
    EXPECT_TRUE(egoCanHandleFlag(h));
    h.tick();
    EXPECT_EQ(h.director.takeTutorLines().size(), 1U);
}

TEST(TutorialDirectorFinaleTest, AnArmSlotSelectedEgoAtTheGrabStepIsMovedOffTheArmAndGetsAFlagArm) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    (void)h.director.takeTutorLines();
    h.server.resetAgent(k_ego_agent_id, withGrappleArm(*h.ego(), true));
    h.tick();
    h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_TRUE(egoCanHandleFlag(h));
    EXPECT_NE(h.ego()->live.slots.current, static_cast<std::uint8_t>(k_arm_slot));
}

TEST(TutorialDirectorFinaleTest,
     AGrappleRegainedDuringTheGrabStepIsSwappedAgainWithoutASecondLine) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    (void)h.director.takeTutorLines();
    h.server.resetAgent(k_ego_agent_id, withGrappleArm(*h.ego(), false));
    h.tick();
    h.tick();
    ASSERT_TRUE(egoCanHandleFlag(h));
    EXPECT_EQ(h.director.takeTutorLines().size(), 1U);
    h.server.resetAgent(k_ego_agent_id, withGrappleArm(*h.ego(), false));
    h.tick();
    h.tick();
    EXPECT_TRUE(egoCanHandleFlag(h));
    EXPECT_TRUE(h.director.takeTutorLines().empty());
}

TEST(TutorialDirectorFinaleTest, AFlagCapableArmIsLeftAloneWithNoLine) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grab);
    if (HasFatalFailure()) return;
    (void)h.director.takeTutorLines();
    PlayerState body = *h.ego();
    body.spawn.loadout.weapons[k_arm_slot] = weapon::WeaponType::k_grenade_impact_rubber;
    body.spawn.arm_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    body.live.arm.item = armItemForWeapon(weapon::WeaponType::k_grenade_impact_rubber);
    ASSERT_TRUE(armCanHandleFlag(body.live.arm.item));
    h.server.resetAgent(k_ego_agent_id, body);
    for (int t = 0; t < 3; ++t) h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_EQ(h.ego()->spawn.arm_weapon, weapon::WeaponType::k_grenade_impact_rubber);
    EXPECT_EQ(h.ego()->spawn.loadout.weapons, body.spawn.loadout.weapons);
    EXPECT_TRUE(h.director.takeTutorLines().empty());
}

// Never after completion: a grapple arm in free play stays the grapple.
TEST(TutorialDirectorFinaleTest, AfterCompletionAGrappleArmIsLeftAlone) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) completeActivePhase(h);
    ASSERT_TRUE(h.director.view().completed);
    (void)h.director.takeTutorLines();
    h.server.resetAgent(k_ego_agent_id, withGrappleArm(*h.ego(), true));
    for (int t = 0; t < 3; ++t) h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_EQ(h.ego()->spawn.arm_weapon, weapon::WeaponType::k_grapple);
    EXPECT_FALSE(egoCanHandleFlag(h));
    EXPECT_TRUE(h.director.takeTutorLines().empty());
}

TEST(TutorialDirectorFinaleTest, ADeathAtTheGrabOrCaptureStepRespawnsAtTheVolcanoBottom) {
    for (tutorial::Phase const phase : {tutorial::Phase::k_grab, tutorial::Phase::k_capture}) {
        Harness h;
        advanceTo(h, phase);
        if (HasFatalFailure()) return;
        (void)h.server.killAgent(k_ego_agent_id);
        for (int t = 0; t < 50 && !h.ego().has_value(); ++t) h.tick();
        ASSERT_TRUE(h.ego().has_value()) << static_cast<int>(phase);
        EXPECT_TRUE(insideFootprint(spawnZone(respawnAfter(tutorial::Phase::k_volcano)).footprint,
                                    *h.ego()))
            << static_cast<int>(phase);
        EXPECT_EQ(tutorialMap()
                      .zones[static_cast<std::size_t>(
                          spawnZone(respawnAfter(tutorial::Phase::k_volcano)).zone_index)]
                      .name,
                  "volcano_bottom");
    }
}

// -- k_view_third: every enabled third-person port ----------------------------------------------

void showPort(Harness& h, std::uint8_t port) {
    h.app_state.view = TutorialViewKind::k_third;
    h.app_state.third_port = port;
    h.tick();
}

TEST(TutorialDirectorViewTest, ViewThirdCompletesOnlyOnceAllThreeEnabledPortsWereShown) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_third);
    if (HasFatalFailure()) return;
    showPort(h, 1);
    showPort(h, 2);
    showPort(h, 2);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    showPort(h, 3);
    EXPECT_NE(h.director.phase(), tutorial::Phase::k_view_third);
}

TEST(TutorialDirectorViewTest, ViewThirdIgnoresPortsShownBeforeItsEntry) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_3d);
    if (HasFatalFailure()) return;
    showPort(h, 1);  // completes k_view_3d; port 1 on screen before k_view_third began
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    showPort(h, 2);
    showPort(h, 3);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    showPort(h, 1);
    EXPECT_NE(h.director.phase(), tutorial::Phase::k_view_third);
}

TEST(TutorialDirectorViewTest, ViewThirdNeedsOnlyTheEnabledPorts) {
    Harness h;
    h.app_state.third_ports_enabled = {true, false, true};
    advanceTo(h, tutorial::Phase::k_view_third);
    if (HasFatalFailure()) return;
    showPort(h, 1);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
    showPort(h, 3);
    EXPECT_NE(h.director.phase(), tutorial::Phase::k_view_third);
}

TEST(TutorialDirectorViewTest, ViewThirdWithNoEnabledPortCompletesOnItsFirstTick) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_third);
    if (HasFatalFailure()) return;
    h.app_state.third_ports_enabled = {false, false, false};
    h.app_state.view = TutorialViewKind::k_first;
    h.tick();
    EXPECT_NE(h.director.phase(), tutorial::Phase::k_view_third);
}

TEST(TutorialDirectorViewTest, PortZeroInThirdViewCountsForNoPort) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_third);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 5; ++t) showPort(h, 0);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
}

TEST(TutorialDirectorViewTest, APortNumberOutsideThirdViewCountsForNothing) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_third);
    if (HasFatalFailure()) return;
    h.app_state.view = TutorialViewKind::k_side_3d;
    for (std::uint8_t port = 1; port <= 3; ++port) {
        h.app_state.third_port = port;
        h.tick();
    }
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_view_third);
}

// -- respawn generation and heading --------------------------------------------------------------

// The director's respawn spawn zone while `phase` is active (director.hpp): the respawn_after zone
// of the latest earlier row that has one (each phase advance moves the anchor there); the ego,
// just respawned, stands in it.
std::optional<std::size_t> respawnZoneDuring(Harness const& h, tutorial::Phase phase) {
    for (int p = static_cast<int>(phase) - 1; p >= 0; --p) {
        std::optional<std::size_t> const zone =
            tutorialCourse().respawn_after[static_cast<std::size_t>(p)];
        if (!zone.has_value()) continue;
        EXPECT_TRUE(insideFootprint(spawnZone(*zone).footprint, *h.ego())) << p;
        return zone;
    }
    return std::nullopt;
}

// The heading from the ego's respawn zone anchor to the centre of `phase`'s face zone, computed
// from the map's own coordinates.
double expectedRespawnYaw(Harness const& h, tutorial::Phase phase) {
    std::optional<std::size_t> const spawn = respawnZoneDuring(h, phase);
    EXPECT_TRUE(spawn.has_value());
    RegionPoint const anchor =
        planShapeAnchorMm(spawnZone(spawn.value_or(0)).footprint, tutorialMap().region_points);
    std::optional<std::size_t> const face =
        tutorialCourse().face_zone[static_cast<std::size_t>(phase)];
    EXPECT_TRUE(face.has_value());
    RegionAabbMm const box = planShapeAabbMm(tutorialMap().zones[face.value_or(0)].footprint,
                                             tutorialMap().region_points);
    double const cx = 0.5 * (box.min_x_mm + box.max_x_mm);
    double const cy = 0.5 * (box.min_y_mm + box.max_y_mm);
    return std::atan2(cy - anchor.y_mm, cx - anchor.x_mm);
}

void expectYawTowardFaceZone(Harness const& h, tutorial::Phase phase) {
    std::optional<double> const yaw = h.director.view().respawn_yaw_rad;
    ASSERT_TRUE(yaw.has_value()) << static_cast<int>(phase);
    double const expected = expectedRespawnYaw(h, phase);
    EXPECT_NEAR(std::remainder(*yaw - expected, 2.0 * std::numbers::pi), 0.0, 1e-6)
        << static_cast<int>(phase);
}

TEST(TutorialDirectorRespawnTest, GenerationIsZeroBeforeAndOneAfterTheFirstSpawn) {
    Harness h;
    EXPECT_EQ(h.director.view().respawn_generation, 0u);
    h.tick();
    ASSERT_TRUE(h.ego().has_value());
    EXPECT_EQ(h.director.view().respawn_generation, 1u);
}

TEST(TutorialDirectorRespawnTest, GenerationRisesByOnePerRespawnAndNotOtherwise) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_3d);
    if (HasFatalFailure()) return;
    std::uint32_t const before = h.director.view().respawn_generation;
    for (int t = 0; t < 10; ++t) h.tick();
    EXPECT_EQ(h.director.view().respawn_generation, before);
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.view().respawn_generation, before + 1);
    for (int t = 0; t < 10; ++t) h.tick();
    EXPECT_EQ(h.director.view().respawn_generation, before + 1);
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.view().respawn_generation, before + 2);
}

TEST(TutorialDirectorRespawnTest, ARespawnFacesTheActiveRowsFaceZone) {
    for (tutorial::Phase const phase :
         {tutorial::Phase::k_leg_a, tutorial::Phase::k_grab, tutorial::Phase::k_capture}) {
        Harness h;
        advanceTo(h, phase);
        if (HasFatalFailure()) return;
        dieAndRespawn(h);
        if (HasFatalFailure()) return;
        expectYawTowardFaceZone(h, phase);
    }
}

TEST(TutorialDirectorRespawnTest, ARespawnInARowWithoutAFaceZoneHasNoYaw) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_view_first);
    if (HasFatalFailure()) return;
    ASSERT_FALSE(tutorial::faceZoneName(tutorial::Phase::k_view_first).has_value());
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_FALSE(h.director.view().respawn_yaw_rad.has_value());
}

TEST(TutorialDirectorRespawnTest, ARespawnAfterCompletionHasNoYaw) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_done);
    if (HasFatalFailure()) return;
    ASSERT_TRUE(h.director.view().completed);
    std::uint32_t const before = h.director.view().respawn_generation;
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.view().respawn_generation, before + 1);
    EXPECT_FALSE(h.director.view().respawn_yaw_rad.has_value());
}

// Smoke: the idle ego dies at pillar A's leg and at pillar B's; each respawn bumps the generation
// and faces that leg's pillar zone.
TEST(TutorialDirectorRespawnTest, SmokeLegAToLegBWithARespawnAtEachPillar) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_leg_a);
    if (HasFatalFailure()) return;
    std::uint32_t const start = h.director.view().respawn_generation;
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.view().respawn_generation, start + 1);
    expectYawTowardFaceZone(h, tutorial::Phase::k_leg_a);
    completeActivePhase(h);
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_leg_b);
    std::uint32_t const at_b = h.director.view().respawn_generation;
    dieAndRespawn(h);
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.director.view().respawn_generation, at_b + 1);
    expectYawTowardFaceZone(h, tutorial::Phase::k_leg_b);
}

// -- Teaching popups: the director's queue -------------------------------------------------------

using PK = ui::TutorialPopupKind;

bool& dismissedFlag(Harness& h, PK kind) {
    return h.app_state.popups_dismissed[static_cast<std::size_t>(kind)];
}

std::optional<PK> popupKind(Harness const& h) {
    std::optional<ui::TutorialPopup> const& p = h.director.view().popup;
    return p.has_value() ? std::optional<PK>{p->kind} : std::nullopt;
}

// Reports `kind` dismissed and ticks once so the director drops it.
void dismissPopup(Harness& h, PK kind) {
    dismissedFlag(h, kind) = true;
    h.tick();
}

// advanceTo(target), then dismisses the phase popups raised on the way (shield, grenades, map,
// loadout).
void advanceToWithPhasePopupsDismissed(Harness& h, tutorial::Phase target) {
    advanceTo(h, target);
    if (::testing::Test::HasFatalFailure()) return;
    dismissedFlag(h, PK::k_shield) = true;
    dismissedFlag(h, PK::k_grenades) = true;
    dismissedFlag(h, PK::k_map_screen) = true;
    dismissedFlag(h, PK::k_loadout_screen) = true;
    h.tick();
    ASSERT_EQ(popupKind(h), std::nullopt) << "test premise: no other popup pending";
}

void expectPopupTextFreeOfBraces(Harness const& h) {
    std::optional<ui::TutorialPopup> const& p = h.director.view().popup;
    if (!p.has_value()) return;
    EXPECT_EQ(p->title.find('{'), std::string::npos) << p->title;
    EXPECT_EQ(p->body.find('{'), std::string::npos) << p->body;
    EXPECT_FALSE(p->title.empty());
    EXPECT_FALSE(p->body.empty());
}

TEST(TutorialDirectorPopupTest, TheShieldPopupOutlivesTheDiscStepUntilDismissed) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_disc);
    if (HasFatalFailure()) return;
    EXPECT_EQ(popupKind(h), PK::k_shield);
    completeActivePhase(h);
    ASSERT_NE(h.director.phase(), tutorial::Phase::k_disc);
    for (int t = 0; t < 5; ++t) h.tick();
    EXPECT_EQ(popupKind(h), PK::k_shield) << "kept after the step, not dismissed";
    bool const grenades_raised = h.director.phase() == tutorial::Phase::k_grenades;
    dismissPopup(h, PK::k_shield);
    EXPECT_EQ(popupKind(h), grenades_raised ? std::optional<PK>{PK::k_grenades} : std::nullopt)
        << "the next queued kind, or none";
}

TEST(TutorialDirectorPopupTest, AnUndismissedShieldPopupHoldsTheGrenadesPopupBehindIt) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_grenades);
    if (HasFatalFailure()) return;
    EXPECT_EQ(popupKind(h), PK::k_shield) << "the oldest raised kind is the front";
    dismissPopup(h, PK::k_shield);
    EXPECT_EQ(popupKind(h), PK::k_grenades);
    expectPopupTextFreeOfBraces(h);
    dismissPopup(h, PK::k_grenades);
    EXPECT_EQ(popupKind(h), std::nullopt);
}

TEST(TutorialDirectorPopupTest, ADismissedPhasePopupNeverReturns) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    dismissPopup(h, PK::k_shield);
    dismissPopup(h, PK::k_grenades);
    dismissPopup(h, PK::k_map_screen);
    for (int t = 0; t < 5; ++t) {
        h.tick();
        EXPECT_EQ(popupKind(h), std::nullopt) << t;
    }
}

// At the booths with the phase popups dismissed, in the heavy armour; false on a setup failure.
bool heavyAtTheBooths(Harness& h) {
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (::testing::Test::HasFatalFailure()) return false;
    stepOntoBooth(h, armourBooth(suit::SuitType::k_heavy));
    if (::testing::Test::HasFatalFailure()) return false;
    EXPECT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_heavy);
    EXPECT_EQ(popupKind(h), std::nullopt) << "an armour booth raises nothing";
    return true;
}

TEST(TutorialDirectorPopupTest, AShockGrenadeThenAProtectorQueueShockThenProtector) {
    Harness h;
    if (!heavyAtTheBooths(h)) return;
    stepOntoBooth(h, weaponBooth(W::k_grenade_impact_shock));
    if (HasFatalFailure()) return;
    EXPECT_EQ(popupKind(h), PK::k_shock_payload);
    expectPopupTextFreeOfBraces(h);
    stepOntoBooth(h, weaponBooth(W::k_protector));
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.arm_weapon, W::k_protector) << "test premise: the heavy takes it";
    EXPECT_EQ(popupKind(h), PK::k_shock_payload) << "the protector waits behind the shock";
    dismissPopup(h, PK::k_shock_payload);
    EXPECT_EQ(popupKind(h), PK::k_protector);
    expectPopupTextFreeOfBraces(h);
    dismissPopup(h, PK::k_protector);
    EXPECT_EQ(popupKind(h), std::nullopt);
}

TEST(TutorialDirectorPopupTest, TheBoomBlasterBoothQueuesItsPopupOnce) {
    Harness h;
    if (!heavyAtTheBooths(h)) return;
    stepOntoBooth(h, weaponBooth(W::k_boom_blaster));
    if (HasFatalFailure()) return;
    EXPECT_EQ(popupKind(h), PK::k_boom_blaster);
    expectPopupTextFreeOfBraces(h);
    std::optional<ui::TutorialPopup> const& p = h.director.view().popup;
    ASSERT_TRUE(p.has_value());
    weapon::Shockwave const* row = common::extension<weapon::Shockwave>(W::k_boom_blaster);
    ASSERT_NE(row, nullptr);
    std::string const metres = std::to_string(
        static_cast<long long>(std::floor(row->range.numerical_value_in(mm) / 1000.0)));
    bool named = false;
    for (std::size_t at = p->body.find(metres); at != std::string::npos;
         at = p->body.find(metres, at + 1)) {
        bool const digit_before =
            at > 0 && std::isdigit(static_cast<unsigned char>(p->body[at - 1]));
        std::size_t const end = at + metres.size();
        bool const digit_after =
            end < p->body.size() && std::isdigit(static_cast<unsigned char>(p->body[end]));
        named = named || (!digit_before && !digit_after);
    }
    EXPECT_TRUE(named) << "body \"" << p->body << "\" names the row's range " << metres << " m";
    dismissPopup(h, PK::k_boom_blaster);
    EXPECT_EQ(popupKind(h), PK::k_laser_aim);
    dismissPopup(h, PK::k_laser_aim);
    EXPECT_EQ(popupKind(h), std::nullopt);
    leaveBooths(h);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_boom_blaster));
    if (HasFatalFailure()) return;
    EXPECT_EQ(popupKind(h), std::nullopt) << "raising it again does nothing";
}

TEST(TutorialDirectorPopupTest, ReapplyingAShockBoothDoesNotRequeueTheShockPopup) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_grenade_impact_shock));
    if (HasFatalFailure()) return;
    ASSERT_EQ(popupKind(h), PK::k_shock_payload);
    dismissPopup(h, PK::k_shock_payload);
    leaveBooths(h);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_grenade_bouncy_shock));
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.arm_weapon, W::k_grenade_bouncy_shock);
    EXPECT_EQ(popupKind(h), std::nullopt);
}

TEST(TutorialDirectorPopupTest, ARaisedButUndismissedKindIsNotQueuedTwice) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_grenade_impact_shock));
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_marker));
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_shock_baton));
    if (HasFatalFailure()) return;
    ASSERT_EQ(popupKind(h), PK::k_shock_payload);
    dismissPopup(h, PK::k_shock_payload);
    EXPECT_EQ(popupKind(h), PK::k_marker);
    dismissPopup(h, PK::k_marker);
    EXPECT_EQ(popupKind(h), std::nullopt);
}

TEST(TutorialDirectorPopupTest, ARefusedProtectorBoothRaisesNothing) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_light);
    stepOntoBooth(h, weaponBooth(W::k_protector));
    if (HasFatalFailure()) return;
    ASSERT_NE(h.ego()->spawn.arm_weapon, W::k_protector) << "test premise: refused";
    EXPECT_EQ(popupKind(h), std::nullopt);
}

TEST(TutorialDirectorPopupTest, EveryBoothPopupKindShowsWithTextFreeOfBraces) {
    Harness h;
    if (!heavyAtTheBooths(h)) return;
    for (W const w : {W::k_grenade_impact_shock, W::k_grenade_impact_impulse, W::k_protector,
                      W::k_marker, W::k_railgun}) {
        stepOntoBooth(h, weaponBooth(w));
        if (HasFatalFailure()) return;
        std::optional<PK> const kind = popupKind(h);
        ASSERT_TRUE(kind.has_value()) << weapon::name(w);
        expectPopupTextFreeOfBraces(h);
        dismissPopup(h, *kind);
        EXPECT_EQ(popupKind(h), std::nullopt) << weapon::name(w);
    }
}

// -- Arm-weapon booths --------------------------------------------------------------------------

std::size_t armGunBooth(W w) { return boothIndexOf(BoothKind::k_arm_weapon, w); }

TEST(TutorialDirectorArmoryTest, AnArmWeaponBoothPutsItsGunInTheArmAndKeepsTheSlot) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    PlayerState const before = *h.ego();
    ASSERT_NE(before.live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_arm));
    stepOntoBooth(h, armGunBooth(W::k_chaingun_s));
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.arm_weapon, W::k_chaingun_s);
    EXPECT_EQ(ego->live.arm.item, ArmItem::k_weapon);
    EXPECT_EQ(ego->live.slots.current, before.live.slots.current);
    EXPECT_EQ(popupKind(h), PK::k_arm_weapons);
}

TEST(TutorialDirectorArmoryTest, AnArmWeaponBoothTakenFromTheArmSlotMovesOffItFirst) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    PlayerState body = *h.ego();
    body.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = W::k_grapple;
    body.spawn.arm_weapon = W::k_grapple;
    body.live.arm.item = armItemForWeapon(W::k_grapple);
    body.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    h.server.resetAgent(k_ego_agent_id, body);
    stepOntoBooth(h, armGunBooth(W::k_chaingun_s));
    if (HasFatalFailure()) return;
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->spawn.arm_weapon, W::k_chaingun_s);
    EXPECT_EQ(ego->live.arm.item, ArmItem::k_weapon);
    EXPECT_NE(ego->live.slots.current, static_cast<std::uint8_t>(InventorySlot::k_arm));
}

TEST(TutorialDirectorArmoryTest, EveryArmWeaponBoothArmsEverySuit) {
    for (suit::SuitType const s :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Harness h;
        advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
        if (HasFatalFailure()) return;
        if (s != suit::SuitType::k_light) {
            stepOntoBooth(h, armourBooth(s));
            if (HasFatalFailure()) return;
        }
        for (Booth const& b : booths()) {
            if (b.kind != BoothKind::k_arm_weapon) continue;
            stepOntoBooth(h, armGunBooth(b.weapon));
            if (HasFatalFailure()) return;
            EXPECT_EQ(h.ego()->spawn.arm_weapon, b.weapon) << boothZoneName(b);
            EXPECT_EQ(h.ego()->live.arm.item, ArmItem::k_weapon) << boothZoneName(b);
            leaveBooths(h);
            if (HasFatalFailure()) return;
        }
    }
}

// -- The flag arm from the volcano step on -------------------------------------------------------

// Moves the live ego, keeping its suit, inventory and arm, to the middle of `zone` at rest; no
// tick.
void moveEgoKeepingKit(Harness& h, MapZone const& zone) {
    std::optional<PlayerState> ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    PlayerState const at = egoInZone(zone, h.director.phase());
    ego->live.body.position = at.live.body.position;
    ego->live.body.prev_position = at.live.body.position;
    ego->live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    h.server.resetAgent(k_ego_agent_id, *ego);
}

void expectDefaultThrow(Harness const& h, char const* what) {
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value()) << what;
    EXPECT_TRUE(armCanHandleFlag(ego->live.arm.item)) << what;
    EXPECT_EQ(ego->live.arm.item, armItemForWeapon(weapon::k_default_arm_throw)) << what;
}

void expectFlagPurgeAtTheVolcano(std::size_t booth) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_tunnel);
    if (::testing::Test::HasFatalFailure()) return;
    stepOntoBooth(h, booth);
    if (::testing::Test::HasFatalFailure()) return;
    W const taken = booths()[booth].weapon;
    for (int t = 0; t < 3; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_tunnel);
    EXPECT_EQ(h.ego()->spawn.arm_weapon, taken) << "before the volcano step the arm is kept";
    EXPECT_FALSE(armCanHandleFlag(h.ego()->live.arm.item));

    moveEgoKeepingKit(h, targetZone(tutorial::Phase::k_tunnel));
    if (::testing::Test::HasFatalFailure()) return;
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_volcano);
    (void)h.director.takeTutorLines();  // the step's own message
    h.tick();
    expectDefaultThrow(h, "after the first volcano beforeTick");
    EXPECT_EQ(h.director.takeTutorLines().size(), 1U) << "the flag-arm line";

    dieAndRespawn(h);
    if (::testing::Test::HasFatalFailure()) return;
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_volcano);
    EXPECT_NE(h.ego()->spawn.arm_weapon, taken) << "the respawn tools lost it";
    EXPECT_TRUE(armCanHandleFlag(h.ego()->live.arm.item));
    h.tick();
    EXPECT_TRUE(h.director.takeTutorLines().empty()) << "the line at most once per phase";
}

TEST(TutorialDirectorFinaleTest, AGrappleFromItsBoothIsPurgedAtTheVolcanoStepAndOnRespawn) {
    expectFlagPurgeAtTheVolcano(weaponBooth(W::k_grapple));
}

TEST(TutorialDirectorFinaleTest, AnArmGunFromItsBoothIsPurgedAtTheVolcanoStepAndOnRespawn) {
    expectFlagPurgeAtTheVolcano(armGunBooth(W::k_chaingun_s));
}

// -- Smoke: the armory gallery from the booths to the volcano ------------------------------------

// Puts the live ego, keeping its kit, grounded on the floor at the anchor of the booth zone
// `zone_name`, then ticks twice (enter, apply).
void walkIntoBooth(Harness& h, std::string const& zone_name) {
    std::size_t booth = booths().size();
    for (std::size_t i = 0; i < booths().size(); ++i) {
        if (boothZoneName(booths()[i]) == zone_name) booth = i;
    }
    ASSERT_LT(booth, booths().size()) << zone_name;
    MapZone const& zone = boothZone(booth);
    PlayerState body = *h.ego();
    // The zone's floor is its z_span min (ui::TutorialProp::floor_z_mm); a floor may hang above.
    PlayerState const ground = egoInZoneAtZ(zone, zone.z_span->min_mm + 1.0, h.director.phase());
    body.live.body.position = ground.live.body.position;
    body.live.body.prev_position = ground.live.body.position;
    body.live.body.velocity = Vec3<ExactSpeed>{0 * (mm / s), 0 * (mm / s), 0 * (mm / s)};
    body.live.body.grounded = true;
    h.server.resetAgent(k_ego_agent_id, body);
    h.tick();
    h.tick();
}

TEST(TutorialDirectorArmoryTest, SmokeShockGrenadeThenArmGunThenTheVolcanoTakesTheGunBack) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;

    walkIntoBooth(h, "booth_grenade_impact_shock");
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.ego()->spawn.arm_weapon, W::k_grenade_impact_shock);
    EXPECT_EQ(popupKind(h), PK::k_shock_payload);
    dismissPopup(h, PK::k_shock_payload);
    EXPECT_EQ(popupKind(h), std::nullopt);

    walkIntoBooth(h, "booth_arm_chaingun_s");
    if (HasFatalFailure()) return;
    EXPECT_EQ(h.ego()->live.arm.item, ArmItem::k_weapon);
    EXPECT_EQ(popupKind(h), PK::k_arm_weapons);
    dismissPopup(h, PK::k_arm_weapons);
    EXPECT_EQ(popupKind(h), std::nullopt);

    for (int guard = 0; guard < 8 && h.director.phase() != tutorial::Phase::k_tunnel; ++guard) {
        completeActivePhase(h);
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_tunnel);
    ASSERT_EQ(h.ego()->spawn.arm_weapon, W::k_chaingun_s);
    moveEgoKeepingKit(h, targetZone(tutorial::Phase::k_tunnel));
    if (HasFatalFailure()) return;
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_volcano);
    (void)h.director.takeTutorLines();
    h.tick();
    expectDefaultThrow(h, "the volcano step");
    EXPECT_EQ(h.director.takeTutorLines().size(), 1U);
}

// Entering k_done raises the k_complete popup in the same afterTick that first reports completed;
// no earlier phase raises it.
TEST(TutorialDirectorTest, TheFirstCompletedViewCarriesTheCompletePopup) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        std::optional<ui::TutorialPopup> const& popup = h.director.view().popup;
        EXPECT_FALSE(popup.has_value() && popup->kind == ui::TutorialPopupKind::k_complete)
            << "phase " << static_cast<int>(h.director.phase());
        // The shell dismisses each teaching popup it is shown, as a player would.
        if (popup.has_value()) {
            h.app_state.popups_dismissed[static_cast<std::size_t>(popup->kind)] = true;
        }
        completeActivePhase(h);
    }
    ui::TutorialView const& view = h.director.view();
    ASSERT_TRUE(view.completed);
    ASSERT_TRUE(view.popup.has_value());
    EXPECT_EQ(view.popup->kind, ui::TutorialPopupKind::k_complete);
    EXPECT_FALSE(view.popup->title.empty());
    EXPECT_FALSE(view.popup->body.empty());
}

// A popup still queued at k_done keeps showing first; k_complete follows once it is dismissed.
TEST(TutorialDirectorTest, TheCompletePopupWaitsBehindAStillQueuedPopup) {
    Harness h;
    h.tick();
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        std::optional<ui::TutorialPopup> const& popup = h.director.view().popup;
        // Every popup but the shield's is dismissed as it shows; the shield's stays queued.
        if (popup.has_value() && popup->kind != ui::TutorialPopupKind::k_shield) {
            h.app_state.popups_dismissed[static_cast<std::size_t>(popup->kind)] = true;
        }
        completeActivePhase(h);
    }
    ASSERT_TRUE(h.director.view().completed);
    ASSERT_TRUE(h.director.view().popup.has_value());
    EXPECT_EQ(h.director.view().popup->kind, ui::TutorialPopupKind::k_shield);
    // Dismiss whatever queued behind the shield's popup until k_complete shows.
    for (int i = 0; i < 2 * static_cast<int>(ui::k_tutorial_popup_kind_count); ++i) {
        std::optional<ui::TutorialPopup> const& popup = h.director.view().popup;
        if (popup.has_value() && popup->kind == ui::TutorialPopupKind::k_complete) break;
        if (popup.has_value()) {
            h.app_state.popups_dismissed[static_cast<std::size_t>(popup->kind)] = true;
        }
        h.tick();
    }
    EXPECT_TRUE(h.director.view().completed);
    ASSERT_TRUE(h.director.view().popup.has_value());
    EXPECT_EQ(h.director.view().popup->kind, ui::TutorialPopupKind::k_complete);
}

// -- The targeting-laser popup of large-weapon booths -------------------------------------------

// Every booth that raises k_laser_aim (boothRaisesLaserPopup), in booths() order.
std::vector<std::size_t> laserBooths() {
    std::vector<std::size_t> out;
    std::span<Booth const> const all = booths();
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (boothRaisesLaserPopup(all[i])) out.push_back(i);
    }
    return out;
}

constexpr char const* k_test_laser_key = "LASERKEY7";

TEST(TutorialDirectorPopupTest, TheTargetingLaserFollowsBoomBlasterAndNamesTheLaserKey) {
    Harness h;
    h.app_state.key_names.marker_laser = k_test_laser_key;
    if (!heavyAtTheBooths(h)) return;
    stepOntoBooth(h, weaponBooth(W::k_boom_blaster));
    if (HasFatalFailure()) return;
    ASSERT_EQ(popupKind(h), PK::k_boom_blaster);
    dismissPopup(h, PK::k_boom_blaster);
    ASSERT_EQ(popupKind(h), PK::k_laser_aim);
    std::optional<ui::TutorialPopup> const& p = h.director.view().popup;
    EXPECT_EQ(p->title, "TARGETING LASER");
    EXPECT_NE(p->body.find(k_test_laser_key), std::string::npos) << p->body;
    expectPopupTextFreeOfBraces(h);
}

TEST(TutorialDirectorPopupTest, ASecondLargeBoothRaisesNoNewPopup) {
    Harness h;
    if (!heavyAtTheBooths(h)) return;
    std::vector<std::size_t> const large = laserBooths();
    std::size_t const boom = weaponBooth(W::k_boom_blaster);
    auto const other = std::ranges::find_if(large, [boom](std::size_t b) { return b != boom; });
    ASSERT_NE(other, large.end()) << "test premise: a large booth besides the boom blaster";
    stepOntoBooth(h, boom);
    if (HasFatalFailure()) return;
    dismissPopup(h, PK::k_boom_blaster);
    dismissPopup(h, PK::k_laser_aim);
    ASSERT_EQ(popupKind(h), std::nullopt);
    leaveBooths(h);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, *other);
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.loadout.weapons[h.ego()->live.slots.current], booths()[*other].weapon)
        << "test premise: the heavy takes it";
    EXPECT_EQ(popupKind(h), std::nullopt);
}

TEST(TutorialDirectorPopupTest, ALargeBoothAsLightIsRefusedAndRaisesNoTargetingLaser) {
    Harness h;
    advanceToWithPhasePopupsDismissed(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->spawn.suit_type, suit::SuitType::k_light);
    for (std::size_t const b : laserBooths()) {
        stepOntoBooth(h, b);
        if (HasFatalFailure()) return;
        auto const& weapons = h.ego()->spawn.loadout.weapons;
        ASSERT_EQ(std::ranges::find(weapons, booths()[b].weapon), weapons.end())
            << "test premise: refused, " << boothZoneName(booths()[b]);
        EXPECT_EQ(popupKind(h), std::nullopt) << boothZoneName(booths()[b]);
        leaveBooths(h);
        if (HasFatalFailure()) return;
    }
}

// Smoke: a heavy passes every large booth, then finishes the course; TARGETING LASER shows once.
TEST(TutorialDirectorPopupTest, SmokeAHeavyBoothPassRaisesTargetingLaserOnceThenCompletes) {
    Harness h;
    if (!heavyAtTheBooths(h)) return;
    int laser_shown = 0;
    auto drain = [&h, &laser_shown] {
        for (int i = 0; i < static_cast<int>(ui::k_tutorial_popup_kind_count); ++i) {
            std::optional<PK> const kind = popupKind(h);
            if (!kind.has_value() || *kind == PK::k_complete) return;
            if (*kind == PK::k_laser_aim) ++laser_shown;
            dismissPopup(h, *kind);
        }
    };
    std::vector<std::size_t> const large = laserBooths();
    ASSERT_FALSE(large.empty());
    for (std::size_t const b : large) {
        stepOntoBooth(h, b);
        if (HasFatalFailure()) return;
        drain();
        leaveBooths(h);
        if (HasFatalFailure()) return;
        drain();
    }
    EXPECT_EQ(laser_shown, 1);
    for (int guard = 0; guard < 64 && !h.director.view().completed; ++guard) {
        drain();
        completeActivePhase(h);
    }
    drain();
    EXPECT_TRUE(h.director.view().completed);
    EXPECT_EQ(laser_shown, 1) << "no later step raises it again";
}

// -- Early grab: a flag carried before k_grab completes it on the first tick after its entry ----

std::optional<FlagState> coreFlag(Harness const& h) {
    for (FlagState const& f : h.server.state().flags) {
        if (f.spawn.team_id == tutorial::k_core_team) return f;
    }
    return std::nullopt;
}

bool egoCarriesTheCoreFlag(Harness const& h) {
    std::optional<FlagState> const f = coreFlag(h);
    return f.has_value() && f->live.phase == FlagPhase::k_carried &&
           f->live.holder == k_ego_agent_id;
}

TEST(TutorialDirectorFinaleTest, AFlagGrabbedDuringTheVolcanoStepCompletesTheGrabStepAtOnce) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_volcano);
    if (HasFatalFailure()) return;
    expectDefaultThrow(h, "test premise: the volcano step's default throw");
    MapObjective const core = standOf(tutorial::k_core_team);
    moveEgoTo(h, core.x_mm, core.y_mm);
    if (HasFatalFailure()) return;
    for (int t = 0; t < 200 && !egoCarriesTheCoreFlag(h); ++t) h.tick();
    ASSERT_TRUE(egoCarriesTheCoreFlag(h)) << "test premise: the ego grabbed CORE's flag";
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_volcano);
    moveEgoKeepingKit(h, targetZone(tutorial::Phase::k_volcano));
    if (HasFatalFailure()) return;
    for (int t = 0; t < 5 && h.director.phase() == tutorial::Phase::k_volcano; ++t) h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_grab);
    ASSERT_TRUE(egoCarriesTheCoreFlag(h)) << "test premise: still carried at the entry";
    h.tick();
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_capture);
}

// -- Suit props stand on the floor ---------------------------------------------------------------

TEST(TutorialDirectorArmoryTest, SuitPropsCentreAtHalfTheSuitHeightAboveTheFloor) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    h.tick();
    std::vector<ui::TutorialProp> const& props = h.director.view().props;
    std::optional<double> weapon_lift;
    std::size_t suits = 0;
    for (ui::TutorialProp const& p : props) {
        double const lift = p.center_z_mm - p.floor_z_mm;
        if (p.is_suit) {
            ++suits;
            double const half =
                0.5 *
                suit::describe(static_cast<suit::SuitType>(p.suit)).height.numerical_value_in(mm);
            EXPECT_NEAR(lift, half, 1.0) << "suit " << static_cast<int>(p.suit);
        } else {
            EXPECT_GT(lift, 0.0);
            if (!weapon_lift.has_value()) weapon_lift = lift;
            EXPECT_NEAR(lift, *weapon_lift, 1.0) << "every weapon prop at one height";
        }
    }
    EXPECT_GT(suits, 0U);
    EXPECT_TRUE(weapon_lift.has_value());
}

// -- Tutor lines and the map/loadout popups ------------------------------------------------------

std::string substitutedMessage(Harness const& h, tutorial::Phase phase) {
    return ui::substituteKeyNames(tutorial::step(phase).message, h.app_state.key_names);
}

std::ptrdiff_t countOf(std::vector<std::string> const& lines, std::string const& line) {
    return std::count(lines.begin(), lines.end(), line);
}

void expectGreetingThenMoveLeft(std::string const& name, std::string const& greeted) {
    Harness h;
    h.tick();
    (void)h.director.takeTutorLines();
    h.answerName(name);
    h.tick();
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_move_left);
    std::vector<std::string> const lines = h.director.takeTutorLines();
    std::string const greeting = "Nice to meet you, " + greeted + "!";
    auto const g = std::find(lines.begin(), lines.end(), greeting);
    ASSERT_NE(g, lines.end()) << name;
    ASSERT_NE(g + 1, lines.end()) << "a line follows the greeting";
    EXPECT_EQ(*(g + 1), substitutedMessage(h, tutorial::Phase::k_move_left));
    EXPECT_EQ(countOf(lines, substitutedMessage(h, tutorial::Phase::k_name)), 0);
}

TEST(TutorialDirectorLinesTest, TheGreetingIsFollowedByTheMoveLeftMessage) {
    expectGreetingThenMoveLeft("Ben", "Ben");
}

TEST(TutorialDirectorLinesTest, TheFriendGreetingIsFollowedByTheMoveLeftMessage) {
    expectGreetingThenMoveLeft("", "friend");
}

TEST(TutorialDirectorLinesTest, EveryPhaseAfterTheNameDrainsItsOwnMessageOnce) {
    Harness h;
    std::vector<std::string> lines;
    auto const drain = [&] {
        std::vector<std::string> const d = h.director.takeTutorLines();
        lines.insert(lines.end(), d.begin(), d.end());
    };
    h.tick();
    for (int guard = 0; guard < 64 && h.director.phase() != tutorial::Phase::k_done; ++guard) {
        drain();
        completeActivePhase(h);
        if (HasFatalFailure()) return;
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_done);
    drain();
    for (std::size_t i = 1; i < tutorial::k_phase_count; ++i) {
        std::string const message = substitutedMessage(h, static_cast<tutorial::Phase>(i));
        std::ptrdiff_t rows_with_message = 0;
        for (std::size_t j = 1; j < tutorial::k_phase_count; ++j) {
            if (substitutedMessage(h, static_cast<tutorial::Phase>(j)) == message) {
                ++rows_with_message;
            }
        }
        EXPECT_EQ(countOf(lines, message), rows_with_message) << "phase " << i << ": " << message;
    }
    EXPECT_EQ(countOf(lines, substitutedMessage(h, tutorial::Phase::k_name)), 0);
}

// Reports every kind except `keep` and k_complete dismissed, then ticks once.
void dismissAllBut(Harness& h, PK keep) {
    for (std::size_t k = 0; k < ui::k_tutorial_popup_kind_count; ++k) {
        auto const kind = static_cast<PK>(k);
        if (kind != keep && kind != PK::k_complete) dismissedFlag(h, kind) = true;
    }
    h.tick();
}

void expectScreenPopup(tutorial::Phase phase, PK kind, std::string const& title) {
    Harness h;
    h.app_state.key_names.map = "F1";
    h.app_state.key_names.loadout = "F2";
    advanceTo(h, phase);
    if (::testing::Test::HasFatalFailure()) return;
    dismissAllBut(h, kind);
    ASSERT_EQ(h.director.phase(), phase) << "test premise: still in the lesson";
    std::optional<ui::TutorialPopup> const& popup = h.director.view().popup;
    ASSERT_TRUE(popup.has_value());
    EXPECT_EQ(popup->kind, kind);
    EXPECT_EQ(popup->title, title);
    EXPECT_EQ(popup->body, substitutedMessage(h, phase));
    EXPECT_EQ(popup->body.find('{'), std::string::npos) << popup->body;
    std::string_view const raw = tutorial::step(phase).message;
    if (raw.find("{map}") != std::string_view::npos) {
        EXPECT_NE(popup->body.find("F1"), std::string::npos) << popup->body;
    }
    if (raw.find("{loadout}") != std::string_view::npos) {
        EXPECT_NE(popup->body.find("F2"), std::string::npos) << popup->body;
    }

    for (int t = 0; t < 3; ++t) h.tick();
    EXPECT_EQ(popupKind(h), kind) << "kept until dismissed";
    dismissPopup(h, kind);
    EXPECT_EQ(popupKind(h), std::nullopt);

    ASSERT_EQ(h.director.phase(), phase);
    dieAndRespawn(h);
    if (::testing::Test::HasFatalFailure()) return;
    ASSERT_EQ(h.director.phase(), phase);
    for (int t = 0; t < 3; ++t) {
        h.tick();
        EXPECT_EQ(popupKind(h), std::nullopt) << "a respawn does not raise it again " << t;
    }
}

TEST(TutorialDirectorPopupTest, EnteringTheMapRaisesTheMapScreenPopupOnce) {
    expectScreenPopup(tutorial::Phase::k_map, PK::k_map_screen, "MAP SCREEN");
}

TEST(TutorialDirectorPopupTest, EnteringTheLoadoutRaisesTheLoadoutScreenPopupOnce) {
    expectScreenPopup(tutorial::Phase::k_loadout, PK::k_loadout_screen, "LOADOUT SCREEN");
}

// Smoke: from the name to the loadout lesson, dismissing each popup as it appears; the phase
// popups come in course order and the name's message never reaches the chat.
TEST(TutorialDirectorPopupTest, SmokeNameToLoadoutSeesThePhasePopupsInOrder) {
    Harness h;
    std::vector<PK> seen;
    std::vector<std::string> lines;
    auto const drain = [&] {
        std::vector<std::string> const d = h.director.takeTutorLines();
        lines.insert(lines.end(), d.begin(), d.end());
    };
    auto const dismiss_shown = [&] {
        for (int t = 0; t < 16 && popupKind(h).has_value(); ++t) {
            PK const kind = *popupKind(h);
            if (seen.empty() || seen.back() != kind) seen.push_back(kind);
            dismissPopup(h, kind);
        }
    };
    h.tick();
    for (int guard = 0; guard < 64 && h.director.phase() != tutorial::Phase::k_tunnel; ++guard) {
        dismiss_shown();
        drain();
        completeActivePhase(h);
        if (HasFatalFailure()) return;
    }
    ASSERT_EQ(h.director.phase(), tutorial::Phase::k_tunnel);
    dismiss_shown();
    drain();

    std::vector<PK> phase_popups;
    for (PK const k : seen) {
        if (k == PK::k_shield || k == PK::k_grenades || k == PK::k_map_screen ||
            k == PK::k_loadout_screen) {
            phase_popups.push_back(k);
        }
    }
    EXPECT_EQ(phase_popups, (std::vector<PK>{PK::k_shield, PK::k_grenades, PK::k_map_screen,
                                             PK::k_loadout_screen}));
    auto const map_at = std::find(seen.begin(), seen.end(), PK::k_map_screen);
    for (auto it = seen.begin(); it != map_at; ++it) {
        EXPECT_TRUE(*it == PK::k_shield || *it == PK::k_grenades)
            << "only phase popups before the map: " << static_cast<int>(*it);
    }
    EXPECT_EQ(countOf(lines, substitutedMessage(h, tutorial::Phase::k_name)), 0);
}

// A slot switch on the tick after the disc grant holds: the grant is an entry effect, applied once.
TEST(TutorialDirectorTest, ASlotSwitchRightAfterTheDiscGrantSticks) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_disc);
    h.tick();
    std::optional<PlayerState> ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    ASSERT_EQ(ego->live.slots.current, 2) << "test premise: the grant made the disc current";
    ASSERT_NE(ego->spawn.loadout.weapons[1], weapon::WeaponType::k_none)
        << "test premise: slot 1 holds the revolver";
    PlayerInputState pick;
    pick.intents.select_slot = std::uint8_t{1};
    h.tick(pick);
    for (int t = 0; t < 120; ++t) h.tick();
    ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->live.slots.current, 1);
    EXPECT_EQ(h.director.phase(), tutorial::Phase::k_disc) << "no phase entry re-granted";
}

// A slot switch while still standing on the booth that just equipped holds: a booth applies on
// entry only.
TEST(TutorialDirectorArmoryTest, ASlotSwitchWhileStandingOnTheBoothThatEquippedSticks) {
    Harness h;
    advanceTo(h, tutorial::Phase::k_booths);
    if (HasFatalFailure()) return;
    stepOntoBooth(h, weaponBooth(W::k_pistol));
    if (HasFatalFailure()) return;
    ASSERT_EQ(h.ego()->live.slots.current, k_w1_slot) << "test premise: the booth equipped";
    std::optional<std::uint8_t> other;
    for (InventorySlot const s :
         {InventorySlot::k_weapon_2, InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        auto const i = static_cast<std::size_t>(s);
        if (!other && h.ego()->spawn.loadout.weapons[i] != weapon::WeaponType::k_none) {
            other = static_cast<std::uint8_t>(i);
        }
    }
    ASSERT_TRUE(other.has_value()) << "test premise: a second numbered slot is occupied";
    W const other_weapon = h.ego()->spawn.loadout.weapons[*other];
    PlayerInputState pick;
    pick.intents.select_slot = *other;
    h.tick(pick);
    for (int t = 0; t < 120; ++t) h.tick();
    std::optional<PlayerState> const ego = h.ego();
    ASSERT_TRUE(ego.has_value());
    EXPECT_EQ(ego->live.slots.current, *other);
    EXPECT_EQ(ego->spawn.loadout.weapons[*other], other_weapon);
}

}  // namespace
}  // namespace unbound::tutorial
