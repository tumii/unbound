/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/core_muscle.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/female_form.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/neck_form.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/seat_form.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/thruster_mount.hpp"

// core_muscle.hpp against its Doxygen: the skin holds the plain undersuit, bulges at every apex by
// more on a heavier suit, mirrors, and meshes to a closed surface. The table's relations are the
// header's static_asserts. No table value, fullness, blend radius or cell is pinned.
namespace unbound::render3d {
namespace {

constexpr std::array<suit::SuitType, 3> k_suit_types = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

using V3 = std::array<double, 3>;

V3 along(V3 const& p, V3 const& d, double t) {
    return {p[0] + (t * d[0]), p[1] + (t * d[1]), p[2] + (t * d[2])};
}

double dist(V3 const& a, V3 const& b) { return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]); }

double skin(suit::SuitType suit, std::size_t i, V3 const& p) {
    return coreSkinOutsideMm(suit, i, p[0], p[1], p[2]);
}

double plain(suit::SuitType suit, std::size_t i, V3 const& p) {
    return undersuitOutsideMm(suit, i, p[0], p[1], p[2]);
}

// Body-frame (right, forward, up) of a mesh vertex in the rest frame of `part`'s bone.
V3 bodyPoint(suit::SuitType suit, BodyPart const& part, EntityVertex const& v) {
    FrameOffsetMm const joint =
        suitSkeleton(suit).joint[toUnderlying(bodyPartBones(part.kind, part.side).bone)];
    return {v.position[0] + static_cast<double>(joint.right.numerical_value_in(mm)),
            v.position[2] + static_cast<double>(joint.forward.numerical_value_in(mm)),
            v.position[1] + static_cast<double>(joint.up.numerical_value_in(mm))};
}

std::vector<std::size_t> anatomyParts(suit::SuitType suit) {
    std::vector<std::size_t> parts;
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (hasAnatomy(body[i].kind)) parts.push_back(i);
    }
    return parts;
}

// The part of `kind` a muscle's apex is taken on: right or centre.
std::size_t apexPart(suit::SuitType suit, BodyPartKind kind) {
    std::span<BodyPart const> const body = suitCoreBody(suit);
    for (std::size_t i = 0; i < k_body_part_max; ++i) {
        if (body[i].kind == kind && body[i].side != BodySide::k_left) return i;
    }
    ADD_FAILURE() << "no such part";
    return 0;
}

// Part `i`'s skin mesh, built once for the whole run.
EntityMeshData const& cachedSkin(suit::SuitType suit, std::size_t i) {
    static std::map<std::pair<suit::SuitType, std::size_t>, EntityMeshData> cache;
    auto const key = std::pair{suit, i};
    auto found = cache.find(key);
    if (found == cache.end()) found = cache.emplace(key, buildCoreSkinPartMesh(suit, i)).first;
    return found->second;
}

// A grid of body-frame points over the part's plain undersuit, two cells past it on every side.
std::vector<V3> samplesAround(suit::SuitType suit, std::size_t i) {
    EntityMeshData const undersuit = buildUndersuitPartMesh(suit, i);
    BodyPart const& part = suitCoreBody(suit)[i];
    double const big = std::numeric_limits<double>::max();
    V3 lo{big, big, big};
    V3 hi{-big, -big, -big};
    for (EntityVertex const& v : undersuit.vertices) {
        V3 const p = bodyPoint(suit, part, v);
        for (std::size_t k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], p[k]);
            hi[k] = std::max(hi[k], p[k]);
        }
    }
    double const margin = 2.0 * undersuitCellMm(suit, i);
    constexpr int k_steps = 10;
    std::vector<V3> points;
    for (int a = 0; a <= k_steps; ++a) {
        for (int b = 0; b <= k_steps; ++b) {
            for (int c = 0; c <= k_steps; ++c) {
                std::array<int, 3> const steps{a, b, c};
                V3 p{};
                for (std::size_t k = 0; k < 3; ++k) {
                    p[k] = lo[k] - margin + ((hi[k] - lo[k] + (2.0 * margin)) * steps[k] / k_steps);
                }
                points.push_back(p);
            }
        }
    }
    return points;
}

// The apex's height over the plain undersuit along its direction.
double heightOverUndersuit(suit::SuitType suit, std::size_t i, CoreMuscle const& muscle) {
    auto const [apex, dir] = coreMuscleApex(suit, i, muscle);
    double outer = 0.0;
    double inner = 1.0;
    while (plain(suit, i, along(apex, dir, -inner)) > 0.0) {
        outer = inner;
        inner += 1.0;
        if (inner > 1000.0) {
            ADD_FAILURE() << "the line from the apex never enters the undersuit";
            return 0.0;
        }
    }
    for (int k = 0; k < 40; ++k) {
        double const middle = (outer + inner) / 2.0;
        (plain(suit, i, along(apex, dir, -middle)) > 0.0 ? outer : inner) = middle;
    }
    return inner;
}

