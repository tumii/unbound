/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// render/debris.hpp against its Doxygen. Relations only: no tuning constant is asserted as a
// literal; every expectation is derived from the named constants or from the posing functions the
// header says the pieces come from.
#include "src/unbound/render/debris.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/render/entity_visual_tuning.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::render {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::size_t k_pieces_per_suit = k_body_part_max;
constexpr std::int64_t k_frame_ns = 16'000'000;

// --- small vector helpers on raw mm / mm-per-second doubles (DebrisPiece::velocity is one) ---

Vec3<double> mmOf(Vec3<Length> const& v) {
    return {v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}
Vec3<double> sub(Vec3<double> const& a, Vec3<double> const& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
double dot3(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
double len(Vec3<double> const& a) { return std::sqrt(dot3(a, a)); }
Vec3<double> scaled(Vec3<double> const& a, double k) { return {a.x * k, a.y * k, a.z * k}; }
Vec3<double> unit(Vec3<double> const& a) { return scaled(a, 1.0 / len(a)); }
Vec3<double> center(DebrisPiece const& p) { return mmOf(debrisCenter(p.part)); }
double mmPerS(Speed v) { return v.numerical_value_in(mm / s); }

void expectVecNear(Vec3<double> const& expected, Vec3<double> const& actual, double tol) {
    EXPECT_NEAR(expected.x, actual.x, tol);
    EXPECT_NEAR(expected.y, actual.y, tol);
    EXPECT_NEAR(expected.z, actual.z, tol);
}

void expectLengthVecNear(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, 1e-6 * mm);
}

void expectSamePiece(DebrisPiece const& e, DebrisPiece const& a) {
    EXPECT_EQ(e.part.kind, a.part.kind);
    EXPECT_EQ(e.part.side, a.part.side);
    EXPECT_EQ(e.part.shape, a.part.shape);
    expectLengthVecNear(e.part.a, a.part.a);
    expectLengthVecNear(e.part.b, a.part.b);
    expectLengthVecNear(e.part.box.center, a.part.box.center);
    expectVecNear(e.part.box.forward, a.part.box.forward, 1e-9);
    expectVecNear(e.part.box.right, a.part.box.right, 1e-9);
    expectVecNear(e.part.box.up, a.part.box.up, 1e-9);
    expectVecNear(e.velocity, a.velocity, 1e-6);
    expectVecNear(e.spin_axis, a.spin_axis, 1e-12);
    EXPECT_NEAR(e.spin_rate, a.spin_rate, 1e-12);
    EXPECT_EQ(e.contact_radius_mm, a.contact_radius_mm);
    EXPECT_EQ(e.born_ns, a.born_ns);
    EXPECT_EQ(e.resting, a.resting);
}

void expectSamePieces(std::vector<DebrisPiece> const& e, std::vector<DebrisPiece> const& a) {
    ASSERT_EQ(e.size(), a.size());
    for (std::size_t i = 0; i < e.size(); ++i) {
        SCOPED_TRACE(i);
        expectSamePiece(e[i], a[i]);
    }
}

// --- fixtures ---

DebrisSuit suitAt(std::uint64_t agent_id, std::int64_t x_mm, std::int64_t y_mm,
                  Vec3<std::int32_t> velocity_mm_s = {0, 0, 0},
                  suit::SuitType type = suit::SuitType::k_medium) {
    PlayerState state;
    state.spawn.agent_id = agent_id;
    state.spawn.suit_type = type;
    state.live.body.position = Vec3Point<ExactLength>{x_mm * mm, y_mm * mm, 0 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = velocity_mm_s.z == 0;
    state.live.body.velocity = Vec3<ExactSpeed>{velocity_mm_s.x * mm / s, velocity_mm_s.y * mm / s,
                                                velocity_mm_s.z * mm / s};
    Vec3<double> const frame{1.0, 0.0, 0.0};
    WeaponAim const aim{
        .frame = frame,
        .target = Vec3<Length>{(x_mm + 10'000.0) * mm, y_mm * 1.0 * mm, 1500.0 * mm}};
    return DebrisSuit{.state = state,
                      .aim = aim,
                      .motion = BodyMotion{},
                      .body_color = RenderColor{0.2f, 0.4f, 0.6f, 1.0f},
                      .armor_color = RenderColor{0.3f, 0.3f, 0.35f, 1.0f},
                      .effect_color = RenderColor{0.9f, 0.1f, 0.1f, 1.0f}};
}

Vec3<double> bodyMiddle(DebrisSuit const& suit) {
    PlayerState const& st = suit.state;
    double const h =
        MilliMeterF64{suit::describe(st.spawn.suit_type).height}.numerical_value_in(mm);
    return {static_cast<double>(toMillimeters(st.live.body.position.x)),
            static_cast<double>(toMillimeters(st.live.body.position.y)),
            static_cast<double>(toMillimeters(st.live.body.position.z)) + h / 2.0};
}

Vec3<double> bodyVelocity(DebrisSuit const& suit) {
    auto const& v = suit.state.live.body.velocity;
    return {static_cast<double>(v.x.numerical_value_in(mm / s)),
            static_cast<double>(v.y.numerical_value_in(mm / s)),
            static_cast<double>(v.z.numerical_value_in(mm / s))};
}

Explosion blastAt(Vec3<double> const& at_mm, std::int64_t spawn_ns,
                  weapon::WeaponType weapon = weapon::WeaponType::k_grenade_bouncy_explosive) {
    Explosion e;
    e.position = Vec3Point<ExactLength>{exactLengthFromMm(std::llround(at_mm.x)),
                                        exactLengthFromMm(std::llround(at_mm.y)),
                                        exactLengthFromMm(std::llround(at_mm.z))};
    e.source_weapon = weapon;
    e.spawn_timestamp = tickFromNanos(spawn_ns);
    return e;
}

Vec3<double> blastPosition(Explosion const& e) {
    return {static_cast<double>(toMillimeters(e.position.x)),
            static_cast<double>(toMillimeters(e.position.y)),
            static_cast<double>(toMillimeters(e.position.z))};
}

// The velocity one explosion adds to a piece centred at `c`, as spawnDebris's \detail states it.
Vec3<double> documentedBlast(Explosion const& e, Vec3<double> const& c) {
    double const r = explosionRadius(e).numerical_value_in(mm);
    Vec3<double> const off = sub(c, blastPosition(e));
    double const d = len(off);
    if (d >= r) return {0.0, 0.0, 0.0};
    Vec3<double> const dir = d < 1.0 ? Vec3<double>{0.0, 0.0, 1.0} : unit(off);
    double const f = d <= r / 2.0 ? 1.0 : (r - d) / (r / 2.0);
    return scaled(dir, mmPerS(k_debris_blast_speed) * f);
}

constexpr std::int64_t k_pose_ns = 7'000'000'000;

DebrisPiece spherePiece(Vec3<double> at_mm, double radius_mm, Vec3<double> velocity = {}) {
    DebrisPiece p;
    p.part.kind = BodyPartKind::k_head;
    p.part.shape = BodyPartShape::k_sphere;
    p.part.a = Vec3<Length>{at_mm.x * mm, at_mm.y * mm, at_mm.z * mm};
    p.part.b = p.part.a;
    p.part.radius = radius_mm * mm;
    p.velocity = velocity;
    p.contact_radius_mm = radius_mm;
    p.born_ns = 0;
    return p;
}

// A box piece with tilted axes, a tumble and its smallest half extent as its contact radius.
DebrisPiece boxPiece(Vec3<double> at_mm, Vec3<double> velocity = {}) {
    DebrisPiece p;
    p.part.kind = BodyPartKind::k_chest;
    p.part.shape = BodyPartShape::k_box;
    double const c = std::cos(0.3);
    double const sn = std::sin(0.3);
    p.part.box.center = Vec3<Length>{at_mm.x * mm, at_mm.y * mm, at_mm.z * mm};
    p.part.box.forward = {c, sn, 0.0};
    p.part.box.right = {sn, -c, 0.0};
    p.part.box.up = {0.0, 0.0, 1.0};
    p.part.box.half_extents = Vec3<Length>{120.0 * mm, 200.0 * mm, 80.0 * mm};
    p.part.a = p.part.box.center;
    p.part.b = p.part.box.center;
    p.velocity = velocity;
    p.spin_axis = unit(Vec3<double>{0.3, 0.5, 0.8});
    p.spin_rate = k_debris_spin_max;
    p.contact_radius_mm = 80.0;
    return p;
}

DebrisPiece capsulePiece(Vec3<double> at_mm, Vec3<double> velocity = {}) {
    DebrisPiece p;
    p.part.kind = BodyPartKind::k_thigh;
    p.part.shape = BodyPartShape::k_capsule;
    p.part.a = Vec3<Length>{at_mm.x * mm, at_mm.y * mm, (at_mm.z - 200.0) * mm};
    p.part.b = Vec3<Length>{at_mm.x * mm, at_mm.y * mm, (at_mm.z + 200.0) * mm};
    p.part.radius = 70.0 * mm;
    p.velocity = velocity;
    p.spin_axis = unit(Vec3<double>{1.0, 0.0, 0.2});
    p.spin_rate = k_debris_spin_max;
    p.contact_radius_mm = 70.0;
    return p;
}

// --- debrisCenter ---

TEST(DebrisCenterTest, ASphereTurnsAboutItsA) {
    BodyPartPose part;
    part.shape = BodyPartShape::k_sphere;
    part.a = Vec3<Length>{100.0 * mm, 200.0 * mm, 300.0 * mm};
    part.b = Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm};
    expectLengthVecNear(part.a, debrisCenter(part));
}

TEST(DebrisCenterTest, ACapsuleTurnsAboutItsMidpoint) {
    for (BodyPartShape const shape : {BodyPartShape::k_capsule}) {
        BodyPartPose part;
        part.shape = shape;
        part.a = Vec3<Length>{100.0 * mm, 200.0 * mm, 300.0 * mm};
        part.b = Vec3<Length>{300.0 * mm, -200.0 * mm, 700.0 * mm};
        expectLengthVecNear(Vec3<Length>{200.0 * mm, 0.0 * mm, 500.0 * mm}, debrisCenter(part));
    }
}

TEST(DebrisCenterTest, ABoxTurnsAboutItsBoxCentre) {
    BodyPartPose part;
    part.shape = BodyPartShape::k_box;
    part.a = Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm};
    part.b = Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm};
    part.box.center = Vec3<Length>{-50.0 * mm, 80.0 * mm, 900.0 * mm};
    expectLengthVecNear(part.box.center, debrisCenter(part));
}

// --- spawnDebris, run for every suit (body middle and part sizes differ) ---

class SpawnDebrisTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    static DebrisSuit suitOf(std::uint64_t agent_id, std::int64_t x_mm, std::int64_t y_mm,
                             Vec3<std::int32_t> velocity_mm_s = {0, 0, 0}) {
        return suitAt(agent_id, x_mm, y_mm, velocity_mm_s, GetParam());
    }
    static suit::SuitType otherSuit(suit::SuitType s) {
        return s == suit::SuitType::k_heavy ? suit::SuitType::k_light : suit::SuitType::k_heavy;
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, SpawnDebrisTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// --- spawnDebris: shape of the result ---

TEST_P(SpawnDebrisTest, ThePiecesAreThePosedPartsInOrder) {
    DebrisSuit const suit = suitOf(7, 1000, -500);
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, k_pose_ns);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);

    BodyPartPoses const posed =
        posedBodyPartPoses(suit.state, suit.aim, tickFromNanos(k_pose_ns), suit.motion);
    ASSERT_EQ(posed.count, k_body_part_max);
    for (std::size_t i = 0; i < posed.count; ++i) {
        SCOPED_TRACE(i);
        BodyPartPose const& e = posed.parts[i];
        BodyPartPose const& a = pieces[i].part;
        EXPECT_EQ(e.kind, a.kind);
        EXPECT_EQ(e.side, a.side);
        EXPECT_EQ(e.shape, a.shape);
        expectLengthVecNear(e.a, a.a);
        expectLengthVecNear(e.b, a.b);
        EXPECT_QUANTITY_NEAR(e.radius, a.radius, 1e-9 * mm);
        expectLengthVecNear(e.box.center, a.box.center);
        expectLengthVecNear(e.box.half_extents, a.box.half_extents);
        EXPECT_QUANTITY_NEAR(e.taper_bottom_half_right, a.taper_bottom_half_right, 1e-9 * mm);
    }
}

TEST_P(SpawnDebrisTest, EveryPieceCarriesTheMannequinPalette) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, k_pose_ns);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);
    SDL_FColor const body{suit.body_color.r, suit.body_color.g, suit.body_color.b,
                          suit.body_color.a};
    SDL_FColor const armor{suit.armor_color.r, suit.armor_color.g, suit.armor_color.b,
                           suit.armor_color.a};
    std::array<SDL_FColor, 4> const mid = mannequinPalette(armor, body);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        SCOPED_TRACE(i);
        for (std::size_t t = 0; t < 4; ++t) {
            EXPECT_FLOAT_EQ(pieces[i].body_palette[t].r, mid[t].r);
            EXPECT_FLOAT_EQ(pieces[i].body_palette[t].g, mid[t].g);
            EXPECT_FLOAT_EQ(pieces[i].body_palette[t].b, mid[t].b);
            EXPECT_FLOAT_EQ(pieces[i].body_palette[t].a, mid[t].a);
        }
    }
}

