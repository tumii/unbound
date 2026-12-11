/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// stepWorld's late actions from world_state.hpp's "Back-dated late impulses" and "Late judgement"
// paragraphs: a late jump, dash or shot recoil moves its author as the in-time path would have,
// late rounds are judged against the frames' agents, and frames that judge nothing change nothing.

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/late_action.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

constexpr std::uint64_t k_author = 7;
constexpr std::uint64_t k_target = 8;
constexpr std::array<int, 4> k_lags{1, 3, 10, 19};

TickPoint nextTick(TickPoint t) { return t + k_physics_tick_ns * ns; }

Vec3Point<ExactLength> pointAt(std::int64_t x_mm, std::int64_t y_mm, std::int64_t z_mm) {
    return Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, z_mm * mm};
}

std::vector<suit::SuitType> allSuits() {
    std::vector<suit::SuitType> out;
    for (auto i = 0U; i < toUnderlying(suit::SuitType::k_count); ++i) {
        out.push_back(static_cast<suit::SuitType>(i));
    }
    return out;
}

PlayerState agentAt(std::uint64_t id, suit::SuitType suit, std::int64_t x_mm) {
    PlayerState p;
    p.spawn.agent_id = id;
    p.spawn.suit_type = suit;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.body.position = pointAt(x_mm, 0, 0);
    p.live.body.prev_position = p.live.body.position;
    p.live.body.grounded = true;
    return p;
}

void equip(PlayerState& p, WeaponType w) {
    auto const i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    p.spawn.loadout.weapons[i] = w;
    p.live.slots.magazine_rounds[i] = magazineRounds(w);
    p.live.slots.current = static_cast<std::uint8_t>(i);
}

WorldState loneAuthor(suit::SuitType suit, WeaponType w = WeaponType::k_disc_launcher_s) {
    PlayerState a = agentAt(k_author, suit, 0);
    equip(a, w);
    WorldState world;
    world.agents.push_back(a);
    return world;
}

PlayerState const& find(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return a;
    }
    ADD_FAILURE() << "no agent " << id;
    return w.agents.front();
}

PlayerState const& author(WorldState const& w) { return find(w, k_author); }

struct Decided {
    WorldState world;
    std::vector<AgentAction> actions;
};

WorldState stepWith(WorldState const& prev, PlayerInputState in, GameMap const& map,
                    WorldStepEvents* events = nullptr) {
    in.controls.tick = nextTick(prev.tick);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(in));
    return stepWorld(prev, wi, map, nullptr, events);
}

Decided decide(WorldState const& prev, PlayerInputState in, GameMap const& map) {
    WorldStepEvents events;
    Decided d;
    d.world = stepWith(prev, in, map, &events);
    std::uint64_t seq = 1;
    for (AgentActionRecord const& r : events.actions) {
        if (r.agent_id != k_author) continue;
        d.actions.push_back(r.action);
        d.actions.back().seq = seq++;
    }
    return d;
}

WorldState idle(WorldState w, GameMap const& map, int ticks, PlayerInputState in = {}) {
    for (int i = 0; i < ticks; ++i) w = stepWith(w, in, map);
    return w;
}

WorldState applyActions(WorldState const& prev, std::vector<AgentAction> actions,
                        GameMap const& map, WorldStepEvents* events = nullptr,
                        std::span<LateJudgeFrame const> frames = {}) {
    PlayerControls controls;
    controls.tick = nextTick(prev.tick);
    WorldInput wi;
    wi.agent_inputs.push_back(AgentInput(controls, std::move(actions)));
    return stepWorld(prev, wi, map, nullptr, events, nullptr, std::nullopt, frames);
}

bool hasKind(std::vector<AgentAction> const& actions, ActionKind kind) {
    for (AgentAction const& a : actions) {
        if (a.kind == kind) return true;
    }
    return false;
}

PlayerInputState withoutIntents(PlayerInputState in) {
    in.intents = {};
    return in;
}

// One late-versus-in-time run: the in-time path decides `in` on the first tick and idles `lag`
// ticks; the late path steps the same controls without the intents, idles, and applies the
// decided actions `lag` ticks late. Both end on the same tick.
struct LateRun {
    WorldState in_time;
    WorldState late;
    // The in-time velocity gain on the action's tick.
    Vec3<ExactSpeed> dv;
    bool rejected = false;
    bool decided = false;
};

LateRun runLate(WorldState const& w0, PlayerInputState in, ActionKind kind, int lag,
                GameMap const& map) {
    LateRun r;
    Decided const d = decide(w0, in, map);
    r.decided = hasKind(d.actions, kind);
    WorldState const plain = stepWith(w0, withoutIntents(in), map);
    r.dv = author(d.world).live.body.velocity - author(plain).live.body.velocity;
    r.in_time = idle(d.world, map, lag);
    WorldState const before = idle(plain, map, lag - 1);
    WorldStepEvents events;
    r.late = applyActions(before, d.actions, map, &events);
    r.rejected = !events.rejected_actions.empty();
    return r;
}