// Where the skin's surface crosses the line from the apex, not outside, to the point the reach past
// it, outside.
V3 surfacePastApex(suit::SuitType suit, std::size_t i, CoreMuscle const& muscle) {
    auto const [apex, dir] = coreMuscleApex(suit, i, muscle);
    double inner = 0.0;
    double outer = coreMuscleReachMm(suit, muscle.kind) + 1.0;
    for (int k = 0; k < 40; ++k) {
        double const middle = (inner + outer) / 2.0;
        (skin(suit, i, along(apex, dir, middle)) > 0.0 ? outer : inner) = middle;
    }
    return along(apex, dir, inner);
}

V3 bodyFrame(FrameOffsetMm const& offset) {
    return {static_cast<double>(offset.right.numerical_value_in(mm)),
            static_cast<double>(offset.forward.numerical_value_in(mm)),
            static_cast<double>(offset.up.numerical_value_in(mm))};
}

V3 cross(V3 const& a, V3 const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}

V3 unit(V3 const& v) {
    double const length = dist(v, V3{});
    return {v[0] / length, v[1] / length, v[2] / length};
}

// A point of an end plane on the host's axis, and the plane's normal pointing past it.
struct EndPlane {
    V3 centre;
    V3 past;
};

// The end planes `coreSkinOutsideMm` lists for the part, none for a kind it does not list.
std::vector<EndPlane> endPlanes(suit::SuitType suit, std::size_t i) {
    BodyPart const host = anatomyHost(suit, i);
    V3 const a = bodyFrame(host.a);
    if (host.kind == BodyPartKind::k_abdomen) {
        V3 const half = bodyFrame(host.half_extents);
        return {{{a[0], a[1], a[2] - half[2]}, {0, 0, -1}}};
    }
    V3 const b = bodyFrame(host.b);
    V3 const u = unit({b[0] - a[0], b[1] - a[1], b[2] - a[2]});
    switch (host.kind) {
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_thigh:
            return {{b, u}};
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_shin:
            return {{a, {-u[0], -u[1], -u[2]}}, {b, u}};
        default:
            return {};
    }
}

class CoreSkinTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    static std::span<BodyPart const> body() { return suitCoreBody(GetParam()); }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, CoreSkinTest, ::testing::ValuesIn(k_suit_types));

TEST_P(CoreSkinTest, EveryApexHasAUnitDirectionAndLiesOutsideThePlainUndersuit) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        std::size_t const i = apexPart(GetParam(), muscle.kind);
        auto const [apex, dir] = coreMuscleApex(GetParam(), i, muscle);
        EXPECT_NEAR(dist(dir, V3{}), 1.0, 1e-9);
        EXPECT_GT(plain(GetParam(), i, apex), 0.0) << &muscle - k_core_muscles.data();
    }
}

TEST_P(CoreSkinTest, TheSkinAtAnApexIsNeverOutside) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        SCOPED_TRACE(&muscle - k_core_muscles.data());
        std::size_t const i = apexPart(GetParam(), muscle.kind);
        V3 const apex = coreMuscleApex(GetParam(), i, muscle).first;
        double const value = skin(GetParam(), i, apex);
        EXPECT_LE(value, 1e-9);
    }
}

TEST_P(CoreSkinTest, APointTheReachPastAnApexIsOutsideTheSkin) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        std::size_t const i = apexPart(GetParam(), muscle.kind);
        auto const [apex, dir] = coreMuscleApex(GetParam(), i, muscle);
        V3 const past = along(apex, dir, coreMuscleReachMm(GetParam(), muscle.kind) + 1.0);
        EXPECT_GT(skin(GetParam(), i, past), 0.0) << &muscle - k_core_muscles.data();
    }
}

TEST_P(CoreSkinTest, ThePlainUndersuitOfEveryPartIsInsideTheSkin) {
    for (std::size_t const i : anatomyParts(GetParam())) {
        SCOPED_TRACE(i);
        int inside = 0;
        for (V3 const& p : samplesAround(GetParam(), i)) {
            if (plain(GetParam(), i, p) >= 0.0) continue;
            ++inside;
            EXPECT_LT(skin(GetParam(), i, p), 0.0);
        }
        EXPECT_GT(inside, 0);
    }
}

