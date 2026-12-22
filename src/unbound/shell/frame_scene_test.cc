/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/frame_scene.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "src/unbound/animation/sub_tick.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/interp.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/bot_name.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/state/rubber_patch.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;

PlayerState makeState(std::uint64_t agent_id, Vec3Point<ExactLength> prev_position,
                      Vec3Point<ExactLength> position,
                      suit::SuitType suit = suit::SuitType::k_light) {
    PlayerState state;
    state.spawn.agent_id = agent_id;
    state.live.body.prev_position = prev_position;
    state.live.body.position = position;
    state.spawn.suit_type = suit;
    state.live.vitals.energy = 777;
    return state;
}

// Every timing/camera field FrameSceneInput lists is reproduced on the
// FrameScene exactly, per buildFrameScene's \brief.
TEST(BuildFrameSceneTest, TimingAndCameraFieldsAreCopiedThrough) {
    FrameSceneInput input;
    input.now_ns = 123456789;
    input.snapshot_ns = 100000000;
    input.snapshot_arrival_ns = 90000000;
    input.slice.origin = Vec3d{1.0, 2.0, 3.0};
    input.slice.direction = Vec3d{0.0, 1.0, 0.0};
    input.app_mode = AppMode::k_birds_eye_select_spawn;
    input.view_mode = ViewMode::k_third;
    input.fly_active = true;
    input.debug_overlay = false;
    input.look_heading_yaw = 1.25;
    input.look_view_pitch = -0.5;
    input.follow_active = true;
    input.follow_first_person = true;
    input.mouse_x = 42.0f;
    input.mouse_y = 24.0f;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_EQ(scene.now_ns, input.now_ns);
    EXPECT_EQ(scene.snapshot_ns, input.snapshot_ns);
    EXPECT_EQ(scene.snapshot_arrival_ns, input.snapshot_arrival_ns);
    EXPECT_EQ(scene.slice.origin.x, input.slice.origin.x);
    EXPECT_EQ(scene.slice.origin.y, input.slice.origin.y);
    EXPECT_EQ(scene.slice.origin.z, input.slice.origin.z);
    EXPECT_EQ(scene.slice.direction.y, input.slice.direction.y);
    EXPECT_EQ(scene.app_mode, input.app_mode);
    EXPECT_EQ(scene.view_mode, input.view_mode);
    EXPECT_EQ(scene.fly_active, input.fly_active);
    EXPECT_EQ(scene.debug_overlay, input.debug_overlay);
    EXPECT_DOUBLE_EQ(scene.look_heading_yaw, input.look_heading_yaw);
    EXPECT_DOUBLE_EQ(scene.look_view_pitch, input.look_view_pitch);
    EXPECT_EQ(scene.follow_active, input.follow_active);
    EXPECT_EQ(scene.follow_first_person, input.follow_first_person);
    EXPECT_FLOAT_EQ(scene.mouse_x, input.mouse_x);
    EXPECT_FLOAT_EQ(scene.mouse_y, input.mouse_y);
}

// aim_clamp is copied through like the other camera fields (buildFrameScene's \brief,
// FrameSceneInput::aim_clamp), whatever the blend fractions.
TEST(BuildFrameSceneTest, AnAimClampIsCopiedThroughWhateverTheBlendFractions) {
    Slice plane;
    plane.origin = Vec3d{1500.0, -2500.0, 300.0};
    plane.direction =
        Vec3d{std::cos(std::numbers::pi / 6.0), std::sin(std::numbers::pi / 6.0), 0.0};
    for (double const frac : {0.0, 0.37, 1.0}) {
        FrameSceneInput input;
        input.aim_clamp = plane;
        input.agent_frac = frac;
        input.pose_frac = 1.0 - frac;

        FrameScene const scene = buildFrameScene(input, ColorPalette{});

        ASSERT_TRUE(scene.aim_clamp.has_value()) << "frac " << frac;
        EXPECT_EQ(scene.aim_clamp->origin.x, plane.origin.x);
        EXPECT_EQ(scene.aim_clamp->origin.y, plane.origin.y);
        EXPECT_EQ(scene.aim_clamp->origin.z, plane.origin.z);
        EXPECT_EQ(scene.aim_clamp->direction.x, plane.direction.x);
        EXPECT_EQ(scene.aim_clamp->direction.y, plane.direction.y);
        EXPECT_EQ(scene.aim_clamp->direction.z, plane.direction.z);
    }
}

TEST(BuildFrameSceneTest, NoAimClampGivesNone) {
    for (double const frac : {0.0, 0.5, 1.0}) {
        FrameSceneInput input;
        input.agent_frac = frac;
        input.pose_frac = frac;
        EXPECT_FALSE(buildFrameScene(input, ColorPalette{}).aim_clamp.has_value()) << frac;
    }
}

// fov_target_deg/fov_transition_ms are copied straight through
// like the other camera fields; a caller that never sets them (their own
// defaults) gets the FrameScene defaults 90 / 0.
TEST(BuildFrameSceneTest, FovTargetAndTransitionAreCopiedThrough) {
    FrameSceneInput input;
    input.fov_target_deg = 45.0;
    input.fov_transition_ms = 250.0;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_DOUBLE_EQ(scene.fov_target_deg, 45.0);
    EXPECT_DOUBLE_EQ(scene.fov_transition_ms, 250.0);
}

TEST(BuildFrameSceneTest, FovFieldsDefaultToNinetyDegreesAndAnInstantSnap) {
    FrameScene const scene = buildFrameScene(FrameSceneInput{}, ColorPalette{});

    EXPECT_DOUBLE_EQ(scene.fov_target_deg, 90.0);
    EXPECT_DOUBLE_EQ(scene.fov_transition_ms, 0.0);
}

// The ego's position is sub-tick blended by agent_frac via the same
// lerpPoint the doc names; non-position fields ride along unchanged.
TEST(BuildFrameSceneTest, EgoPositionIsSubTickBlendedByAgentFrac) {
    Vec3Point<ExactLength> const prev{0 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const now{1000 * mm, 0 * mm, 0 * mm};

    FrameSceneInput input;
    input.ego_has_body = true;
    input.ego = makeState(5, prev, now);
    input.agent_frac = 0.25;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});
    Vec3Point<ExactLength> const expected = lerpPoint(prev, now, 0.25);

    EXPECT_TRUE(scene.ego_has_body);
    EXPECT_EQ(scene.ego.spawn.agent_id, 5u);
    EXPECT_EQ(scene.ego.live.vitals.energy, 777);
    EXPECT_QUANTITY_EQ(expected.x, scene.ego.live.body.position.x);
    EXPECT_QUANTITY_EQ(expected.y, scene.ego.live.body.position.y);
    EXPECT_QUANTITY_EQ(expected.z, scene.ego.live.body.position.z);
}

