/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include "src/unbound/input/keymap.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/deployable_step.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "src/unbound/physics/ski_field.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The whole attach flow headless: KeyMapper -> step() with the app's face lookup
// (skiLockFaceNear over worldSolids), one map() and one step() per tick, the EgoContext filled
// from the previous tick's state the way shell/ego_context.hpp's egoContextFrom does.
namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr double k_wall1_face_x_mm = -3000.0;
constexpr double k_wall2_face_x_mm = 3000.0;
constexpr double k_wall_thickness_mm = 1000.0;
constexpr double k_wall_height_mm = 8000.0;
constexpr double k_wall_length_mm = 20'000.0;
constexpr double k_start_gap_mm = 2000.0;
constexpr double k_start_z_mm = 4000.0;
constexpr double k_start_rise_mm_s = 7000.0;
constexpr double k_drift_mm_s = 3000.0;
constexpr int k_lock_window_ticks = 3;
constexpr int k_jump_off_ticks = 20;
constexpr int k_max_ticks = 300;
double const k_reach_mm = Length{k_ski_range}.numerical_value_in(mm);
constexpr double k_along_wall_yaw = std::numbers::pi / 2.0;

StructurePrimitive wallBox(double center_x_mm) {
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = center_x_mm;
    wall.center_y_mm = 0.0;
    wall.center_z_mm = k_wall_height_mm / 2.0;
    wall.half_x_mm = k_wall_thickness_mm / 2.0;
    wall.half_y_mm = k_wall_length_mm / 2.0;
    wall.half_z_mm = k_wall_height_mm / 2.0;
    return wall;
}

/// \brief flatFloor plus two parallel box walls whose inner faces stand at x = -3 m (normal +x)
///   and x = +3 m (normal -x).
GameMap const& corridorMap() {
    static GameMap const k_map = [] {
        GameMap map = flatFloor();
        map.structures.push_back(wallBox(k_wall1_face_x_mm - k_wall_thickness_mm / 2.0));
        map.structures.push_back(wallBox(k_wall2_face_x_mm + k_wall_thickness_mm / 2.0));
        buildRegionIndex(&map);
        return map;
    }();
    return k_map;
}

double radiusMm(suit::SuitType suit) { return suitCapsule(suit).radiusMm().numerical_value_in(mm); }

double xMm(PlayerState const& p) {
    return static_cast<double>(p.live.body.position.x.numerical_value_in(mm));
}

/// \brief The capsule's horizontal distance to wall 1's face (`wall == 1`) or wall 2's.
double gapMm(PlayerState const& p, int wall) {
    double const r = radiusMm(p.spawn.suit_type);
    return wall == 1 ? xMm(p) - k_wall1_face_x_mm - r : k_wall2_face_x_mm - xMm(p) - r;
}

PlayerState bodyAt(suit::SuitType suit, double x, double y, double z, double vx, double vz) {
    PlayerState p;
    p.spawn.agent_id = 3;
    p.spawn.suit_type = suit;
    p.live.vitals.armor = suit::describe(suit).armor;
    p.live.vitals.energy = suit::describe(suit).energy;
    p.live.body.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                                  exactLengthFromMm(std::llround(y)),
                                                  exactLengthFromMm(std::llround(z))};
    p.live.body.prev_position = p.live.body.position;
    p.live.body.velocity =
        Vec3<ExactSpeed>{std::llround(vx) * mm / s, 0 * mm / s, std::llround(vz) * mm / s};
    return p;
}

/// \brief Beside wall 1 at 2 m capsule distance, in the air, drifting toward it at 3 m/s.
PlayerState besideWall1(suit::SuitType suit) {
    return bodyAt(suit, k_wall1_face_x_mm + k_start_gap_mm + radiusMm(suit), -5000.0, k_start_z_mm,
                  -k_drift_mm_s, k_start_rise_mm_s);
}

ActionLevels levelsOf(std::initializer_list<InputAction> held) {
    ActionLevels levels{};
    for (InputAction const a : held) levels[static_cast<std::size_t>(a)] = true;
    return levels;
}

/// \brief One headless client: mapper + body + map, one map() and one step() per tick.
struct Flow {
    GameMap const& map;
    PlayerState state;
    KeymapSettings settings;
    MovementConstraint constraint = freeHeading();
    double yaw = k_along_wall_yaw;
    KeyMapper mapper;
    int tick = 0;

