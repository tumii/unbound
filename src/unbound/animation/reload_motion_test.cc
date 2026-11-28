// reloadMotion (weapon_progress.hpp), the shotgun break
// (shotgunBreakRad, weaponPartPoses' break_rad), the pistol magazine (pistolMagazinePose) and the
// left hand's k_reload hold in humanArmPoses. Timers are read symbolically from the weapon tables,
// never as millisecond figures.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/reload_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using weapon::WeaponType;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

constexpr InventorySlot k_slot = InventorySlot::k_weapon_1;
constexpr std::size_t k_index = static_cast<std::size_t>(k_slot);

void expectVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual, Length tolerance) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, tolerance);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, tolerance);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, tolerance);
}

void expectDirNear(Vec3<double> const& expected, Vec3<double> const& actual) {
    EXPECT_NEAR(expected.x, actual.x, 1e-9);
    EXPECT_NEAR(expected.y, actual.y, 1e-9);
    EXPECT_NEAR(expected.z, actual.z, 1e-9);
}

Length reachOf(suit::SuitType suit) {
    BodyProportions const& body = suitGeometry(suit).body_proportions;
    return MilliMeterF64{body.upper_arm_length + body.forearm_length};
}

double breakMaxRad() {
    return static_cast<double>(k_shotgun_break_deg.numerical_value_in(deg)) * std::numbers::pi /
           180.0;
}

// `suit`'s default loadout with `held` in the first weapon slot, which is current; no switch.
PlayerState holding(suit::SuitType suit, WeaponType held) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons = defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons[k_index] = held;
    state.live.slots.current = static_cast<std::uint8_t>(k_slot);
    return state;
}

NanosecondI64 scaled(NanosecondI64 total, double fraction) {
    return static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * fraction)) *
           ns;
}

// A pistol whose magazine reload has run `p` of `magazineReload(k_pistol)`.
PlayerState pistolReloadAt(suit::SuitType suit, double p) {
    PlayerState state = holding(suit, WeaponType::k_pistol);
    state.live.slots.magazine_reload_remaining[k_index] =
        scaled(magazineReload(WeaponType::k_pistol), 1.0 - p);
    return state;
}

// A shotgun whose fire cooldown has run `p` of its `cooldown`.
PlayerState shotgunBreakAt(suit::SuitType suit, double p) {
    PlayerState state = holding(suit, WeaponType::k_shotgun);
    state.live.slots.cooldown_remaining[k_index] =
        scaled(weapon::describe(WeaponType::k_shotgun).cooldown, 1.0 - p);
    return state;
}

// A level aim along `yaw_deg` from `state`'s eye, target 10 m out.
WeaponAim levelAim(PlayerState const& state, double yaw_deg) {
    double const yaw = yaw_deg * std::numbers::pi / 180.0;
    Vec3<double> const view{std::cos(yaw), std::sin(yaw), 0.0};
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

// --- reloadMotion ---

// ISSUE 26-10-01-13 Body-motion and gun-roll test gaps
TEST(ReloadMotionTest, APistolReloadingInTheCurrentSlotRunsWithTheElapsedShareOfItsReload) {
    for (double const p : {0.0, 0.25, 0.5, 0.99}) {
        std::optional<ReloadMotion> const motion =
            reloadMotion(pistolReloadAt(suit::SuitType::k_light, p), k_now);
        ASSERT_TRUE(motion.has_value()) << p;
        EXPECT_EQ(motion->kind, ReloadKind::k_pistol_magazine);
        EXPECT_NEAR(motion->progress, p, 1e-9);
    }
}

TEST(ReloadMotionTest, APistolRemainingAboveItsReloadIsClampedToZero) {
    std::optional<ReloadMotion> const motion =
        reloadMotion(pistolReloadAt(suit::SuitType::k_light, -1.0), k_now);
    ASSERT_TRUE(motion.has_value());
    EXPECT_EQ(motion->kind, ReloadKind::k_pistol_magazine);
    EXPECT_EQ(motion->progress, 0.0);
}

TEST(ReloadMotionTest, APistolWithAFullMagazineHasNoMotionEvenWhileItsFireCoolsDown) {
    PlayerState state = holding(suit::SuitType::k_light, WeaponType::k_pistol);
    EXPECT_FALSE(reloadMotion(state, k_now).has_value());
    state.live.slots.cooldown_remaining[k_index] = weapon::describe(WeaponType::k_pistol).cooldown;
    EXPECT_FALSE(reloadMotion(state, k_now).has_value());
}

TEST(ReloadMotionTest, ARevolverReloadRunsOverItsOwnReloadAsAMagazineChange) {
    NanosecondI64 const reload = magazineReload(WeaponType::k_revolver);
    ASSERT_GT(reload, 1 * ns);
    PlayerState state = holding(suit::SuitType::k_light, WeaponType::k_revolver);
    struct Case {
        NanosecondI64 remaining;
        double progress;
    };
    for (Case const c : {Case{reload, 0.0}, Case{reload / 2, 0.5}}) {
        state.live.slots.magazine_reload_remaining[k_index] = c.remaining;
        std::optional<ReloadMotion> const motion = reloadMotion(state, k_now);
        ASSERT_TRUE(motion.has_value()) << c.progress;
        EXPECT_EQ(motion->kind, ReloadKind::k_pistol_magazine);
        EXPECT_NEAR(motion->progress, c.progress, 1e-9);
    }
    state.live.slots.magazine_reload_remaining[k_index] = 1 * ns;
    std::optional<ReloadMotion> const last = reloadMotion(state, k_now);
    ASSERT_TRUE(last.has_value());
    EXPECT_EQ(last->kind, ReloadKind::k_pistol_magazine);
    EXPECT_LT(last->progress, 1.0);
    EXPECT_GT(last->progress, 0.99);
}

TEST(ReloadMotionTest, ARevolverNotReloadingHasNoMotion) {
    PlayerState state = holding(suit::SuitType::k_light, WeaponType::k_revolver);
    EXPECT_FALSE(reloadMotion(state, k_now).has_value());
    state.live.slots.cooldown_remaining[k_index] =
        weapon::describe(WeaponType::k_revolver).cooldown;
    EXPECT_FALSE(reloadMotion(state, k_now).has_value());
}

TEST(ReloadMotionTest, AShotgunInItsWaitBreaksWithTheElapsedShareOfItsCooldown) {
    for (double const p : {0.0, 0.3, 0.75, 0.99}) {
        std::optional<ReloadMotion> const motion =
            reloadMotion(shotgunBreakAt(suit::SuitType::k_heavy, p), k_now);
        ASSERT_TRUE(motion.has_value()) << p;
        EXPECT_EQ(motion->kind, ReloadKind::k_shotgun_break);
        EXPECT_NEAR(motion->progress, p, 1e-9);
    }
}

// A switch may leave the cooldown above the weapon's own: the progress is clamped to 0.
TEST(ReloadMotionTest, AShotgunCooldownAboveItsOwnIsClampedToZero) {
    std::optional<ReloadMotion> const motion =
        reloadMotion(shotgunBreakAt(suit::SuitType::k_heavy, -0.5), k_now);
    ASSERT_TRUE(motion.has_value());
    EXPECT_EQ(motion->kind, ReloadKind::k_shotgun_break);
    EXPECT_EQ(motion->progress, 0.0);
}

TEST(ReloadMotionTest, AReadyShotgunHasNoMotion) {
    EXPECT_FALSE(reloadMotion(holding(suit::SuitType::k_heavy, WeaponType::k_shotgun), k_now));
}

TEST(ReloadMotionTest, AnyOtherWeaponWithATimerRunningHasNoMotion) {
    for (WeaponType const type : {WeaponType::k_chaingun_s, WeaponType::k_disc_launcher_m,
                                  WeaponType::k_impaler_m, WeaponType::k_railgun}) {
        PlayerState state = holding(suit::SuitType::k_heavy, type);
        state.live.slots.cooldown_remaining[k_index] = weapon::describe(type).cooldown;
        state.live.slots.magazine_reload_remaining[k_index] = 100'000'000 * ns;
        EXPECT_FALSE(reloadMotion(state, k_now).has_value()) << weapon::name(type);
    }
    PlayerState empty = holding(suit::SuitType::k_heavy, WeaponType::k_none);
    empty.live.slots.cooldown_remaining[k_index] = 100'000'000 * ns;
    EXPECT_FALSE(reloadMotion(empty, k_now).has_value());
}

TEST(ReloadMotionTest, NoMotionWhileASwitchIsInProgressAndItPlaysOnceTheSwitchIsDone) {
    for (PlayerState state : {pistolReloadAt(suit::SuitType::k_medium, 0.5),
                              shotgunBreakAt(suit::SuitType::k_medium, 0.5)}) {
        state.live.slots.switched_at = k_now;
        ASSERT_LT(slotSwitchProgress(state, k_now), 1.0);
        EXPECT_FALSE(reloadMotion(state, k_now).has_value());
        state.live.slots.switched_at = k_now - 10'000'000'000 * ns;
        ASSERT_EQ(slotSwitchProgress(state, k_now), 1.0);
        EXPECT_TRUE(reloadMotion(state, k_now).has_value());
    }
}

TEST(ReloadMotionTest, ANonCurrentSlotNeverAnimates) {
    for (PlayerState state : {pistolReloadAt(suit::SuitType::k_light, 0.5),
                              shotgunBreakAt(suit::SuitType::k_light, 0.5)}) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
            WeaponType::k_disc_launcher_s;
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        EXPECT_FALSE(reloadMotion(state, k_now).has_value());
    }
}