TEST_P(CoreSkinTest, AStepOfTheSkinsValueNeverPassesThroughItsSurface) {
    constexpr std::array<V3, 6> k_directions{
        {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    for (std::size_t const i : anatomyParts(GetParam())) {
        SCOPED_TRACE(i);
        for (V3 const& p : samplesAround(GetParam(), i)) {
            double const value = skin(GetParam(), i, p);
            if (value <= 0.0) continue;
            for (V3 const& d : k_directions) {
                ASSERT_GE(skin(GetParam(), i, along(p, d, value)), -1e-9);
            }
        }
    }
}

TEST_P(CoreSkinTest, APartWithNoMuscleIsExactlyItsUndersuit) {
    int checked = 0;
    for (std::size_t const i : anatomyParts(GetParam())) {
        if (body()[i].kind != BodyPartKind::k_neck) continue;
        ++checked;
        for (V3 const& p : samplesAround(GetParam(), i)) {
            EXPECT_EQ(skin(GetParam(), i, p), plain(GetParam(), i, p));
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(CoreSkinTest, ALeftPartsValueIsItsRightTwinsAtTheMirroredPoint) {
    int pairs = 0;
    for (std::size_t const l : anatomyParts(GetParam())) {
        if (body()[l].side != BodySide::k_left) continue;
        for (std::size_t const r : anatomyParts(GetParam())) {
            if (body()[r].side != BodySide::k_right || body()[r].kind != body()[l].kind) continue;
            ++pairs;
            SCOPED_TRACE(l);
            for (V3 const& p : samplesAround(GetParam(), l)) {
                EXPECT_NEAR(skin(GetParam(), l, p), skin(GetParam(), r, {-p[0], p[1], p[2]}), 1e-9);
            }
        }
    }
    EXPECT_GT(pairs, 0);
}

// On a ring around the part, in the end plane and a little past it, the undersuit's surface point
// is on the skin's surface and the skin ends just outside it: nothing overhangs the next part.
TEST_P(CoreSkinTest, AtAndPastAnEndPlaneTheSkinsSurfaceIsTheUndersuits) {
    constexpr int k_ring_points = 48;
    constexpr double k_ring_tolerance_mm = 1e-3;
    constexpr double k_undersuit_surface_mm = 1e-6;
    constexpr double k_clear_mm = 2.0;
    constexpr double k_two_pi = 6.283185307179586;
    int rings = 0;
    for (std::size_t const i : anatomyParts(GetParam())) {
        if (body()[i].side == BodySide::k_left) continue;
        for (EndPlane const& plane : endPlanes(GetParam(), i)) {
            V3 const e0 =
                unit(cross(plane.past, std::abs(plane.past[0]) < 0.9 ? V3{1, 0, 0} : V3{0, 1, 0}));
            V3 const e1 = cross(plane.past, e0);
            for (double const beyond : {0.0, 1.0, 5.0}) {
                SCOPED_TRACE(testing::Message() << "part " << i << " beyond " << beyond);
                V3 const centre = along(plane.centre, plane.past, beyond);
                ++rings;
                for (int k = 0; k < k_ring_points; ++k) {
                    double const angle = k_two_pi * k / k_ring_points;
                    V3 const ray = along(along(V3{}, e0, std::cos(angle)), e1, std::sin(angle));
                    // Past the abdomen's flat bottom face no ray starts inside the undersuit.
                    if (plain(GetParam(), i, centre) > k_undersuit_surface_mm) {
                        EXPECT_GT(skin(GetParam(), i, along(centre, ray, 10.0)), 0.0);
                        continue;
                    }
                    double inner = 0.0;
                    double outer = 10.0;
                    while (plain(GetParam(), i, along(centre, ray, outer)) <=
                           k_undersuit_surface_mm) {
                        outer *= 2.0;
                    }
                    for (int step = 0; step < 50; ++step) {
                        double const middle = (inner + outer) / 2.0;
                        (plain(GetParam(), i, along(centre, ray, middle)) > k_undersuit_surface_mm
                             ? outer
                             : inner) = middle;
                    }
                    EXPECT_NEAR(skin(GetParam(), i, along(centre, ray, inner)), 0.0,
                                k_ring_tolerance_mm);
                    EXPECT_GT(skin(GetParam(), i, along(centre, ray, inner + k_clear_mm)), 0.0);
                }
            }
        }
    }
    EXPECT_GT(rings, 0);
}

// The pelvis tucks the waist in: seen along `+-x` at the seam's height, on the abdomen's axis and
// at depths around it, the abdomen's skin never stands proud of the pelvis's.
TEST_P(CoreSkinTest, AtTheWaistSeamThePelvisSkinStandsAtOrPastTheAbdomenSkin) {
    constexpr double k_tolerance_mm = 1.0;
    constexpr double k_far_mm = 600.0;
    constexpr double k_step_mm = 0.5;
    std::size_t const abdomen = apexPart(GetParam(), BodyPartKind::k_abdomen);
    std::size_t const pelvis = apexPart(GetParam(), BodyPartKind::k_pelvis);
    BodyPart const host = anatomyHost(GetParam(), abdomen);
    V3 const centre = bodyFrame(host.a);
    double const seam = centre[2] - bodyFrame(host.half_extents)[2] +
                        (static_cast<double>(host.rounding.numerical_value_in(mm)) / 2.0);
    // The outermost `|right|` of part `i`'s skin on the line, or negative if the line misses it.
    auto const outermost = [&](std::size_t i, double side, double forward) {
        for (double x = k_far_mm; x >= 0.0; x -= k_step_mm) {
            if (skin(GetParam(), i, {side * x, forward, seam}) > 0.0) continue;
            double inner = x;
            double outer = x + k_step_mm;
            for (int step = 0; step < 30; ++step) {
                double const middle = (inner + outer) / 2.0;
                (skin(GetParam(), i, {side * middle, forward, seam}) > 0.0 ? outer : inner) =
                    middle;
            }
            return inner;
        }
        return -1.0;
    };
    int compared = 0;
    for (double const side : {1.0, -1.0}) {
        for (double const depth : {0.0, -40.0, 40.0, -80.0, 80.0}) {
            SCOPED_TRACE(testing::Message() << "side " << side << " depth " << depth);
            double const forward = centre[1] + depth;
            double const waist = outermost(abdomen, side, forward);
            if (waist < 0.0) continue;
            ++compared;
            EXPECT_GE(outermost(pelvis, side, forward), waist - k_tolerance_mm);
        }
    }
    EXPECT_GE(compared, 2);
}

TEST_P(CoreSkinTest, TheReachIsPositiveExactlyForAKindWithAMuscle) {
    for (BodyPart const& part : body()) {
        bool const muscled =
            std::any_of(k_core_muscles.begin(), k_core_muscles.end(),
                        [&](CoreMuscle const& muscle) { return muscle.kind == part.kind; });
        float const reach = coreMuscleReachMm(GetParam(), part.kind);
        if (muscled) {
            EXPECT_GT(reach, 0.0f);
        } else {
            EXPECT_EQ(reach, 0.0f);
        }
    }
}

TEST_P(CoreSkinTest, NoApexLiesFurtherFromThePlainUndersuitThanTheReach) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        std::size_t const i = apexPart(GetParam(), muscle.kind);
        V3 const apex = coreMuscleApex(GetParam(), i, muscle).first;
        EXPECT_LE(plain(GetParam(), i, apex), coreMuscleReachMm(GetParam(), muscle.kind))
            << &muscle - k_core_muscles.data();
    }
}

TEST_P(CoreSkinTest, EveryPartsMeshIsNonEmptyClosedAndUndersuitToned) {
    for (std::size_t const i : anatomyParts(GetParam())) {
        SCOPED_TRACE(i);
        EntityMeshData const& mesh = cachedSkin(GetParam(), i);
        ASSERT_FALSE(mesh.vertices.empty());
        ASSERT_EQ(mesh.indices.size() % 3, 0u);
        for (EntityVertex const& v : mesh.vertices) {
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
        }
        using Key = std::tuple<long long, long long, long long>;
        auto const key = [&](std::uint32_t k) {
            auto const& p = mesh.vertices[k].position;
            return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                       std::llround(p[2] * 1000.0)};
        };
        std::map<std::pair<Key, Key>, int> edges;
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            for (std::size_t k = 0; k < 3; ++k) {
                ++edges[{key(mesh.indices[t + k]), key(mesh.indices[t + ((k + 1) % 3)])}];
            }
        }
        for (auto const& [edge, count] : edges) {
            auto const reverse = edges.find({edge.second, edge.first});
            ASSERT_TRUE(reverse != edges.end()) << "an open edge";
            EXPECT_EQ(reverse->second, count);
        }
    }
}

TEST_P(CoreSkinTest, EveryMeshVertexLiesWithinOneCellOfTheSkin) {
    for (std::size_t const i : anatomyParts(GetParam())) {
        SCOPED_TRACE(i);
        double const cell = coreSkinCellMm(GetParam(), i);
        for (EntityVertex const& v : cachedSkin(GetParam(), i).vertices) {
            ASSERT_LE(std::abs(skin(GetParam(), i, bodyPoint(GetParam(), body()[i], v))), cell);
        }
    }
}

// The mesh carries the muscle: near the skin's surface past the apex a vertex stands at least half
// the muscle's height off the plain undersuit, which a mesh with the muscle clipped has not.
TEST_P(CoreSkinTest, TheMeshReachesTheSkinsSurfacePastEveryApex) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        SCOPED_TRACE(&muscle - k_core_muscles.data());
        std::size_t const i = apexPart(GetParam(), muscle.kind);
        V3 const surface = surfacePastApex(GetParam(), i, muscle);
        double highest = -std::numeric_limits<double>::max();
        for (EntityVertex const& v : cachedSkin(GetParam(), i).vertices) {
            V3 const p = bodyPoint(GetParam(), body()[i], v);
            if (dist(p, surface) <= 2.0 * coreSkinCellMm(GetParam(), i)) {
                highest = std::max(highest, plain(GetParam(), i, p));
            }
        }
        EXPECT_GE(highest, heightOverUndersuit(GetParam(), i, muscle) / 2.0);
    }
}