    EgoContext ego() const {
        EgoContext e;
        if (state.live.vitals.armor <= 0) return e;
        e.has_body = true;
        e.grounded = state.live.body.grounded;
        e.attached = state.live.body.ski_locked;
        e.jetting = state.live.body.jetting;
        e.skiing = state.live.body.skiing;
        e.weapons = state.spawn.loadout.weapons;
        e.current_slot = state.live.slots.current;
        e.arm_item = state.live.arm.item;
        e.suit_type = state.spawn.suit_type;
        std::vector<StructurePrimitive> const solids = worldSolids(map, {});
        if (std::optional<Vec3<double>> const n = skiLockFaceNear(state, map, solids)) {
            e.facing_face_normal = Vec3d{n->x, n->y, n->z};
        }
        return e;
    }

    void once(ActionLevels const& levels) {
        ++tick;
        TickPoint const now = tickFromNanos(static_cast<std::int64_t>(tick) * k_physics_tick_ns);
        PlayerInputState const in =
            mapper.map(levels, ego(), settings, now, Vec3d{}, MouseLookAngles{yaw, 0.0});
        std::vector<StructurePrimitive> const solids = worldSolids(map, {});
        state = step(state, in, now, map, constraint, solids).state;
    }

    bool locked() const { return state.live.body.ski_locked; }
};

/// \brief Steps with `levels` until the capsule first comes within reach of `wall`, then up to
///   the lock window more; whether it is locked by then. Fails when reach never comes.
bool locksWithinWindow(Flow* f, ActionLevels const& levels, int wall) {
    int t = 0;
    while (gapMm(f->state, wall) > k_reach_mm) {
        if (++t > k_max_ticks) {
            ADD_FAILURE() << "never reached wall " << wall;
            return false;
        }
        f->once(levels);
        if (f->locked()) return true;
    }
    for (int w = 0; w < k_lock_window_ticks; ++w) {
        if (f->locked()) return true;
        f->once(levels);
    }
    return f->locked();
}

/// \brief Steps `ticks` ticks with `levels`; whether the body was locked on any of them.
bool everLocked(Flow* f, ActionLevels const& levels, int ticks) {
    bool any = false;
    for (int t = 0; t < ticks; ++t) {
        f->once(levels);
        any = any || f->locked();
    }
    return any;
}

KeymapSettings holdSki() {
    KeymapSettings s;
    s.attach_mode = AttachMode::k_hold;
    s.attach_with_ski = true;
    return s;
}
KeymapSettings holdKey() {
    KeymapSettings s;
    s.attach_mode = AttachMode::k_hold;
    s.attach_with_ski = false;
    return s;
}
KeymapSettings holdDirection() {
    KeymapSettings s;
    s.attach_mode = AttachMode::k_hold;
    s.attach_with_ski = false;
    s.attach_with_direction = true;
    return s;
}
KeymapSettings toggleSki() {
    KeymapSettings s;
    s.attach_mode = AttachMode::k_toggle;
    s.attach_with_ski = true;
    return s;
}

Flow flowFor(suit::SuitType suit, KeymapSettings settings, double yaw) {
    Flow f{corridorMap(), besideWall1(suit)};
    f.settings = settings;
    f.yaw = yaw;
    return f;
}

constexpr InputAction k_ski = InputAction::k_ski;
constexpr InputAction k_fwd = InputAction::k_move_forward;
constexpr InputAction k_left = InputAction::k_move_left;
constexpr InputAction k_jump = InputAction::k_jump;

// Looking along +y, k_move_left points -x: toward wall 1.

// -- Criteria 1-3: ski held before reach ------------------------------------------

TEST(AttachFlowHoldTest, SkiForwardAndTheTowardKeyHeldBeforeReachLockEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Flow f = flowFor(suit, holdSki(), k_along_wall_yaw);
        EXPECT_TRUE(locksWithinWindow(&f, levelsOf({k_ski, k_fwd, k_left}), 1)) << suit::name(suit);
    }
}