// reloadMotion has a value exactly when the left hand works a side-arm reload (left_hand.hpp),
// over the classes leftHandReloading names.
TEST(ReloadMotionTest, HasAValueExactlyWhenTheLeftHandIsReloading) {
    std::vector<PlayerState> states;
    for (suit::SuitType const suit : k_suits) {
        for (PlayerState const& reloading :
             {pistolReloadAt(suit, 0.5), shotgunBreakAt(suit, 0.5)}) {
            states.push_back(reloading);
            PlayerState one_left = reloading;
            one_left.live.slots.magazine_reload_remaining[k_index] = std::min(
                one_left.live.slots.magazine_reload_remaining[k_index], NanosecondI64{1 * ns});
            one_left.live.slots.cooldown_remaining[k_index] =
                std::min(one_left.live.slots.cooldown_remaining[k_index], NanosecondI64{1 * ns});
            states.push_back(one_left);
            PlayerState switching = reloading;
            switching.live.slots.switched_at = k_now;
            states.push_back(switching);
            PlayerState lance = reloading;
            lance.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
                WeaponType::k_speed_lance;
            lance.live.melee.deployed = true;
            states.push_back(lance);
            PlayerState other_slot = reloading;
            other_slot.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
                WeaponType::k_disc_launcher_s;
            other_slot.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
            states.push_back(other_slot);
        }
        PlayerState cooling_pistol = holding(suit, WeaponType::k_pistol);
        cooling_pistol.live.slots.cooldown_remaining[k_index] =
            weapon::describe(WeaponType::k_pistol).cooldown;
        states.push_back(cooling_pistol);
        states.push_back(holding(suit, WeaponType::k_shotgun));
        for (WeaponType const type :
             {WeaponType::k_chaingun_s, WeaponType::k_disc_launcher_m, WeaponType::k_none}) {
            PlayerState other = holding(suit, type);
            other.live.slots.cooldown_remaining[k_index] = 100'000'000 * ns;
            other.live.slots.magazine_reload_remaining[k_index] = 100'000'000 * ns;
            states.push_back(other);
        }
    }
    bool seen_true = false;
    bool seen_false = false;
    for (std::size_t i = 0; i < states.size(); ++i) {
        bool const reloading = leftHandReloading(states[i], k_now);
        (reloading ? seen_true : seen_false) = true;
        EXPECT_EQ(reloadMotion(states[i], k_now).has_value(), reloading) << "case " << i;
    }
    EXPECT_TRUE(seen_true);
    EXPECT_TRUE(seen_false);
}

// --- slotSwitchInProgress against slotSwitchProgress ---

// For every now >= switched_at, a draw is in progress exactly while its progress is below 1, on
// every suit and every slot.
TEST(SlotSwitchInProgressTest, AgreesWithTheProgressBelowOne) {
    for (suit::SuitType const suit : k_suits) {
        for (std::size_t s = 0; s < k_inventory_slot_count; ++s) {
            PlayerState state = holding(suit, WeaponType::k_pistol);
            state.live.slots.current = static_cast<std::uint8_t>(s);
            state.live.slots.switched_at = k_now;
            NanosecondI64 const d = slotSwitchDuration(suit, state.spawn.loadout.weapons,
                                                       static_cast<InventorySlot>(s));
            std::vector<TickPoint> nows = {k_now, k_now + 1 * ns, k_now + d - 1 * ns, k_now + d,
                                           k_now + d + 1 * ns};
            for (std::int64_t ms = 0; ms * 1'000'000 * ns <= 2 * d; ++ms)
                nows.push_back(k_now + ms * 1'000'000 * ns);
            for (TickPoint const now : nows) {
                EXPECT_EQ(slotSwitchInProgress(state, now), slotSwitchProgress(state, now) < 1.0)
                    << suit::name(suit) << " slot " << s << " at " << toNanos(now - k_now) << " ns";
            }
        }
    }
}