Length norm(Vec3<Length> const& v) {
    return Length(mp_units::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
}

Speed norm(Vec3<ExactSpeed> const& v) {
    Vec3<Speed> const f(v);
    return Speed(mp_units::sqrt(f.x * f.x + f.y * f.y + f.z * f.z));
}

Length positionBound(Speed dv, int lag) {
    return Length(0.1 * dv * (static_cast<double>(lag) * k_physics_tick)) + 5.0 * mm;
}

Length gap(WorldState const& a, WorldState const& b) {
    return norm(Vec3<Length>(author(a).live.body.position - author(b).live.body.position));
}

// ---- back-dating, no frames ----

TEST(LateBackDatingTest, ALateJumpLandsOnTheInTimeArcForEverySuitAndLag) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            PlayerInputState in;
            in.intents.jump_pressed = true;
            LateRun const r = runLate(loneAuthor(suit), in, ActionKind::k_jump, lag, map);
            ASSERT_TRUE(r.decided) << "setup: the jump must be decided";
            EXPECT_FALSE(r.rejected);
            ASSERT_EQ(r.late.tick, r.in_time.tick);
            Speed const dv = norm(r.dv);
            EXPECT_LE(gap(r.late, r.in_time), positionBound(dv, lag))
                << suit::displayName(suit) << " lag " << lag;
            EXPECT_QUANTITY_NEAR(Speed(author(r.in_time).live.body.velocity.z),
                                 Speed(author(r.late).live.body.velocity.z),
                                 0.05 * dv + 10.0 * mm / s)
                << suit::displayName(suit) << " lag " << lag;
        }
}

WorldState airborne(suit::SuitType suit) {
    WorldState w = loneAuthor(suit);
    w.agents[0].live.body.position = pointAt(0, 0, 500'000);
    w.agents[0].live.body.prev_position = w.agents[0].live.body.position;
    w.agents[0].live.body.grounded = false;
    return w;
}

PlayerInputState airDash(bool sideways) {
    PlayerInputState in;
    in.controls.jet_held = true;
    in.controls.thrust_z = 1;
    in.controls.move_right = sideways;
    in.intents.dash_pressed = true;
    return in;
}

TEST(LateBackDatingTest, ALateAirborneDashLandsOnTheInTimePathForEverySuitAndLag) {
    GameMap const map = flatFloor();
    for (bool const sideways : {true, false})
        for (suit::SuitType const suit : allSuits())
            for (int const lag : k_lags) {
                LateRun const r =
                    runLate(airborne(suit), airDash(sideways), ActionKind::k_dash, lag, map);
                ASSERT_TRUE(r.decided) << "setup: the dash must be decided";
                EXPECT_FALSE(r.rejected);
                EXPECT_LE(gap(r.late, r.in_time), positionBound(norm(r.dv), lag))
                    << suit::displayName(suit) << " lag " << lag
                    << (sideways ? " sideways" : " straight up");
            }
}

TEST(LateBackDatingTest, ALateDashTowardANearWallEndsOutsideTheWall) {
    GameMap const map = flatFloorWithWall();
    int const lag = 19;
    for (suit::SuitType const suit : allSuits()) {
        double const radius_mm = suit::describe(suit).radius.numerical_value_in(mm);
        std::int64_t const x0 =
            static_cast<std::int64_t>(k_fixture_wall_face_x_mm - radius_mm) - 300;
        WorldState w0 = loneAuthor(suit);
        w0.agents[0].live.body.position = pointAt(x0, 0, 0);
        w0.agents[0].live.body.prev_position = w0.agents[0].live.body.position;
        PlayerInputState in;
        in.controls.jet_held = true;
        in.controls.move_right = true;
        in.intents.dash_pressed = true;
        LateRun const r = runLate(w0, in, ActionKind::k_dash, lag, map);
        ASSERT_TRUE(r.decided) << "setup: the dash must be decided";
        ASSERT_GT(Length(norm(r.dv) * (lag * k_physics_tick)), 300.0 * mm)
            << "setup: the lag's travel must reach the wall";
        double const x = toMillimeters(author(r.late).live.body.position.x);
        EXPECT_LE(x + radius_mm, k_fixture_wall_face_x_mm + 1.0) << suit::displayName(suit);
    }
}

WorldState boomAuthor(suit::SuitType suit) { return loneAuthor(suit, WeaponType::k_boom_blaster); }

WorldState airborneBoomAuthor(suit::SuitType suit) {
    WorldState w = boomAuthor(suit);
    w.agents[0].live.body.position = pointAt(0, 0, 500'000);
    w.agents[0].live.body.prev_position = w.agents[0].live.body.position;
    w.agents[0].live.body.grounded = false;
    return w;
}

// Whether the author's own shot pushed it on any tick of the in-time path (a push on the owner
// always deals damage to it, so it shows as a self DamageEvent).
bool selfPushedInTime(WorldState const& w0, PlayerInputState in, GameMap const& map, int lag) {
    WorldState w = w0;
    for (int i = 0; i <= lag; ++i) {
        WorldStepEvents events;
        w = stepWith(w, i == 0 ? in : PlayerInputState{}, map, &events);
        for (DamageEvent const& e : events.damage) {
            if (e.source_owner == k_author && e.target_agent == k_author) return true;
        }
    }
    return false;
}

TEST(LateBackDatingTest, ALateShockwaveShotsRecoilLandsOnTheInTimePath) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            PlayerInputState in;
            // Level, away: no rebound.
            in.controls.aim_target = pointAt(40'000, 0, 501'200);
            in.intents.fire_pressed = true;
            WorldState const w0 = airborneBoomAuthor(suit);
            ASSERT_FALSE(selfPushedInTime(w0, in, map, lag))
                << "setup: no part may reach the shooter";
            LateRun const r = runLate(w0, in, ActionKind::k_fire, lag, map);
            ASSERT_TRUE(r.decided) << "setup: the shot must be decided";
            EXPECT_FALSE(r.rejected);
            ASSERT_GT(norm(r.dv), 0.0 * mm / s) << "setup: the shot must recoil";
            EXPECT_LE(gap(r.late, r.in_time), positionBound(norm(r.dv), lag))
                << suit::displayName(suit) << " lag " << lag;
        }
}