TEST(AttachFlowHoldTest, SkiAndForwardAlongTheWallLockEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Flow f = flowFor(suit, holdSki(), k_along_wall_yaw);
        EXPECT_TRUE(locksWithinWindow(&f, levelsOf({k_ski, k_fwd}), 1)) << suit::name(suit);
    }
}

TEST(AttachFlowHoldTest, SkiAndForwardLookingAtTheWallDoNotLockEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Flow f = flowFor(suit, holdSki(), std::numbers::pi);
        EXPECT_FALSE(locksWithinWindow(&f, levelsOf({k_ski, k_fwd}), 1)) << suit::name(suit);
    }
}

// -- Criterion 5: releasing ski -------------------------------------------------------------

struct ModeCell {
    std::string_view name;
    KeymapSettings settings;
    std::vector<InputAction> engage;
};

std::vector<ModeCell> modeCells() {
    return {
        {"hold+ski", holdSki(), {k_ski, k_fwd}},
        {"hold+key", holdKey(), {k_ski, InputAction::k_attach}},
        {"hold+direction", holdDirection(), {k_ski, k_left}},
        {"toggle+ski", toggleSki(), {k_ski, k_fwd}},
    };
}

ActionLevels levelsOf(std::vector<InputAction> const& held, std::optional<InputAction> extra = {}) {
    ActionLevels levels{};
    for (InputAction const a : held) levels[static_cast<std::size_t>(a)] = true;
    if (extra.has_value()) levels[static_cast<std::size_t>(*extra)] = true;
    return levels;
}

ActionLevels without(ActionLevels levels, InputAction a) {
    levels[static_cast<std::size_t>(a)] = false;
    return levels;
}

TEST(AttachFlowModesTest, ReleasingSkiUnlocksInEveryMode) {
    for (ModeCell const& cell : modeCells()) {
        Flow f = flowFor(suit::SuitType::k_light, cell.settings, k_along_wall_yaw);
        ActionLevels const held = levelsOf(cell.engage);
        ASSERT_TRUE(locksWithinWindow(&f, held, 1)) << cell.name;
        f.once(without(held, k_ski));
        if (f.locked()) f.once(without(held, k_ski));
        EXPECT_FALSE(f.locked()) << cell.name;
    }
}

// -- Criterion 6: jump-off and the next wall ---------------------------------------------------

/// \brief `held` with the jump key held too.
ActionLevels withJump(ActionLevels held) {
    held[static_cast<std::size_t>(k_jump)] = true;
    return held;
}

/// \brief Locks on wall 1 with `held`, jumps with all keys still held, and checks the capsule
///   leaves reach within the jump-off window without re-locking wall 1.
void jumpOff(Flow* f, ActionLevels const& held, std::string_view name) {
    ASSERT_TRUE(locksWithinWindow(f, held, 1)) << name;
    for (int t = 0; t < 30 && !f->state.live.body.grounded; ++t) f->once(held);
    ASSERT_TRUE(f->locked() && f->state.live.body.grounded) << name << " never rides the wall";
    ActionLevels const jumping = withJump(held);
    bool left = false;
    for (int t = 0; t < k_jump_off_ticks && !left; ++t) {
        f->once(jumping);
        EXPECT_FALSE(t > 0 && f->locked()) << name << " re-locked at jump-off tick " << t;
        left = gapMm(f->state, 1) > k_reach_mm;
    }
    EXPECT_TRUE(left) << name << " still within reach of wall 1";
    for (int t = 0; t < 60 && gapMm(f->state, 1) < 1500.0; ++t) {
        f->once(jumping);
        EXPECT_FALSE(f->locked() && gapMm(f->state, 1) <= k_reach_mm) << name << " wall 1 again";
    }
}

TEST(AttachFlowJumpTest, AJumpLeavesTheWallAndTheNextWallLocksWithTheSameKeysEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Flow f = flowFor(suit, holdSki(), k_along_wall_yaw);
        ActionLevels const held = levelsOf({k_ski, k_fwd});
        jumpOff(&f, held, suit::name(suit));
        EXPECT_TRUE(locksWithinWindow(&f, withJump(held), 2)) << suit::name(suit);
    }
}