// --- shotgunBreakRad ---

TEST(ShotgunBreakRadTest, OpensOverTheFirstQuarterStaysOpenAndClosesOverTheLast) {
    struct Case {
        double p;
        double share;
    };
    for (Case const c : {Case{0.0, 0.0}, Case{0.125, 0.5}, Case{0.25, 1.0}, Case{0.5, 1.0},
                         Case{0.75, 1.0}, Case{0.875, 0.5}, Case{1.0, 0.0}}) {
        PlayerState const state = shotgunBreakAt(suit::SuitType::k_heavy, c.p);
        EXPECT_NEAR(shotgunBreakRad(state, k_slot, k_now), c.share * breakMaxRad(), 1e-6)
            << "p " << c.p;
    }
}

TEST(ShotgunBreakRadTest, StaysWithinZeroAndTheDocumentedMaximum) {
    for (int i = 0; i <= 100; ++i) {
        double const rad =
            shotgunBreakRad(shotgunBreakAt(suit::SuitType::k_heavy, i / 100.0), k_slot, k_now);
        EXPECT_GE(rad, 0.0) << i;
        EXPECT_LE(rad, breakMaxRad() + 1e-12) << i;
    }
}

TEST(ShotgunBreakRadTest, IsZeroForAnotherSlotAnotherWeaponOrASwitch) {
    PlayerState const breaking = shotgunBreakAt(suit::SuitType::k_heavy, 0.5);
    EXPECT_EQ(shotgunBreakRad(breaking, InventorySlot::k_weapon_2, k_now), 0.0);
    EXPECT_EQ(shotgunBreakRad(pistolReloadAt(suit::SuitType::k_heavy, 0.5), k_slot, k_now), 0.0);
    PlayerState switching = breaking;
    switching.live.slots.switched_at = k_now;
    EXPECT_EQ(shotgunBreakRad(switching, k_slot, k_now), 0.0);
}

// --- weaponPartPoses' break_rad ---

// A tilted, off-origin shotgun envelope with an orthonormal basis.
WeaponBoxPose tiltedShotgun() {
    Vec3<double> const forward = normalized(Vec3<double>{1.0, 2.0, 0.5});
    Vec3<double> const right = normalized(cross(forward, Vec3<double>{0.0, 0.0, 1.0}));
    return WeaponBoxPose{Vec3<Length>{300.0 * mm, -120.0 * mm, 1400.0 * mm}, forward, right,
                         cross(right, forward),
                         weaponFrameVec(weaponBoxHalfExtents(WeaponType::k_shotgun))};
}

// The hinge line's point on the envelope: the rear edge of its bottom face, at right = 0.
Vec3<Length> hingePoint(WeaponBoxPose const& e) {
    return e.center - e.up * e.half_extents.y - e.forward * e.half_extents.z;
}

Vec3<Length> localToWorld(WeaponBoxPose const& p, Vec3<Length> const& q) {
    return p.center + p.right * q.x + p.up * q.y + p.forward * q.z;
}

Vec3<Length> worldToLocal(WeaponBoxPose const& p, Vec3<Length> const& w) {
    Vec3<Length> const d = w - p.center;
    return Vec3<Length>{dot(d, p.right), dot(d, p.up), dot(d, p.forward)};
}

TEST(WeaponPartPosesBreakTest, TheShotgunsTwoBarrelsAreItsBreakingParts) {
    std::size_t breaking = 0;
    for (WeaponPart const& part : weaponParts(WeaponType::k_shotgun)) {
        if (part.breaks) ++breaking;
    }
    EXPECT_EQ(breaking, 2u);
}

// A breaking part moves rigidly about the hinge line: every point of it keeps its place in the
// part's own frame, the hinge point stays put, and the muzzle end tips down by exactly break_rad.
TEST(WeaponPartPosesBreakTest, BarrelsRotateRigidlyAboutTheFixedHingeMuzzleDown) {
    WeaponBoxPose const envelope = tiltedShotgun();
    Vec3<Length> const hinge = hingePoint(envelope);
    WeaponPartPoses const closed =
        weaponPartPoses(envelope, WeaponType::k_shotgun, 0.0, 0.0, 0.0,
                        weapon::describe(WeaponType::k_shotgun).category);
    std::span<WeaponPart const> const parts = weaponParts(WeaponType::k_shotgun);
    for (double const b : {0.1, 0.4, breakMaxRad()}) {
        WeaponPartPoses const open =
            weaponPartPoses(envelope, WeaponType::k_shotgun, 0.0, 0.0, b,
                            weapon::describe(WeaponType::k_shotgun).category);
        ASSERT_EQ(open.count, closed.count);
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (!parts[i].breaks) continue;
            SCOPED_TRACE("b " + std::to_string(b) + " part " + std::to_string(i));
            WeaponBoxPose const& before = closed.parts[i].pose;
            WeaponBoxPose const& after = open.parts[i].pose;
            // The hinge point, in the part's own frame, maps to the same world point.
            expectVecNear(hinge, localToWorld(after, worldToLocal(before, hinge)), k_tol);
            // So does any corner keep its distance to the hinge line (rigid rotation).
            Vec3<Length> const corner{before.half_extents.x, before.half_extents.y,
                                      before.half_extents.z};
            Length const before_off =
                magnitude(cross(localToWorld(before, corner) - hinge, envelope.right));
            Length const after_off =
                magnitude(cross(localToWorld(after, corner) - hinge, envelope.right));
            EXPECT_QUANTITY_NEAR(before_off, after_off, k_tol);
            expectDirNear(before.right, after.right);
            EXPECT_NEAR(dot(after.forward, before.forward), std::cos(b), 1e-9);
            EXPECT_NEAR(dot(after.forward, envelope.up), -std::sin(b), 1e-9);
            EXPECT_NEAR(dot(after.up, after.forward), 0.0, 1e-9);
            expectVecNear(before.half_extents, after.half_extents, k_tol);
        }
    }
}