// agent_frac's own default (1.0) is documented as "keeps position as-is
// instead of lerping toward a stale prev_position" -- the no-blend case a
// wall-clock-free caller like scene_viewer relies on.
TEST(BuildFrameSceneTest, DefaultAgentFracLeavesPositionAtTheLiveValue) {
    Vec3Point<ExactLength> const prev{0 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const now{1000 * mm, 500 * mm, -250 * mm};

    FrameSceneInput input;
    input.ego_has_body = true;
    input.ego = makeState(5, prev, now);

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_QUANTITY_EQ(now.x, scene.ego.live.body.position.x);
    EXPECT_QUANTITY_EQ(now.y, scene.ego.live.body.position.y);
    EXPECT_QUANTITY_EQ(now.z, scene.ego.live.body.position.z);
}

PlayerState egoWithHook(GrapplePhase phase) {
    Vec3Point<ExactLength> const at{0 * mm, 0 * mm, 0 * mm};
    PlayerState state = makeState(5, at, at);
    state.live.grapple.phase = phase;
    state.live.grapple.anchor = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 2000 * mm};
    state.live.grapple.hook_velocity =
        Vec3<ExactSpeed>{80'000 * mm / s, 0 * mm / s, -1000 * mm / s};
    return state;
}

TEST(BuildFrameSceneTest, AFlyingHookIsDrawnBackAlongItsVelocityBeforeTheTickEnds) {
    FrameSceneInput input;
    input.ego_has_body = true;
    input.ego = egoWithHook(GrapplePhase::k_flying);
    input.agent_frac = 0.25;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    AgentGrapple const& hook = input.ego.live.grapple;
    double const back_s = (0.25 - 1.0) * k_physics_tick.numerical_value_in(s);
    Length const expected_x = Length{hook.anchor.x} + Speed{hook.hook_velocity.x} * (back_s * s);
    Length const expected_z = Length{hook.anchor.z} + Speed{hook.hook_velocity.z} * (back_s * s);
    EXPECT_QUANTITY_NEAR(expected_x, Length{scene.ego.live.grapple.anchor.x}, 0.6 * mm);
    EXPECT_QUANTITY_NEAR(expected_z, Length{scene.ego.live.grapple.anchor.z}, 0.6 * mm);
}

TEST(BuildFrameSceneTest, AFlyingHookIsUnchangedAtTheEndOfTheTick) {
    FrameSceneInput input;
    input.ego_has_body = true;
    input.ego = egoWithHook(GrapplePhase::k_flying);
    input.agent_frac = 1.0;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_QUANTITY_EQ(input.ego.live.grapple.anchor.x, scene.ego.live.grapple.anchor.x);
    EXPECT_QUANTITY_EQ(input.ego.live.grapple.anchor.z, scene.ego.live.grapple.anchor.z);
}

TEST(BuildFrameSceneTest, AnAttachedAnchorIsNotMovedByTheBlend) {
    FrameSceneInput input;
    input.ego_has_body = true;
    input.ego = egoWithHook(GrapplePhase::k_attached);
    input.agent_frac = 0.25;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_QUANTITY_EQ(input.ego.live.grapple.anchor.x, scene.ego.live.grapple.anchor.x);
}

// The spectator follow target is blended exactly like the ego.
TEST(BuildFrameSceneTest, FollowStateIsBlendedLikeTheEgo) {
    Vec3Point<ExactLength> const prev{0 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const now{2000 * mm, 0 * mm, 0 * mm};

    FrameSceneInput input;
    input.follow_active = true;
    input.follow_state = makeState(9, prev, now);
    input.agent_frac = 0.5;

    FrameScene const scene = buildFrameScene(input, ColorPalette{});
    Vec3Point<ExactLength> const expected = lerpPoint(prev, now, 0.5);

    EXPECT_QUANTITY_EQ(expected.x, scene.follow_state.live.body.position.x);
}

// Every bot in input.bots survives to a RenderAgent, each blended by
// agent_frac like the ego -- matched by agent_id (order is not part of the
// documented contract).
TEST(BuildFrameSceneTest, EveryBotIsPresentAndBlended) {
    FrameSceneInput input;
    input.agent_frac = 0.5;
    input.bots.push_back(makeState(101, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm},
                                   Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm}));
    input.bots.push_back(makeState(102, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm},
                                   Vec3Point<ExactLength>{0 * mm, 2000 * mm, 0 * mm}));

    FrameScene const scene = buildFrameScene(input, ColorPalette{});
    ASSERT_EQ(scene.agents.size(), 2u);

    auto const find = [&](std::uint64_t id) -> RenderAgent const& {
        for (RenderAgent const& agent : scene.agents) {
            if (agent.state.spawn.agent_id == id) return agent;
        }
        ADD_FAILURE() << "no agent with id " << id;
        return scene.agents.front();
    };

    EXPECT_QUANTITY_EQ(500 * mm, find(101).state.live.body.position.x);
    EXPECT_QUANTITY_EQ(1000 * mm, find(102).state.live.body.position.y);
}

// A bot whose agent_id has a roster entry is drawn under that entry's name
// (per \brief: "a matching tag's name/colors").
TEST(BuildFrameSceneTest, MatchedRosterTagSuppliesTheName) {
    FrameSceneInput input;
    input.bots.push_back(makeState(42, {}, {}, suit::SuitType::k_medium));
    AgentIdentity tag;
    tag.agent_id = 42;
    tag.name = "Nova";
    input.roster.push_back(tag);

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.agents.size(), 1u);
    EXPECT_EQ(scene.agents[0].name, "Nova");
}

// A bot with no roster entry falls back to the same bot_<suit> name the
// table (botDisplayName) reports for every machine, unprompted.
TEST(BuildFrameSceneTest, UnmatchedBotGetsTheTableDefaultName) {
    FrameSceneInput input;
    input.bots.push_back(makeState(99, {}, {}, suit::SuitType::k_heavy));

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.agents.size(), 1u);
    EXPECT_EQ(scene.agents[0].name, std::string(botDisplayName(suit::SuitType::k_heavy)));
}