// The mesh is closed around the skin, and its vertices stand within a cell of the surface.
TEST_P(CoreSkinTest, EveryApexLiesInsideTheMeshsBounds) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        SCOPED_TRACE(&muscle - k_core_muscles.data());
        std::size_t const i = apexPart(GetParam(), muscle.kind);
        V3 const apex = coreMuscleApex(GetParam(), i, muscle).first;
        double const big = std::numeric_limits<double>::max();
        V3 lo{big, big, big};
        V3 hi{-big, -big, -big};
        for (EntityVertex const& v : cachedSkin(GetParam(), i).vertices) {
            V3 const p = bodyPoint(GetParam(), body()[i], v);
            for (std::size_t k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], p[k]);
                hi[k] = std::max(hi[k], p[k]);
            }
        }
        double const cell = coreSkinCellMm(GetParam(), i);
        for (std::size_t k = 0; k < 3; ++k) {
            EXPECT_GE(apex[k], lo[k] - cell);
            EXPECT_LE(apex[k], hi[k] + cell);
        }
    }
}

// --- the pelvis skin carries the seat form ---

std::size_t pelvisPart(suit::SuitType suit) { return apexPart(suit, BodyPartKind::k_pelvis); }

TEST_P(CoreSkinTest, EitherGlutesCentreIsInsideThePelvisSkin) {
    V3 const c = seatForm(GetParam()).center;
    std::size_t const i = pelvisPart(GetParam());
    EXPECT_LT(skin(GetParam(), i, c), 0.0);
    EXPECT_LT(skin(GetParam(), i, {-c[0], c[1], c[2]}), 0.0);
}