TEST(AttachFlowDefaultsTest, LockOnSkiAndForwardRideJumpOffAndTheNextWallLocksEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Flow f = flowFor(suit, KeymapSettings{}, k_along_wall_yaw);
        ActionLevels const held = levelsOf({k_ski, k_fwd});
        jumpOff(&f, held, suit::name(suit));
        EXPECT_TRUE(locksWithinWindow(&f, withJump(held), 2)) << suit::name(suit);
    }
}

TEST(AttachFlowDefaultsTest, ReleasingSkiLetsGoEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        Flow f = flowFor(suit, KeymapSettings{}, k_along_wall_yaw);
        ASSERT_TRUE(locksWithinWindow(&f, levelsOf({k_ski, k_fwd}), 1)) << suit::name(suit);
        f.once(levelsOf({}));
        if (f.locked()) f.once(levelsOf({}));
        EXPECT_FALSE(f.locked()) << suit::name(suit);
    }
}

// The jump-off clears a toggle, so in toggle mode ski is pressed once more on the way across.
TEST(AttachFlowJumpTest, AJumpLeavesTheWallInEveryModeAndTheNextWallLocks) {
    for (ModeCell const& cell : modeCells()) {
        if (cell.name == "hold+direction") continue;
        Flow f = flowFor(suit::SuitType::k_light, cell.settings, k_along_wall_yaw);
        ActionLevels const held = levelsOf(cell.engage);
        jumpOff(&f, held, cell.name);
        if (cell.settings.attach_mode == AttachMode::k_toggle) {
            f.once(without(withJump(held), k_ski));
        }
        EXPECT_TRUE(locksWithinWindow(&f, withJump(held), 2)) << cell.name;
    }
}

TEST(AttachFlowJumpTest, AJumpLeavesTheWallWithADirectionIntoTheFace) {
    Flow f = flowFor(suit::SuitType::k_light, holdDirection(), k_along_wall_yaw);
    jumpOff(&f, levelsOf({k_ski, k_left}), "hold+direction");
}

// -- Criteria 7-9: the hold and toggle modes ------------------------------------------------

TEST(AttachFlowModesTest, HoldWithSkiLocksOnSkiAndForward) {
    Flow f = flowFor(suit::SuitType::k_light, holdSki(), k_along_wall_yaw);
    EXPECT_TRUE(locksWithinWindow(&f, levelsOf({k_ski, k_fwd}), 1));
}

TEST(AttachFlowModesTest, HoldWithTheAttachKeyLocksOnKeyAndSkiButNotOnSkiAlone) {
    Flow with_key = flowFor(suit::SuitType::k_light, holdKey(), k_along_wall_yaw);
    EXPECT_TRUE(locksWithinWindow(&with_key, levelsOf({k_ski, InputAction::k_attach}), 1));
    Flow ski_only = flowFor(suit::SuitType::k_light, holdKey(), k_along_wall_yaw);
    EXPECT_FALSE(everLocked(&ski_only, levelsOf({k_ski}), 120));
}

TEST(AttachFlowModesTest, ToggleWithSkiLocksOnTheFirstPressAndUnlocksOnTheSecond) {
    Flow f = flowFor(suit::SuitType::k_light, toggleSki(), k_along_wall_yaw);
    ASSERT_TRUE(locksWithinWindow(&f, levelsOf({k_ski, k_fwd}), 1));
    f.once(levelsOf({}));
    f.once(levelsOf({k_ski, k_fwd}));
    f.once(levelsOf({k_ski, k_fwd}));
    EXPECT_FALSE(f.locked());
    EXPECT_FALSE(everLocked(&f, levelsOf({k_ski, k_fwd}), 10))
        << "a lost lock leaves the toggle off";
}

TEST(AttachFlowModesTest, HoldWithDirectionLocksOnSkiAndADirectionIntoTheFace) {
    Flow f = flowFor(suit::SuitType::k_light, holdDirection(), k_along_wall_yaw);
    EXPECT_TRUE(locksWithinWindow(&f, levelsOf({k_ski, k_left}), 1));
}

// -- Criterion 10: clamped sessions ---------------------------------------------------------

TEST(AttachFlowModesTest, AClampedSessionNeverLocksInAnyMode) {
    for (ModeCell const& cell : modeCells()) {
        Flow f = flowFor(suit::SuitType::k_light, cell.settings, k_along_wall_yaw);
        f.constraint = clampedTo(Slice{});
        EXPECT_FALSE(everLocked(&f, levelsOf(cell.engage), 120)) << cell.name;
    }
}