TEST(LateBackDatingTest, ALateJumpAndUpwardRecoilInOneTickLoseTheLagsGravityOnce) {
    GameMap const map = flatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            PlayerInputState in;
            // Down and ahead: the recoil lifts.
            in.controls.aim_target = pointAt(4000, 0, 0);
            in.intents.fire_pressed = true;
            in.intents.jump_pressed = true;
            WorldState const w0 = boomAuthor(suit);
            Decided const d = decide(w0, in, map);
            ASSERT_TRUE(hasKind(d.actions, ActionKind::k_jump)) << "setup";
            ASSERT_TRUE(hasKind(d.actions, ActionKind::k_fire)) << "setup";
            ASSERT_FALSE(selfPushedInTime(w0, in, map, lag))
                << "setup: no part may reach the shooter";
            LateRun const r = runLate(w0, in, ActionKind::k_fire, lag, map);
            EXPECT_FALSE(r.rejected);
            Speed const lift = Speed(r.dv.z);
            ASSERT_GT(lift, 0.0 * mm / s) << "setup: jump and recoil must lift";
            EXPECT_QUANTITY_NEAR(Speed(author(r.in_time).live.body.velocity.z),
                                 Speed(author(r.late).live.body.velocity.z),
                                 0.05 * lift + 10.0 * mm / s)
                << suit::displayName(suit) << " lag " << lag;
        }
}

Speed velocityGap(WorldState const& a, WorldState const& b) {
    return norm(Vec3<ExactSpeed>(author(a).live.body.velocity - author(b).live.body.velocity));
}

TEST(LateBackDatingTest, ALateLevelGroundDashLandsOnTheInTimePathForEverySuitAndLag) {
    GameMap const map = vastFlatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            PlayerInputState in;
            in.controls.move_right = true;
            in.intents.dash_pressed = true;
            WorldState const w0 = loneAuthor(suit);
            LateRun r = runLate(w0, in, ActionKind::k_dash, lag, map);
            if (!r.decided) {
                in.controls.jet_held = true;
                r = runLate(w0, in, ActionKind::k_dash, lag, map);
            }
            ASSERT_TRUE(r.decided) << "setup: the dash must be decided";
            EXPECT_FALSE(r.rejected);
            Speed const dv = norm(r.dv);
            EXPECT_LE(gap(r.late, r.in_time), positionBound(dv, lag))
                << suit::displayName(suit) << " lag " << lag;
            EXPECT_LE(velocityGap(r.late, r.in_time), 0.05 * dv + 10.0 * mm / s)
                << suit::displayName(suit) << " lag " << lag;
        }
}

TEST(LateBackDatingTest, ALateGroundedLevelShockwaveRecoilLandsOnTheInTimePath) {
    GameMap const map = vastFlatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            PlayerInputState in;
            // Level and away: no part comes back to the shooter.
            in.controls.aim_target = pointAt(40'000, 0, 1200);
            in.intents.fire_pressed = true;
            WorldState const w0 = boomAuthor(suit);
            ASSERT_FALSE(selfPushedInTime(w0, in, map, lag))
                << "setup: no part may reach the shooter";
            LateRun const r = runLate(w0, in, ActionKind::k_fire, lag, map);
            ASSERT_TRUE(r.decided) << "setup: the shot must be decided";
            EXPECT_FALSE(r.rejected);
            Speed const dv = norm(r.dv);
            ASSERT_GT(dv, 0.0 * mm / s) << "setup: the shot must recoil";
            EXPECT_LE(gap(r.late, r.in_time), positionBound(dv, lag))
                << suit::displayName(suit) << " lag " << lag;
            EXPECT_LE(velocityGap(r.late, r.in_time), 0.05 * dv + 10.0 * mm / s)
                << suit::displayName(suit) << " lag " << lag;
        }
}

TEST(LateBackDatingTest, StepReportsALateJumpAndDashAsInStepImpulsesAtTheirTicks) {
    GameMap const map = vastFlatFloor();
    int const lag = 5;
    PlayerInputState jump;
    jump.intents.jump_pressed = true;
    struct Case {
        WorldState w0;
        PlayerInputState in;
        ActionKind kind;
    };
    for (Case const& c :
         {Case{loneAuthor(suit::SuitType::k_medium), jump, ActionKind::k_jump},
          Case{airborne(suit::SuitType::k_medium), airDash(true), ActionKind::k_dash}}) {
        Decided const d = decide(c.w0, c.in, map);
        ASSERT_TRUE(hasKind(d.actions, c.kind)) << "setup: the action must be decided";
        WorldState const before = idle(stepWith(c.w0, withoutIntents(c.in), map), map, lag - 1);
        TickPoint const now = nextTick(before.tick);
        PlayerControls controls;
        controls.tick = now;
        AgentStep const late = step(author(before), AgentInput(controls, d.actions), now, map);
        ASSERT_FALSE(late.output.late_impulses.empty());
        for (LateImpulse const& imp : late.output.late_impulses) {
            EXPECT_EQ(imp.agent_id, k_author);
            EXPECT_EQ(imp.tick, d.world.tick);
            EXPECT_EQ(imp.stage, LateImpulseStage::k_in_step);
        }
        // The same actions in time make no late impulse.
        PlayerControls in_time_controls = c.in.controls;
        in_time_controls.tick = d.world.tick;
        AgentStep const in_time =
            step(author(c.w0), AgentInput(in_time_controls, d.actions), d.world.tick, map);
        EXPECT_TRUE(in_time.output.late_impulses.empty());
    }
}