TEST_P(SpawnDebrisTest, EveryPieceIsBornNowAwakeWithTheContactRadiusOfItsShape) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, k_pose_ns);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        SCOPED_TRACE(i);
        DebrisPiece const& p = pieces[i];
        EXPECT_EQ(p.born_ns, k_pose_ns);
        EXPECT_FALSE(p.resting);
        if (p.part.shape == BodyPartShape::k_box || p.part.shape == BodyPartShape::k_ellipsoid) {
            Vec3<double> const h = mmOf(p.part.box.half_extents);
            EXPECT_NEAR(p.contact_radius_mm, std::min({h.x, h.y, h.z}), 1e-9);
        } else {
            EXPECT_NEAR(p.contact_radius_mm, p.part.radius.numerical_value_in(mm), 1e-9);
        }
    }
}

// --- spawnDebris: velocity ---

TEST_P(SpawnDebrisTest, WithoutAnExplosionEveryPieceScattersFromTheBodysMiddle) {
    DebrisSuit const suit = suitOf(7, 1000, -500);
    Vec3<double> const middle = bodyMiddle(suit);
    for (DebrisPiece const& p : spawnDebris(suit, {}, k_pose_ns)) {
        Vec3<double> const offset = sub(center(p), middle);
        Vec3<double> const dir = len(offset) < 1.0 ? Vec3<double>{0.0, 0.0, 1.0} : unit(offset);
        expectVecNear(scaled(dir, mmPerS(k_debris_scatter_speed)), p.velocity, 1e-6);
    }
}

// Same pose for both bodies, so the scatter part is equal and the difference is the body's.
TEST_P(SpawnDebrisTest, AMovingBodysVelocityIsInEveryPiece) {
    DebrisSuit const still = suitOf(7, 0, 0);
    DebrisSuit const moving = suitOf(7, 0, 0, {9000, -3000, 4000});
    std::vector<DebrisPiece> const a = spawnDebris(still, {}, k_pose_ns);
    std::vector<DebrisPiece> const b = spawnDebris(moving, {}, k_pose_ns);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        SCOPED_TRACE(i);
        expectVecNear(bodyVelocity(moving), sub(b[i].velocity, a[i].velocity), 1e-6);
    }
}

// Pieces and the blast part of their velocity for one explosion list.
std::vector<Vec3<double>> blastParts(DebrisSuit const& suit, std::span<Explosion const> blasts,
                                     std::vector<DebrisPiece>* pieces_out = nullptr) {
    std::vector<DebrisPiece> const plain = spawnDebris(suit, {}, k_pose_ns);
    std::vector<DebrisPiece> const thrown = spawnDebris(suit, blasts, k_pose_ns);
    std::vector<Vec3<double>> out;
    for (std::size_t i = 0; i < plain.size(); ++i) {
        out.push_back(sub(thrown[i].velocity, plain[i].velocity));
    }
    if (pieces_out != nullptr) *pieces_out = plain;
    return out;
}

TEST_P(SpawnDebrisTest, AnExplosionInsideWindowAndRadiusThrowsPiecesAwayFromItsCentre) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    Explosion const blast = blastAt({300.0, 150.0, 100.0}, k_pose_ns);
    std::vector<Explosion> const blasts{blast};
    std::vector<DebrisPiece> pieces;
    std::vector<Vec3<double>> const parts = blastParts(suit, blasts, &pieces);
    std::size_t reached = 0;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        SCOPED_TRACE(i);
        Vec3<double> const expected = documentedBlast(blast, center(pieces[i]));
        expectVecNear(expected, parts[i], 1e-6);
        if (len(expected) > 0.0) {
            ++reached;
            EXPECT_GT(dot3(parts[i], sub(center(pieces[i]), blastPosition(blast))), 0.0);
        }
    }
    EXPECT_GT(reached, 0u) << "fixture: the blast should reach some piece";
}

TEST_P(SpawnDebrisTest, ANearerPieceIsThrownAtLeastAsHardAndHarderInTheTaper) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    Explosion const blast = blastAt({300.0, 150.0, 100.0}, k_pose_ns);
    double const half_radius = explosionRadius(blast).numerical_value_in(mm) / 2.0;
    std::vector<Explosion> const blasts{blast};
    std::vector<DebrisPiece> pieces;
    std::vector<Vec3<double>> const parts = blastParts(suit, blasts, &pieces);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        for (std::size_t j = 0; j < pieces.size(); ++j) {
            double const di = len(sub(center(pieces[i]), blastPosition(blast)));
            double const dj = len(sub(center(pieces[j]), blastPosition(blast)));
            if (di + 1.0 < dj && len(parts[j]) > 0.0) {
                if (dj > half_radius) {
                    EXPECT_GT(len(parts[i]), len(parts[j])) << i << " vs " << j;
                } else {
                    EXPECT_GE(len(parts[i]) + 1e-6, len(parts[j])) << i << " vs " << j;
                }
            }
        }
    }
}

TEST_P(SpawnDebrisTest, TheBlastScalesWithThePushPercent) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    for (weapon::WeaponType const w : {weapon::WeaponType::k_grenade_bouncy_explosive,
                                       weapon::WeaponType::k_grenade_bouncy_impulse,
                                       weapon::WeaponType::k_grenade_bouncy_shock}) {
        SCOPED_TRACE(static_cast<int>(w));
        Explosion const blast = blastAt({0.0, 0.0, 200.0}, k_pose_ns, w);
        std::vector<Explosion> const blasts{blast};
        std::vector<DebrisPiece> pieces;
        std::vector<Vec3<double>> const parts = blastParts(suit, blasts, &pieces);
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            expectVecNear(documentedBlast(blast, center(pieces[i])), parts[i], 1e-6);
        }
    }
}