// input.roster may be entirely empty (a scene with no other players) --
// this must not crash and must still fall back to the table default.
TEST(BuildFrameSceneTest, EmptyRosterIsAcceptedForAnUnmatchedBot) {
    FrameSceneInput input;
    input.bots.push_back(makeState(7, {}, {}, suit::SuitType::k_light));
    input.roster.clear();

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.agents.size(), 1u);
    EXPECT_EQ(scene.agents[0].name, std::string(botDisplayName(suit::SuitType::k_light)));
}

// -- genders: buildFrameScene's "Genders" sentence ---------------------------------------------

TEST(BuildFrameSceneTest, EgoGenderIsTheInputsForBothGenders) {
    FrameSceneInput input;
    EXPECT_EQ(buildFrameScene(input, ColorPalette{}).ego_gender, Gender::k_male);
    input.ego_gender = Gender::k_female;
    EXPECT_EQ(buildFrameScene(input, ColorPalette{}).ego_gender, Gender::k_female);
    input.ego_gender = Gender::k_male;
    EXPECT_EQ(buildFrameScene(input, ColorPalette{}).ego_gender, Gender::k_male);
}

bool sameColors(RenderAgentColors const& a, RenderAgentColors const& b) {
    auto const same = [](RenderColor x, RenderColor y) {
        return x.r == y.r && x.g == y.g && x.b == y.b && x.a == y.a;
    };
    return same(a.team, b.team) && same(a.player, b.player) && same(a.effect, b.effect);
}

AgentIdentity genderedTag(std::uint64_t id, Gender gender) {
    AgentIdentity tag;
    tag.agent_id = id;
    tag.name = "Tagged";
    tag.body_color = Color{10, 20, 30, 255};
    tag.effect_color = Color{40, 50, 60, 255};
    tag.gender = gender;
    return tag;
}

TEST(BuildFrameSceneTest, ARosterTagsGenderWinsOverTheParityRuleInBothDirections) {
    FrameSceneInput input;
    // Id 4 is even (botGender says male), id 9 odd (botGender says female).
    input.bots.push_back(makeState(4, {}, {}));
    input.bots.push_back(makeState(9, {}, {}));
    input.roster.push_back(genderedTag(4, Gender::k_female));
    input.roster.push_back(genderedTag(9, Gender::k_male));

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.agents.size(), 2u);
    EXPECT_EQ(scene.agents[0].gender, Gender::k_female);
    EXPECT_EQ(scene.agents[1].gender, Gender::k_male);
}

TEST(BuildFrameSceneTest, AnUntaggedAgentGetsBotGenderOfItsId) {
    FrameSceneInput input;
    input.bots.push_back(makeState(6, {}, {}));
    input.bots.push_back(makeState(11, {}, {}));

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.agents.size(), 2u);
    EXPECT_EQ(scene.agents[0].gender, botGender(6));
    EXPECT_EQ(scene.agents[1].gender, botGender(11));
}

TEST(BuildFrameSceneTest, GenderChangesNoNameOrColour) {
    FrameSceneInput male;
    male.bots.push_back(makeState(3, {}, {}, suit::SuitType::k_medium));
    male.bots.push_back(makeState(8, {}, {}, suit::SuitType::k_heavy));
    male.roster.push_back(genderedTag(3, Gender::k_male));
    male.roster.push_back(genderedTag(8, Gender::k_male));
    FrameSceneInput female = male;
    for (AgentIdentity& tag : female.roster) tag.gender = Gender::k_female;
    female.ego_gender = Gender::k_female;

    FrameScene const a = buildFrameScene(male, ColorPalette{});
    FrameScene const b = buildFrameScene(female, ColorPalette{});

    ASSERT_EQ(a.agents.size(), 2u);
    ASSERT_EQ(b.agents.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        EXPECT_NE(a.agents[i].gender, b.agents[i].gender);
        EXPECT_EQ(a.agents[i].name, b.agents[i].name);
        EXPECT_TRUE(sameColors(a.agents[i].colors, b.agents[i].colors));
    }
    EXPECT_TRUE(sameColors(a.ego_colors, b.ego_colors));
}

// Projectiles/explosions are named explicitly as NOT part of the
// ego/follow/bots blend set -- they pass through even while agent_frac
// would otherwise move a position.
TEST(BuildFrameSceneTest, ProjectilesAndExplosionsPassThroughUnblended) {
    FrameSceneInput input;
    input.agent_frac = 0.5;

    ProjectileState projectile;
    projectile.spawn.id = 7;
    projectile.live.position = Vec3Point<ExactLength>{500 * mm, 0 * mm, 0 * mm};
    input.projectiles.push_back(projectile);

    Explosion explosion;
    explosion.position = Vec3Point<ExactLength>{300 * mm, 0 * mm, 0 * mm};
    input.explosions.push_back(explosion);

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.projectiles.size(), 1u);
    EXPECT_EQ(scene.projectiles[0].spawn.id, 7u);
    EXPECT_QUANTITY_EQ(500 * mm, scene.projectiles[0].live.position.x);

    ASSERT_EQ(scene.explosions.size(), 1u);
    EXPECT_QUANTITY_EQ(300 * mm, scene.explosions[0].position.x);
}

// Flags (the sim's own, rides every snapshot) are copied straight through like
// deployables/projectiles/explosions -- not part of the ego/follow/bots sub-tick blend set; a
// stand whose flag is in the world is kept, the others are dropped.
TEST(BuildFrameSceneTest, FlagsPassThroughUnblendedAndStandsFollowTheirFlags) {
    FrameSceneInput input;
    input.agent_frac = 0.5;

    FlagState flag;
    flag.spawn.team_id = 2;
    flag.spawn.stand = Vec3Point<ExactLength>{1234 * mm, 0 * mm, 0 * mm};
    flag.live.phase = FlagPhase::k_dropped;
    flag.live.position = Vec3Point<ExactLength>{700 * mm, 0 * mm, 0 * mm};
    input.flags.push_back(flag);

    MapObjective stand;
    stand.kind = ObjectiveKind::k_flag_stand;
    stand.team_id = 2;
    stand.x_mm = 1234.0;
    input.flag_stands.push_back(stand);
    MapObjective flagless = stand;
    flagless.team_id = 1;
    input.flag_stands.push_back(flagless);

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.flags.size(), 1u);
    EXPECT_EQ(scene.flags[0].spawn.team_id, 2);
    EXPECT_EQ(scene.flags[0].live.phase, FlagPhase::k_dropped);
    EXPECT_QUANTITY_EQ(700 * mm, scene.flags[0].live.position.x);

    ASSERT_EQ(scene.flag_stands.size(), 1u);
    EXPECT_EQ(scene.flag_stands[0].team_id, 2);
    EXPECT_DOUBLE_EQ(scene.flag_stands[0].x_mm, 1234.0);
}