TEST_P(CoreSkinTest, EveryPointInsideAGluteIsInsideThePelvisSkin) {
    SeatForm const s = seatForm(GetParam());
    std::size_t const i = pelvisPart(GetParam());
    constexpr int k_steps = 8;
    int checked = 0;
    for (int a = -k_steps; a <= k_steps; ++a) {
        for (int b = -k_steps; b <= k_steps; ++b) {
            for (int c = -k_steps; c <= k_steps; ++c) {
                V3 const q{static_cast<double>(a) / k_steps, static_cast<double>(b) / k_steps,
                           static_cast<double>(c) / k_steps};
                if (dist(q, V3{}) >= 0.99) continue;
                V3 const p{s.center[0] + (q[0] * s.radii[0]), s.center[1] + (q[1] * s.radii[1]),
                           s.center[2] + (q[2] * s.radii[2])};
                ASSERT_LT(seatFormOutsideMm(GetParam(), p[0], p[1], p[2]), 0.0);
                ++checked;
                EXPECT_LT(skin(GetParam(), i, p), 0.0);
                EXPECT_LT(skin(GetParam(), i, {-p[0], p[1], p[2]}), 0.0);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(CoreSkinTest, ThePelvisReachCoversTheSeatFormsAxisPoints) {
    SeatForm const s = seatForm(GetParam());
    std::size_t const i = pelvisPart(GetParam());
    double const reach = coreMuscleReachMm(GetParam(), BodyPartKind::k_pelvis);
    for (std::size_t k = 0; k < 3; ++k) {
        for (double const sign : {-1.0, 1.0}) {
            V3 p = s.center;
            p[k] += sign * s.radii[k];
            EXPECT_LE(plain(GetParam(), i, p), reach + 1e-3) << k << " " << sign;
        }
    }
}

TEST_P(CoreSkinTest, ThePelvisMeshReachesBehindTheHipsOverTheSeatForm) {
    std::size_t const i = pelvisPart(GetParam());
    double const t = static_cast<double>(
        suitGeometry(GetParam()).body_proportions.thigh_radius.start.numerical_value_in(mm));
    double back_plane = 0.0;
    for (BodyPart const& part : body()) {
        if (part.kind == BodyPartKind::k_hip_joint && part.side == BodySide::k_right) {
            back_plane = bodyFrame(part.a)[1] - t;
        }
    }
    SeatBounds const seat = seatFormBounds(GetParam());
    double const cell = coreSkinCellMm(GetParam(), i);
    double const big = std::numeric_limits<double>::max();
    V3 lo{big, big, big};
    V3 hi{-big, -big, -big};
    for (EntityVertex const& v : cachedSkin(GetParam(), i).vertices) {
        V3 const p = bodyPoint(GetParam(), body()[i], v);
        for (std::size_t k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], p[k]);
            hi[k] = std::max(hi[k], p[k]);
        }
    }
    EXPECT_LE(lo[1], back_plane - (0.5 * k_seat_bulge_share * t));
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_LE(lo[k], seat.low[k] + cell) << k;
        EXPECT_GE(hi[k], seat.high[k] - cell) << k;
    }
}

TEST_P(CoreSkinTest, TheCellIsTheUndersuitsCappedAtTheCoarsest) {
    for (std::size_t const i : anatomyParts(GetParam())) {
        SCOPED_TRACE(i);
        EXPECT_EQ(coreSkinCellMm(GetParam(), i),
                  std::min(undersuitCellMm(GetParam(), i), k_core_skin_cell_max_mm));
    }
}

// The chest part, and the heights up the spine ridge's rear.
std::size_t chestPart(suit::SuitType suit) { return apexPart(suit, BodyPartKind::k_chest); }

template <typename Check>
void forRidgeRear(suit::SuitType suit, Check const& check) {
    double const floor =
        static_cast<double>(suitGeometry(suit).stow_floor_up.numerical_value_in(mm));
    PackBounds const box = spineRidgeBounds(suit);
    for (double u = floor + 1.0; u <= box.high[2]; u += 5.0) {
        check(u, spineRidgeRearMm(suit, u));
    }
}

TEST_P(CoreSkinTest, EveryPointInsideTheSpineRidgeIsInsideTheChestSkin) {
    suit::SuitType const suit = GetParam();
    std::size_t const chest = chestPart(suit);
    PackBounds const box = spineRidgeBounds(suit);
    int inside = 0;
    for (double r = box.low[0]; r <= box.high[0]; r += 5.0) {
        for (double f = box.low[1]; f <= box.high[1]; f += 5.0) {
            for (double u = box.low[2]; u <= box.high[2]; u += 5.0) {
                if (spineRidgeOutsideMm(suit, r, f, u) >= 0.0) continue;
                ++inside;
                ASSERT_LT(skin(suit, chest, {r, f, u}), 0.0) << r << " " << f << " " << u;
            }
        }
    }
    EXPECT_GT(inside, 0);
}

TEST_P(CoreSkinTest, ThePointAClearMarginBehindTheRidgesRearIsOutsideTheChestSkin) {
    suit::SuitType const suit = GetParam();
    std::size_t const chest = chestPart(suit);
    double const margin = static_cast<double>(coreMuscleReachMm(suit, BodyPartKind::k_chest)) +
                          k_core_muscle_union_mm;
    int checked = 0;
    forRidgeRear(suit, [&](double u, double rear) {
        ++checked;
        EXPECT_GT(skin(suit, chest, {0.0, rear - margin, u}), 0.0) << u;
    });
    EXPECT_GT(checked, 0);
}

TEST_P(CoreSkinTest, NoPartButTheChestCarriesTheRidge) {
    suit::SuitType const suit = GetParam();
    int checked = 0;
    for (std::size_t const i : anatomyParts(suit)) {
        if (body()[i].kind == BodyPartKind::k_chest) continue;
        SCOPED_TRACE(i);
        double const clear = static_cast<double>(coreMuscleReachMm(suit, body()[i].kind)) +
                             k_core_muscle_union_mm + k_core_muscle_blend_mm;
        forRidgeRear(suit, [&](double u, double rear) {
            V3 const p{0.0, rear + 1.0, u};
            if (spineRidgeOutsideMm(suit, p[0], p[1], p[2]) >= 0.0 || plain(suit, i, p) <= clear) {
                return;
            }
            ++checked;
            EXPECT_GT(skin(suit, i, p), 0.0) << u;
        });
    }
    EXPECT_GT(checked, 0);
}

TEST_P(CoreSkinTest, TheChestMeshReachesTheRidgesRearOnTheMirrorPlane) {
    suit::SuitType const suit = GetParam();
    std::size_t const chest = chestPart(suit);
    double const cell = coreSkinCellMm(suit, chest);
    std::vector<V3> points;
    for (EntityVertex const& v : cachedSkin(suit, chest).vertices) {
        points.push_back(bodyPoint(suit, body()[chest], v));
    }
    double const floor =
        static_cast<double>(suitGeometry(suit).stow_floor_up.numerical_value_in(mm));
    int checked = 0;
    for (double u = floor + (3.0 * k_pack_shell_mm); u <= spineRidgeWholeSectionTopMm(suit);
         u += 2.0) {
        std::optional<SpineRidgeSeat> const seat = spineRidgeRearSeat(suit, 0.0, u, 0.0);
        ASSERT_TRUE(seat.has_value()) << u;
        ++checked;
        bool const reached = std::ranges::any_of(points, [&](V3 const& p) {
            return std::fabs(p[0] - seat->point[0]) <= cell &&
                   std::fabs(p[2] - seat->point[2]) <= cell &&
                   std::fabs(p[1] - seat->point[1]) <= cell;
        });
        EXPECT_TRUE(reached) << u;
    }
    EXPECT_GT(checked, 0);
}

TEST_P(CoreSkinTest, TheSuitsMeshesKeepTheTriangleBudget) {
    std::size_t triangles = 0;
    for (std::size_t const i : anatomyParts(GetParam())) {
        triangles += cachedSkin(GetParam(), i).indices.size() / 3;
    }
    EXPECT_LE(triangles, k_core_skin_suit_triangle_max);
}

TEST(CoreSkinLadderTest, EveryApexStandsHigherOverTheUndersuitFromLightToHeavy) {
    for (CoreMuscle const& muscle : k_core_muscles) {
        SCOPED_TRACE(&muscle - k_core_muscles.data());
        std::array<double, 3> heights{};
        for (std::size_t s = 0; s < k_suit_types.size(); ++s) {
            suit::SuitType const suit = k_suit_types[s];
            heights[s] = heightOverUndersuit(suit, apexPart(suit, muscle.kind), muscle);
        }
        EXPECT_LT(heights[0], heights[1]);
        EXPECT_LT(heights[1], heights[2]);
    }
}

// The yoke's skin carries the neck fillets: its reach covers the form's radius and a quarter of
// the blend, and still grows from the light to the heavy.
TEST(CoreSkinLadderTest, TheYokeReachCoversTheNeckFormAndGrowsFromLightToHeavy) {
    double previous = -1.0;
    for (suit::SuitType const suit : k_suit_types) {
        double const reach = coreMuscleReachMm(suit, BodyPartKind::k_yoke);
        double const form = neckFillet(suit).radius_a + (k_neck_fillet_blend_mm / 4.0);
        EXPECT_GE(reach, form - 1e-4) << static_cast<int>(suit);
        EXPECT_GT(reach, previous) << static_cast<int>(suit);
        previous = reach;
    }
}

TEST(CoreSkinLadderTest, TheReachGrowsStrictlyFromLightToHeavyForEveryMuscledKind) {
    std::set<BodyPartKind> kinds;
    for (CoreMuscle const& muscle : k_core_muscles) kinds.insert(muscle.kind);
    for (BodyPartKind const kind : kinds) {
        SCOPED_TRACE(toUnderlying(kind));
        EXPECT_LT(coreMuscleReachMm(k_suit_types[0], kind),
                  coreMuscleReachMm(k_suit_types[1], kind));
        EXPECT_LT(coreMuscleReachMm(k_suit_types[1], kind),
                  coreMuscleReachMm(k_suit_types[2], kind));
    }
}

TEST_P(CoreSkinTest, TheChestSkinDrawsTheRidgesFootWiderThanItsStemBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    std::size_t const chest = chestPart(suit);
    BodyPart const& part = suitCoreBody(suit)[chest];
    double const t = k_pack_shell_mm;
    double const floor =
        static_cast<double>(suitGeometry(suit).stow_floor_up.numerical_value_in(mm));
    double const back = spineRidgeRearMm(suit, spineRidgeBottomMm(suit), 0.0);
    double const stem = spineRidgeHalfWidthMm(suit, floor) + t;
    double const foot = k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)];
    EXPECT_TRUE(std::ranges::any_of(cachedSkin(suit, chest).vertices, [&](EntityVertex const& v) {
        V3 const p = bodyPoint(suit, part, v);
        double const across = std::fabs(p[0]);
        return p[2] < floor - t && p[1] < back - t && across > stem && across <= foot;
    }));
}