TEST_P(SpawnDebrisTest, AnExplosionOutsideItsRadiusAddsNothing) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    Explosion probe = blastAt({0.0, 0.0, 0.0}, k_pose_ns);
    double const r = explosionRadius(probe).numerical_value_in(mm);
    Explosion const far = blastAt({r + 5000.0, 0.0, 1000.0}, k_pose_ns);
    std::vector<Explosion> const blasts{far};
    for (Vec3<double> const& part : blastParts(suit, blasts)) {
        expectVecNear({0.0, 0.0, 0.0}, part, 0.0);
    }
}

TEST_P(SpawnDebrisTest, AnExplosionOutsideTheWindowOnEitherSideAddsNothing) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    for (std::int64_t const spawn :
         {k_pose_ns - k_debris_blast_window_ns - 1, k_pose_ns + k_debris_blast_window_ns + 1}) {
        SCOPED_TRACE(spawn);
        std::vector<Explosion> const blasts{blastAt({0.0, 0.0, 200.0}, spawn)};
        for (Vec3<double> const& part : blastParts(suit, blasts)) {
            expectVecNear({0.0, 0.0, 0.0}, part, 0.0);
        }
    }
}

TEST_P(SpawnDebrisTest, AnExplosionAtEitherWindowBoundaryStillThrows) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    for (std::int64_t const spawn :
         {k_pose_ns - k_debris_blast_window_ns, k_pose_ns + k_debris_blast_window_ns}) {
        SCOPED_TRACE(spawn);
        Explosion const blast = blastAt({0.0, 0.0, 200.0}, spawn);
        std::vector<Explosion> const blasts{blast};
        std::vector<DebrisPiece> pieces;
        std::vector<Vec3<double>> const parts = blastParts(suit, blasts, &pieces);
        double total = 0.0;
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            expectVecNear(documentedBlast(blast, center(pieces[i])), parts[i], 1e-6);
            total += len(parts[i]);
        }
        EXPECT_GT(total, 0.0);
    }
}

TEST_P(SpawnDebrisTest, TwoExplosionsContributionsAdd) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    Explosion const one = blastAt({300.0, 0.0, 100.0}, k_pose_ns);
    Explosion const two = blastAt({-200.0, 250.0, 1200.0}, k_pose_ns - 10'000'000,
                                  weapon::WeaponType::k_grenade_bouncy_impulse);
    std::vector<Explosion> const a{one};
    std::vector<Explosion> const b{two};
    std::vector<Explosion> const both{one, two};
    std::vector<Vec3<double>> const pa = blastParts(suit, a);
    std::vector<Vec3<double>> const pb = blastParts(suit, b);
    std::vector<Vec3<double>> const pab = blastParts(suit, both);
    for (std::size_t i = 0; i < pab.size(); ++i) {
        SCOPED_TRACE(i);
        expectVecNear({pa[i].x + pb[i].x, pa[i].y + pb[i].y, pa[i].z + pb[i].z}, pab[i], 1e-6);
    }
}

// --- spawnDebris: spin and determinism ---

TEST_P(SpawnDebrisTest, SpinAxisIsUnitAndRateWithinBounds) {
    for (std::uint64_t const id : {0ull, 1ull, 42ull, 0xFFFF'FFFF'FFFF'FFFFull}) {
        for (DebrisPiece const& p : spawnDebris(suitOf(id, 0, 0), {}, k_pose_ns)) {
            EXPECT_NEAR(len(p.spin_axis), 1.0, 1e-9);
            EXPECT_GE(p.spin_rate, 0.0);
            EXPECT_LE(p.spin_rate, k_debris_spin_max);
        }
    }
}

TEST_P(SpawnDebrisTest, SpinDependsOnlyOnAgentIdAndIndex) {
    std::vector<DebrisPiece> const a = spawnDebris(suitOf(42, 0, 0), {}, k_pose_ns);
    std::vector<DebrisPiece> const b = spawnDebris(
        suitAt(42, -3000, 2500, {5000, 0, 3000}, otherSuit(GetParam())),
        std::vector<Explosion>{blastAt({-3000.0, 2500.0, 100.0}, k_pose_ns + 1'000'000)},
        k_pose_ns + 1'000'000);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(a[i].spin_axis.x, b[i].spin_axis.x);
        EXPECT_EQ(a[i].spin_axis.y, b[i].spin_axis.y);
        EXPECT_EQ(a[i].spin_axis.z, b[i].spin_axis.z);
        EXPECT_EQ(a[i].spin_rate, b[i].spin_rate);
    }
}

TEST_P(SpawnDebrisTest, SpinDiffersBetweenIndicesOfOneAgent) {
    std::vector<DebrisPiece> const pieces = spawnDebris(suitOf(42, 0, 0), {}, k_pose_ns);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        for (std::size_t j = i + 1; j < pieces.size(); ++j) {
            bool const same = pieces[i].spin_axis.x == pieces[j].spin_axis.x &&
                              pieces[i].spin_axis.y == pieces[j].spin_axis.y &&
                              pieces[i].spin_axis.z == pieces[j].spin_axis.z &&
                              pieces[i].spin_rate == pieces[j].spin_rate;
            EXPECT_FALSE(same) << i << " and " << j;
        }
    }
}

// --- the mesh frame ---

// `p`'s debris centre in its own frame (right, forward, up components), mm.
Vec3<double> centreInFrame(DebrisPiece const& p) {
    Vec3<double> const off = sub(center(p), p.frame_origin);
    return {dot3(off, p.frame_right), dot3(off, p.frame_forward), dot3(off, p.frame_up)};
}

void expectOrthonormal(Vec3<double> const& r, Vec3<double> const& f, Vec3<double> const& u) {
    EXPECT_NEAR(len(r), 1.0, 1e-9);
    EXPECT_NEAR(len(f), 1.0, 1e-9);
    EXPECT_NEAR(len(u), 1.0, 1e-9);
    EXPECT_NEAR(dot3(r, f), 0.0, 1e-9);
    EXPECT_NEAR(dot3(r, u), 0.0, 1e-9);
    EXPECT_NEAR(dot3(f, u), 0.0, 1e-9);
}

TEST_P(SpawnDebrisTest, EachPieceStartsInItsPartsFrame) {
    DebrisSuit const suit = suitOf(7, 1000, -500);
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, k_pose_ns);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);
    BodyPartPoses const posed =
        posedBodyPartPoses(suit.state, suit.aim, tickFromNanos(k_pose_ns), suit.motion);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        SCOPED_TRACE(i);
        BodyPartPose const& e = posed.parts[i];
        DebrisPiece const& p = pieces[i];
        expectVecNear(mmOf(e.frame_origin), p.frame_origin, 1e-6);
        expectVecNear(e.frame_right, p.frame_right, 1e-12);
        expectVecNear(e.frame_forward, p.frame_forward, 1e-12);
        expectVecNear(e.frame_up, p.frame_up, 1e-12);
        expectLengthVecNear(e.frame_origin, p.part.frame_origin);
        EXPECT_EQ(p.part_index, i);
    }
}

TEST_P(SpawnDebrisTest, EveryPieceCarriesItsSuitAndTheSuitsMeshPalette) {
    DebrisSuit const suit = suitOf(7, 0, 0);
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, k_pose_ns);
    SDL_FColor const body{suit.body_color.r, suit.body_color.g, suit.body_color.b,
                          suit.body_color.a};
    SDL_FColor const effect{suit.effect_color.r, suit.effect_color.g, suit.effect_color.b,
                            suit.effect_color.a};
    SDL_FColor const armor{suit.armor_color.r, suit.armor_color.g, suit.armor_color.b,
                           suit.armor_color.a};
    std::array<SDL_FColor, 4> const palette = suitBodyPalette(
        armor, body, effect, factionStyle(factionOfTeam(suit.state.spawn.team_id)).mesh.skin);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(pieces[i].suit_type, GetParam());
        for (std::size_t t = 0; t < 4; ++t) {
            EXPECT_FLOAT_EQ(pieces[i].palette[t].r, palette[t].r);
            EXPECT_FLOAT_EQ(pieces[i].palette[t].g, palette[t].g);
            EXPECT_FLOAT_EQ(pieces[i].palette[t].b, palette[t].b);
            EXPECT_FLOAT_EQ(pieces[i].palette[t].a, palette[t].a);
        }
    }
}

// Thrown by a blast, tumbling and bouncing on the floor: every piece's frame moves with it.
TEST_P(SpawnDebrisTest, AFrameStaysRigidWithItsPieceThroughFlightAndBounces) {
    GameMap const map = flatFloor();
    DebrisSuit const suit = suitOf(7, 0, 0, {2000, -1000, 3000});
    std::vector<Explosion> const blasts{blastAt({300.0, 200.0, 400.0}, k_pose_ns)};
    std::vector<DebrisPiece> pieces = spawnDebris(suit, blasts, k_pose_ns);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);
    std::vector<Vec3<double>> local;
    for (DebrisPiece const& p : pieces) local.push_back(centreInFrame(p));
    for (int frame = 0; frame < 150; ++frame) {
        stepDebris(pieces, map, k_frame_ns);
        for (std::size_t i = 0; i < pieces.size(); ++i) {
            SCOPED_TRACE(i);
            DebrisPiece const& p = pieces[i];
            expectOrthonormal(p.frame_right, p.frame_forward, p.frame_up);
            expectVecNear(local[i], centreInFrame(p), 1e-6);
            expectVecNear(p.frame_origin, mmOf(p.part.frame_origin), 1e-6);
            expectVecNear(p.frame_right, p.part.frame_right, 1e-9);
            expectVecNear(p.frame_forward, p.part.frame_forward, 1e-9);
            expectVecNear(p.frame_up, p.part.frame_up, 1e-9);
        }
        if (::testing::Test::HasFailure()) return;
    }
}