MapObjective standAt(std::uint8_t team, double x_mm, double y_mm, double z_mm) {
    MapObjective o;
    o.kind = ObjectiveKind::k_flag_stand;
    o.team_id = team;
    o.x_mm = x_mm;
    o.y_mm = y_mm;
    o.z_mm = z_mm;
    return o;
}

FlagState flagAt(std::uint8_t team, std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm,
                 FlagPhase phase) {
    FlagState f;
    f.spawn.team_id = team;
    f.spawn.stand = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
    f.live.phase = phase;
    f.live.position = Vec3Point<ExactLength>{(x_mm + 5000) * mm, y_mm * mm, z_mm * mm};
    return f;
}

TEST(StandsWithFlagsTest, AMatchingFlagKeepsItsStandWhateverItsPhase) {
    std::vector<MapObjective> const stands = {standAt(0, 1000.0, -2000.0, 3000.0)};
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_carried, FlagPhase::k_dropped}) {
        SCOPED_TRACE(static_cast<int>(phase));
        std::vector<MapObjective> const kept =
            standsWithFlags(stands, {flagAt(0, 1000, -2000, 3000, phase)});
        ASSERT_EQ(kept.size(), 1u);
        EXPECT_EQ(kept[0].team_id, 0);
        EXPECT_DOUBLE_EQ(kept[0].x_mm, 1000.0);
    }
}

TEST(StandsWithFlagsTest, AFlagOfAnotherTeamAtTheSameSpotDropsTheStand) {
    std::vector<MapObjective> const stands = {standAt(0, 1000.0, -2000.0, 3000.0)};
    EXPECT_TRUE(standsWithFlags(stands, {flagAt(1, 1000, -2000, 3000, FlagPhase::k_home)}).empty());
}

TEST(StandsWithFlagsTest, AFlagOneMillimetreOffDropsTheStand) {
    std::vector<MapObjective> const stands = {standAt(0, 1000.0, -2000.0, 3000.0)};
    EXPECT_TRUE(standsWithFlags(stands, {flagAt(0, 1001, -2000, 3000, FlagPhase::k_home)}).empty());
    EXPECT_TRUE(standsWithFlags(stands, {flagAt(0, 1000, -2001, 3000, FlagPhase::k_home)}).empty());
    EXPECT_TRUE(standsWithFlags(stands, {flagAt(0, 1000, -2000, 2999, FlagPhase::k_home)}).empty());
}

TEST(StandsWithFlagsTest, AFractionalStandMatchesTheFlagAtItsRoundedPosition) {
    std::vector<MapObjective> const stands = {standAt(2, 1000.4, -1999.6, 2999.7)};
    std::vector<MapObjective> const kept =
        standsWithFlags(stands, {flagAt(2, 1000, -2000, 3000, FlagPhase::k_home)});
    ASSERT_EQ(kept.size(), 1u);
    EXPECT_DOUBLE_EQ(kept[0].x_mm, 1000.4);
}

TEST(StandsWithFlagsTest, NoFlagsKeepsNoStands) {
    std::vector<MapObjective> const stands = {standAt(1, 0.0, 0.0, 0.0),
                                              standAt(2, 10.0, 0.0, 0.0)};
    EXPECT_TRUE(standsWithFlags(stands, {}).empty());
}

TEST(StandsWithFlagsTest, KeptStandsKeepTheirInputOrder) {
    std::vector<MapObjective> const stands = {
        standAt(2, 4000.0, 0.0, 0.0), standAt(0, 0.0, 0.0, 0.0), standAt(1, -4000.0, 0.0, 0.0)};
    // Flags listed in the opposite order; the team-0 stand has none.
    std::vector<FlagState> const flags = {flagAt(1, -4000, 0, 0, FlagPhase::k_home),
                                          flagAt(2, 4000, 0, 0, FlagPhase::k_home)};
    std::vector<MapObjective> const kept = standsWithFlags(stands, flags);
    ASSERT_EQ(kept.size(), 2u);
    EXPECT_EQ(kept[0].team_id, 2);
    EXPECT_EQ(kept[1].team_id, 1);
}

// The HUD/overlay-only fields FrameSceneInput has no field for (spawn
// markers, hit marker, scoreboard, match HUD, spawn zones) are left
// default-constructed, per buildFrameScene's \brief. course_markers
// is main.cpp-owned the same way spawn_markers
// is -- buildFrameScene never touches it either.
TEST(BuildFrameSceneTest, UnlistedHudFieldsAreDefaultConstructed) {
    FrameScene const scene = buildFrameScene(FrameSceneInput{}, ColorPalette{});

    EXPECT_TRUE(scene.spawn_markers.empty());
    EXPECT_FALSE(scene.have_live_pick);
    EXPECT_FALSE(scene.show_spawn_zones);
    EXPECT_FALSE(scene.show_hit_marker);
    EXPECT_FALSE(scene.show_scoreboard);
    EXPECT_TRUE(scene.scoreboard.empty());
    EXPECT_FALSE(scene.match.show);
    EXPECT_TRUE(scene.course_markers.empty());
}

// The ended rounds and the round epoch ride through unchanged.
TEST(BuildFrameSceneTest, EndedRoundsAndRoundEpochAreCopiedThrough) {
    FrameSceneInput input;
    EndedRound r;
    r.id = 77;
    r.end_tick = tickFromNanos(3 * k_physics_tick_ns);
    input.ended_rounds = {r};
    input.round_epoch = 5;
    FrameScene const scene = buildFrameScene(input, ColorPalette{});
    ASSERT_EQ(scene.ended_rounds.size(), 1u);
    EXPECT_EQ(scene.ended_rounds[0].id, 77u);
    EXPECT_EQ(scene.ended_rounds[0].end_tick, r.end_tick);
    EXPECT_EQ(scene.round_epoch, 5u);
}