TEST(WeaponPartPosesBreakTest, NonBreakingPartsAndTheTriggerNeverMoveWithTheBreak) {
    for (WeaponType const type :
         {WeaponType::k_pistol, WeaponType::k_shotgun, WeaponType::k_chaingun_s,
          WeaponType::k_chaingun_l, WeaponType::k_impaler_m, WeaponType::k_disc_launcher_s,
          WeaponType::k_railgun, WeaponType::k_mortar}) {
        WeaponBoxPose envelope = tiltedShotgun();
        envelope.half_extents = weaponFrameVec(weaponBoxHalfExtents(type));
        std::span<WeaponPart const> const parts = weaponParts(type);
        WeaponPartPoses const rest =
            weaponPartPoses(envelope, type, 0.3, 0.0, 0.0, weapon::describe(type).category);
        for (double const b : {0.2, 1.0, -0.5}) {
            WeaponPartPoses const moved =
                weaponPartPoses(envelope, type, 0.3, 0.0, b, weapon::describe(type).category);
            ASSERT_EQ(rest.count, moved.count) << weapon::name(type);
            for (std::size_t i = 0; i < rest.count; ++i) {
                if (i < parts.size() && parts[i].breaks) continue;
                SCOPED_TRACE(std::string(weapon::name(type)) + " part " + std::to_string(i));
                expectVecNear(rest.parts[i].pose.center, moved.parts[i].pose.center, k_tol);
                expectDirNear(rest.parts[i].pose.forward, moved.parts[i].pose.forward);
                expectDirNear(rest.parts[i].pose.up, moved.parts[i].pose.up);
            }
        }
    }
}

// shotgunBreechPoint is the mean of the breaking parts' rear-face centres.
TEST(ShotgunBreechPointTest, IsTheMeanOfTheBrokenBarrelsRearFaceCentres) {
    WeaponBoxPose const envelope = tiltedShotgun();
    std::span<WeaponPart const> const parts = weaponParts(WeaponType::k_shotgun);
    for (double const b : {0.0, 0.3, breakMaxRad()}) {
        WeaponPartPoses const posed =
            weaponPartPoses(envelope, WeaponType::k_shotgun, 0.0, 0.0, b,
                            weapon::describe(WeaponType::k_shotgun).category);
        Vec3<Length> sum{0.0 * mm, 0.0 * mm, 0.0 * mm};
        double count = 0.0;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (!parts[i].breaks) continue;
            WeaponBoxPose const& p = posed.parts[i].pose;
            sum = sum + (p.center - p.forward * p.half_extents.z);
            count += 1.0;
        }
        ASSERT_GT(count, 0.0);
        expectVecNear(sum * (1.0 / count), detail::shotgunBreechPoint(envelope, b), k_tol);
    }
}

// --- pistolMagazineCenter's named points ---

TEST(PistolMagazineCenterTest, SlidesOutDropsComesBackAndSeatsAtTheFifths) {
    WeaponBoxPose envelope = tiltedShotgun();
    envelope.half_extents = weaponFrameVec(weaponBoxHalfExtents(WeaponType::k_pistol));
    Vec3<Length> const seated = triggerGripPoint(envelope, WeaponType::k_pistol) -
                                envelope.up * MilliMeterF64{k_pistol_magazine_seat_drop};
    Vec3<Length> const out = seated - envelope.up * k_pistol_magazine_out_mm;
    Vec3<Length> const dropped =
        out - Vec3<Length>{0.0 * mm, 0.0 * mm, MilliMeterF64{k_pistol_magazine_drop_mm}};
    expectVecNear(seated, *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.0),
                  k_tol);
    expectVecNear(seated, *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, -0.3),
                  k_tol);
    expectVecNear(out, *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.2), k_tol);
    expectVecNear(dropped, *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.4),
                  k_tol);
    expectVecNear(out, *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.6), k_tol);
    expectVecNear(seated, *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.8 - 1e-9),
                  1e-3 * mm);
    EXPECT_FALSE(detail::pistolMagazineCenter(envelope, WeaponType::k_pistol,
                                              k_pistol_magazine_seated_from));
    EXPECT_FALSE(detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 1.0));
    // Linear within a fifth: the midpoint of [0.2, 0.4) is halfway from out to dropped.
    expectVecNear(out + (dropped - out) * 0.5,
                  *detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.3), k_tol);
}

// The revolver's magazine path is the pistol's schedule seated on the revolver's own trigger
// point, which is not the pistol's on the same box.
TEST(PistolMagazineCenterTest, ARevolverSeatsOnItsOwnTriggerPointAtTheSameFifths) {
    WeaponBoxPose envelope = tiltedShotgun();
    envelope.half_extents = weaponFrameVec(weaponBoxHalfExtents(WeaponType::k_revolver));
    Vec3<Length> const drop = envelope.up * MilliMeterF64{k_pistol_magazine_seat_drop};
    Vec3<Length> const seated = triggerGripPoint(envelope, WeaponType::k_revolver) - drop;
    Vec3<Length> const pistol_seated = triggerGripPoint(envelope, WeaponType::k_pistol) - drop;
    EXPECT_GT(magnitude(seated - pistol_seated), 1.0 * mm);
    Vec3<Length> const out = seated - envelope.up * k_pistol_magazine_out_mm;
    Vec3<Length> const dropped =
        out - Vec3<Length>{0.0 * mm, 0.0 * mm, MilliMeterF64{k_pistol_magazine_drop_mm}};
    auto const at = [&](double p) {
        return detail::pistolMagazineCenter(envelope, WeaponType::k_revolver, p);
    };
    expectVecNear(seated, *at(0.0), k_tol);
    expectVecNear(seated, *at(-0.3), k_tol);
    expectVecNear(out, *at(0.2), k_tol);
    expectVecNear(dropped, *at(0.4), k_tol);
    expectVecNear(out, *at(0.6), k_tol);
    expectVecNear(out + (dropped - out) * 0.5, *at(0.3), k_tol);
    expectVecNear(seated, *at(0.8 - 1e-9), 1e-3 * mm);
    EXPECT_FALSE(at(k_pistol_magazine_seated_from));
    EXPECT_FALSE(at(1.0));
}

// --- pistolMagazinePose ---