TEST_P(SpawnDebrisTest, ATumblingPiecesFrameTurns) {
    GameMap const map = flatFloor();
    DebrisSuit const suit = suitOf(7, 0, 50'000);
    std::vector<DebrisPiece> pieces = spawnDebris(suit, {}, k_pose_ns);
    std::vector<DebrisPiece> const before = pieces;
    stepDebris(pieces, map, k_frame_ns);
    int turned = 0;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        if (pieces[i].spin_rate > 0.0 &&
            dot3(before[i].frame_up, pieces[i].frame_up) < 1.0 - 1e-9) {
            ++turned;
        }
    }
    EXPECT_GT(turned, 0);
}

// --- stepDebris ---

// Asserts `after` is `before` moved rigidly: radius, half extents, segment length, orthonormal
// box axes.
void expectRigid(DebrisPiece const& before, DebrisPiece const& after) {
    EXPECT_QUANTITY_NEAR(before.part.radius, after.part.radius, 1e-6 * mm);
    expectLengthVecNear(before.part.box.half_extents, after.part.box.half_extents);
    double const seg_before = len(sub(mmOf(before.part.a), mmOf(before.part.b)));
    double const seg_after = len(sub(mmOf(after.part.a), mmOf(after.part.b)));
    EXPECT_NEAR(seg_before, seg_after, 1e-6);
    if (after.part.shape == BodyPartShape::k_box) {
        WeaponBoxPose const& b = after.part.box;
        EXPECT_NEAR(len(b.forward), 1.0, 1e-9);
        EXPECT_NEAR(len(b.right), 1.0, 1e-9);
        EXPECT_NEAR(len(b.up), 1.0, 1e-9);
        EXPECT_NEAR(dot3(b.forward, b.right), 0.0, 1e-9);
        EXPECT_NEAR(dot3(b.forward, b.up), 0.0, 1e-9);
        EXPECT_NEAR(dot3(b.right, b.up), 0.0, 1e-9);
    }
}

// Per the \detail: per step velocity.z -= g dt, then the piece moves by velocity * dt.
TEST(StepDebrisTest, FreeFallGainsGravityAndThePositionFollowsRigidly) {
    GameMap const map = flatFloor();
    std::vector<DebrisPiece> pieces{spherePiece({0.0, 0.0, 6000.0}, 100.0, {1000.0, 0.0, 0.0}),
                                    boxPiece({1000.0, 0.0, 6000.0}, {0.0, 500.0, 0.0}),
                                    capsulePiece({-1000.0, 0.0, 6000.0})};
    std::vector<DebrisPiece> const before = pieces;
    constexpr int k_steps = 5;
    stepDebris(pieces, map, k_steps * k_debris_max_step_ns);

    double const dt = static_cast<double>(k_debris_max_step_ns) * 1e-9;
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const dv = g * dt * k_steps;
    double const dz = g * dt * dt * (k_steps * (k_steps + 1) / 2.0);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_FALSE(pieces[i].resting);
        expectVecNear({before[i].velocity.x, before[i].velocity.y, before[i].velocity.z - dv},
                      pieces[i].velocity, 1e-6);
        Vec3<double> const c0 = center(before[i]);
        double const t = dt * k_steps;
        expectVecNear({c0.x + before[i].velocity.x * t, c0.y + before[i].velocity.y * t,
                       c0.z + before[i].velocity.z * t - dz},
                      center(pieces[i]), 1e-6);
        expectRigid(before[i], pieces[i]);
    }
}

TEST(StepDebrisTest, ATumblingPieceTurnsAboutItsCentre) {
    GameMap const map = flatFloor();
    std::vector<DebrisPiece> pieces{capsulePiece({0.0, 0.0, 6000.0})};
    DebrisPiece const before = pieces[0];
    stepDebris(pieces, map, k_debris_max_step_ns);
    Vec3<double> const axis_before = unit(sub(mmOf(before.part.b), mmOf(before.part.a)));
    Vec3<double> const axis_after = unit(sub(mmOf(pieces[0].part.b), mmOf(pieces[0].part.a)));
    EXPECT_LT(dot3(axis_before, axis_after), 1.0 - 1e-9);
    expectRigid(before, pieces[0]);
}

// Steps `pieces` for `total_ns` in frame-sized calls.
void stepFor(std::vector<DebrisPiece>& pieces, GameMap const& map, std::int64_t total_ns) {
    for (std::int64_t t = 0; t < total_ns; t += k_frame_ns) stepDebris(pieces, map, k_frame_ns);
}