// Tick_wall_ns is copied straight through; its default is the sim tick.
TEST(BuildFrameSceneTest, TickWallNsIsCopiedThroughAndDefaultsToTheSimTick) {
    FrameSceneInput input;
    input.tick_wall_ns = 2 * k_physics_tick_ns;
    EXPECT_EQ(buildFrameScene(input, ColorPalette{}).tick_wall_ns, 2 * k_physics_tick_ns);
    EXPECT_EQ(buildFrameScene(FrameSceneInput{}, ColorPalette{}).tick_wall_ns, k_physics_tick_ns);
}

// Every agent with a running timer of each kind, so subTickPoseState has something to change.
PlayerState makeTimedState(std::uint64_t agent_id) {
    PlayerState state = makeState(agent_id, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm},
                                  Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm});
    NanosecondI64 const running = 3 * k_physics_tick_ns * ns;
    state.live.arm.charge_ns = running;
    state.live.arm.cooldown_remaining = running;
    state.live.melee.cooldown_remaining = running;
    state.live.slots.cooldown_remaining[1] = running;
    state.live.slots.magazine_reload_remaining[2] = running;
    return state;
}

FrameSceneInput timedInput(double pose_frac) {
    FrameSceneInput input;
    input.snapshot_ns = 500 * k_physics_tick_ns;
    input.agent_frac = 0.5;
    input.pose_frac = pose_frac;
    input.ego_has_body = true;
    input.ego = makeTimedState(1);
    input.follow_active = true;
    input.follow_state = makeTimedState(2);
    input.bots.push_back(makeTimedState(3));
    return input;
}

void expectTimersEqual(PlayerState const& expected, PlayerState const& actual) {
    EXPECT_QUANTITY_EQ(expected.live.arm.charge_ns, actual.live.arm.charge_ns);
    EXPECT_QUANTITY_EQ(expected.live.arm.cooldown_remaining, actual.live.arm.cooldown_remaining);
    EXPECT_QUANTITY_EQ(expected.live.melee.cooldown_remaining,
                       actual.live.melee.cooldown_remaining);
    for (std::size_t i = 0; i < expected.live.slots.cooldown_remaining.size(); ++i) {
        EXPECT_QUANTITY_EQ(expected.live.slots.cooldown_remaining[i],
                           actual.live.slots.cooldown_remaining[i]);
        EXPECT_QUANTITY_EQ(expected.live.slots.magazine_reload_remaining[i],
                           actual.live.slots.magazine_reload_remaining[i]);
    }
}

// pose_frac = 0 draws the exact tick: pose_ns is the snapshot time and every agent carries its
// input timers, only its position blended.
TEST(BuildFrameSceneTest, ZeroPoseFracDrawsAtTheSnapshotWithTheInputTimers) {
    FrameSceneInput const input = timedInput(0.0);
    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_EQ(scene.pose_ns, input.snapshot_ns);
    expectTimersEqual(input.ego, scene.ego);
    expectTimersEqual(input.follow_state, scene.follow_state);
    ASSERT_EQ(scene.agents.size(), 1u);
    expectTimersEqual(input.bots[0], scene.agents[0].state);
    Vec3Point<ExactLength> const blended =
        lerpPoint(input.ego.live.body.prev_position, input.ego.live.body.position, 0.5);
    EXPECT_QUANTITY_EQ(blended.x, scene.ego.live.body.position.x);
}

// pose_frac = 0.5 draws half a sim tick ahead and advances every agent's timers by that much.
TEST(BuildFrameSceneTest, HalfPoseFracAdvancesPoseNsAndEveryAgentsTimersByHalfATick) {
    FrameSceneInput const input = timedInput(0.5);
    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    EXPECT_EQ(scene.pose_ns, input.snapshot_ns + k_physics_tick_ns / 2);
    NanosecondI64 const ahead = (scene.pose_ns - input.snapshot_ns) * ns;
    expectTimersEqual(subTickPoseState(input.ego, ahead), scene.ego);
    expectTimersEqual(subTickPoseState(input.follow_state, ahead), scene.follow_state);
    ASSERT_EQ(scene.agents.size(), 1u);
    expectTimersEqual(subTickPoseState(input.bots[0], ahead), scene.agents[0].state);
}

// pose_ns counts sim time, not wall time: a slowed tick_wall_ns does not stretch it.
TEST(BuildFrameSceneTest, PoseNsIsIndependentOfTickWallNs) {
    FrameSceneInput input = timedInput(0.5);
    FrameScene const normal = buildFrameScene(input, ColorPalette{});
    input.tick_wall_ns = 20 * k_physics_tick_ns;
    EXPECT_EQ(buildFrameScene(input, ColorPalette{}).pose_ns, normal.pose_ns);
}

// The position blend carries a set aim_target along rigidly, for the ego,
// the follow target and every bot, at every agent_frac.
TEST(BuildFrameSceneTest, TheBlendKeepsAimTargetMinusPositionAtTheTicksValue) {
    Vec3Point<ExactLength> const prev{0 * mm, 0 * mm, 0 * mm};
    Vec3Point<ExactLength> const now{1001 * mm, -333 * mm, 77 * mm};
    PlayerState aiming = makeState(0, prev, now);
    aiming.live.look.aim_target = Vec3Point<ExactLength>{900 * mm, -2500 * mm, -1200 * mm};
    Vec3<ExactLength> const offset = *aiming.live.look.aim_target - aiming.live.body.position;

    for (double const frac : {0.0, 0.5, 1.0}) {
        FrameSceneInput input;
        input.agent_frac = frac;
        input.ego_has_body = true;
        input.ego = aiming;
        input.follow_active = true;
        input.follow_state = aiming;
        input.bots.push_back(aiming);
        FrameScene const scene = buildFrameScene(input, ColorPalette{});
        ASSERT_EQ(scene.agents.size(), 1u);
        for (PlayerState const* s : {&scene.ego, &scene.follow_state, &scene.agents[0].state}) {
            SCOPED_TRACE(frac);
            ASSERT_TRUE(s->live.look.aim_target.has_value());
            Vec3<ExactLength> const got = *s->live.look.aim_target - s->live.body.position;
            EXPECT_QUANTITY_EQ(offset.x, got.x);
            EXPECT_QUANTITY_EQ(offset.y, got.y);
            EXPECT_QUANTITY_EQ(offset.z, got.z);
        }
    }
}