PlayerInputState recoilDownAhead() {
    PlayerInputState in;
    // Down and ahead: the recoil lifts.
    in.controls.aim_target = pointAt(4000, 0, 0);
    in.intents.fire_pressed = true;
    return in;
}

TEST(LateBackDatingTest, ALateLiftThenALateDashOnTheNextTickStayOnTheInTimePath) {
    // Produced tick P: a late recoil lifts the grounded author in time. P+1: a late airborne dash.
    GameMap const map = vastFlatFloor();
    int cases = 0;
    for (suit::SuitType const suit : allSuits())
        for (int const lag : {3, 10, 19}) {
            PlayerInputState const fire = recoilDownAhead();
            PlayerInputState const dash = airDash(true);
            WorldState const w0 = boomAuthor(suit);
            ASSERT_FALSE(selfPushedInTime(w0, fire, map, lag + 1))
                << "setup: no part may reach the shooter";
            Decided const fired = decide(w0, fire, map);
            ASSERT_TRUE(hasKind(fired.actions, ActionKind::k_fire)) << "setup";
            WorldState const plain1 = stepWith(w0, withoutIntents(fire), map);
            // The dash is decided on the first tick after the shot that starts in the air and
            // allows it.
            WorldState in_time_pre = fired.world;
            WorldState late_pre = plain1;
            Decided dashed = decide(in_time_pre, dash, map);
            int dash_offset = 1;
            auto airborne_dash = [&] {
                return hasKind(dashed.actions, ActionKind::k_dash) &&
                       !author(in_time_pre).live.body.grounded;
            };
            while (!airborne_dash() && dash_offset < lag - 1) {
                in_time_pre = idle(in_time_pre, map, 1);
                late_pre = idle(late_pre, map, 1);
                dashed = decide(in_time_pre, dash, map);
                ++dash_offset;
            }
            // A suit whose energy the shot leaves short of a dash in the air is not this case.
            if (!airborne_dash()) continue;
            ++cases;
            Speed const dv =
                velocityGap(fired.world, plain1) +
                velocityGap(dashed.world, stepWith(in_time_pre, withoutIntents(dash), map));
            WorldState const in_time_p = idle(dashed.world, map, lag - dash_offset);
            ASSERT_FALSE(author(in_time_p).live.body.grounded)
                << "setup: in time the recoil lifts the author off by P";
            WorldState const in_time = idle(in_time_p, map, 1);

            WorldState const before =
                idle(stepWith(late_pre, withoutIntents(dash), map), map, lag - 1 - dash_offset);
            WorldStepEvents fire_events;
            WorldState const late_p = applyActions(before, fired.actions, map, &fire_events);
            ASSERT_EQ(late_p.tick, in_time_p.tick);
            EXPECT_TRUE(fire_events.rejected_actions.empty());
            EXPECT_FALSE(author(late_p).live.body.grounded)
                << suit::displayName(suit) << " lag " << lag;
            WorldStepEvents dash_events;
            WorldState const late = applyActions(late_p, dashed.actions, map, &dash_events);
            ASSERT_EQ(late.tick, in_time.tick);
            EXPECT_TRUE(dash_events.rejected_actions.empty());
            EXPECT_LE(gap(late, in_time), positionBound(dv, lag))
                << suit::displayName(suit) << " lag " << lag;
        }
    EXPECT_GT(cases, 0) << "setup: some suit must afford the dash after the shot";
}

TEST(LateBackDatingTest, ALateJumpLeavesGroundedAsTheInTimePathHasItAtP) {
    GameMap const map = vastFlatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : k_lags) {
            PlayerInputState in;
            in.intents.jump_pressed = true;
            LateRun const r = runLate(loneAuthor(suit), in, ActionKind::k_jump, lag, map);
            ASSERT_TRUE(r.decided) << "setup: the jump must be decided";
            EXPECT_EQ(author(r.late).live.body.grounded, author(r.in_time).live.body.grounded)
                << suit::displayName(suit) << " lag " << lag;
        }
}