TEST(PistolMagazinePoseTest, IsAbsentOutsideARunningPistolReloadAndOnceSeated) {
    PlayerState const idle = holding(suit::SuitType::k_light, WeaponType::k_pistol);
    EXPECT_FALSE(pistolMagazinePose(idle, levelAim(idle, 0.0), k_now).has_value());
    for (double const p : {0.8, 0.9, 0.999}) {
        PlayerState const state = pistolReloadAt(suit::SuitType::k_light, p);
        EXPECT_FALSE(pistolMagazinePose(state, levelAim(state, 0.0), k_now).has_value()) << p;
    }
    PlayerState const shotgun = shotgunBreakAt(suit::SuitType::k_light, 0.5);
    EXPECT_FALSE(pistolMagazinePose(shotgun, levelAim(shotgun, 0.0), k_now).has_value());
    PlayerState switching = pistolReloadAt(suit::SuitType::k_light, 0.5);
    AgentPresentation switched_from;
    switched_from.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    switching.live.slots.switched_at = k_now;
    EXPECT_FALSE(pistolMagazinePose(switching, levelAim(switching, 0.0), k_now, {}, switched_from)
                     .has_value());
}

// A revolver at the start of its magazine reload shows the magazine on the seat under the
// revolver's own trigger point (where the out point is within the left arm's reach; elsewhere it is
// not drawn yet).
TEST(PistolMagazinePoseTest, ARevolverReloadStartsOnTheRevolversTriggerPoint) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : {0.0, 125.0}) {
            PlayerState state = holding(suit, WeaponType::k_revolver);
            state.live.slots.magazine_reload_remaining[k_index] =
                magazineReload(WeaponType::k_revolver);
            WeaponAim const aim = levelAim(state, yaw);
            SCOPED_TRACE("suit " + std::to_string(static_cast<int>(suit)) + " yaw " +
                         std::to_string(yaw));
            std::optional<ReloadMotion> const motion = reloadMotion(state, k_now);
            ASSERT_TRUE(motion.has_value());
            ASSERT_EQ(motion->kind, ReloadKind::k_pistol_magazine);
            WeaponBoxPose const held = heldWeaponPose(state, aim);
            HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
            Vec3<Length> const out =
                *detail::pistolMagazineCenter(held, WeaponType::k_revolver, k_reload_hand_in);
            std::optional<WeaponBoxPose> const magazine = pistolMagazinePose(state, aim, k_now);
            if (magnitude(out - left.shoulder) > reachOf(suit)) {
                EXPECT_FALSE(magazine.has_value());
                continue;
            }
            ASSERT_TRUE(magazine.has_value());
            expectVecNear(triggerGripPoint(held, WeaponType::k_revolver) -
                              held.up * MilliMeterF64{k_pistol_magazine_seat_drop},
                          magazine->center, k_tol);
        }
    }
}

// From 0.2 to 0.8 the magazine rides just ahead of the closed left
// hand (`b + t + e` along the hand's forward from the palm centre), and the palm
// is on the named point where its wrist is within the arm's reach, else the wrist is at full reach
// toward the point's wrist.
TEST(PistolMagazinePoseTest, RidesInTheLeftHandOnTheScheduleClampedToReachOnEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : {0.0, 125.0}) {
            for (int i = 0; i < 60; ++i) {
                double const p = 0.2 + 1e-6 + (0.6 * i / 60.0);  // past the timer's ns rounding
                PlayerState const state = pistolReloadAt(suit, p);
                WeaponAim const aim = levelAim(state, yaw);
                SCOPED_TRACE("suit " + std::to_string(static_cast<int>(suit)) + " p " +
                             std::to_string(p));
                std::optional<WeaponBoxPose> const magazine = pistolMagazinePose(state, aim, k_now);
                ASSERT_TRUE(magazine.has_value());
                HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                EXPECT_EQ(left.hold, HandHold::k_reload);
                HandGeometry const& hand = suitHand(suit);
                Length const ahead =
                    MilliMeterF64{
                        hand.palm_half.forward +
                        hand.digits[static_cast<std::size_t>(Digit::k_index)].half_thickness} +
                    magnitude(weaponFrameVec(k_pistol_magazine_half_extents));
                expectVecNear(palmCenter(suit, left) + left.hand_forward * ahead, magazine->center,
                              k_tol);
                WeaponBoxPose const held = heldWeaponPose(state, aim);
                Vec3<Length> const named =
                    *detail::pistolMagazineCenter(held, WeaponType::k_pistol, p);
                Length const to_palm = MilliMeterF64{hand.wrist_to_palm};
                expectVecNear(detail::clampedToReach(left.shoulder, named - held.forward * to_palm,
                                                     reachOf(suit)),
                              left.wrist, k_tol);
                EXPECT_LE(magnitude(left.wrist - left.shoulder), reachOf(suit) + k_tol);
            }
        }
    }
}

// Before 0.2 the magazine slides straight down out of the grip (when the out point is within
// reach), and it sits on its seat (the seated magazine's centre) at p = 0.
TEST(PistolMagazinePoseTest, SlidesOutOfTheGripBeforeTheHandTakesIt) {
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {0.0, 0.1, 0.19}) {
            PlayerState const state = pistolReloadAt(suit, p);
            WeaponAim const aim = levelAim(state, 0.0);
            WeaponBoxPose const held = heldWeaponPose(state, aim);
            HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
            Vec3<Length> const out = *detail::pistolMagazineCenter(held, WeaponType::k_pistol, 0.2);
            std::optional<WeaponBoxPose> const magazine = pistolMagazinePose(state, aim, k_now);
            if (magnitude(out - left.shoulder) > reachOf(suit)) {
                EXPECT_FALSE(magazine.has_value()) << p;
                continue;
            }
            ASSERT_TRUE(magazine.has_value()) << p;
            Vec3<Length> const seated = triggerGripPoint(held, WeaponType::k_pistol) -
                                        held.up * MilliMeterF64{k_pistol_magazine_seat_drop};
            EXPECT_LT(magnitude(cross(magazine->center - seated, held.up)), k_tol);
            EXPECT_LE(dot(magazine->center - seated, held.up), 0.0 * mm);
            if (p == 0.0) {
                expectVecNear(seated, magazine->center, k_tol);
            }
        }
    }
}