TEST(BuildFrameSceneTest, AnUnsetAimTargetStaysUnsetThroughTheBlend) {
    FrameSceneInput input;
    input.agent_frac = 0.5;
    input.ego_has_body = true;
    input.ego = makeState(1, Vec3Point<ExactLength>{0 * mm, 0 * mm, 0 * mm},
                          Vec3Point<ExactLength>{1000 * mm, 0 * mm, 0 * mm});
    input.follow_active = true;
    input.follow_state = input.ego;
    input.bots.push_back(input.ego);
    FrameScene const scene = buildFrameScene(input, ColorPalette{});
    EXPECT_FALSE(scene.ego.live.look.aim_target.has_value());
    EXPECT_FALSE(scene.follow_state.live.look.aim_target.has_value());
    ASSERT_EQ(scene.agents.size(), 1u);
    EXPECT_FALSE(scene.agents[0].state.live.look.aim_target.has_value());
}

// A withheld agent is blended and posed exactly as the same agent in `bots`, and is not drawn.
TEST(BuildFrameSceneTest, AWithheldAgentIsPosedLikeABotButIsNotAmongTheAgents) {
    PlayerState hidden = makeTimedState(7);
    hidden.live.look.aim_target = Vec3Point<ExactLength>{900 * mm, -2500 * mm, -1200 * mm};
    hidden.live.grapple = egoWithHook(GrapplePhase::k_flying).live.grapple;
    FrameSceneInput as_bot = timedInput(0.5);
    as_bot.bots = {hidden};
    FrameSceneInput as_withheld = timedInput(0.5);
    as_withheld.withheld_agents = {hidden};

    FrameScene const drawn = buildFrameScene(as_bot, ColorPalette{});
    FrameScene const scene = buildFrameScene(as_withheld, ColorPalette{});

    ASSERT_EQ(scene.agents.size(), 1u);
    EXPECT_NE(scene.agents[0].state.spawn.agent_id, 7u);
    EXPECT_TRUE(drawn.withheld_agents.empty());
    ASSERT_EQ(scene.withheld_agents.size(), 1u);
    ASSERT_EQ(drawn.agents.size(), 1u);
    PlayerState const& want = drawn.agents[0].state;
    PlayerState const& got = scene.withheld_agents[0];
    EXPECT_EQ(got.spawn.agent_id, 7u);
    ASSERT_NE(want.live.body.position.x, hidden.live.body.position.x) << "fixture: blended";
    EXPECT_QUANTITY_EQ(want.live.body.position.x, got.live.body.position.x);
    EXPECT_QUANTITY_EQ(want.live.body.position.y, got.live.body.position.y);
    EXPECT_QUANTITY_EQ(want.live.body.position.z, got.live.body.position.z);
    ASSERT_TRUE(got.live.look.aim_target.has_value());
    EXPECT_QUANTITY_EQ(want.live.look.aim_target->x, got.live.look.aim_target->x);
    EXPECT_QUANTITY_EQ(want.live.grapple.anchor.x, got.live.grapple.anchor.x);
    expectTimersEqual(want, got);
}

TEST(BuildFrameSceneTest, WithheldDeployableIdsAreCopiedThroughAndDefaultToNone) {
    FrameSceneInput input;
    EXPECT_TRUE(buildFrameScene(input, ColorPalette{}).withheld_deployables.empty());
    input.withheld_deployables = {12, 4};
    EXPECT_EQ(buildFrameScene(input, ColorPalette{}).withheld_deployables,
              input.withheld_deployables);
}

// -- Colour smoke: a viewer on team 1 (own human ego), an enemy human and an enemy bot on team 2,
// under each scheme, checked against the relations buildFrameScene's and resolveAgentColors' docs
// promise (never the canonical hex values).

constexpr std::uint64_t k_ego_id = 1;
constexpr std::uint64_t k_enemy_human_id = 2;
constexpr std::uint64_t k_enemy_bot_id = 3;
constexpr Color k_ego_player{200, 10, 10, 255};
constexpr Color k_ego_effect{10, 200, 10, 255};
constexpr Color k_enemy_player{10, 10, 200, 255};
constexpr Color k_enemy_effect{200, 200, 10, 255};
constexpr Color k_enemy_mix{255, 0, 255, 255};

bool sameRender(RenderColor a, Color b) {
    RenderColor const e = renderColorOf(b);
    return a.r == e.r && a.g == e.g && a.b == e.b && a.a == e.a;
}