// --- the gendered skin ---

class GenderedCoreSkinTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    static suit::SuitType suit() { return GetParam(); }
    static std::span<BodyPart const> femaleBody() {
        return genderCoreBody(GetParam(), Gender::k_female);
    }
    static std::vector<std::size_t> femaleParts() {
        std::vector<std::size_t> parts;
        for (std::size_t i = 0; i < k_body_part_max; ++i) {
            if (hasAnatomy(femaleBody()[i].kind)) parts.push_back(i);
        }
        return parts;
    }
    static double female(std::size_t i, V3 const& p) {
        return coreSkinOutsideMm(GetParam(), Gender::k_female, i, p[0], p[1], p[2]);
    }
    // Part `i`'s female skin mesh, built once for the whole run.
    static EntityMeshData const& femaleSkin(std::size_t i) {
        static std::map<std::pair<suit::SuitType, std::size_t>, EntityMeshData> cache;
        auto const key = std::pair{GetParam(), i};
        auto found = cache.find(key);
        if (found == cache.end()) {
            found =
                cache.emplace(key, buildCoreSkinPartMesh(GetParam(), Gender::k_female, i)).first;
        }
        return found->second;
    }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, GenderedCoreSkinTest, ::testing::ValuesIn(k_suit_types));

// A 7 x 7 x 7 grid over the box from `lo` to `hi` grown by `margin` on every side.
std::vector<V3> grid(V3 lo, V3 hi, double margin) {
    constexpr int k_steps = 6;
    std::vector<V3> points;
    for (int a = 0; a <= k_steps; ++a) {
        for (int b = 0; b <= k_steps; ++b) {
            for (int c = 0; c <= k_steps; ++c) {
                std::array<int, 3> const steps{a, b, c};
                V3 p{};
                for (std::size_t k = 0; k < 3; ++k) {
                    p[k] = lo[k] - margin + ((hi[k] - lo[k] + (2.0 * margin)) * steps[k] / k_steps);
                }
                points.push_back(p);
            }
        }
    }
    return points;
}