// Just before the hand takes it, the magazine lies straight below the seat (the seated magazine's
// centre) by the travel `D * p / 0.2`, with `D = max(out, 2 * grip_span - trigger half height +
// e)`.
TEST(PistolMagazinePoseTest, JustBeforeTheHandTakesItTheMagazineIsTheTravelBelowTheSeat) {
    double const p = 0.199;
    Vec3<Length> const half = weaponFrameVec(k_pistol_magazine_half_extents);
    Length const e = magnitude(half);
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = pistolReloadAt(suit, p);
        WeaponAim const aim = levelAim(state, 0.0);
        WeaponBoxPose const held = heldWeaponPose(state, aim);
        std::optional<WeaponBoxPose> const magazine = pistolMagazinePose(state, aim, k_now);
        if (!magazine.has_value()) continue;  // out point beyond reach: covered above
        ++checked;
        Length const d = std::max(Length{k_pistol_magazine_out_mm},
                                  Length{MilliMeterF64{2 * suitHand(suit).grip_span}} -
                                      Length{MilliMeterF64{k_weapon_trigger_half_extents.up}} + e);
        Vec3<Length> const seat = triggerGripPoint(held, WeaponType::k_pistol) -
                                  held.up * MilliMeterF64{k_pistol_magazine_seat_drop};
        expectVecNear(seat - held.up * (d * (p / 0.2)), magazine->center, 1e-3 * mm);
    }
    EXPECT_GT(checked, 0);
}

// The loose magazine's seat is the seated magazine part's centre: at p = 0 the centre equals the
// last part weaponPartPoses appends for the light pistol on a hand-held carrier.
TEST(PistolMagazineCenterTest, TheSeatIsTheCentreOfTheSeatedMagazinePart) {
    WeaponBoxPose envelope = tiltedShotgun();
    envelope.half_extents = weaponFrameVec(weaponBoxHalfExtents(WeaponType::k_pistol));
    std::optional<Vec3<Length>> const seat =
        detail::pistolMagazineCenter(envelope, WeaponType::k_pistol, 0.0);
    ASSERT_TRUE(seat.has_value());
    WeaponPartPoses const parts = weaponPartPoses(envelope, WeaponType::k_pistol, 0.0, 0.0, 0.0,
                                                  weapon::WeaponCategoryType::k_side_arm);
    ASSERT_GE(parts.count, 1U);
    expectVecNear(parts.parts[parts.count - 1].pose.center, *seat, k_tol);
}

// The slide is monotonic: the magazine moves further below the grip as p grows toward 0.2, and
// covers at least the out distance (D >= k_pistol_magazine_out_mm) by the end of it.
TEST(PistolMagazinePoseTest, SlideDepthGrowsWithProgressAndReachesTheOutDistance) {
    for (suit::SuitType const suit : k_suits) {
        Length last = -1.0 * mm;
        for (double const p : {0.02, 0.06, 0.1, 0.14, 0.18, 0.199}) {
            PlayerState const state = pistolReloadAt(suit, p);
            WeaponAim const aim = levelAim(state, 0.0);
            WeaponBoxPose const held = heldWeaponPose(state, aim);
            std::optional<WeaponBoxPose> const magazine = pistolMagazinePose(state, aim, k_now);
            if (!magazine.has_value()) break;  // out point beyond reach: covered above
            Length const depth =
                dot(triggerGripPoint(held, WeaponType::k_pistol) - magazine->center, held.up);
            EXPECT_GT(depth, last) << p;
            last = depth;
            if (p == 0.199) {
                EXPECT_GE(depth, Length{k_pistol_magazine_out_mm} * (0.199 / 0.2) - k_tol);
            }
        }
    }
}

TEST(PistolMagazinePoseTest, HasTheHeldPistolsAxesAndTheMagazineHalfExtents) {
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {0.1, 0.3, 0.7}) {
            PlayerState const state = pistolReloadAt(suit, p);
            WeaponAim const aim = levelAim(state, 125.0);
            std::optional<WeaponBoxPose> const magazine = pistolMagazinePose(state, aim, k_now);
            if (!magazine.has_value()) continue;  // the p < 0.2 unreachable-out case
            WeaponBoxPose const held = heldWeaponPose(state, aim);
            expectDirNear(held.forward, magazine->forward);
            expectDirNear(held.right, magazine->right);
            expectDirNear(held.up, magazine->up);
            expectVecNear(weaponFrameVec(k_pistol_magazine_half_extents), magazine->half_extents,
                          k_tol);
        }
    }
}

// --- humanArmPoses' k_reload ---

// The left hand's reload target on the held weapon at progress `p` (the \detail's X(p)).
Vec3<Length> reloadTarget(PlayerState const& state, WeaponAim const& aim, double p) {
    WeaponBoxPose const held = heldWeaponPose(state, aim);
    if (state.spawn.loadout.weapons[k_index] == WeaponType::k_pistol) {
        return detail::pistolMagazineCenter(held, WeaponType::k_pistol, p)
            .value_or(triggerGripPoint(held, WeaponType::k_pistol) -
                      held.up * MilliMeterF64{k_pistol_magazine_seat_drop});
    }
    return detail::shotgunBreechPoint(held, shotgunBreakRad(state, k_slot, k_now));
}

PlayerState reloadAt(WeaponType type, suit::SuitType suit, double p) {
    return type == WeaponType::k_pistol ? pistolReloadAt(suit, p) : shotgunBreakAt(suit, p);
}

TEST(HumanArmPosesReloadTest, TheLeftHandHoldsKReloadExactlyWhileAReloadPlays) {
    for (WeaponType const type : {WeaponType::k_pistol, WeaponType::k_shotgun}) {
        for (suit::SuitType const suit : k_suits) {
            for (double const p : {0.0, 0.1, 0.5, 0.85, 0.99}) {
                PlayerState const state = reloadAt(type, suit, p);
                EXPECT_EQ(humanArmPoses(state, levelAim(state, 0.0), k_now).left.hold,
                          HandHold::k_reload)
                    << weapon::name(type) << " p " << p;
            }
            PlayerState const idle = holding(suit, type);
            EXPECT_NE(humanArmPoses(idle, levelAim(idle, 0.0), k_now).left.hold, HandHold::k_reload)
                << weapon::name(type);
            PlayerState switching = reloadAt(type, suit, 0.5);
            AgentPresentation switched_from;
            switched_from.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
            switching.live.slots.switched_at = k_now;
            EXPECT_NE(humanArmPoses(switching, levelAim(switching, 0.0), k_now, {}, switched_from)
                          .left.hold,
                      HandHold::k_reload)
                << weapon::name(type) << " during a switch";
        }
    }
}

