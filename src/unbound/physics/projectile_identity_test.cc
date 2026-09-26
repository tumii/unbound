// PLAN-projectile-weapon-identity: a projectile's, a blast's and the arm's identity is one
// weapon::WeaponType; every derived property is read off that weapon's row.
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

#include "src/unbound/physics/arm_item.hpp"
#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/movement_constraint.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/projectile_properties.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/weapon/explosion.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {
namespace {

std::vector<weapon::WeaponType> armThrowables() {
    std::vector<weapon::WeaponType> out;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (weapon::isArmThrowable(d.type)) out.push_back(d.type);
    }
    return out;
}

std::vector<weapon::ProjectileType> everyBodyButNone() {
    std::vector<weapon::ProjectileType> out;
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::ProjectileType::k_count); ++i) {
        out.push_back(static_cast<weapon::ProjectileType>(i));
    }
    return out;
}

void expectHelpersReadTheWeapon(weapon::WeaponType w) {
    ProjectileState p;
    p.weapon = w;
    EXPECT_EQ(projectileBody(p), weapon::projectile(w)) << weapon::name(w);
    EXPECT_EQ(projectileBehavior(p), weapon::behavior(w)) << weapon::name(w);
    EXPECT_EQ(projectilePayload(p), weapon::payload(w)) << weapon::name(w);
}

// --- projectileBody / projectileBehavior / projectilePayload ---

TEST(ProjectileIdentityTest, HelpersReadTheReferenceWeaponOfEveryBody) {
    for (weapon::ProjectileType const body : everyBodyButNone()) {
        weapon::WeaponType const w = referenceWeapon(body);
        if (w == weapon::WeaponType::k_none) continue;  // a body no weapon fires
        expectHelpersReadTheWeapon(w);
        ProjectileState p;
        p.weapon = w;
        EXPECT_EQ(projectileBody(p), body) << weapon::name(w);
    }
}

TEST(ProjectileIdentityTest, HelpersReadEveryArmThrowable) {
    std::vector<weapon::WeaponType> const throwables = armThrowables();
    ASSERT_FALSE(throwables.empty());
    for (weapon::WeaponType const w : throwables) expectHelpersReadTheWeapon(w);
}

TEST(ProjectileIdentityTest, DefaultConstructedProjectileIsABall) {
    EXPECT_EQ(projectileBody(ProjectileState{}), weapon::ProjectileType::k_ball);
}

// spawnThrownProjectile's own contract: the thrown projectile is the arm weapon, for every arm
// throwable that flies (a k_placed one is placed, never thrown).
TEST(ProjectileIdentityTest, EveryFlyingThrowableIsThrownAsTheArmWeapon) {
    for (weapon::WeaponType const w : armThrowables()) {
        if (weapon::behavior(w) == weapon::ImpactBehavior::k_placed) continue;
        PlayerState state;
        state.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 5000 * mm};
        state.arm_weapon = w;
        state.arm_item = armItemForWeapon(w);
        PlayerInputState input;
        input.aim_target = Vec3Point<ExactLength>{10'000 * mm, 0 * mm, 6'000 * mm};

        ProjectileState const thrown =
            spawnThrownProjectile(state, input, LightSuit{}, MovementConstraint{});
        EXPECT_EQ(thrown.weapon, state.arm_weapon) << weapon::name(w);
    }
}

// --- isGrenadeBody ---

TEST(IsGrenadeBodyTest, TrueExactlyForGrenadeAndMine) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::ProjectileType::k_count); ++i) {
        auto const body = static_cast<weapon::ProjectileType>(i);
        bool const expected =
            body == weapon::ProjectileType::k_grenade || body == weapon::ProjectileType::k_mine;
        EXPECT_EQ(isGrenadeBody(body), expected) << i;
    }
}

// --- explosionRadius / explosionPushPercent / explosionPayload ---

TEST(ExplosionIdentityTest, HelpersReadTheSourceWeaponsExplosionRow) {
    int exploding = 0;
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        weapon::Explosion const* const row = extension<weapon::Explosion>(d.type);
        if (row == nullptr) continue;
        ++exploding;
        Explosion e;
        e.source_weapon = d.type;
        EXPECT_QUANTITY_EQ(explosionRadius(e), row->radius);
        EXPECT_EQ(static_cast<int>(explosionPushPercent(e)), row->push.numerical_value_in(percent))
            << d.name;
        EXPECT_EQ(explosionPayload(e), weapon::payload(d.type)) << d.name;
    }
    EXPECT_GT(exploding, 0);
}

