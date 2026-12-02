/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/shell/ego_context.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"

// Smoke test: every suit on a 70-degree terrain face with default keys, through KeyMapper (its
// EgoContext built by egoContextFrom with skiLockFaceNear, as the app does) and stepWorld. Ski
// alone never locks, whatever the view; ski and forward lock while looking along the face, the lock
// holds while the view turns downhill, releasing forward ends it, and pressing forward again while
// looking downhill does not lock.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::uint64_t k_id = 7;
constexpr double k_face_deg = 70.0;
constexpr double k_deg = std::numbers::pi / 180.0;
constexpr int k_one_second = 100;
// The face rises along +x: downhill (its out direction) is -x, the level line runs along +-y.
constexpr double k_downhill_yaw = std::numbers::pi;
constexpr double k_along_yaw = std::numbers::pi / 2.0;

GameMap steepFace() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    double const slope = std::tan(k_face_deg * k_deg);
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, slope, 0.0, [slope](double x, double) { return slope * x; }));
    buildRegionIndex(&map);
    return map;
}
Vec3<double> const k_face_normal{-std::sin(k_face_deg * k_deg), 0.0, std::cos(k_face_deg * k_deg)};

ActionLevels with(std::initializer_list<InputAction> actions) {
    ActionLevels levels{};
    for (InputAction a : actions) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}
ActionLevels const k_space = with({InputAction::k_ski});
ActionLevels const k_space_forward = with({InputAction::k_ski, InputAction::k_move_forward});

PlayerState bodyAt(suit::SuitType suit, double x, double z) {
    PlayerState body;
    body.spawn.agent_id = k_id;
    body.spawn.suit_type = suit;
    body.live.vitals.armor = suit::describe(suit).armor;
    body.live.vitals.energy = suit::describe(suit).energy;
    body.live.body.position =
        Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)), exactLengthFromMm(0),
                               exactLengthFromMm(std::llround(z))};
    body.live.body.prev_position = body.live.body.position;
    return body;
}

// The body at (x, 0) with its feet at the face's ski layer: the highest whole mm, searched downward
// from well above, at which skiSurface reports the terrain within the layer.
PlayerState atTheLayer(GameMap const& map, suit::SuitType suit, double x) {
    double const layer = Length{k_ski_layer}.numerical_value_in(mm);
    double const top = std::tan(k_face_deg * k_deg) * x + 5000.0;
    for (double z = top; z > top - 10'000.0; z -= 1.0) {
        PlayerState const p = bodyAt(suit, x, z);
        Vec3<Length> const feet{Length{p.live.body.position.x}, Length{p.live.body.position.y},
                                Length{p.live.body.position.z}};
        SkiSurface const s = skiSurface(map, map.structures, feet, suitCapsule(suit), skiUp(p));
        if (s.found && s.kind == SkiSurfaceKind::k_terrain &&
            Length{s.distance}.numerical_value_in(mm) <= layer) {
            return p;
        }
    }
    return bodyAt(suit, x, top);
}

struct Session {
    GameMap const& map;
    WorldState world;
    KeyMapper mapper;
    KeymapSettings settings{};
    int tick = 0;

    PlayerState const& me() const { return world.agents.front(); }
    PlayerState const& advance(ActionLevels const& levels, double yaw) {
        std::optional<Vec3<double>> const face = skiLockFaceNear(me(), map, map.structures);
        SessionView view;
        view.local.has_body = true;
        view.local.state = me();
        std::optional<Vec3d> face_d;
        if (face) face_d = Vec3d{face->x, face->y, face->z};
        EgoContext const ego = app::egoContextFrom(view, face_d);
        ++tick;
        WorldInput input;
        input.agent_inputs.push_back(
            mapper.map(levels, ego, settings,
                       tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns), Vec3d{},
                       MouseLookAngles{yaw, 0.0}));
        world = stepWorld(world, input, map);
        return me();
    }
};

Session sessionWith(GameMap const& map, PlayerState const& body) {
    Session session{map};
    session.world.agents = {body};
    session.world.rules.constraint = freeHeading();
    return session;
}

double zMm(PlayerState const& p) {
    return static_cast<double>(p.live.body.position.z.numerical_value_in(mm));
}
Vec3<double> velocityMms(PlayerState const& p) {
    return Vec3<double>{static_cast<double>(p.live.body.velocity.x.numerical_value_in(mm / s)),
                        static_cast<double>(p.live.body.velocity.y.numerical_value_in(mm / s)),
                        static_cast<double>(p.live.body.velocity.z.numerical_value_in(mm / s))};
}