TEST(LateBackDatingTest, ALateSmallLiftTheInTimePathHasLandedFromLeavesTheAuthorGrounded) {
    GameMap const map = vastFlatFloor();
    int const lag = 19;
    int landed = 0;
    for (suit::SuitType const suit : allSuits()) {
        PlayerInputState in;
        // Far ahead and a little down: a small upward part of the recoil.
        in.controls.aim_target = pointAt(40'000, 0, 0);
        in.intents.fire_pressed = true;
        WorldState const w0 = boomAuthor(suit);
        ASSERT_FALSE(selfPushedInTime(w0, in, map, lag)) << "setup: no part may reach the shooter";
        LateRun const r = runLate(w0, in, ActionKind::k_fire, lag, map);
        ASSERT_TRUE(r.decided) << "setup: the shot must be decided";
        ASSERT_GT(Speed(r.dv.z), 0.0 * mm / s) << "setup: the recoil must lift";
        // A suit this recoil holds off the ground at P is not this case.
        if (!author(r.in_time).live.body.grounded) continue;
        ++landed;
        EXPECT_TRUE(author(r.late).live.body.grounded) << suit::displayName(suit);
    }
    EXPECT_GT(landed, 0) << "setup: in time some suit must be back on the ground at P";
}

// ---- judgement against frames ----

constexpr std::int64_t k_target_x_mm = 3000;
constexpr int k_shot_lag = 15;

WorldState duel() {
    WorldState w = loneAuthor(suit::SuitType::k_medium);
    w.agents.push_back(agentAt(k_target, suit::SuitType::k_medium, k_target_x_mm));
    return w;
}

PlayerInputState shootTarget() {
    PlayerInputState in;
    in.controls.aim_target = pointAt(k_target_x_mm, 0, 1000);
    in.intents.fire_pressed = true;
    return in;
}

// The worlds a server holds for the ticks from the shot's tick up to the tick before the produced
// one: the world stepped without the shot, one per tick.
struct History {
    std::vector<WorldState> worlds;
    std::vector<LateJudgeFrame> frames;
    std::vector<AgentAction> shot;
};

History history(GameMap const& map) {
    History h;
    WorldState const w0 = duel();
    h.shot = decide(w0, shootTarget(), map).actions;
    h.worlds.reserve(k_shot_lag);
    WorldState w = stepWith(w0, withoutIntents(shootTarget()), map);
    h.worlds.push_back(w);
    for (int i = 1; i < k_shot_lag; ++i) {
        w = idle(w, map, 1);
        h.worlds.push_back(w);
    }
    for (WorldState const& world : h.worlds) h.frames.push_back({world.tick, world.agents});
    return h;
}

// The last held world with the target moved far behind the author, off the shot's path (it has
// left; the default constraint keeps bodies on the slice, so it leaves along x).
WorldState targetLeft(History const& h) {
    WorldState w = h.worlds.back();
    for (PlayerState& a : w.agents) {
        if (a.spawn.agent_id != k_target) continue;
        // Far behind the author.
        a.live.body.position = pointAt(-40'000, 0, 0);
        a.live.body.prev_position = a.live.body.position;
    }
    return w;
}

bool authorHurtTarget(WorldStepEvents const& events) {
    for (DamageEvent const& e : events.damage) {
        if (e.source_owner == k_author && e.target_agent == k_target && e.amount > 0) return true;
    }
    return false;
}

TEST(LateJudgementTest, InTimeSetupTheShotReachesTheTargetWithinTheLag) {
    GameMap const map = flatFloor();
    WorldState w = duel();
    bool hurt = false;
    for (int i = 0; i <= k_shot_lag && !hurt; ++i) {
        WorldStepEvents events;
        w = stepWith(w, i == 0 ? shootTarget() : PlayerInputState{}, map, &events);
        hurt = authorHurtTarget(events);
    }
    EXPECT_TRUE(hurt) << "the scenario needs the in-time shot to reach the target in time";
}

TEST(LateJudgementTest, ALateRoundHitsAFrameTargetThatTheLiveAgentHasLeft) {
    GameMap const map = flatFloor();
    History const h = history(map);
    ASSERT_TRUE(hasKind(h.shot, ActionKind::k_fire));
    WorldState const before = targetLeft(h);

    WorldStepEvents with_events;
    WorldState const judged = applyActions(before, h.shot, map, &with_events, h.frames);
    WorldState const without_shot = applyActions(before, {}, map);
    EXPECT_TRUE(authorHurtTarget(with_events));
    PlayerState const& hit = find(judged, k_target);
    PlayerState const& spared = find(without_shot, k_target);
    EXPECT_LT(hit.live.vitals.armor + hit.live.vitals.shield,
              spared.live.vitals.armor + spared.live.vitals.shield);
    EXPECT_QUANTITY_EQ(spared.live.body.position.x, hit.live.body.position.x);
    EXPECT_QUANTITY_EQ(spared.live.body.position.y, hit.live.body.position.y);
    EXPECT_QUANTITY_EQ(spared.live.body.position.z, hit.live.body.position.z);
    // Catch-up damage never back-dates the shield regen gate.
    ASSERT_TRUE(hit.live.vitals.last_damage.has_value());
    EXPECT_GE(*hit.live.vitals.last_damage, judged.tick);

    WorldStepEvents no_frame_events;
    applyActions(before, h.shot, map, &no_frame_events);
    EXPECT_FALSE(authorHurtTarget(no_frame_events));
}

TEST(LateJudgementTest, ConstructedFramesPlacingTheTargetOnTheLineAreJudged) {
    GameMap const map = flatFloor();
    History const h = history(map);
    WorldState const before = targetLeft(h);
    // Frames the test places directly: every held tick has the target standing on the shot's line.
    std::vector<std::vector<PlayerState>> placed;
    placed.reserve(h.worlds.size());
    std::vector<LateJudgeFrame> frames;
    for (WorldState const& world : h.worlds) {
        placed.push_back({agentAt(k_author, suit::SuitType::k_medium, 0),
                          agentAt(k_target, suit::SuitType::k_medium, k_target_x_mm)});
        frames.push_back({world.tick, placed.back()});
    }
    WorldStepEvents events;
    applyActions(before, h.shot, map, &events, frames);
    EXPECT_TRUE(authorHurtTarget(events));
}

TEST(LateJudgementTest, AnAgentMissingFromALaterFrameIsNotJudged) {
    GameMap const map = flatFloor();
    History h = history(map);
    WorldState const before = targetLeft(h);
    std::vector<PlayerState> const author_only{author(h.worlds.back())};
    // The target is absent at the last held tick.
    h.frames.back().agents = author_only;
    WorldStepEvents events;
    applyActions(before, h.shot, map, &events, h.frames);
    EXPECT_FALSE(authorHurtTarget(events));
}

TEST(LateJudgementTest, FramesThatJudgeNothingGiveTheSameBytes) {
    GameMap const map = flatFloor();
    History const h = history(map);
    WorldState const before = targetLeft(h);
    WorldState const plain = applyActions(before, h.shot, map);
    // Frames holding no agent the round meets.
    std::vector<PlayerState> const nobody{};
    std::vector<LateJudgeFrame> empty_frames;
    for (WorldState const& world : h.worlds) empty_frames.push_back({world.tick, nobody});
    EXPECT_EQ(serializeWorldState(applyActions(before, h.shot, map, nullptr, empty_frames)),
              serializeWorldState(plain));
    // No frame for any catch-up tick (only frames at or after the produced tick).
    WorldState const far_world = h.worlds.back();
    std::vector<LateJudgeFrame> const future{{nextTick(before.tick), far_world.agents}};
    EXPECT_EQ(serializeWorldState(applyActions(before, h.shot, map, nullptr, future)),
              serializeWorldState(plain));
}

TEST(LateJudgementTest, AnInTimeOnlyInputIgnoresAnyFrames) {
    GameMap const map = flatFloor();
    History const h = history(map);
    WorldState const before = h.worlds.back();
    Decided const now_shot = decide(before, shootTarget(), map);
    ASSERT_TRUE(hasKind(now_shot.actions, ActionKind::k_fire));
    std::vector<std::vector<PlayerState>> placed;
    placed.reserve(h.worlds.size());
    std::vector<LateJudgeFrame> frames;
    for (WorldState const& world : h.worlds) {
        placed.push_back({agentAt(k_author, suit::SuitType::k_heavy, 2000),
                          agentAt(k_target, suit::SuitType::k_light, 500)});
        frames.push_back({world.tick, placed.back()});
    }
    EXPECT_EQ(serializeWorldState(applyActions(before, now_shot.actions, map, nullptr, frames)),
              serializeWorldState(applyActions(before, now_shot.actions, map)));
}

// ---- judgement by kind of round ----

WorldState duelWith(WeaponType w) {
    WorldState world = loneAuthor(suit::SuitType::k_medium, w);
    world.agents.push_back(agentAt(k_target, suit::SuitType::k_medium, k_target_x_mm));
    return world;
}

PlayerInputState shootAt(Vec3Point<ExactLength> aim) {
    PlayerInputState in;
    in.controls.aim_target = aim;
    in.intents.fire_pressed = true;
    return in;
}

// The app-like history of a shot `lag` ticks late from `w0`: the decided shot and the worlds
// stepped without it from the shot's tick up to the tick before the produced one, as frames.
History historyOf(WorldState const& w0, PlayerInputState shot, GameMap const& map, int lag) {
    History h;
    h.shot = decide(w0, shot, map).actions;
    WorldState w = stepWith(w0, withoutIntents(shot), map);
    h.worlds.push_back(w);
    for (int i = 1; i < lag; ++i) {
        w = idle(w, map, 1);
        h.worlds.push_back(w);
    }
    for (WorldState const& world : h.worlds) h.frames.push_back({world.tick, world.agents});
    return h;
}

// The in-time path of the same shot: decided on the first tick, then idle up to the produced tick.
WorldState inTimeOf(WorldState const& w0, PlayerInputState shot, GameMap const& map, int lag,
                    std::vector<WorldStepEvents>* events = nullptr) {
    WorldState w = w0;
    for (int i = 0; i <= lag; ++i) {
        WorldStepEvents e;
        w = stepWith(w, i == 0 ? shot : PlayerInputState{}, map, &e);
        if (events != nullptr) events->push_back(e);
    }
    return w;
}

bool authorHurtTargetBy(WorldStepEvents const& events, DamageSource source) {
    for (DamageEvent const& e : events.damage) {
        if (e.source_owner == k_author && e.target_agent == k_target && e.source == source &&
            e.amount > 0)
            return true;
    }
    return false;
}

ProjectileState const* authorRound(WorldState const& w) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.owner == k_author) return &p;
    }
    return nullptr;
}