bool sameRenderColor(RenderColor a, RenderColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

bool sameRoles(RenderAgentColors const& a, RenderAgentColors const& b) {
    return sameRenderColor(a.team, b.team) && sameRenderColor(a.player, b.player) &&
           sameRenderColor(a.effect, b.effect);
}

bool renderBetween(float v, std::uint8_t a, std::uint8_t b) {
    float const lo = static_cast<float>(std::min(a, b)) / 255.0f;
    float const hi = static_cast<float>(std::max(a, b)) / 255.0f;
    return v >= lo && v <= hi;
}

FrameSceneInput threeAgentInput() {
    FrameSceneInput input;
    input.ego_has_body = true;
    input.ego = makeState(k_ego_id, {}, {});
    input.ego.spawn.team_id = 1;
    input.ego_player = k_ego_player;
    input.ego_effect = k_ego_effect;
    PlayerState enemy_human = makeState(k_enemy_human_id, {}, {});
    enemy_human.spawn.team_id = 2;
    PlayerState enemy_bot = makeState(k_enemy_bot_id, {}, {});
    enemy_bot.spawn.team_id = 2;
    input.bots = {enemy_human, enemy_bot};
    AgentIdentity tag;
    tag.agent_id = k_enemy_human_id;
    tag.name = "Rival";
    tag.body_color = k_enemy_player;
    tag.effect_color = k_enemy_effect;
    input.roster.push_back(tag);
    return input;
}

struct ThreeAgents {
    RenderAgentColors ego;
    RenderAgentColors enemy_human;
    RenderAgentColors enemy_bot;
};

ThreeAgents sceneColours(ColorSettings const& settings) {
    FrameScene const scene =
        buildFrameScene(threeAgentInput(), buildColorPalette(settings, ColorViewer{k_ego_id, 1}));
    ThreeAgents out{scene.ego_colors, {}, {}};
    bool human = false;
    bool bot = false;
    for (RenderAgent const& a : scene.agents) {
        if (a.state.spawn.agent_id == k_enemy_human_id) {
            out.enemy_human = a.colors;
            human = true;
        }
        if (a.state.spawn.agent_id == k_enemy_bot_id) {
            out.enemy_bot = a.colors;
            bot = true;
        }
    }
    EXPECT_TRUE(human && bot);
    return out;
}

ColorSettings schemeOnly(ColorScheme scheme) {
    ColorSettings s;
    s.scheme = scheme;
    return s;
}

TEST(FrameSceneColorSmokeTest, DefaultDrawsConfiguredColoursAndBotsTheirTeamsCanon) {
    ThreeAgents const c = sceneColours(schemeOnly(ColorScheme::k_default));
    TeamColors const one = canonicalTeamColors(1);
    TeamColors const two = canonicalTeamColors(2);
    EXPECT_TRUE(sameRender(c.ego.player, k_ego_player));
    EXPECT_TRUE(sameRender(c.ego.effect, k_ego_effect));
    EXPECT_TRUE(sameRender(c.ego.team, one.team));
    EXPECT_TRUE(sameRender(c.enemy_human.player, k_enemy_player));
    EXPECT_TRUE(sameRender(c.enemy_human.effect, k_enemy_effect));
    EXPECT_TRUE(sameRender(c.enemy_human.team, two.team));
    EXPECT_TRUE(sameRender(c.enemy_bot.player, two.player));
    EXPECT_TRUE(sameRender(c.enemy_bot.effect, two.effect));
    EXPECT_TRUE(sameRender(c.enemy_bot.team, two.team));
}

TEST(FrameSceneColorSmokeTest, CanonicalDrawsTeamEffectsAndPlayersBetweenCanonAndOwn) {
    ThreeAgents const c = sceneColours(schemeOnly(ColorScheme::k_canonical));
    TeamColors const one = canonicalTeamColors(1);
    TeamColors const two = canonicalTeamColors(2);
    EXPECT_TRUE(sameRender(c.ego.effect, one.effect));
    EXPECT_TRUE(sameRender(c.ego.team, one.team));
    EXPECT_TRUE(renderBetween(c.ego.player.r, one.player.r, k_ego_player.r));
    EXPECT_TRUE(renderBetween(c.ego.player.g, one.player.g, k_ego_player.g));
    EXPECT_TRUE(renderBetween(c.ego.player.b, one.player.b, k_ego_player.b));
    EXPECT_TRUE(sameRender(c.enemy_human.effect, two.effect));
    EXPECT_TRUE(sameRender(c.enemy_human.team, two.team));
    EXPECT_TRUE(renderBetween(c.enemy_human.player.r, two.player.r, k_enemy_player.r));
    EXPECT_TRUE(renderBetween(c.enemy_human.player.g, two.player.g, k_enemy_player.g));
    EXPECT_TRUE(renderBetween(c.enemy_human.player.b, two.player.b, k_enemy_player.b));
    EXPECT_TRUE(sameRender(c.enemy_bot.player, two.player));
    EXPECT_TRUE(sameRender(c.enemy_bot.effect, two.effect));
    EXPECT_TRUE(sameRender(c.enemy_bot.team, two.team));
}

TEST(FrameSceneColorSmokeTest, OverrideAtZeroPercentDrawsLikeCanonical) {
    ThreeAgents const o = sceneColours(schemeOnly(ColorScheme::k_override));
    ThreeAgents const k = sceneColours(schemeOnly(ColorScheme::k_canonical));
    EXPECT_TRUE(sameRoles(o.ego, k.ego));
    EXPECT_TRUE(sameRoles(o.enemy_human, k.enemy_human));
    EXPECT_TRUE(sameRoles(o.enemy_bot, k.enemy_bot));
}

TEST(FrameSceneColorSmokeTest, FullEnemyEffectOverridePaintsOnlyTheTwoEnemies) {
    ColorSettings s = schemeOnly(ColorScheme::k_override);
    s.enemy.effect = ColorOverride{k_enemy_mix, 100};
    ThreeAgents const o = sceneColours(s);
    ThreeAgents const k = sceneColours(schemeOnly(ColorScheme::k_canonical));
    EXPECT_TRUE(sameRender(o.enemy_human.effect, k_enemy_mix));
    EXPECT_TRUE(sameRender(o.enemy_bot.effect, k_enemy_mix));
    EXPECT_TRUE(sameRoles(o.ego, k.ego));
    EXPECT_TRUE(sameRenderColor(o.enemy_human.player, k.enemy_human.player));
    EXPECT_TRUE(sameRenderColor(o.enemy_human.team, k.enemy_human.team));
    EXPECT_TRUE(sameRenderColor(o.enemy_bot.player, k.enemy_bot.player));
    EXPECT_TRUE(sameRenderColor(o.enemy_bot.team, k.enemy_bot.team));
}

TEST(BuildFrameSceneTest, EgoColoursResolveWithThePaletteViewerWithoutABody) {
    FrameSceneInput input = threeAgentInput();
    input.ego_has_body = false;
    input.ego = PlayerState{};
    ColorPalette const palette =
        buildColorPalette(schemeOnly(ColorScheme::k_canonical), ColorViewer{k_ego_id, 2});
    FrameScene const scene = buildFrameScene(input, palette);
    EXPECT_TRUE(sameRoles(scene.ego_colors,
                          renderAgentColorsOf(paletteAgent(
                              palette, {k_ego_id, 2, input.ego_player, input.ego_effect}))));
}

TEST(BuildFrameSceneTest, EgoColoursResolveWithTheEgoSpawnWithABody) {
    FrameSceneInput const input = threeAgentInput();
    ColorPalette const palette =
        buildColorPalette(schemeOnly(ColorScheme::k_canonical), ColorViewer{k_ego_id, 1});
    FrameScene const scene = buildFrameScene(input, palette);
    EXPECT_TRUE(sameRoles(scene.ego_colors,
                          renderAgentColorsOf(paletteAgent(
                              palette, {k_ego_id, 1, input.ego_player, input.ego_effect}))));
}

// A dead local player: its own deployable (by owner id and team) draws in its ego colours.
TEST(FrameSceneColorSmokeTest, ADeadLocalPlayersOwnDeployableDrawsInItsEgoColours) {
    FrameSceneInput input = threeAgentInput();
    input.ego_has_body = false;
    input.ego = PlayerState{};
    ColorPalette const palette =
        buildColorPalette(schemeOnly(ColorScheme::k_default), ColorViewer{k_ego_id, 1});
    FrameScene const scene = buildFrameScene(input, palette);
    EXPECT_TRUE(sameRoles(sceneAgentColors(scene, palette, k_ego_id, 1), scene.ego_colors));
    EXPECT_TRUE(sameRender(scene.ego_colors.player, k_ego_player));
}

TEST(BuildFrameSceneTest, WithABodyTheBodysTeamWinsOverTheViewersTeam) {
    FrameSceneInput const input = threeAgentInput();  // the body is on team 1
    ColorPalette const palette =
        buildColorPalette(schemeOnly(ColorScheme::k_canonical), ColorViewer{k_ego_id, 2});
    FrameScene const scene = buildFrameScene(input, palette);
    EXPECT_TRUE(sameRoles(scene.ego_colors,
                          renderAgentColorsOf(paletteAgent(
                              palette, {k_ego_id, 1, input.ego_player, input.ego_effect}))));
    EXPECT_FALSE(sameRoles(scene.ego_colors,
                           renderAgentColorsOf(paletteAgent(
                               palette, {k_ego_id, 2, input.ego_player, input.ego_effect}))));
}

TEST(BuildFrameSceneTest, BodilessWithoutAViewerIdResolvesTheEgoSpawnIdOnTheViewersTeam) {
    FrameSceneInput input = threeAgentInput();
    input.ego_has_body = false;
    input.ego.spawn.team_id = 1;
    ColorPalette const palette =
        buildColorPalette(schemeOnly(ColorScheme::k_canonical), ColorViewer{std::nullopt, 2});
    FrameScene const scene = buildFrameScene(input, palette);
    EXPECT_TRUE(sameRoles(scene.ego_colors,
                          renderAgentColorsOf(paletteAgent(
                              palette, {k_ego_id, 2, input.ego_player, input.ego_effect}))));
}

// --- knowledge ---

// Team 1's knowledge: bots 3 (a teammate), 4 (an enemy at two quarters), 5 (an enemy without an
// entry) and 6 (a tracked enemy).
struct KnowledgeInput {
    FrameSceneInput input;
    TeamKnowledge knowledge;
    KnowledgeInput() {
        TickPoint const at = tickFromNanos(4'000'000'000);
        knowledge.side = KnowledgeSide{1, 1};
        knowledge.updated_at = at;
        AgentKnowledge partial;
        partial.agent_id = 4;
        partial.gathered = k_info_quarter_duration * 2;
        AgentKnowledge tracked;
        tracked.agent_id = 6;
        tracked.tracked_until = at + k_laser_track_duration;
        knowledge.agents = {partial, tracked};
        for (std::uint64_t const id : {3u, 4u, 5u, 6u}) {
            PlayerState bot = makeState(id, {}, {});
            bot.spawn.team_id = id == 3 ? 1 : 2;
            input.bots.push_back(bot);
        }
    }
};

TEST(BuildFrameSceneTest, EachAgentsInfoIsInfoForOfTheKnowledge) {
    KnowledgeInput k;
    k.input.knowledge = &k.knowledge;
    FrameScene const scene = buildFrameScene(k.input, ColorPalette{});
    ASSERT_EQ(scene.agents.size(), k.input.bots.size());
    for (PlayerState const& bot : k.input.bots) {
        auto const it = std::ranges::find_if(scene.agents, [&](RenderAgent const& a) {
            return a.state.spawn.agent_id == bot.spawn.agent_id;
        });
        ASSERT_NE(it, scene.agents.end()) << bot.spawn.agent_id;
        EXPECT_EQ(it->info, infoFor(k.knowledge, bot)) << bot.spawn.agent_id;
    }
    // The cases are distinct: a teammate unrestricted, partial, none, tracked.
    auto const info_of = [&](std::uint64_t id) {
        return std::ranges::find_if(
                   scene.agents, [&](RenderAgent const& a) { return a.state.spawn.agent_id == id; })
            ->info;
    };
    EXPECT_EQ(info_of(3), std::nullopt);
    EXPECT_EQ(info_of(4), (std::optional<AgentInfo>{AgentInfo{2, false}}));
    EXPECT_EQ(info_of(5), (std::optional<AgentInfo>{AgentInfo{0, false}}));
    EXPECT_EQ(info_of(6), (std::optional<AgentInfo>{AgentInfo{k_info_quarters, true}}));
}

TEST(BuildFrameSceneTest, WithoutKnowledgeEveryAgentIsUnrestricted) {
    KnowledgeInput const k;
    FrameScene const scene = buildFrameScene(k.input, ColorPalette{});
    ASSERT_EQ(scene.agents.size(), k.input.bots.size());
    for (RenderAgent const& a : scene.agents) {
        EXPECT_FALSE(a.info.has_value()) << a.state.spawn.agent_id;
    }
}

// Rubber patches are copied straight through like deployables.
TEST(BuildFrameSceneTest, RubberPatchesPassThroughUnchanged) {
    FrameSceneInput input;
    input.agent_frac = 0.5;
    RubberPatch a;
    a.center = Vec3Point<ExactLength>{100 * mm, -200 * mm, 300 * mm};
    a.source_weapon = weapon::WeaponType::k_grenade_impact_rubber;
    a.spawn_tick = tickFromNanos(4'000'000'000);
    RubberPatch b = a;
    b.center = Vec3Point<ExactLength>{-5 * mm, 6 * mm, 7 * mm};
    b.spawn_tick = tickFromNanos(9'000'000'000);
    input.rubber_patches = {a, b};

    FrameScene const scene = buildFrameScene(input, ColorPalette{});

    ASSERT_EQ(scene.rubber_patches.size(), 2u);
    for (std::size_t i = 0; i < 2; ++i) {
        RubberPatch const& want = input.rubber_patches[i];
        RubberPatch const& got = scene.rubber_patches[i];
        EXPECT_QUANTITY_EQ(want.center.x, got.center.x);
        EXPECT_QUANTITY_EQ(want.center.y, got.center.y);
        EXPECT_QUANTITY_EQ(want.center.z, got.center.z);
        EXPECT_EQ(want.source_weapon, got.source_weapon);
        EXPECT_EQ(want.spawn_tick, got.spawn_tick);
    }
}

}  // namespace
}  // namespace unbound::app