TEST(StepDebrisTest, APieceAboveFlatGroundComesToRestOnItAndStaysThere) {
    GameMap const map = flatFloor();
    std::vector<DebrisPiece> pieces{spherePiece({500.0, 300.0, 3000.0}, 100.0),
                                    boxPiece({-500.0, 300.0, 3000.0}, {800.0, 0.0, 2000.0})};
    stepFor(pieces, map, k_debris_life_ns);
    double const cast = k_debris_cast_step_mm.numerical_value_in(mm);
    for (DebrisPiece const& p : pieces) {
        EXPECT_TRUE(p.resting);
        EXPECT_GT(center(p).z, 0.0);
        EXPECT_LE(center(p).z, p.contact_radius_mm + cast);
    }
    std::vector<DebrisPiece> const rested = pieces;
    stepFor(pieces, map, 1'000'000'000);
    expectSamePieces(rested, pieces);
}

TEST(StepDebrisTest, APieceAboveAStructureComesToRestOnItsTop) {
    GameMap map = flatFloor();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = 0.0;
    box.center_y_mm = 0.0;
    box.center_z_mm = 1000.0;
    box.half_x_mm = 2000.0;
    box.half_y_mm = 2000.0;
    box.half_z_mm = 1000.0;
    map.structures.push_back(box);
    double const top = box.center_z_mm + box.half_z_mm;

    std::vector<DebrisPiece> pieces{spherePiece({0.0, 0.0, top + 2000.0}, 100.0)};
    stepFor(pieces, map, k_debris_life_ns);
    double const cast = k_debris_cast_step_mm.numerical_value_in(mm);
    EXPECT_TRUE(pieces[0].resting);
    EXPECT_GT(center(pieces[0]).z, top);
    EXPECT_LE(center(pieces[0]).z, top + pieces[0].contact_radius_mm + cast);
}

// halfHeightDivider: a wall along x at y = 0, 200 mm half-width, up to z = 2500 mm.
TEST(StepDebrisTest, APieceThrownAtAWallEndsOnTheNearSide) {
    GameMap const map = halfHeightDivider();
    std::vector<DebrisPiece> pieces{
        spherePiece({0.0, -3000.0, 1000.0}, 100.0, {0.0, 20'000.0, 0.0})};
    stepFor(pieces, map, k_debris_life_ns);
    EXPECT_LT(center(pieces[0]).y, -200.0);
    EXPECT_GT(center(pieces[0]).z, 0.0);
}

constexpr std::array<double, 6> k_contact_radii_mm = {10.0, 15.0, 20.0, 25.0, 50.0, 100.0};

StructurePrimitive boxStructure(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = cx;
    box.center_y_mm = cy;
    box.center_z_mm = cz;
    box.half_x_mm = hx;
    box.half_y_mm = hy;
    box.half_z_mm = hz;
    return box;
}

bool insideBox(StructurePrimitive const& box, Vec3<double> const& p) {
    return std::abs(p.x - box.center_x_mm) < box.half_x_mm &&
           std::abs(p.y - box.center_y_mm) < box.half_y_mm &&
           std::abs(p.z - box.center_z_mm) < box.half_z_mm;
}

// Steps one piece in single `k_debris_max_step_ns` steps for `total_ns` and calls `check` with the
// piece after each one.
template <typename Check>
void stepEach(DebrisPiece const& piece, GameMap const& map, std::int64_t total_ns,
              Check const& check) {
    std::vector<DebrisPiece> pieces{piece};
    for (std::int64_t t = 0; t < total_ns; t += k_debris_max_step_ns) {
        stepDebris(pieces, map, k_debris_max_step_ns);
        check(pieces[0]);
    }
}

// For every contact radius > 0 (small ones like a palm's or the visor's included) and fast throws,
// a piece never ends a step with its centre below the flat floor.
TEST(StepDebrisTest, NoPieceEverEndsAStepInsideTheFloor) {
    GameMap const map = flatFloor();
    for (double const r : k_contact_radii_mm) {
        for (Vec3<double> const v :
             {Vec3<double>{0.0, 0.0, -2000.0}, Vec3<double>{0.0, 0.0, -40'000.0},
              Vec3<double>{15'000.0, 5000.0, -25'000.0}}) {
            SCOPED_TRACE(r);
            SCOPED_TRACE(v.z);
            stepEach(spherePiece({0.0, 0.0, 1500.0}, r, v), map, 3'000'000'000,
                     [](DebrisPiece const& p) { EXPECT_GT(center(p).z, 0.0); });
        }
    }
}

// halfHeightDivider: a wall along x at y = 0, 200 mm half-width, up to z = 2500 mm.
TEST(StepDebrisTest, NoPieceEverEndsAStepInsideAWall) {
    GameMap const map = halfHeightDivider();
    for (double const r : k_contact_radii_mm) {
        for (double const speed : {3000.0, 30'000.0}) {
            SCOPED_TRACE(r);
            SCOPED_TRACE(speed);
            stepEach(spherePiece({0.0, -3000.0, 1200.0}, r, {0.0, speed, 500.0}), map,
                     3'000'000'000, [](DebrisPiece const& p) {
                         Vec3<double> const c = center(p);
                         EXPECT_FALSE(std::abs(c.y) < 200.0 && c.z < 2500.0)
                             << c.x << ", " << c.y << ", " << c.z;
                         EXPECT_GT(c.z, 0.0);
                     });
        }
    }
}

TEST(StepDebrisTest, NoPieceEverEndsAStepInsideAStructure) {
    GameMap map = flatFloor();
    StructurePrimitive const box = boxStructure(0.0, 0.0, 1000.0, 2000.0, 2000.0, 1000.0);
    map.structures.push_back(box);
    for (double const r : k_contact_radii_mm) {
        for (Vec3<double> const v :
             {Vec3<double>{0.0, 0.0, -30'000.0}, Vec3<double>{20'000.0, 0.0, -20'000.0}}) {
            SCOPED_TRACE(r);
            SCOPED_TRACE(v.x);
            stepEach(spherePiece({-1000.0, 0.0, 4000.0}, r, v), map, 3'000'000'000,
                     [&box](DebrisPiece const& p) {
                         EXPECT_FALSE(insideBox(box, center(p)));
                         EXPECT_GT(center(p).z, 0.0);
                     });
        }
    }
}

// A slow sideways hit (still moving up, so not a downward hit) into the halfHeightDivider wall
// reverses and damps the velocity but does not rest the piece in the air; it falls on and rests
// only on the floor, on the near side.
TEST(StepDebrisTest, ASidewaysHitIntoAWallDoesNotRestThePiece) {
    GameMap const map = halfHeightDivider();
    double const r = 50.0;
    double const cast = k_debris_cast_step_mm.numerical_value_in(mm);
    double const slow = mmPerS(k_debris_rest_speed);
    bool bounced = false;
    bool rested = false;
    stepEach(spherePiece({0.0, -200.0 - r - 5.0, 1500.0}, r, {0.0, slow, 4.0 * slow}), map,
             k_debris_life_ns, [&](DebrisPiece const& p) {
                 if (p.velocity.y < 0.0) bounced = true;
                 if (p.resting) {
                     rested = true;
                     EXPECT_LE(center(p).z, r + cast);
                 }
                 EXPECT_LT(center(p).y, -200.0);
             });
    EXPECT_TRUE(bounced);
    EXPECT_TRUE(rested);
}

// Steps a sphere of radius 50 mm starting 5 mm short of the halfHeightDivider wall's -y face with
// `velocity` until its first hit (its y velocity turns negative); expects it not resting then,
// never on the wall's far side, and resting on the floor by the end of a life.
void expectWallHitFallsOn(Vec3<double> const& velocity) {
    GameMap const map = halfHeightDivider();
    double const r = 50.0;
    double const cast = k_debris_cast_step_mm.numerical_value_in(mm);
    std::vector<DebrisPiece> pieces{spherePiece({0.0, -200.0 - r - 5.0, 1500.0}, r, velocity)};
    bool hit = false;
    for (std::int64_t t = 0; t < k_debris_life_ns; t += k_debris_max_step_ns) {
        bool const before = pieces[0].velocity.y < 0.0;
        stepDebris(pieces, map, k_debris_max_step_ns);
        if (!before && pieces[0].velocity.y < 0.0) {
            hit = true;
            EXPECT_FALSE(pieces[0].resting) << "rested on the wall";
        }
        if (pieces[0].resting) EXPECT_LE(center(pieces[0]).z, r + cast);
        EXPECT_LT(center(pieces[0]).y, -200.0);
    }
    EXPECT_TRUE(hit);
    EXPECT_TRUE(pieces[0].resting);
}

// A slow level sideways hit (vertical speed about zero) does not rest the piece on the wall,
// although its speed after the hit is below the rest speed.
TEST(StepDebrisTest, ASlowLevelHitIntoAWallDoesNotRestThePiece) {
    double const g_dt = k_gravity.numerical_value_in(mm / (s * s)) *
                        static_cast<double>(k_debris_max_step_ns) * 1e-9;
    double const across = 2.0 * mmPerS(k_debris_rest_speed);
    ASSERT_LT(g_dt, across);
    ASSERT_LT(std::hypot(across, 2.0 * g_dt) * k_debris_restitution, mmPerS(k_debris_rest_speed));
    expectWallHitFallsOn({0.0, across, 0.0});
}

// A slow falling slanted hit (downward speed below the horizontal speed) does not rest the piece on
// the wall.
TEST(StepDebrisTest, ASlowSlantedFallingHitIntoAWallDoesNotRestThePiece) {
    double const g_dt = k_gravity.numerical_value_in(mm / (s * s)) *
                        static_cast<double>(k_debris_max_step_ns) * 1e-9;
    double const rest = mmPerS(k_debris_rest_speed);
    double const across = 3.0 * rest;
    double const down = rest;
    ASSERT_LT(down + 2.0 * g_dt, across);
    ASSERT_LT(std::hypot(across, down + 2.0 * g_dt) * k_debris_restitution, rest);
    expectWallHitFallsOn({0.0, across, -down});
}

// A slow mostly-downward hit on the floor rests the piece at that hit.
TEST(StepDebrisTest, ASlowMostlyDownwardHitRests) {
    GameMap const map = flatFloor();
    double const g_dt = k_gravity.numerical_value_in(mm / (s * s)) *
                        static_cast<double>(k_debris_max_step_ns) * 1e-9;
    double const rest = mmPerS(k_debris_rest_speed);
    double const r = 50.0;
    double const cast = k_debris_cast_step_mm.numerical_value_in(mm);
    Vec3<double> const v{0.1 * rest, 0.0, -rest};
    ASSERT_LT(std::hypot(v.x, rest + 4.0 * g_dt) * k_debris_restitution, rest);
    std::vector<DebrisPiece> pieces{spherePiece({0.0, 0.0, r + 5.0}, r, v)};
    bool rested = false;
    for (int i = 0; i < 4 && !rested; ++i) {
        stepDebris(pieces, map, k_debris_max_step_ns);
        rested = pieces[0].resting;
    }
    EXPECT_TRUE(rested);
    EXPECT_GT(center(pieces[0]).z, 0.0);
    EXPECT_LE(center(pieces[0]).z, r + cast);
}

// A slow upward hit into the underside of a box structure reverses and damps the velocity; the
// piece does not rest against the ceiling but falls on to the floor.
TEST(StepDebrisTest, AnUpwardHitIntoACeilingDoesNotRestThePiece) {
    GameMap map = flatFloor();
    StructurePrimitive const box = boxStructure(0.0, 0.0, 2500.0, 2000.0, 2000.0, 500.0);
    map.structures.push_back(box);
    double const underside = box.center_z_mm - box.half_z_mm;
    double const r = 50.0;
    double const cast = k_debris_cast_step_mm.numerical_value_in(mm);
    std::vector<DebrisPiece> pieces{spherePiece({0.0, 0.0, underside - r - 5.0}, r,
                                                {0.0, 0.0, 2.0 * mmPerS(k_debris_rest_speed)})};
    bool hit = false;
    for (std::int64_t t = 0; t < k_debris_life_ns; t += k_debris_max_step_ns) {
        double const vz_before = pieces[0].velocity.z;
        stepDebris(pieces, map, k_debris_max_step_ns);
        if (vz_before > 0.0 && pieces[0].velocity.z < 0.0 &&
            center(pieces[0]).z > underside - 2.0 * r - cast) {
            hit = true;
            EXPECT_FALSE(pieces[0].resting);
        }
        if (pieces[0].resting) EXPECT_LE(center(pieces[0]).z, r + cast);
        EXPECT_LT(center(pieces[0]).z, underside);
    }
    EXPECT_TRUE(hit);
    EXPECT_TRUE(pieces[0].resting);
}

// A box falling fast enough that the speed after the hit stays above the rest speed, its centre
// just above its contact radius so the first cast reaches the floor; the axes must not turn.
TEST(StepDebrisTest, AHitReversesAndScalesTheVelocityWithoutTurning) {
    GameMap const map = flatFloor();
    double const dt = static_cast<double>(k_debris_max_step_ns) * 1e-9;
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double const v0 = 4.0 * mmPerS(k_debris_rest_speed) / k_debris_restitution;
    DebrisPiece piece = boxPiece({0.0, 0.0, 0.0});
    double const r = piece.contact_radius_mm;
    double const v1 = v0 + g * dt;
    ASSERT_GT(v1 * dt, 10.0);
    piece = boxPiece({0.0, 0.0, r + 10.0}, {0.0, 0.0, -v0});
    std::vector<DebrisPiece> pieces{piece};
    stepDebris(pieces, map, k_debris_max_step_ns);

    DebrisPiece const& p = pieces[0];
    EXPECT_FALSE(p.resting);
    expectVecNear({0.0, 0.0, v1 * k_debris_restitution}, p.velocity, 1e-6);
    EXPECT_NEAR(p.spin_rate, piece.spin_rate * k_debris_restitution, 1e-12);
    expectVecNear(piece.part.box.forward, p.part.box.forward, 1e-12);
    expectVecNear(piece.part.box.right, p.part.box.right, 1e-12);
    expectVecNear(piece.part.box.up, p.part.box.up, 1e-12);
    EXPECT_LE(center(p).z, r + 10.0);
    EXPECT_GT(center(p).z, 0.0);
    EXPECT_NEAR(center(p).x, 0.0, 1e-9);
    EXPECT_NEAR(center(p).y, 0.0, 1e-9);
}

// A sphere slightly sunk into the floor at rest: its first step's cast hits, moving down.
TEST(StepDebrisTest, AHitBelowTheRestSpeedRests) {
    GameMap const map = flatFloor();
    double const dt = static_cast<double>(k_debris_max_step_ns) * 1e-9;
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    ASSERT_LT(g * dt * k_debris_restitution, mmPerS(k_debris_rest_speed))
        << "fixture: one step of gravity must bounce below the rest speed";
    double const r = k_debris_cast_step_mm.numerical_value_in(mm) * 2.0;
    std::vector<DebrisPiece> pieces{spherePiece({0.0, 0.0, r - 10.0}, r)};
    pieces[0].spin_rate = k_debris_spin_max;
    stepDebris(pieces, map, k_debris_max_step_ns);
    EXPECT_TRUE(pieces[0].resting);
    expectVecNear({0.0, 0.0, 0.0}, pieces[0].velocity, 0.0);
    EXPECT_EQ(pieces[0].spin_rate, 0.0);
}

TEST(StepDebrisTest, ANonPositiveElapsedTimeChangesNothing) {
    GameMap const map = flatFloor();
    std::vector<DebrisPiece> pieces{spherePiece({0.0, 0.0, 3000.0}, 100.0, {100.0, 0.0, 0.0}),
                                    boxPiece({0.0, 500.0, 3000.0})};
    std::vector<DebrisPiece> const before = pieces;
    stepDebris(pieces, map, 0);
    expectSamePieces(before, pieces);
    stepDebris(pieces, map, -k_debris_max_step_ns);
    expectSamePieces(before, pieces);
}

TEST(StepDebrisTest, OneLongStepEqualsTheShortStepsItIsSplitInto) {
    GameMap const map = flatFloor();
    std::vector<DebrisPiece> const start{
        spherePiece({0.0, 0.0, 1500.0}, 100.0, {2000.0, 0.0, 1000.0}),
        boxPiece({0.0, 1000.0, 900.0}, {0.0, -500.0, -3000.0}),
        capsulePiece({1000.0, 0.0, 4000.0})};
    std::int64_t const remainder = k_debris_max_step_ns / 3;
    std::int64_t const total = 40 * k_debris_max_step_ns + remainder;
    std::vector<DebrisPiece> one = start;
    stepDebris(one, map, total);
    std::vector<DebrisPiece> many = start;
    for (int i = 0; i < 40; ++i) stepDebris(many, map, k_debris_max_step_ns);
    stepDebris(many, map, remainder);
    expectSamePieces(many, one);
}

TEST(StepDebrisTest, ARestingPieceIsNeverChanged) {
    GameMap const map = flatFloor();
    std::vector<DebrisPiece> pieces{boxPiece({0.0, 0.0, 3000.0})};
    pieces[0].resting = true;
    pieces[0].spin_rate = 0.0;
    std::vector<DebrisPiece> const before = pieces;
    stepFor(pieces, map, 1'000'000'000);
    expectSamePieces(before, pieces);
}

// Two pieces on the same spot, falling through each other.
TEST(StepDebrisTest, PiecesDoNotAffectEachOther) {
    GameMap const map = flatFloor();
    DebrisPiece const a = spherePiece({0.0, 0.0, 2000.0}, 100.0, {0.0, 0.0, -1000.0});
    DebrisPiece const b = boxPiece({0.0, 0.0, 2000.0}, {0.0, 0.0, 1000.0});
    std::vector<DebrisPiece> together{a, b};
    std::vector<DebrisPiece> alone_a{a};
    std::vector<DebrisPiece> alone_b{b};
    stepFor(together, map, 2'000'000'000);
    stepFor(alone_a, map, 2'000'000'000);
    stepFor(alone_b, map, 2'000'000'000);
    expectSamePiece(alone_a[0], together[0]);
    expectSamePiece(alone_b[0], together[1]);
}

// --- debrisAlpha ---

TEST(DebrisAlphaTest, OpaqueUpToTheHoldIncludingNegativeAges) {
    EXPECT_EQ(debrisAlpha(-1'000'000'000), 1.0f);
    EXPECT_EQ(debrisAlpha(0), 1.0f);
    EXPECT_EQ(debrisAlpha(k_debris_hold_ns), 1.0f);
}

TEST(DebrisAlphaTest, HalfwayThroughTheFadeIsHalfOpaque) {
    EXPECT_NEAR(debrisAlpha((k_debris_hold_ns + k_debris_life_ns) / 2), 0.5f, 1e-4f);
}

TEST(DebrisAlphaTest, ZeroAtAndBeyondTheLife) {
    EXPECT_EQ(debrisAlpha(k_debris_life_ns), 0.0f);
    EXPECT_EQ(debrisAlpha(k_debris_life_ns + 1), 0.0f);
    EXPECT_EQ(debrisAlpha(10 * k_debris_life_ns), 0.0f);
}

TEST(DebrisAlphaTest, MonotoneNonIncreasing) {
    float prev = debrisAlpha(-k_debris_life_ns);
    for (std::int64_t age = -k_debris_life_ns; age <= 2 * k_debris_life_ns; age += 7'000'000) {
        float const a = debrisAlpha(age);
        EXPECT_LE(a, prev) << age;
        EXPECT_GE(a, 0.0f);
        EXPECT_LE(a, 1.0f);
        prev = a;
    }
}

// --- updateDebrisField ---

class UpdateDebrisFieldTest : public ::testing::Test {
   protected:
    GameMap m_map = flatFloor();
    DebrisSuit m_a = suitAt(1, -2000, 0);
    DebrisSuit m_b = suitAt(2, 2000, 0);
    std::int64_t m_now = k_pose_ns;

    void update(std::vector<DebrisSuit> const& suits, std::uint64_t epoch = 3) {
        updateDebrisField(m_field, suits, {}, m_map, m_now, epoch);
    }

    DebrisField m_field;
};

TEST_F(UpdateDebrisFieldTest, TheFirstCallOnlyRemembers) {
    update({m_a, m_b});
    EXPECT_TRUE(m_field.pieces.empty());
    EXPECT_TRUE(m_field.primed);
    EXPECT_EQ(m_field.seen.size(), 2u);
    EXPECT_EQ(m_field.last_pose_ns, m_now);
    EXPECT_EQ(m_field.round_epoch, 3u);
}

TEST_F(UpdateDebrisFieldTest, AMissingSuitSpawnsItsPiecesOnceAndNotAgain) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_EQ(m_field.pieces.size(), k_pieces_per_suit);
    for (DebrisPiece const& p : m_field.pieces) EXPECT_EQ(p.born_ns, m_now);
    for (int i = 0; i < 10; ++i) {
        m_now += k_frame_ns;
        update({m_a});
        EXPECT_EQ(m_field.pieces.size(), k_pieces_per_suit);
    }
}

TEST_F(UpdateDebrisFieldTest, SpawnedPiecesAreSteppedByTheFramesElapsedTime) {
    std::int64_t const before = m_now;
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    std::vector<DebrisPiece> expected = spawnDebris(m_b, {}, m_now);
    stepDebris(expected, m_map, m_now - before);
    expectSamePieces(expected, m_field.pieces);
}

TEST_F(UpdateDebrisFieldTest, AFallenSuitsPiecesCarryItsTeamsFaction) {
    m_b.state.spawn.team_id = 2;
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_EQ(m_field.pieces.size(), k_pieces_per_suit);
    for (DebrisPiece const& p : m_field.pieces) EXPECT_EQ(p.faction, Faction::k_deep);
}

TEST_F(UpdateDebrisFieldTest, ASuitPresentInBothFramesSpawnsNothingEvenAfterALargeMove) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    DebrisSuit moved = m_a;
    moved.state.live.body.position.x += 50'000 * mm;
    update({moved, m_b});
    EXPECT_TRUE(m_field.pieces.empty());
}

TEST_F(UpdateDebrisFieldTest, AnEmptySuitListMakesEverySuitFallApart) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({});
    EXPECT_EQ(m_field.pieces.size(), 2 * k_pieces_per_suit);
}

using Ids = std::vector<std::uint64_t>;

TEST_F(UpdateDebrisFieldTest, AForgottenSuitSpawnsNothingAndTheOtherFallsApart) {
    update({m_a, m_b});
    std::int64_t const before = m_now;
    forgetDebrisSuits(m_field, Ids{1});
    m_now += k_frame_ns;
    update({});
    std::vector<DebrisPiece> expected = spawnDebris(m_b, {}, m_now);
    stepDebris(expected, m_map, m_now - before);
    expectSamePieces(expected, m_field.pieces);
}

TEST_F(UpdateDebrisFieldTest, ForgettingKeepsThePiecesThePoseTimeAndTheEpoch) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    std::vector<DebrisPiece> const pieces = m_field.pieces;
    ASSERT_FALSE(pieces.empty());
    forgetDebrisSuits(m_field, Ids{1, 2});
    expectSamePieces(pieces, m_field.pieces);
    EXPECT_TRUE(m_field.primed);
    EXPECT_EQ(m_field.last_pose_ns, m_now);
    EXPECT_EQ(m_field.round_epoch, 3u);
    m_now += k_frame_ns;
    update({});
    EXPECT_EQ(m_field.pieces.size(), pieces.size()) << "b's pieces fall on, a adds none";
}

TEST_F(UpdateDebrisFieldTest, ForgettingAnUnknownIdOrNobodyChangesNothing) {
    update({m_a, m_b});
    forgetDebrisSuits(m_field, Ids{});
    forgetDebrisSuits(m_field, Ids{99});
    EXPECT_EQ(m_field.seen.size(), 2u);
    m_now += k_frame_ns;
    update({});
    EXPECT_EQ(m_field.pieces.size(), 2 * k_pieces_per_suit);
}

TEST_F(UpdateDebrisFieldTest, AForgottenSuitDrawnAgainShattersWhenItVanishes) {
    update({m_a, m_b});
    forgetDebrisSuits(m_field, Ids{1});
    m_now += k_frame_ns;
    update({m_b});
    m_now += k_frame_ns;
    update({m_a, m_b});
    ASSERT_TRUE(m_field.pieces.empty());
    m_now += k_frame_ns;
    update({m_b});
    EXPECT_EQ(m_field.pieces.size(), k_pieces_per_suit);
}

TEST_F(UpdateDebrisFieldTest, AnEpochChangeClearsAndSpawnsNothing) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_FALSE(m_field.pieces.empty());
    m_now += k_frame_ns;
    update({}, 4);
    EXPECT_TRUE(m_field.pieces.empty());
    EXPECT_EQ(m_field.round_epoch, 4u);
    EXPECT_EQ(m_field.last_pose_ns, m_now);
}

TEST_F(UpdateDebrisFieldTest, TimeGoingBackClearsAndSpawnsNothing) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_FALSE(m_field.pieces.empty());
    m_now -= 2 * k_frame_ns;
    update({});
    EXPECT_TRUE(m_field.pieces.empty());
    EXPECT_EQ(m_field.last_pose_ns, m_now);
}

TEST_F(UpdateDebrisFieldTest, AGapBeyondTheSnapTimeClearsAndSpawnsNothing) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_FALSE(m_field.pieces.empty());
    m_now += k_debris_snap_ns + 1;
    update({});
    EXPECT_TRUE(m_field.pieces.empty());
}

// --- debrisFieldResets ---

constexpr std::int64_t k_last_ns = 9'000'000'000;
constexpr std::uint64_t k_last_epoch = 3;

bool resets(std::int64_t pose_ns) {
    return debrisFieldResets(true, k_last_epoch, k_last_ns, k_last_epoch, pose_ns);
}

TEST(DebrisFieldResetsTest, AnUnprimedFieldResets) {
    EXPECT_TRUE(debrisFieldResets(false, k_last_epoch, k_last_ns, k_last_epoch, k_last_ns));
}

TEST(DebrisFieldResetsTest, ADifferentEpochResets) {
    EXPECT_TRUE(debrisFieldResets(true, k_last_epoch, k_last_ns, k_last_epoch + 1, k_last_ns));
}

TEST(DebrisFieldResetsTest, TheSamePoseDoesNotReset) { EXPECT_FALSE(resets(k_last_ns)); }

TEST(DebrisFieldResetsTest, ABackwardStepUpToTheToleranceIsJitter) {
    EXPECT_FALSE(resets(k_last_ns - k_debris_rewind_tolerance_ns));
    EXPECT_TRUE(resets(k_last_ns - k_debris_rewind_tolerance_ns - 1));
}

TEST(DebrisFieldResetsTest, AForwardStepUpToTheSnapTimeDoesNotReset) {
    EXPECT_FALSE(resets(k_last_ns + k_debris_snap_ns));
    EXPECT_TRUE(resets(k_last_ns + k_debris_snap_ns + 1));
}

TEST(DebrisFieldResetsTest, TheMeasuredReplayJitterDoesNotReset) {
    EXPECT_FALSE(resets(k_last_ns - 1'830'000));
}

// --- updateDebrisField across a tolerated backward step ---

TEST_F(UpdateDebrisFieldTest, AJitterStepBackKeepsEveryPieceAndTheStoredPose) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_FALSE(m_field.pieces.empty());
    std::vector<DebrisPiece> const before = m_field.pieces;
    std::int64_t const last = m_field.last_pose_ns;
    m_now = last - 1'830'000;
    update({m_a});
    expectSamePieces(before, m_field.pieces);
    EXPECT_EQ(m_field.last_pose_ns, last);
}

TEST_F(UpdateDebrisFieldTest, AfterJitterTheNextFrameStepsFromTheStoredPose) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    std::int64_t const last = m_field.last_pose_ns;
    std::vector<DebrisPiece> expected = m_field.pieces;
    m_now = last - 1'830'000;
    update({m_a});
    m_now = last + 4'000'000;
    update({m_a});
    stepDebris(expected, m_map, 4'000'000);
    expectSamePieces(expected, m_field.pieces);
    EXPECT_EQ(m_field.last_pose_ns, m_now);
}

TEST_F(UpdateDebrisFieldTest, AStepBackBeyondTheToleranceDropsEveryPiece) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_FALSE(m_field.pieces.empty());
    m_now = m_field.last_pose_ns - k_debris_rewind_tolerance_ns - 1'000'000;
    update({m_a});
    EXPECT_TRUE(m_field.pieces.empty());
}

TEST_F(UpdateDebrisFieldTest, ASuitVanishingOnAJitterStepIsBornAtTheStoredPose) {
    update({m_a, m_b});
    std::int64_t const last = m_field.last_pose_ns;
    m_now = last - 1'830'000;
    update({m_a});
    ASSERT_EQ(m_field.pieces.size(), k_pieces_per_suit);
    for (DebrisPiece const& p : m_field.pieces) EXPECT_EQ(p.born_ns, last);
    EXPECT_EQ(m_field.last_pose_ns, last);
}

TEST_F(UpdateDebrisFieldTest, AGapOfExactlyTheSnapTimeStillSteps) {
    update({m_a, m_b});
    m_now += k_debris_snap_ns;
    update({m_a});
    EXPECT_EQ(m_field.pieces.size(), k_pieces_per_suit);
}

TEST_F(UpdateDebrisFieldTest, PiecesExpireAtTheLifeTime) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    std::int64_t const born = m_now;
    std::int64_t const step = k_debris_snap_ns / 2;
    while (m_now + step < born + k_debris_life_ns) {
        m_now += step;
        update({m_a});
        EXPECT_EQ(m_field.pieces.size(), k_pieces_per_suit);
    }
    m_now = born + k_debris_life_ns - 1;
    update({m_a});
    EXPECT_EQ(m_field.pieces.size(), k_pieces_per_suit);
    m_now = born + k_debris_life_ns;
    update({m_a});
    EXPECT_TRUE(m_field.pieces.empty());
}

// The early suits fall apart one frame before the late ones.
TEST_F(UpdateDebrisFieldTest, ThePieceCapDropsTheOldest) {
    std::size_t const late_suits = k_debris_max_pieces / k_pieces_per_suit;
    ASSERT_GE(late_suits, 1u);
    std::vector<DebrisSuit> early;
    std::vector<DebrisSuit> late;
    for (std::size_t i = 0; i < 2; ++i) early.push_back(suitAt(100 + i, -6000, -6000 + 800 * i));
    for (std::size_t i = 0; i < late_suits; ++i) {
        late.push_back(suitAt(200 + i, 3000 + 300 * static_cast<std::int64_t>(i % 10),
                              -6000 + 1200 * static_cast<std::int64_t>(i / 10)));
    }
    std::vector<DebrisSuit> all = early;
    all.insert(all.end(), late.begin(), late.end());
    update(all);
    m_now += k_frame_ns;
    update(late);
    std::int64_t const early_born = m_now;
    ASSERT_EQ(m_field.pieces.size(), early.size() * k_pieces_per_suit);
    m_now += k_frame_ns;
    update({});
    std::int64_t const late_born = m_now;
    ASSERT_GT(early.size() * k_pieces_per_suit + late_suits * k_pieces_per_suit,
              k_debris_max_pieces);
    EXPECT_EQ(m_field.pieces.size(), k_debris_max_pieces);
    std::size_t late_count = 0;
    for (DebrisPiece const& p : m_field.pieces) {
        EXPECT_TRUE(p.born_ns == early_born || p.born_ns == late_born);
        if (p.born_ns == late_born) ++late_count;
    }
    EXPECT_EQ(late_count, late_suits * k_pieces_per_suit);
}

TEST_F(UpdateDebrisFieldTest, ClearThenAPopulatedCallSpawnsNothing) {
    update({m_a, m_b});
    m_now += k_frame_ns;
    update({m_a});
    ASSERT_FALSE(m_field.pieces.empty());
    clearDebrisField(m_field);
    EXPECT_TRUE(m_field.pieces.empty());
    EXPECT_TRUE(m_field.seen.empty());
    EXPECT_FALSE(m_field.primed);
    m_now += k_frame_ns;
    update({m_b});
    EXPECT_TRUE(m_field.pieces.empty());
    m_now += k_frame_ns;
    update({});
    EXPECT_EQ(m_field.pieces.size(), k_pieces_per_suit);
}

TEST_F(UpdateDebrisFieldTest, OfDuplicateAgentIdsTheLastIsRemembered) {
    DebrisSuit first = suitAt(5, -4000, 0);
    DebrisSuit last = suitAt(5, 4000, 0);
    std::int64_t const before = m_now;
    update({first, last});
    m_now += k_frame_ns;
    update({});
    std::vector<DebrisPiece> expected = spawnDebris(last, {}, m_now);
    stepDebris(expected, m_map, m_now - before);
    expectSamePieces(expected, m_field.pieces);
}

// --- debrisAt ---

std::vector<DebrisPiece> flyingPieces() {
    return {spherePiece({0.0, 0.0, 6000.0}, 100.0, {1000.0, -300.0, 200.0}),
            boxPiece({1000.0, 0.0, 6000.0}, {0.0, 500.0, -100.0}),
            capsulePiece({-1000.0, 0.0, 6000.0}, {-200.0, 0.0, 0.0})};
}

void expectEveryPieceFaction(std::uint8_t team_id, Faction expected) {
    SCOPED_TRACE(static_cast<int>(team_id));
    DebrisSuit suit = suitAt(7, 0, 0);
    suit.state.spawn.team_id = team_id;
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, 0);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);
    for (DebrisPiece const& piece : pieces) EXPECT_EQ(piece.faction, expected);
}