// In [0.2, 0.8) the left palm is on the magazine / breech where its
// wrist (`wrist_to_palm` behind it along the gun's forward) is within reach, else that wrist is at
// full reach toward it, on every suit at level aim; the hand points along the gun, palm up on the
// pistol, back of the hand up on the shotgun.
TEST(HumanArmPosesReloadTest, InTheMiddleWindowTheLeftHandIsOnTheTargetClampedToReach) {
    for (WeaponType const type : {WeaponType::k_pistol, WeaponType::k_shotgun}) {
        for (suit::SuitType const suit : k_suits) {
            for (double const yaw : {0.0, 125.0}) {
                for (int i = 0; i < 30; ++i) {
                    double const p = 0.2 + (0.6 * i / 30.0);
                    PlayerState const state = reloadAt(type, suit, p);
                    WeaponAim const aim = levelAim(state, yaw);
                    HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                    SCOPED_TRACE(std::string(weapon::name(type)) + " suit " +
                                 std::to_string(static_cast<int>(suit)) + " p " +
                                 std::to_string(p));
                    WeaponBoxPose const held = heldWeaponPose(state, aim);
                    Length const to_palm = MilliMeterF64{suitHand(suit).wrist_to_palm};
                    expectVecNear(
                        detail::clampedToReach(left.shoulder,
                                               reloadTarget(state, aim, p) - held.forward * to_palm,
                                               reachOf(suit)),
                        left.wrist, k_tol);
                    expectDirNear(held.forward, left.hand_forward);
                    expectDirNear(type == WeaponType::k_shotgun ? held.up : -held.up, left.hand_up);
                    EXPECT_EQ(left.grip, HandGrip::k_fist);
                }
            }
        }
    }
}

// The shotgun break reload holds the left fist for the whole reload: both blend windows (where the
// blend alone would show the normal grip) and the hold.
TEST(HumanArmPosesReloadTest, TheShotgunBreakKeepsTheLeftFistForTheWholeReload) {
    double const in = k_reload_hand_in;
    double const out = k_reload_hand_out;
    for (suit::SuitType const suit : k_suits) {
        for (double const p : {in / 4.0, in / 2.0, (in + out) / 2.0, out + ((1.0 - out) / 2.0),
                               out + (3.0 * (1.0 - out) / 4.0)}) {
            PlayerState const state = shotgunBreakAt(suit, p);
            HumanArmPose const left = humanArmPoses(state, levelAim(state, 0.0), k_now).left;
            EXPECT_EQ(left.grip, HandGrip::k_fist)
                << "suit " << static_cast<int>(suit) << " p " << p;
        }
    }
}

// Mid-hold the shotgun's left hand shows the back of the hand up, the pistol's the palm up.
TEST(HumanArmPosesReloadTest, MidHoldTheShotgunHandIsBackUpAndThePistolHandPalmUp) {
    double const mid = (k_reload_hand_in + k_reload_hand_out) / 2.0;
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : {0.0, 125.0}) {
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " yaw " << yaw);
            PlayerState const shotgun = shotgunBreakAt(suit, mid);
            WeaponAim const shotgun_aim = levelAim(shotgun, yaw);
            EXPECT_GT(dot(humanArmPoses(shotgun, shotgun_aim, k_now).left.hand_up,
                          heldWeaponPose(shotgun, shotgun_aim).up),
                      0.0);
            PlayerState const pistol = pistolReloadAt(suit, mid);
            WeaponAim const pistol_aim = levelAim(pistol, yaw);
            EXPECT_LT(dot(humanArmPoses(pistol, pistol_aim, k_now).left.hand_up,
                          heldWeaponPose(pistol, pistol_aim).up),
                      0.0);
        }
    }
}

// humanArmPoses' "Inner reach" promise: in the middle window the reloading hand points along the
// gun, or is turned from it by at most 15.5 degrees with its wrist on the inner reach, at every
// pitch in -45..45.
TEST(HumanArmPosesReloadTest, TheReloadingHandTurnsAtMostThePromisedAngleFromTheGun) {
    for (WeaponType const type : {WeaponType::k_pistol, WeaponType::k_shotgun}) {
        for (suit::SuitType const suit : k_suits) {
            for (int pitch_deg = -45; pitch_deg <= 45; pitch_deg += 5) {
                for (double const p : {0.25, 0.4, 0.55, 0.7}) {
                    PlayerState const state = reloadAt(type, suit, p);
                    double const pitch = pitch_deg * std::numbers::pi / 180.0;
                    Vec3<double> const view = aimDirFromYawPitch(0.5, pitch);
                    WeaponAim const aim =
                        weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
                    HumanArmPose const left = humanArmPoses(state, aim, k_now).left;
                    SCOPED_TRACE(std::string(weapon::name(type)) + " suit " +
                                 std::to_string(static_cast<int>(suit)) + " pitch " +
                                 std::to_string(pitch_deg) + " p " + std::to_string(p));
                    ASSERT_EQ(left.hold, HandHold::k_reload);
                    double const turn = std::acos(std::clamp(
                        dot(heldWeaponPose(state, reloadHoldAim(state, aim, k_now)).forward,
                            left.hand_forward),
                        -1.0, 1.0));
                    EXPECT_LE(turn, (15.5 * std::numbers::pi / 180.0) + 1e-9);
                    if (turn > 1e-6) {
                        BodyProportions const& body = suitGeometry(suit).body_proportions;
                        Length const r_in =
                            abs(MilliMeterF64{body.upper_arm_length - body.forearm_length});
                        EXPECT_QUANTITY_NEAR(r_in, magnitude(left.wrist - left.shoulder),
                                             0.01 * mm);
                    }
                }
            }
        }
    }
}

// The reload clamp is measured from the posed left shoulder, so
// under a moved body the reloading wrist stays within the arm's reach of that shoulder.
TEST(HumanArmPosesReloadTest, UnderABodyMotionTheReloadingWristIsWithinReachOfThePosedShoulder) {
    std::array<BodyMotion, 3> const motions = {
        BodyMotion{.root_pitch = 0.25, .root_roll = -0.15},
        BodyMotion{.torso_pitch = 0.4, .head_pitch = 0.2},
        BodyMotion{.root_pitch = -0.2, .root_roll = 0.2, .torso_pitch = -0.3, .drop = 60.0 * mm}};
    for (WeaponType const type : {WeaponType::k_pistol, WeaponType::k_shotgun}) {
        for (suit::SuitType const suit : k_suits) {
            for (double const p : {0.1, 0.3, 0.5, 0.7, 0.9}) {
                PlayerState const state = reloadAt(type, suit, p);
                for (double const yaw_deg : {0.0, 135.0}) {
                    WeaponAim const aim = levelAim(state, yaw_deg);
                    for (BodyMotion const& m : motions) {
                        HumanArmPose const left = humanArmPoses(state, aim, k_now, m).left;
                        SCOPED_TRACE(::testing::Message() << suit::name(suit) << " p " << p);
                        ASSERT_EQ(left.hold, HandHold::k_reload);
                        Vec3<Length> const shoulder =
                            torsoSkeletonPose(state, aim.frame, m)
                                .bones[toUnderlying(Bone::k_left_upper_arm)]
                                .origin;
                        EXPECT_LT(magnitude(left.shoulder - shoulder), 1e-6 * mm);
                        EXPECT_LE(magnitude(left.wrist - shoulder), reachOf(suit) + 1e-6 * mm);
                    }
                }
            }
        }
    }
}

