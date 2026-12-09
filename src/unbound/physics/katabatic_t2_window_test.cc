/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The `katabatic_t2` building window against the suits: every suit's every round-firing weapon
// (the numbered slots and the arm slot as a weapon) leaves, at level aim, from a muzzle and a
// launch-check point whose heights above the upper floor lie inside the window with 0.1 m to
// spare, and the window is lower than every suit's capsule, so no suit fits through.
// The window is found by solid/open probes in its wall, never taken from a constant. Points are
// in metres in a team's base frame B (origin the flag stand, z relative to the flag); world (x, y)
// = manifest (y, -x).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "gtest/gtest.h"
#include "src/unbound/physics/launch_clearance.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

struct Frame {
    double cx_mm;
    double cy_mm;
    double z_mm;
    double yaw_deg;
};

Frame const k_bases[] = {
    {463373.0, -177553.0, 96036.0, -89.9544},
    {-438399.1476877343, 380518.58754203335, 89545.5, -179.909},
};

// The upper floor (the body's top) in B.
constexpr double k_floor_m = 7.0;

Vec3<double> toWorld(Frame const& f, double u, double v, double z) {
    double const yaw = f.yaw_deg * std::numbers::pi / 180.0;
    double const mx = f.cx_mm + 1000.0 * (std::cos(yaw) * u - std::sin(yaw) * v);
    double const my = f.cy_mm + 1000.0 * (std::sin(yaw) * u + std::cos(yaw) * v);
    return Vec3<double>{my, -mx, f.z_mm + 1000.0 * z};
}

bool solid(GameMap const& map, Vec3<double> const& p) {
    for (StructurePrimitive const& s : map.structures) {
        if (structureContainsPoint(s, p)) {
            return true;
        }
    }
    return false;
}

// The window's open run in the wall at B (14, 24), probed every 0.05 m: the lowest and highest
// open probe.
struct OpenRun {
    double bottom_m;
    double top_m;
};

std::optional<OpenRun> windowRun(GameMap const& map, Frame const& f) {
    std::optional<OpenRun> run;
    for (int i = 1; i * 0.05 < 5.0; ++i) {
        double const z = k_floor_m + i * 0.05;
        bool const open = !solid(map, toWorld(f, 14.0, 24.0, z));
        if (open && !run) {
            run = OpenRun{z, z};
        } else if (open && run && z - run->top_m < 0.051) {
            run->top_m = z;
        } else if (!open && run) {
            break;
        }
    }
    return run;
}

// Heights above the feet of the muzzle and of its launch-check point, for `suit` holding `w` in
// `slot`, at level aim.
struct Extremes {
    Length lo = 1e9 * mm;
    Length hi = -1e9 * mm;
    int count = 0;
    void add(Length h) {
        lo = std::min(lo, h);
        hi = std::max(hi, h);
    }
};

void addShot(Extremes& ex, suit::SuitType suit, InventorySlot slot, weapon::WeaponType w) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
    state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = w;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    Vec3<double> const dir{1.0, 0.0, 0.0};
    WeaponAim const aim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
    Vec3<Length> const muzzle = muzzlePoint(state, aim, 0);
    ex.add(muzzle.z);
    Vec3Point<ExactLength> const origin{
        exactLengthFromMm(std::llround(muzzle.x.numerical_value_in(mm))),
        exactLengthFromMm(std::llround(muzzle.y.numerical_value_in(mm))),
        exactLengthFromMm(std::llround(muzzle.z.numerical_value_in(mm)))};
    Vec3Point<ExactLength> const safe = launchSafePoint(state, origin);
    ex.add(Length{safe.z});
    ++ex.count;
}

Extremes shotHeights() {
    Extremes ex;
    for (auto s = 0; s < static_cast<int>(suit::SuitType::k_count); ++s) {
        auto const suit = static_cast<suit::SuitType>(s);
        Loadout empty;
        empty.suit = suit;
        empty.weapons.fill(weapon::WeaponType::k_none);
        for (auto i = 1; i < static_cast<int>(weapon::WeaponType::k_count); ++i) {
            auto const w = static_cast<weapon::WeaponType>(i);
            if (weapon::isMeleeWeapon(w)) {
                continue;
            }
            for (InventorySlot slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                       InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
                if (weaponFitsLoadout(empty, slot, w)) {
                    addShot(ex, suit, InventorySlot::k_weapon_1, w);
                    break;
                }
            }
            if (weaponFitsLoadout(empty, InventorySlot::k_arm, w) &&
                armItemForWeapon(w) == ArmItem::k_weapon) {
                addShot(ex, suit, InventorySlot::k_arm, w);
            }
        }
    }
    return ex;
}

TEST(KatabaticT2WindowTest, EverySuitShootsThroughAndNoneFits) {
    GameMap const map = loadMap("maps/katabatic_t2.map.ubd");
    Extremes const ex = shotHeights();
    ASSERT_GT(ex.count, 0);
    ASSERT_TRUE(ex.lo <= ex.hi);
    Length const floor = k_floor_m * 1000.0 * mm;
    for (Frame const& f : k_bases) {
        for (double s : {1.0, -1.0}) {
            Frame const probe = f;
            // The image building's window is at B (-14, -24): rotate the frame half a turn.
            Frame const image{probe.cx_mm, probe.cy_mm, probe.z_mm, probe.yaw_deg + 180.0};
            std::optional<OpenRun> const run = windowRun(map, s > 0 ? probe : image);
            ASSERT_TRUE(run.has_value()) << "no window in the wall, s " << s;
            Length const bottom = run->bottom_m * 1000.0 * mm;
            Length const top = run->top_m * 1000.0 * mm;
            EXPECT_TRUE(bottom <= floor + ex.lo - 100.0 * mm)
                << "window bottom " << run->bottom_m << " m, lowest shot "
                << ex.lo.numerical_value_in(mm) << " mm above the floor";
            EXPECT_TRUE(top >= floor + ex.hi + 100.0 * mm)
                << "window top " << run->top_m << " m, highest shot "
                << ex.hi.numerical_value_in(mm) << " mm above the floor";
            // The probes bound the opening to within one step on each side.
            Length const height = top - bottom + 100.0 * mm;
            for (auto i = 0; i < static_cast<int>(suit::SuitType::k_count); ++i) {
                auto const suit = static_cast<suit::SuitType>(i);
                EXPECT_TRUE(height < Length{suitCapsule(suit).heightMm()})
                    << "suit " << i << " fits through a window " << height.numerical_value_in(mm)
                    << " mm tall";
            }
        }
    }
}

}  // namespace
}  // namespace unbound