Length distance(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return norm(Vec3<Length>(a - b));
}

TEST(LateJudgementTest, AJudgedEndBlastsTheFrameAgentAlthoughTheLiveAgentIsOutOfReach) {
    GameMap const map = flatFloor();
    History const h = history(map);
    WorldState const before = targetLeft(h);
    WorldStepEvents events;
    WorldState const judged = applyActions(before, h.shot, map, &events, h.frames);
    ASSERT_EQ(events.explosions.size(), 1U) << "the round ends in its catch-up and blasts";
    EXPECT_TRUE(authorHurtTargetBy(events, DamageSource::k_explosion));
    // The blast is where the round met the frame target, far beyond reach of the live agent.
    PlayerState const& live_target = find(judged, k_target);
    Vec3Point<ExactLength> const framed_target = find(h.worlds.back(), k_target).live.body.position;
    EXPECT_LT(distance(events.explosions[0].position, framed_target),
              distance(events.explosions[0].position, live_target.live.body.position));
    PlayerState const& spared = find(applyActions(before, {}, map), k_target);
    EXPECT_LT(live_target.live.vitals.armor + live_target.live.vitals.shield,
              spared.live.vitals.armor + spared.live.vitals.shield);

    WorldStepEvents plain_events;
    applyActions(before, h.shot, map, &plain_events);
    EXPECT_FALSE(authorHurtTarget(plain_events));
}

