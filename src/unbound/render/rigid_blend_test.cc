/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/rigid_blend.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/view_cull.hpp"

// rigid_blend.hpp against its Doxygen: the blended point is the rigid placement at weight 0, the
// side's carry placement at weight 1, the midpoint at half weight, and the bounding sphere holds
// every blended point of random frames.
namespace unbound::render3d {
namespace {

Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 scale(Vec3 a, double s) { return {a.x * s, a.y * s, a.z * s}; }
double len(Vec3 a) { return std::sqrt(dot(a, a)); }

// `v` turned by `angle` about unit `axis` (Rodrigues).
Vec3 rotated(Vec3 v, Vec3 axis, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return add(add(scale(v, c), scale(cross(axis, v), s)), scale(axis, dot(axis, v) * (1.0 - c)));
}

// A point placed rigidly on `f`, as the RigidFrame brief states.
Vec3 placed(RigidFrame const& f, std::array<float, 3> const& p) {
    return add(add(add(f.origin_mm, scale(f.right, p[0])), scale(f.up, p[1])),
               scale(f.forward, p[2]));
}

void expectNear(Vec3 got, Vec3 want, double tol) {
    EXPECT_NEAR(got.x, want.x, tol);
    EXPECT_NEAR(got.y, want.y, tol);
    EXPECT_NEAR(got.z, want.z, tol);
}

std::uint32_t toneOfByte(std::uint32_t byte, bool left) {
    return (byte << k_tone_blend_shift) | (left ? k_tone_blend_left_bit : 0u);
}

// A random rigid frame: the unit axes turned up to `max_angle` about a random axis, the origin
// moved up to `max_shift_mm` from `base`.
RigidFrame randomFrame(std::mt19937& rng, Vec3 base, double max_angle, double max_shift_mm) {
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    Vec3 axis{};
    do {
        axis = {unit(rng), unit(rng), unit(rng)};
    } while (len(axis) < 0.1 || len(axis) > 1.0);
    axis = scale(axis, 1.0 / len(axis));
    double const angle = max_angle * std::abs(unit(rng));
    Vec3 shift{};
    do {
        shift = {unit(rng), unit(rng), unit(rng)};
    } while (len(shift) > 1.0);
    return RigidFrame{.origin_mm = add(base, scale(shift, max_shift_mm)),
                      .right = rotated({1, 0, 0}, axis, angle),
                      .up = rotated({0, 1, 0}, axis, angle),
                      .forward = rotated({0, 0, 1}, axis, angle)};
}

RigidFrame const k_frame{
    .origin_mm = {100.0, -40.0, 900.0}, .right = {1, 0, 0}, .up = {0, 0, 1}, .forward = {0, -1, 0}};

constexpr std::array<std::array<float, 3>, 4> k_points = {
    {{0.0f, 0.0f, 0.0f}, {80.0f, -30.0f, -55.0f}, {-62.5f, 12.0f, 40.0f}, {5.0f, 140.0f, -9.0f}}};

TEST(BlendedMeshPointTest, WeightZeroIsTheRigidPlacementWhateverTheCarry) {
    std::mt19937 rng(11);
    for (int n = 0; n < 50; ++n) {
        CarryFrames const carry{randomFrame(rng, k_frame.origin_mm, 2.0, 500.0),
                                randomFrame(rng, k_frame.origin_mm, 2.0, 500.0)};
        for (auto const& p : k_points) {
            for (std::uint32_t const tone : {0u, 0x87u, k_tone_blend_left_bit, 0xFFu}) {
                Vec3 const got = blendedMeshPoint(k_frame, carry, p, tone);
                Vec3 const want = placed(k_frame, p);
                EXPECT_EQ(got.x, want.x);
                EXPECT_EQ(got.y, want.y);
                EXPECT_EQ(got.z, want.z);
            }
        }
    }
}

TEST(BlendedMeshPointTest, WeightOneIsTheCarryPlacementOfTheSideBitsFrame) {
    std::mt19937 rng(12);
    for (int n = 0; n < 50; ++n) {
        CarryFrames const carry{randomFrame(rng, k_frame.origin_mm, 2.0, 500.0),
                                randomFrame(rng, k_frame.origin_mm, 2.0, 500.0)};
        for (auto const& p : k_points) {
            expectNear(blendedMeshPoint(k_frame, carry, p, toneOfByte(255u, false) | 0x3u),
                       placed(carry.right, p), 1e-6);
            expectNear(blendedMeshPoint(k_frame, carry, p, toneOfByte(255u, true) | 0x3u),
                       placed(carry.left, p), 1e-6);
        }
    }
}

TEST(BlendedMeshPointTest, WeightByte128IsTheMidpointOfRigidAndCarry) {
    std::mt19937 rng(13);
    double const w = 128.0 / 255.0;
    for (int n = 0; n < 50; ++n) {
        CarryFrames const carry{randomFrame(rng, k_frame.origin_mm, 2.0, 500.0),
                                randomFrame(rng, k_frame.origin_mm, 2.0, 500.0)};
        for (auto const& p : k_points) {
            for (bool const left : {false, true}) {
                RigidFrame const& c = left ? carry.left : carry.right;
                Vec3 const want = add(scale(placed(k_frame, p), 1.0 - w), scale(placed(c, p), w));
                expectNear(blendedMeshPoint(k_frame, carry, p, toneOfByte(128u, left)), want, 1e-3);
            }
        }
    }
}

TEST(BlendedMeshPointTest, CarryFramesEqualToTheFrameGiveTheRigidPlacementForEveryTone) {
    CarryFrames const carry{k_frame, k_frame};
    for (auto const& p : k_points) {
        for (std::uint32_t byte = 0; byte <= 255u; ++byte) {
            for (bool const left : {false, true}) {
                expectNear(blendedMeshPoint(k_frame, carry, p, toneOfByte(byte, left)),
                           placed(k_frame, p), 1e-6);
            }
        }
    }
}

TEST(BlendedPlacedSphereTest, EqualFramesGiveThePlacedSphere) {
    std::mt19937 rng(14);
    for (int n = 0; n < 30; ++n) {
        RigidFrame const f = randomFrame(rng, {0, 0, 0}, std::numbers::pi, 2000.0);
        BoundingSphere const mesh{.center_mm = {12.0, -7.0, 30.0}, .radius_mm = 150.0};
        BoundingSphere const got = blendedPlacedSphere(mesh, f, CarryFrames{f, f});
        BoundingSphere const want = placedSphere(mesh, f.origin_mm, f.right, f.up, f.forward);
        expectNear(got.center_mm, want.center_mm, 1e-9);
        EXPECT_NEAR(got.radius_mm, want.radius_mm, 1e-9);
    }
}

TEST(BlendedPlacedSphereTest, HoldsEveryBlendedPointOfRandomFrames) {
    std::mt19937 rng(15);
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    std::uniform_int_distribution<std::uint32_t> byte(1u, 254u);
    BoundingSphere const mesh{.center_mm = {10.0, 20.0, -30.0}, .radius_mm = 180.0};
    for (int n = 0; n < 200; ++n) {
        RigidFrame const frame = randomFrame(rng, {0, 0, 0}, std::numbers::pi, 3000.0);
        double const max_turn = 2.0 * std::numbers::pi / 3.0;
        CarryFrames const carry{randomFrame(rng, frame.origin_mm, max_turn, 500.0),
                                randomFrame(rng, frame.origin_mm, max_turn, 500.0)};
        BoundingSphere const sphere = blendedPlacedSphere(mesh, frame, carry);
        for (int k = 0; k < 40; ++k) {
            Vec3 d{};
            do {
                d = {unit(rng), unit(rng), unit(rng)};
            } while (len(d) > 1.0);
            Vec3 const local = add(mesh.center_mm, scale(d, mesh.radius_mm));
            std::array<float, 3> const p = {static_cast<float>(local.x),
                                            static_cast<float>(local.y),
                                            static_cast<float>(local.z)};
            for (std::uint32_t const b : {0u, 255u, byte(rng)}) {
                for (bool const left : {false, true}) {
                    Vec3 const q = blendedMeshPoint(frame, carry, p, toneOfByte(b, left));
                    EXPECT_LE(len(sub(q, sphere.center_mm)), sphere.radius_mm + 1e-3)
                        << "frame " << n << " byte " << b << " left " << left;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