// The grid over the body-frame bounds of `mesh` (in `part`'s bone frame) grown by 50 mm.
std::vector<V3> gridAround(suit::SuitType suit, BodyPart const& part, EntityMeshData const& mesh) {
    double const big = std::numeric_limits<double>::max();
    V3 lo{big, big, big};
    V3 hi{-big, -big, -big};
    for (EntityVertex const& v : mesh.vertices) {
        V3 const p = bodyPoint(suit, part, v);
        for (std::size_t k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], p[k]);
            hi[k] = std::max(hi[k], p[k]);
        }
    }
    return grid(lo, hi, 50.0);
}

double smin(double f, double g, double k) {
    double const h = std::max(k - std::fabs(f - g), 0.0);
    return std::min(f, g) - (h * h / (4.0 * k));
}

TEST_P(GenderedCoreSkinTest, TheMaleValueIsTheFourArgumentSkins) {
    for (std::size_t const i : anatomyParts(suit())) {
        SCOPED_TRACE(i);
        for (V3 const& p : gridAround(suit(), suitCoreBody(suit())[i], cachedSkin(suit(), i))) {
            ASSERT_EQ(coreSkinOutsideMm(suit(), Gender::k_male, i, p[0], p[1], p[2]),
                      skin(suit(), i, p));
        }
    }
}

TEST_P(GenderedCoreSkinTest, TheMaleCellIsTheTwoArgumentCell) {
    for (std::size_t const i : anatomyParts(suit())) {
        EXPECT_EQ(coreSkinCellMm(suit(), Gender::k_male, i), coreSkinCellMm(suit(), i)) << i;
    }
}

TEST_P(GenderedCoreSkinTest, TheMaleMeshIsTheTwoArgumentMesh) {
    for (std::size_t const i : anatomyParts(suit())) {
        SCOPED_TRACE(i);
        EntityMeshData const male = buildCoreSkinPartMesh(suit(), Gender::k_male, i);
        EntityMeshData const& plain_mesh = cachedSkin(suit(), i);
        ASSERT_EQ(male.vertices.size(), plain_mesh.vertices.size());
        ASSERT_EQ(male.indices, plain_mesh.indices);
        for (std::size_t v = 0; v < male.vertices.size(); ++v) {
            ASSERT_EQ(male.vertices[v].position, plain_mesh.vertices[v].position) << v;
            ASSERT_EQ(male.vertices[v].normal, plain_mesh.vertices[v].normal) << v;
            ASSERT_EQ(male.vertices[v].tone, plain_mesh.vertices[v].tone) << v;
        }
    }
}