void expectEveryPiecePalette(std::uint8_t team_id, SkinStyle skin) {
    SCOPED_TRACE(static_cast<int>(team_id));
    DebrisSuit suit = suitAt(7, 0, 0);
    suit.state.spawn.team_id = team_id;
    auto const sdl = [](auto const& c) { return SDL_FColor{c.r, c.g, c.b, c.a}; };
    std::array<SDL_FColor, 4> const want =
        suitBodyPalette(sdl(suit.armor_color), sdl(suit.body_color), sdl(suit.effect_color), skin);
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, 0);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);
    for (DebrisPiece const& piece : pieces) {
        for (std::size_t t = 0; t < want.size(); ++t) {
            EXPECT_FLOAT_EQ(piece.palette[t].r, want[t].r);
            EXPECT_FLOAT_EQ(piece.palette[t].g, want[t].g);
            EXPECT_FLOAT_EQ(piece.palette[t].b, want[t].b);
            EXPECT_FLOAT_EQ(piece.palette[t].a, want[t].a);
        }
    }
}

TEST(SpawnDebrisFactionTest, ATeamZeroSuitsPiecesCarryTheHexLatticePalette) {
    expectEveryPiecePalette(0, SkinStyle::k_hex_lattice);
}

TEST(SpawnDebrisFactionTest, ATeamOneSuitsPiecesCarryTheRoughSkinPalette) {
    expectEveryPiecePalette(1, SkinStyle::k_rough_skin);
}