TEST(LateJudgementTest, FramesWithNoLiveAgentGiveTheNoFramesBytesForARoundEndingInCatchUp) {
    GameMap const map = flatFloor();
    // Into the floor between the two: the round ends inside its catch-up.
    PlayerInputState const shot = shootAt(pointAt(1500, 0, 0));
    History const h = historyOf(duelWith(WeaponType::k_disc_launcher_s), shot, map, k_shot_lag);
    WorldState const before = targetLeft(h);
    WorldStepEvents plain_events;
    WorldState const plain = applyActions(before, h.shot, map, &plain_events);
    ASSERT_FALSE(plain_events.explosions.empty()) << "setup: the round must end before now";
    std::vector<PlayerState> const nobody{};
    // Agents no live agent is: one stands where the round lands.
    std::vector<PlayerState> const strangers{agentAt(99, suit::SuitType::k_medium, 1500),
                                             agentAt(98, suit::SuitType::k_heavy, 0)};
    for (std::vector<PlayerState> const* held : {&nobody, &strangers}) {
        std::vector<LateJudgeFrame> frames;
        for (WorldState const& world : h.worlds) frames.push_back({world.tick, *held});
        EXPECT_EQ(serializeWorldState(applyActions(before, h.shot, map, nullptr, frames)),
                  serializeWorldState(plain))
            << held->size() << " strangers";
    }
}