constexpr std::initializer_list<suit::SuitType> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

TEST(SkiLockIntentSmokeTest, SpaceAloneLookingDownhillSkisTheFallLine) {
    GameMap const map = steepFace();
    for (suit::SuitType suit : k_suits) {
        PlayerState const start = atTheLayer(map, suit, 10'000.0);
        Session session = sessionWith(map, start);
        for (int t = 0; t < 2 * k_one_second; ++t) {
            ASSERT_FALSE(session.advance(k_space, k_downhill_yaw).live.body.ski_locked)
                << suit::name(suit) << " tick " << t;
        }
        Vec3<double> const v = velocityMms(session.me());
        Vec3<double> const tangential = v - k_face_normal * dot(v, k_face_normal);
        EXPECT_GT(magnitude(tangential), 0.0) << suit::name(suit);
        EXPECT_LE(std::abs(v.y), 0.1 * magnitude(tangential)) << suit::name(suit);
        EXPECT_LT(zMm(session.me()), zMm(start)) << suit::name(suit);
    }
}

TEST(SkiLockIntentSmokeTest, SpaceAloneLookingAlongTheFaceWhileClimbingNeverLocks) {
    GameMap const map = steepFace();
    for (suit::SuitType suit : k_suits) {
        PlayerState start = atTheLayer(map, suit, -10'000.0);
        constexpr double k_speed_mms = 15'000.0;
        start.live.body.velocity.x =
            std::llround(k_speed_mms * std::cos(k_face_deg * k_deg)) * mm / s;
        start.live.body.velocity.z =
            std::llround(k_speed_mms * std::sin(k_face_deg * k_deg)) * mm / s;
        Session session = sessionWith(map, start);
        for (int t = 0; t < k_one_second; ++t) {
            ASSERT_FALSE(session.advance(k_space, k_along_yaw).live.body.ski_locked)
                << suit::name(suit) << " tick " << t;
        }
    }
}

// Space + forward along the face locks within two ticks, and the lock holds while the view turns
// downhill over half a second and stays there for another.
Session lockedThenLookingDownhill(GameMap const& map, suit::SuitType suit) {
    Session session = sessionWith(map, atTheLayer(map, suit, 0.0));
    bool locked = false;
    for (int t = 0; t < 2 && !locked; ++t) {
        locked = session.advance(k_space_forward, k_along_yaw).live.body.ski_locked;
    }
    EXPECT_TRUE(locked) << suit::name(suit) << ": no lock within two ticks";
    constexpr int k_turn = k_one_second / 2;
    for (int t = 1; t <= k_turn; ++t) {
        double const yaw = k_along_yaw + (k_downhill_yaw - k_along_yaw) * t / k_turn;
        EXPECT_TRUE(session.advance(k_space_forward, yaw).live.body.ski_locked)
            << suit::name(suit) << " turning, tick " << t;
    }
    for (int t = 0; t < k_one_second / 2; ++t) {
        EXPECT_TRUE(session.advance(k_space_forward, k_downhill_yaw).live.body.ski_locked)
            << suit::name(suit) << " downhill, tick " << t;
    }
    return session;
}

TEST(SkiLockIntentSmokeTest, SpaceAndForwardAlongTheFaceLockAndHoldAsTheViewTurnsDownhill) {
    GameMap const map = steepFace();
    for (suit::SuitType suit : k_suits) {
        lockedThenLookingDownhill(map, suit);
    }
}

TEST(SkiLockIntentSmokeTest, ReleasingForwardEndsTheLockAndPressingItLookingDownhillDoesNotLock) {
    GameMap const map = steepFace();
    for (suit::SuitType suit : k_suits) {
        Session session = lockedThenLookingDownhill(map, suit);
        ASSERT_TRUE(session.me().live.body.ski_locked) << suit::name(suit);
        EXPECT_FALSE(session.advance(k_space, k_downhill_yaw).live.body.ski_locked)
            << suit::name(suit) << ": the first tick after release";
        for (int t = 0; t < k_one_second / 2; ++t) {
            EXPECT_FALSE(session.advance(k_space_forward, k_downhill_yaw).live.body.ski_locked)
                << suit::name(suit) << " forward again, tick " << t;
        }
    }
}

}  // namespace
}  // namespace unbound