TEST(SpawnDebrisFactionTest, ATeamTwoSuitsPiecesCarryThePlateMailPalette) {
    expectEveryPiecePalette(2, SkinStyle::k_plate_mail);
}

TEST(SpawnDebrisFactionTest, ATeamOneSuitYieldsCorePieces) {
    expectEveryPieceFaction(1, Faction::k_core);
}

TEST(SpawnDebrisFactionTest, ATeamTwoSuitYieldsDeepPieces) {
    expectEveryPieceFaction(2, Faction::k_deep);
}

TEST(SpawnDebrisFactionTest, ATeamlessSuitYieldsMercPieces) {
    expectEveryPieceFaction(0, Faction::k_merc);
}

TEST(DebrisAtTest, ANonPositiveElapsedTimeChangesNothing) {
    for (DebrisPiece const& p : flyingPieces()) {
        for (std::int64_t const e : {std::int64_t{0}, std::int64_t{-1}, -k_frame_ns}) {
            SCOPED_TRACE(e);
            expectSamePiece(p, debrisAt(p, e));
        }
    }
}

TEST(DebrisAtTest, ARestingPieceIsUnchanged) {
    DebrisPiece p = boxPiece({0.0, 0.0, 6000.0}, {300.0, 0.0, 0.0});
    p.resting = true;
    for (std::int64_t const e : {std::int64_t{1}, k_debris_extrapolate_max_ns}) {
        SCOPED_TRACE(e);
        expectSamePiece(p, debrisAt(p, e));
    }
}