TEST(LateJudgementTest, ALateLaunchIsClearedFromTheFrameAuthor) {
    GameMap const map = flatFloorWithWall();
    constexpr int k_lag = 5;
    WorldState w0 = loneAuthor(suit::SuitType::k_medium);
    w0.agents[0].live.body.position = pointAt(4000, 0, 0);
    w0.agents[0].live.body.prev_position = w0.agents[0].live.body.position;
    // Away from the wall.
    PlayerInputState const shot = shootAt(pointAt(-10'000, 0, 1000));
    History const h = historyOf(w0, shot, map, k_lag);
    // The live author has since moved past the wall.
    WorldState before = h.worlds.back();
    before.agents[0].live.body.position = pointAt(9500, 0, 0);
    before.agents[0].live.body.prev_position = before.agents[0].live.body.position;

    WorldState const in_time = inTimeOf(w0, shot, map, k_lag);
    WorldState const judged = applyActions(before, h.shot, map, nullptr, h.frames);
    ProjectileState const* expected = authorRound(in_time);
    ProjectileState const* got = authorRound(judged);
    ASSERT_NE(expected, nullptr) << "setup: the in-time round must still fly";
    ASSERT_NE(got, nullptr);
    EXPECT_EQ(got->spawn.id, expected->spawn.id);
    EXPECT_QUANTITY_EQ(expected->live.position.x, got->live.position.x);
    EXPECT_QUANTITY_EQ(expected->live.position.y, got->live.position.y);
    EXPECT_QUANTITY_EQ(expected->live.position.z, got->live.position.z);
    EXPECT_QUANTITY_EQ(expected->live.velocity.x, got->live.velocity.x);
    EXPECT_QUANTITY_EQ(expected->live.velocity.y, got->live.velocity.y);
    EXPECT_QUANTITY_EQ(expected->live.velocity.z, got->live.velocity.z);

    // Cleared from the live author instead, the wall stands between its axis and the origin.
    WorldState const unframed = applyActions(before, h.shot, map);
    ProjectileState const* blocked = authorRound(unframed);
    EXPECT_TRUE(blocked == nullptr || blocked->live.position.x != expected->live.position.x)
        << "setup: without the frame the wall must change the round";
}

TEST(LateJudgementTest, AStickyRoundAttachedToAFrameTargetRidesTheLiveAgent) {
    GameMap const map = flatFloor();
    PlayerInputState const shot = shootAt(pointAt(k_target_x_mm, 0, 1000));
    History const h = historyOf(duelWith(WeaponType::k_imploder_xs), shot, map, k_shot_lag);
    WorldState const before = targetLeft(h);
    WorldStepEvents events;
    WorldState const judged = applyActions(before, h.shot, map, &events, h.frames);
    ASSERT_EQ(events.attaches.size(), 1U) << "the round attaches to the frame target";
    EXPECT_EQ(events.attaches[0].agent_id, k_target);
    ProjectileState const* round = authorRound(judged);
    ASSERT_NE(round, nullptr);
    EXPECT_EQ(round->live.motion, ProjectileMotion::k_attached);
    EXPECT_EQ(round->live.attached_agent, k_target);
    Vec3Point<ExactLength> const at = find(judged, k_target).live.body.position;
    EXPECT_QUANTITY_EQ(at.x + round->live.attach_offset.x, round->live.position.x);
    EXPECT_QUANTITY_EQ(at.y + round->live.attach_offset.y, round->live.position.y);
    EXPECT_QUANTITY_EQ(at.z + round->live.attach_offset.z, round->live.position.z);

    WorldStepEvents plain_events;
    applyActions(before, h.shot, map, &plain_events);
    EXPECT_TRUE(plain_events.attaches.empty());
}

TEST(LateJudgementTest, AnUnarmedShellBouncesOffAFrameTargetAndHurtsIt) {
    GameMap const map = flatFloor();
    PlayerInputState const shot = shootAt(pointAt(k_target_x_mm, 0, 1000));
    History const h = historyOf(duelWith(WeaponType::k_mortar), shot, map, k_shot_lag);
    WorldState const before = targetLeft(h);
    WorldStepEvents events;
    WorldState const judged = applyActions(before, h.shot, map, &events, h.frames);
    EXPECT_TRUE(authorHurtTargetBy(events, DamageSource::k_projectile));
    EXPECT_TRUE(events.explosions.empty()) << "an unarmed shell does not burst on the target";
    EXPECT_NE(authorRound(judged), nullptr) << "it bounced off and flies on";
    PlayerState const& hit = find(judged, k_target);
    PlayerState const& spared = find(applyActions(before, {}, map), k_target);
    EXPECT_LT(hit.live.vitals.armor + hit.live.vitals.shield,
              spared.live.vitals.armor + spared.live.vitals.shield);

    WorldStepEvents plain_events;
    applyActions(before, h.shot, map, &plain_events);
    EXPECT_FALSE(authorHurtTarget(plain_events));
}

TEST(LateJudgementTest, AProximityFuseDetonatesNearAFrameTarget) {
    GameMap const map = flatFloor();
    // Over the target's head: no direct contact, within the proximity fuse.
    PlayerInputState const shot = shootAt(pointAt(k_target_x_mm + 1000, 0, 2150));
    WorldState const w0 = duelWith(WeaponType::k_grenade_launcher_s);
    std::vector<WorldStepEvents> in_time_events;
    inTimeOf(w0, shot, map, k_shot_lag, &in_time_events);
    bool burst = false;
    for (WorldStepEvents const& e : in_time_events) {
        ASSERT_FALSE(authorHurtTargetBy(e, DamageSource::k_projectile))
            << "setup: the round must pass without a direct hit";
        burst = burst || !e.explosions.empty();
    }
    ASSERT_TRUE(burst) << "setup: in time the fuse must fire near the target";

    History const h = historyOf(w0, shot, map, k_shot_lag);
    WorldState const before = targetLeft(h);
    WorldStepEvents events;
    WorldState const judged = applyActions(before, h.shot, map, &events, h.frames);
    ASSERT_EQ(events.explosions.size(), 1U);
    // The burst is the author's own round, which stays in this tick's output flagged to despawn.
    ProjectileState const* left = authorRound(judged);
    ASSERT_NE(left, nullptr) << "the burst round is in the produced tick's output";
    EXPECT_EQ(left->spawn.id, events.explosions[0].projectile_id);
    EXPECT_TRUE(left->live.should_despawn);
    PlayerState const& spared = find(applyActions(before, {}, map), k_target);
    EXPECT_GT(norm(Vec3<ExactSpeed>(find(judged, k_target).live.body.velocity -
                                    spared.live.body.velocity)),
              0.0 * mm / s)
        << "the blast reaches the frame target";

    WorldStepEvents plain_events;
    WorldState const plain = applyActions(before, h.shot, map, &plain_events);
    EXPECT_TRUE(plain_events.explosions.empty());
    EXPECT_NE(authorRound(plain), nullptr);
}

TEST(LateJudgementTest, TheOwnersOwnLateBlastLandsOnTheInTimePath) {
    GameMap const map = vastFlatFloor();
    for (suit::SuitType const suit : allSuits())
        for (int const lag : {3, 10, 19}) {
            // A disc at its own feet.
            WorldState const w0 = loneAuthor(suit);
            PlayerInputState const shot = shootAt(pointAt(400, 0, 0));
            std::vector<WorldStepEvents> in_time_events;
            WorldState const in_time = inTimeOf(w0, shot, map, lag, &in_time_events);
            // The in-time velocity gain on the blast's tick, against the path without the shot.
            WorldState with = w0;
            WorldState without = w0;
            std::optional<Speed> dv;
            for (int i = 0; i <= lag && !dv; ++i) {
                WorldStepEvents e;
                with = stepWith(with, i == 0 ? shot : PlayerInputState{}, map, &e);
                without =
                    stepWith(without, i == 0 ? withoutIntents(shot) : PlayerInputState{}, map);
                for (DamageEvent const& d : e.damage) {
                    if (d.target_agent == k_author && d.source == DamageSource::k_explosion)
                        dv = velocityGap(with, without);
                }
            }
            ASSERT_TRUE(dv.has_value()) << "setup: the blast must reach the owner within the lag";
            ASSERT_GT(*dv, 0.0 * mm / s);

            History const h = historyOf(w0, shot, map, lag);
            WorldStepEvents events;
            WorldState const late = applyActions(h.worlds.back(), h.shot, map, &events, h.frames);
            ASSERT_EQ(late.tick, in_time.tick);
            EXPECT_TRUE(events.rejected_actions.empty());
            EXPECT_LE(gap(late, in_time),
                      Length(0.1 * *dv * (static_cast<double>(lag) * k_physics_tick)) + 20.0 * mm)
                << suit::displayName(suit) << " lag " << lag;
        }
}

}  // namespace
}  // namespace unbound