TEST(ExplosionIdentityTest, PayloadOfANoneSourceWeaponIsNone) {
    EXPECT_EQ(explosionPayload(Explosion{}), weapon::PayloadType::k_none);
}

// --- armPlaces / armCarriesMines over every arm weapon x every ArmItem ---

TEST(ArmPlacesTest, TrueExactlyForTheProtectorAndAPlacedThrowable) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!fitsArmSlot(d.type)) continue;
        for (std::size_t i = 0; i < k_arm_item_count; ++i) {
            auto const item = static_cast<ArmItem>(i);
            bool const expected = item == ArmItem::k_protector_turret ||
                                  (item == ArmItem::k_grenade && weapon::isArmThrowable(d.type) &&
                                   weapon::behavior(d.type) == weapon::ImpactBehavior::k_placed);
            EXPECT_EQ(armPlaces(item, d.type), expected) << d.name << " item " << i;
        }
    }
}

TEST(ArmCarriesMinesTest, TrueExactlyForAGrenadeArmWithAHoverOrPlacedWeapon) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        if (!fitsArmSlot(d.type)) continue;
        for (std::size_t i = 0; i < k_arm_item_count; ++i) {
            auto const item = static_cast<ArmItem>(i);
            bool const mine = weapon::behavior(d.type) == weapon::ImpactBehavior::k_hover ||
                              weapon::behavior(d.type) == weapon::ImpactBehavior::k_placed;
            EXPECT_EQ(armCarriesMines(item, d.type), item == ArmItem::k_grenade && mine)
                << d.name << " item " << i;
        }
    }
}

TEST(ArmPlacesTest, FlagArmNeitherPlacesNorCarriesMinesWhateverTheArmWeapon) {
    for (weapon::WeaponDescription const& d : weapon::k_weapons) {
        EXPECT_FALSE(armPlaces(ArmItem::k_flag, d.type)) << d.name;
        EXPECT_FALSE(armCarriesMines(ArmItem::k_flag, d.type)) << d.name;
    }
}

// --- armThrowBehaviors / armThrowPayloads ---

template <typename T>
void expectDistinctAndExactlyTheThrowables(std::span<T const> listed,
                                           T (*field)(weapon::WeaponType)) {
    for (std::size_t i = 0; i < listed.size(); ++i) {
        EXPECT_EQ(std::count(listed.begin(), listed.end(), listed[i]), 1) << "duplicate at " << i;
        std::vector<weapon::WeaponType> const t = armThrowables();
        EXPECT_TRUE(std::any_of(t.begin(), t.end(),
                                [&](weapon::WeaponType w) { return field(w) == listed[i]; }))
            << "listed value " << i << " belongs to no arm throwable";
    }
    for (weapon::WeaponType const w : armThrowables()) {
        EXPECT_NE(std::find(listed.begin(), listed.end(), field(w)), listed.end())
            << weapon::name(w);
    }
}

TEST(ArmThrowOptionsTest, BehaviorsAreDistinctAndExactlyTheThrowablesBehaviors) {
    expectDistinctAndExactlyTheThrowables(armThrowBehaviors(), &weapon::behavior);
}

TEST(ArmThrowOptionsTest, PayloadsAreDistinctAndExactlyTheThrowablesPayloads) {
    expectDistinctAndExactlyTheThrowables(armThrowPayloads(), &weapon::payload);
}

// Both lists are in weapon::k_weapons order of first appearance among the arm throwables.
template <typename T>
std::vector<T> firstAppearanceOrder(T (*field)(weapon::WeaponType)) {
    std::vector<T> out;
    for (weapon::WeaponType const w : armThrowables()) {
        if (std::find(out.begin(), out.end(), field(w)) == out.end()) out.push_back(field(w));
    }
    return out;
}