// -- Smoke: the tutorial's first leg-A wall ---------------------------------------------------

GameMap const& tutorialMap() {
    static GameMap const k_map = loadMap("maps/ubd_tutorial.ubdmap");
    return k_map;
}

/// \brief The plan bounding box of the tutorial zone named `name`. \pre It exists.
RegionAabbMm zoneBox(std::string_view name) {
    GameMap const& map = tutorialMap();
    MapZone const& zone = *std::find_if(map.zones.begin(), map.zones.end(),
                                        [&](MapZone const& z) { return z.name == name; });
    return planShapeAabbMm(zone.footprint, map.region_points);
}

/// \brief The tutorial's leg-A walls (boxes whose lower edge is at pillar A's 36 m top, 1 mm,
///   whose x span touches A's rim band, the outer 0.5 m of A's footprint, east of A's centre, and
///   which run from south of A's footprint into it), south to north.
std::vector<StructurePrimitive> legAWalls() {
    constexpr double k_top_z_mm = 36'000.0;
    RegionAabbMm const a = zoneBox("pillar_a");
    double const a_cx = 0.5 * (a.min_x_mm + a.max_x_mm);
    std::vector<StructurePrimitive> walls;
    for (StructurePrimitive const& st : tutorialMap().structures) {
        if (st.kind != StructureKind::k_box) continue;
        if (std::abs(st.center_z_mm - st.half_z_mm - k_top_z_mm) > 1.0) continue;
        if (st.center_x_mm <= a_cx || st.center_x_mm - st.half_x_mm > a.max_x_mm ||
            st.center_x_mm + st.half_x_mm < a.max_x_mm - 500.0) {
            continue;
        }
        if (st.center_y_mm - st.half_y_mm >= a.min_y_mm) continue;
        if (st.center_y_mm + st.half_y_mm <= a.min_y_mm) continue;
        walls.push_back(st);
    }
    std::sort(walls.begin(), walls.end(),
              [](StructurePrimitive const& a, StructurePrimitive const& b) {
                  return a.center_y_mm < b.center_y_mm;
              });
    return walls;
}

/// \brief Whether wall `w` lies west of the line from the roof's NE corner to pillar A's centre
///   (its rider face is then its east face).
bool westOfLegALine(StructurePrimitive const& w) {
    RegionAabbMm const roof = zoneBox("roof");
    RegionAabbMm const a = zoneBox("pillar_a");
    double const a_x = (a.min_x_mm + a.max_x_mm) / 2.0;
    double const a_y = (a.min_y_mm + a.max_y_mm) / 2.0;
    double const t = (w.center_y_mm - roof.max_y_mm) / (a_y - roof.max_y_mm);
    return w.center_x_mm < roof.max_x_mm + t * (a_x - roof.max_x_mm);
}

TEST(AttachFlowTutorialTest, SkiAndForwardAlongTheFirstLegAWallLockOnIt) {
    std::vector<StructurePrimitive> const walls = legAWalls();
    ASSERT_FALSE(walls.empty());
    StructurePrimitive const& w = walls.front();
    bool const west = westOfLegALine(w);
    double const face_x = west ? w.center_x_mm + w.half_x_mm : w.center_x_mm - w.half_x_mm;
    PlayerState start = bodyAt(suit::SuitType::k_light, face_x + (west ? 1000.0 : -1000.0),
                               w.center_y_mm - w.half_y_mm + 1000.0,
                               w.center_z_mm - w.half_z_mm + 2000.0, west ? -2000.0 : 2000.0, 0.0);
    start.live.body.velocity.y = 10'000 * mm / s;
    Flow f{tutorialMap(), start};
    f.yaw = k_along_wall_yaw;
    bool locked = false;
    for (int t = 0; t < 100 && !locked; ++t) {
        f.once(levelsOf({k_ski, k_fwd}));
        locked = f.locked();
    }
    ASSERT_TRUE(locked);
    double const r = radiusMm(suit::SuitType::k_light);
    double const gap = west ? xMm(f.state) - face_x - r : face_x - xMm(f.state) - r;
    EXPECT_LE(gap, k_reach_mm);
}

}  // namespace
}  // namespace unbound