TEST(HumanArmPosesReloadTest, TheRightArmIsUnchangedByAReload) {
    for (WeaponType const type : {WeaponType::k_pistol, WeaponType::k_shotgun}) {
        for (suit::SuitType const suit : k_suits) {
            PlayerState const idle = holding(suit, type);
            HumanArmPose const expected = humanArmPoses(idle, levelAim(idle, 0.0), k_now).right;
            for (double const p : {0.0, 0.1, 0.5, 0.9}) {
                PlayerState const state = reloadAt(type, suit, p);
                HumanArmPose const right = humanArmPoses(state, levelAim(state, 0.0), k_now).right;
                SCOPED_TRACE(std::string(weapon::name(type)) + " p " + std::to_string(p));
                EXPECT_EQ(right.hold, expected.hold);
                expectVecNear(expected.shoulder, right.shoulder, k_tol);
                expectVecNear(expected.elbow, right.elbow, k_tol);
                expectVecNear(expected.wrist, right.wrist, k_tol);
            }
        }
    }
}

// The side-arm pistol's left arm starts from and returns to its ready pose: equal to it at p = 0,
// continuous through the window boundaries and back at it as p runs out (no elbow jump).
TEST(HumanArmPosesReloadTest, AReadyLeftArmLeavesAndRejoinsItsReadyPoseWithoutAJump) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const idle = holding(suit, WeaponType::k_pistol);
        HumanArmPose const ready = humanArmPoses(idle, levelAim(idle, 0.0), k_now).left;
        if (ready.hold != HandHold::k_ready) continue;
        auto const left_at = [&](double p) {
            PlayerState const state = pistolReloadAt(suit, p);
            return humanArmPoses(state, levelAim(state, 0.0), k_now).left;
        };
        SCOPED_TRACE(static_cast<int>(suit));
        HumanArmPose const start = left_at(0.0);
        expectVecNear(ready.elbow, start.elbow, k_tol);
        expectVecNear(ready.wrist, start.wrist, k_tol);
        HumanArmPose const end = left_at(1.0 - 1e-6);
        {
            SCOPED_TRACE("end elbow");
            expectVecNear(ready.elbow, end.elbow, 0.1 * mm);
        }
        {
            SCOPED_TRACE("end wrist");
            expectVecNear(ready.wrist, end.wrist, 0.1 * mm);
        }
        for (double const edge : {0.2, 0.8}) {
            HumanArmPose const before = left_at(edge - 1e-6);
            HumanArmPose const after = left_at(edge + 1e-6);
            SCOPED_TRACE(edge);
            // An arm at full stretch moves its elbow like a square root of the target's step, so
            // a 2e-6 progress step may move it a fraction of a millimetre; a jump is centimetres.
            expectVecNear(before.elbow, after.elbow, 1.0 * mm);
            expectVecNear(before.wrist, after.wrist, 0.1 * mm);
        }
    }
}

TEST(HumanArmPosesReloadTest, AMeleeSwingInFlightOverridesAReload) {
    for (WeaponType const type : {WeaponType::k_pistol, WeaponType::k_shotgun}) {
        PlayerState state = reloadAt(type, suit::SuitType::k_medium, 0.5);
        state.live.melee.cooldown_remaining = meleeCooldown(
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
        ASSERT_TRUE(meleeSwingProgress(state).has_value());
        ASSERT_LT(*meleeSwingProgress(state), 1.0);
        EXPECT_EQ(humanArmPoses(state, levelAim(state, 0.0), k_now).left.hold, HandHold::k_melee)
            << weapon::name(type);
    }
}

// --- the named reload windows and magazine constants ---

TEST(ReloadConstantsTest, TheHandWindowsAndTheMagazineScheduleAgree) {
    EXPECT_GT(k_reload_hand_in, 0.0);
    EXPECT_LT(k_reload_hand_in, k_reload_hand_out);
    EXPECT_LT(k_reload_hand_out, 1.0);
    EXPECT_EQ(k_pistol_magazine_seated_from, k_reload_hand_out);
    // k_reload_hand_in is one fifth of the magazine schedule, and the hand leaves at four fifths.
    EXPECT_NEAR(5.0 * k_reload_hand_in, 1.0, 1e-12);
    EXPECT_NEAR(4.0 * k_reload_hand_in, k_reload_hand_out, 1e-12);
}

TEST(ReloadConstantsTest, TheBreakOpensThenHoldsThenCloses) {
    EXPECT_GT(k_shotgun_break_open_at, 0.0);
    EXPECT_LT(k_shotgun_break_open_at, k_shotgun_break_close_from);
    EXPECT_LT(k_shotgun_break_close_from, 1.0);
    EXPECT_EQ(detail::shotgunBreakShare(0.0), 0.0);
    EXPECT_NEAR(detail::shotgunBreakShare(k_shotgun_break_open_at), 1.0, 1e-12);
    EXPECT_NEAR(detail::shotgunBreakShare(k_shotgun_break_close_from), 1.0, 1e-12);
    EXPECT_NEAR(detail::shotgunBreakShare(1.0), 0.0, 1e-12);
    EXPECT_NEAR(detail::shotgunBreakShare(k_shotgun_break_open_at / 2.0), 0.5, 1e-12);
    EXPECT_NEAR(detail::shotgunBreakShare((1.0 + k_shotgun_break_close_from) / 2.0), 0.5, 1e-12);
}

// The out magazine is wholly below the grip: its travel exceeds the magazine's full height.
TEST(ReloadConstantsTest, TheMagazineSlidesFullyOutOfTheGrip) {
    EXPECT_GT(k_pistol_magazine_out_mm, 2.0 * MilliMeterF64{k_pistol_magazine_half_extents.up});
    EXPECT_GT(k_pistol_magazine_drop_mm, 0.0 * mm);
}

}  // namespace
}  // namespace unbound