TEST(ArmThrowOptionsTest, BothListsFollowTheWeaponTablesOrderOfFirstAppearance) {
    std::vector<weapon::ImpactBehavior> const behaviors = firstAppearanceOrder(&weapon::behavior);
    std::vector<weapon::PayloadType> const payloads = firstAppearanceOrder(&weapon::payload);
    EXPECT_TRUE(std::ranges::equal(armThrowBehaviors(), behaviors));
    EXPECT_TRUE(std::ranges::equal(armThrowPayloads(), payloads));
}

TEST(ArmThrowOptionsTest, EveryBehaviorPayloadPairHasAThrowable) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        for (weapon::PayloadType const p : armThrowPayloads()) {
            weapon::WeaponType const w = weapon::armThrowWeapon(b, p);
            ASSERT_NE(w, weapon::WeaponType::k_none) << weapon::name(b) << ":" << weapon::name(p);
            EXPECT_TRUE(weapon::isArmThrowable(w));
            EXPECT_EQ(weapon::behavior(w), b);
            EXPECT_EQ(weapon::payload(w), p);
        }
    }
}

// --- armThrowFromNames ---

TEST(ArmThrowFromNamesTest, EveryThrowableRoundTripsThroughItsNames) {
    for (weapon::WeaponType const w : armThrowables()) {
        EXPECT_EQ(
            armThrowFromNames(weapon::name(weapon::behavior(w)), weapon::name(weapon::payload(w))),
            w)
            << weapon::name(w);
    }
}

TEST(ArmThrowFromNamesTest, UnknownBehaviorKeepsThePayloadOnTheBouncyThrowable) {
    for (weapon::PayloadType const p : armThrowPayloads()) {
        EXPECT_EQ(armThrowFromNames("frobnicator", weapon::name(p)),
                  weapon::armThrowWeapon(weapon::ImpactBehavior::k_bouncy, p))
            << weapon::name(p);
    }
}

TEST(ArmThrowFromNamesTest, UnknownPayloadKeepsTheBehaviorOnTheExplosiveThrowable) {
    for (weapon::ImpactBehavior const b : armThrowBehaviors()) {
        EXPECT_EQ(armThrowFromNames(weapon::name(b), "frobnicator"),
                  weapon::armThrowWeapon(b, weapon::PayloadType::k_explosive))
            << weapon::name(b);
    }
}

TEST(ArmThrowFromNamesTest, BothUnknownGiveTheDefaultArmThrow) {
    EXPECT_EQ(armThrowFromNames("frobnicator", "frobnicator"), weapon::k_default_arm_throw);
    EXPECT_EQ(armThrowFromNames("", ""), weapon::k_default_arm_throw);
}

TEST(ArmThrowFromNamesTest, ABehaviorNoThrowableHasReadsAsBouncy) {
    EXPECT_EQ(weapon::behavior(armThrowFromNames("none", "explosive")),
              weapon::ImpactBehavior::k_bouncy);
}

// --- setArmChoices / setGrenade: the default throwable's canonical form ---

TEST(ArmChoicesTest, TheDefaultThrowableIsStoredAsAnEmptyArmSlot) {
    Loadout loadout = defaultLoadout(SuitType::k_heavy);
    setArmChoices(loadout, ArmItem::k_weapon, weapon::ImpactBehavior::k_bouncy,
                  weapon::PayloadType::k_explosive, weapon::WeaponType::k_railgun);
    ASSERT_NE(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_none);

    setGrenade(loadout, weapon::k_default_arm_throw);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_none);
    EXPECT_EQ(armWeapon(loadout), weapon::k_default_arm_throw);

    setArmChoices(loadout, ArmItem::k_grenade, weapon::behavior(weapon::k_default_arm_throw),
                  weapon::payload(weapon::k_default_arm_throw), weapon::WeaponType::k_none);
    EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)],
              weapon::WeaponType::k_none);
}

TEST(ArmChoicesTest, EveryOtherThrowableIsStoredInTheArmSlot) {
    for (weapon::WeaponType const w : armThrowables()) {
        if (w == weapon::k_default_arm_throw) continue;
        Loadout loadout = defaultLoadout(SuitType::k_medium);
        setGrenade(loadout, w);
        EXPECT_EQ(loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)], w)
            << weapon::name(w);
        EXPECT_EQ(armWeapon(loadout), w);
    }
}

}  // namespace
}  // namespace unbound