TEST_P(GenderedCoreSkinTest, TheFemaleCellIsTheFemaleUndersuitsCappedAtTheCoarsest) {
    for (std::size_t const i : femaleParts()) {
        EXPECT_EQ(coreSkinCellMm(suit(), Gender::k_female, i),
                  std::min(undersuitCellMm(suit(), Gender::k_female, i), k_core_skin_cell_max_mm))
            << i;
    }
}

TEST_P(GenderedCoreSkinTest, TheFemalePelvisIsTheFemaleUndersuitPelvisSolid) {
    int checked = 0;
    for (std::size_t const i : femaleParts()) {
        if (femaleBody()[i].kind != BodyPartKind::k_pelvis) continue;
        for (V3 const& p : gridAround(suit(), femaleBody()[i], femaleSkin(i))) {
            ++checked;
            double const solid =
                smin(undersuitOutsideMm(suit(), Gender::k_female, i, p[0], p[1], p[2]),
                     femaleSeatJoinOutsideMm(suit(), p[0], p[1], p[2]), k_female_seat_blend_mm);
            ASSERT_NEAR(female(i, p), solid, 1e-9) << p[0] << " " << p[1] << " " << p[2];
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(GenderedCoreSkinTest, EveryPointInsideABreastIsInsideTheFemaleChestSkin) {
    EggForm const bust = bustForm(suit());
    SeatBounds const box = bustBounds(suit());
    int inside = 0;
    for (std::size_t const i : femaleParts()) {
        if (femaleBody()[i].kind != BodyPartKind::k_chest) continue;
        std::vector<V3> points = gridAround(suit(), femaleBody()[i], femaleSkin(i));
        std::vector<V3> const near = grid({box.low[0], box.low[1], box.low[2]},
                                          {box.high[0], box.high[1], box.high[2]}, 0.0);
        points.insert(points.end(), near.begin(), near.end());
        for (V3 const& p : points) {
            if (eggFormOutsideMm(bust, p[0], p[1], p[2]) > 0.0) continue;
            ++inside;
            ASSERT_LE(female(i, p), 0.0) << p[0] << " " << p[1] << " " << p[2];
        }
    }
    EXPECT_GT(inside, 0);
}

TEST_P(GenderedCoreSkinTest, EveryPointInsideTheFemaleUndersuitIsInsideTheFemaleSkin) {
    for (std::size_t const i : femaleParts()) {
        SCOPED_TRACE(i);
        int inside = 0;
        for (V3 const& p : gridAround(suit(), femaleBody()[i], femaleSkin(i))) {
            if (undersuitOutsideMm(suit(), Gender::k_female, i, p[0], p[1], p[2]) > 0.0) continue;
            ++inside;
            ASSERT_LE(female(i, p), 0.0) << p[0] << " " << p[1] << " " << p[2];
        }
        EXPECT_GT(inside, 0);
    }
}

TEST_P(GenderedCoreSkinTest, EveryFemaleMeshIsNonEmptyClosedAndUndersuitToned) {
    for (std::size_t const i : femaleParts()) {
        SCOPED_TRACE(i);
        EntityMeshData const& mesh = femaleSkin(i);
        ASSERT_FALSE(mesh.vertices.empty());
        ASSERT_EQ(mesh.indices.size() % 3, 0U);
        for (EntityVertex const& v : mesh.vertices) {
            ASSERT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_undersuit));
        }
        using Key = std::tuple<long long, long long, long long>;
        auto const key = [&](std::uint32_t k) {
            auto const& p = mesh.vertices[k].position;
            return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                       std::llround(p[2] * 1000.0)};
        };
        std::map<std::pair<Key, Key>, int> edges;
        for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            for (std::size_t k = 0; k < 3; ++k) {
                ++edges[{key(mesh.indices[t + k]), key(mesh.indices[t + ((k + 1) % 3)])}];
            }
        }
        for (auto const& [edge, count] : edges) {
            auto const reverse = edges.find({edge.second, edge.first});
            ASSERT_TRUE(reverse != edges.end()) << "an open edge";
            EXPECT_EQ(reverse->second, count);
        }
    }
}

TEST_P(GenderedCoreSkinTest, EveryFemaleMeshVertexLiesWithinOneCellOfTheFemaleSkin) {
    for (std::size_t const i : femaleParts()) {
        SCOPED_TRACE(i);
        double const cell = coreSkinCellMm(suit(), Gender::k_female, i);
        for (EntityVertex const& v : femaleSkin(i).vertices) {
            ASSERT_LE(std::abs(female(i, bodyPoint(suit(), femaleBody()[i], v))), cell);
        }
    }
}

TEST_P(GenderedCoreSkinTest, TheFemaleMeshesKeepTheFemaleTriangleBudget) {
    std::size_t triangles = 0;
    for (std::size_t const i : femaleParts()) triangles += femaleSkin(i).indices.size() / 3;
    EXPECT_LE(triangles, k_female_core_skin_suit_triangle_max);
}

}  // namespace
}  // namespace unbound::render3d