// High above a flat floor nothing is near the path, so stepDebris is free flight too.
TEST(DebrisAtTest, FreeFlightHighAboveAFlatFloorEqualsStepDebris) {
    GameMap const map = flatFloor();
    for (std::int64_t const e :
         {std::int64_t{1}, k_debris_max_step_ns - 1, k_debris_max_step_ns, k_debris_max_step_ns + 7,
          k_debris_extrapolate_max_ns - 1, k_debris_extrapolate_max_ns}) {
        SCOPED_TRACE(e);
        std::vector<DebrisPiece> stepped = flyingPieces();
        std::vector<DebrisPiece> const before = stepped;
        stepDebris(stepped, map, e);
        for (std::size_t i = 0; i < before.size(); ++i) {
            SCOPED_TRACE(i);
            expectSamePiece(stepped[i], debrisAt(before[i], e));
            expectVecNear(stepped[i].frame_origin, debrisAt(before[i], e).frame_origin, 1e-6);
        }
    }
}

TEST(DebrisAtTest, ElapsedBeyondTheMaxEqualsTheMax) {
    for (DebrisPiece const& p : flyingPieces()) {
        DebrisPiece const at_max = debrisAt(p, k_debris_extrapolate_max_ns);
        for (std::int64_t const e : {k_debris_extrapolate_max_ns + 1,
                                     10 * k_debris_extrapolate_max_ns, k_debris_snap_ns}) {
            SCOPED_TRACE(e);
            expectSamePiece(at_max, debrisAt(p, e));
        }
    }
}

TEST(DebrisAtTest, APieceMovesRigidlyWithItsFrame) {
    for (DebrisPiece p : flyingPieces()) {
        p.frame_origin = sub(center(p), {30.0, -40.0, 50.0});
        p.frame_right = p.part.box.right;
        p.frame_forward = p.part.box.forward;
        p.frame_up = p.part.box.up;
        if (p.part.shape != BodyPartShape::k_box) {
            p.frame_right = {1.0, 0.0, 0.0};
            p.frame_forward = {0.0, 1.0, 0.0};
            p.frame_up = {0.0, 0.0, 1.0};
        }
        DebrisPiece const after = debrisAt(p, k_debris_extrapolate_max_ns);
        expectRigid(p, after);
        EXPECT_NEAR(len(after.frame_right), 1.0, 1e-9);
        EXPECT_NEAR(len(after.frame_forward), 1.0, 1e-9);
        EXPECT_NEAR(len(after.frame_up), 1.0, 1e-9);
        EXPECT_NEAR(dot3(after.frame_right, after.frame_forward), 0.0, 1e-9);
        EXPECT_NEAR(dot3(after.frame_right, after.frame_up), 0.0, 1e-9);
        EXPECT_NEAR(dot3(after.frame_forward, after.frame_up), 0.0, 1e-9);
        // The part's centre expressed in the frame stays constant.
        Vec3<double> const off0 = sub(center(p), p.frame_origin);
        Vec3<double> const off1 = sub(center(after), after.frame_origin);
        EXPECT_NEAR(dot3(off0, p.frame_right), dot3(off1, after.frame_right), 1e-6);
        EXPECT_NEAR(dot3(off0, p.frame_forward), dot3(off1, after.frame_forward), 1e-6);
        EXPECT_NEAR(dot3(off0, p.frame_up), dot3(off1, after.frame_up), 1e-6);
    }
}

// --- spawnDebris: gender ---

void expectSameColors(std::array<RenderColor, 4> const& e, std::array<RenderColor, 4> const& a) {
    for (std::size_t i = 0; i < e.size(); ++i) {
        EXPECT_EQ(e[i].r, a[i].r) << i;
        EXPECT_EQ(e[i].g, a[i].g) << i;
        EXPECT_EQ(e[i].b, a[i].b) << i;
        EXPECT_EQ(e[i].a, a[i].a) << i;
    }
}

TEST_P(SpawnDebrisTest, AFemaleSuitsPiecesAllCarryTheFemaleGender) {
    DebrisSuit suit = suitOf(7, 1000, -500);
    suit.gender = Gender::k_female;
    std::vector<DebrisPiece> const pieces = spawnDebris(suit, {}, k_pose_ns);
    ASSERT_EQ(pieces.size(), k_pieces_per_suit);
    for (DebrisPiece const& p : pieces) EXPECT_EQ(p.gender, Gender::k_female);
}

TEST_P(SpawnDebrisTest, AMaleSuitsPiecesAllCarryTheMaleGender) {
    DebrisSuit suit = suitOf(7, 1000, -500);
    suit.gender = Gender::k_male;
    for (DebrisPiece const& p : spawnDebris(suit, {}, k_pose_ns)) {
        EXPECT_EQ(p.gender, Gender::k_male);
    }
}

TEST_P(SpawnDebrisTest, TheGenderChangesNoOtherFieldOfAnyPiece) {
    DebrisSuit male = suitOf(42, -3000, 2500, {5000, 0, 3000});
    male.gender = Gender::k_male;
    DebrisSuit female = male;
    female.gender = Gender::k_female;
    std::vector<Explosion> const blasts{blastAt({-3000.0, 2500.0, 100.0}, k_pose_ns)};
    std::vector<DebrisPiece> const m = spawnDebris(male, blasts, k_pose_ns);
    std::vector<DebrisPiece> const f = spawnDebris(female, blasts, k_pose_ns);
    expectSamePieces(m, f);
    ASSERT_EQ(m.size(), f.size());
    for (std::size_t i = 0; i < m.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(m[i].suit_type, f[i].suit_type);
        EXPECT_EQ(m[i].part_index, f[i].part_index);
        EXPECT_EQ(m[i].faction, f[i].faction);
        expectLengthVecNear(m[i].part.frame_origin, f[i].part.frame_origin);
        expectVecNear(m[i].frame_origin, f[i].frame_origin, 1e-9);
        expectVecNear(m[i].frame_right, f[i].frame_right, 1e-12);
        expectVecNear(m[i].frame_forward, f[i].frame_forward, 1e-12);
        expectVecNear(m[i].frame_up, f[i].frame_up, 1e-12);
        EXPECT_QUANTITY_NEAR(m[i].part.radius, f[i].part.radius, 1e-9 * mm);
        expectSameColors(m[i].palette, f[i].palette);
        expectSameColors(m[i].body_palette, f[i].body_palette);
    }
}

}  // namespace
}  // namespace unbound::render
