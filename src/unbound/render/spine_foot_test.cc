/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// spine_foot.hpp against its Doxygen: the fillet constants' documented ranges, the drawn ridge's
// stated consequences against `spineRidgeOutsideMm`, its bounds and its mesh, on every suit.
// Relations only: the fillets are re-tuned by hand.
#include "src/unbound/render/spine_foot.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/animation/pack_shell.hpp"
#include "src/unbound/animation/thruster_firing.hpp"
#include "src/unbound/animation/thruster_housing.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/mount_mesh.hpp"
#include "src/unbound/render/pack_ridge.hpp"
#include "src/unbound/render/thruster_root.hpp"
#include "src/unbound/render/thruster_stalk.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/suit/suit_thrusters.hpp"
#include "unbound/modelling/suit/thruster.hpp"
#include "unbound/modelling/suit/thruster_placement.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"

namespace unbound::render3d {
namespace {

using V3 = std::array<double, 3>;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

double whole(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }

BodyProportions const& proportions(suit::SuitType suit) {
    return suitGeometry(suit).body_proportions;
}
double floorOf(suit::SuitType suit) { return whole(suitGeometry(suit).stow_floor_up); }
double topOf(suit::SuitType suit) { return whole(bodyLandmarks(proportions(suit)).backpack_top); }
double rearPlane(suit::SuitType suit) {
    return whole(bodyLandmarks(proportions(suit)).backpack_rear);
}
double coreBack(suit::SuitType suit, double up) {
    return -whole(torsoHalfForwardAt(proportions(suit), static_cast<int>(up) * mm));
}

// Inset 0 and half the room `spineRidgeRearMm`'s precondition leaves.
std::vector<double> insets(suit::SuitType suit) {
    double const room = std::min(coreBack(suit, topOf(suit)), coreBack(suit, floorOf(suit))) +
                        k_spine_ridge_sink_mm - rearPlane(suit);
    return {0.0, room / 2.0};
}

FrameOffsetMm chestJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[static_cast<std::size_t>(Bone::k_chest)];
}

// Mesh vertex `(right, up, forward)` in the bone frame of `joint` as `(right, forward, up)`.
V3 bodyPoint(EntityVertex const& v, FrameOffsetMm joint) {
    return {v.position[0] + whole(joint.right), v.position[2] + whole(joint.forward),
            v.position[1] + whole(joint.up)};
}

// Every main pod's root, as `(point, tangent)` in the body frame.
std::vector<std::pair<V3, V3>> mainRoots(suit::SuitType suit) {
    std::span<ThrusterGeometry const> const specs = suitThrusters(suit);
    std::span<render::ThrusterRoot const> const roots = render::thrusterRoots(suit);
    std::vector<std::pair<V3, V3>> mains;
    for (std::size_t i = 0; i < specs.size(); ++i) {
        if (!isMainThruster(specs[i].role)) continue;
        render::ThrusterRoot const& root = roots[i];
        mains.push_back({{whole(root.point.right), whole(root.point.forward), whole(root.point.up)},
                         {root.tangent.x, root.tangent.y, root.tangent.z}});
    }
    return mains;
}

double distance(V3 const& a, V3 const& b) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

// Calls `check(r, f, u)` on a grid over the drawn bounds grown by a margin.
template <typename Check>
void forDrawnGrid(suit::SuitType suit, double step, Check const& check) {
    constexpr double k_margin = 20.0;
    PackBounds const box = spineRidgeDrawnBounds(suit);
    for (double r = box.low[0] - k_margin; r <= box.high[0] + k_margin; r += step) {
        for (double f = box.low[1] - k_margin; f <= box.high[1] + k_margin; f += step) {
            for (double u = box.low[2] - k_margin; u <= box.high[2] + k_margin; u += step) {
                check(r, f, u);
            }
        }
    }
}

constexpr double k_step = 12.0;

class SpineFootTest : public ::testing::TestWithParam<suit::SuitType> {};

INSTANTIATE_TEST_SUITE_P(EverySuit, SpineFootTest, ::testing::ValuesIn(k_suits));

// --- the constants ---

TEST(SpineFootConstantsTest, EachFilletConstantLiesInItsDocumentedRange) {
    EXPECT_GE(k_spine_foot_fillet_length_mm, 20.0);
    EXPECT_LE(k_spine_foot_fillet_length_mm, 60.0);
    EXPECT_GT(k_spine_foot_fillet_radius_mm, 0.0);
    EXPECT_LE(k_spine_foot_fillet_radius_mm, render::k_thruster_stalk_radius_mm - 2.0);
    EXPECT_GE(k_spine_foot_neck_radius_mm, render::k_thruster_stalk_radius_mm + k_pack_cell_mm);
    EXPECT_GE(k_spine_foot_fillet_reach_mm,
              render::k_thruster_lead_in_mm + k_spine_foot_neck_radius_mm);
    EXPECT_GE(k_spine_foot_fillet_reach_mm,
              k_spine_foot_fillet_length_mm + k_spine_foot_fillet_radius_mm);
    EXPECT_GE(k_spine_foot_fillet_blend_mm, 10.0);
    EXPECT_LE(k_spine_foot_fillet_blend_mm, 30.0);
}

// --- spineRidgeDrawnOutsideMm ---

TEST_P(SpineFootTest, TheDrawnRidgeIsNeverOutsideTheRidge) {
    suit::SuitType const suit = GetParam();
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        forDrawnGrid(suit, k_step, [&](double r, double f, double u) {
            ASSERT_LE(spineRidgeDrawnOutsideMm(suit, r, f, u, inset),
                      spineRidgeOutsideMm(suit, r, f, u, inset))
                << r << " " << f << " " << u;
        });
    }
}

TEST_P(SpineFootTest, FarFromEveryMainRootTheDrawnZeroSetIsTheRidges) {
    suit::SuitType const suit = GetParam();
    std::vector<std::pair<V3, V3>> const roots = mainRoots(suit);
    ASSERT_FALSE(roots.empty());
    double const far = k_spine_foot_fillet_reach_mm + (2.0 * k_spine_foot_fillet_blend_mm);
    int checked = 0;
    double const socket_reach = 2.0 * k_pack_shell_mm;
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        std::vector<TubeRootSocket> const sockets = tubeRootSockets(suit, inset);
        forDrawnGrid(suit, k_step, [&](double r, double f, double u) {
            V3 const p{r, f, u};
            for (auto const& [point, tangent] : roots) {
                if (distance(p, point) <= far) return;
            }
            std::array<double, 3> const at{r, f, u};
            for (TubeRootSocket const& socket : sockets) {
                bool near = true;
                for (std::size_t i = 0; i < 3; ++i) {
                    near = near && at[i] > socket.low[i] - socket_reach &&
                           at[i] < socket.high[i] + socket_reach;
                }
                if (near) return;
            }
            ++checked;
            double const ridge = spineRidgeOutsideMm(suit, r, f, u, inset);
            double const drawn = spineRidgeDrawnOutsideMm(suit, r, f, u, inset);
            if (ridge <= 0.0) {
                ASSERT_EQ(drawn, ridge) << r << " " << f << " " << u;
            } else {
                ASSERT_GT(drawn, 0.0) << r << " " << f << " " << u;
            }
        });
    }
    EXPECT_GT(checked, 0);
}

TEST_P(SpineFootTest, NoFilletReachesIntoAFirableColumn) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    int checked = 0;
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        forDrawnGrid(suit, k_step, [&](double r, double f, double u) {
            if (exhaustCarveMm(rays, Vec3<double>{std::fabs(r), f, u}) <= -k_pack_cell_mm) return;
            ++checked;
            ASSERT_GE(spineRidgeDrawnOutsideMm(suit, r, f, u, inset), 0.0)
                << r << " " << f << " " << u;
        });
        // Along every column's axis, where the columns are sure to be.
        for (ExhaustRay const& ray : rays) {
            for (double along = 0.0; along <= ray.length; along += 5.0) {
                Vec3<double> const p = ray.origin + (ray.direction * along);
                ++checked;
                ASSERT_GE(spineRidgeDrawnOutsideMm(suit, p.x, p.y, p.z, inset), 0.0)
                    << "pod " << ray.pod;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(SpineFootTest, TheFilletsAddNothingBehindTheRearPlane) {
    suit::SuitType const suit = GetParam();
    double const plane = rearPlane(suit);
    int checked = 0;
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        forDrawnGrid(suit, k_step, [&](double r, double f, double u) {
            if (f >= plane || spineRidgeOutsideMm(suit, r, f, u, inset) < 0.0) return;
            ++checked;
            ASSERT_GE(spineRidgeDrawnOutsideMm(suit, r, f, u, inset), 0.0)
                << r << " " << f << " " << u;
        });
    }
    EXPECT_GT(checked, 0);
}

TEST_P(SpineFootTest, EveryPointBelowTheRidgeBottomIsOutside) {
    suit::SuitType const suit = GetParam();
    double const bottom = spineRidgeBottomMm(suit);
    PackBounds const box = spineRidgeDrawnBounds(suit);
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        for (double r = box.low[0]; r <= box.high[0]; r += 3.0) {
            for (double f = box.low[1]; f <= box.high[1]; f += 3.0) {
                ASSERT_GT(spineRidgeDrawnOutsideMm(suit, r, f, bottom - 0.5, inset), 0.0)
                    << r << " " << f;
            }
        }
    }
}

TEST_P(SpineFootTest, HalfwayAlongEveryMainRootsFilletIsInside) {
    suit::SuitType const suit = GetParam();
    std::vector<std::pair<V3, V3>> const roots = mainRoots(suit);
    ASSERT_FALSE(roots.empty());
    double const half = k_spine_foot_fillet_length_mm / 2.0;
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        for (auto const& [point, tangent] : roots) {
            V3 const p{point[0] + (half * tangent[0]), point[1] + (half * tangent[1]),
                       point[2] + (half * tangent[2])};
            EXPECT_LT(spineRidgeDrawnOutsideMm(suit, p[0], p[1], p[2], inset), 0.0)
                << p[0] << " " << p[1] << " " << p[2];
        }
    }
}

// A unit vector perpendicular to the unit `d`.
V3 perpendicular(V3 const& d) {
    V3 const a = std::fabs(d[2]) < 0.9 ? V3{0.0, 0.0, 1.0} : V3{1.0, 0.0, 0.0};
    V3 const c{(d[1] * a[2]) - (d[2] * a[1]), (d[2] * a[0]) - (d[0] * a[2]),
               (d[0] * a[1]) - (d[1] * a[0])};
    double const n = std::hypot(c[0], c[1], c[2]);
    return {c[0] / n, c[1] / n, c[2] / n};
}

// Round every main root, one trunk radius and a millimetre off its tangent's line, the neck holds
// the point: it is inside wherever the carve, the rear plane and the bottom leave the neck alone
// (`c` at least one shell blend below the neck's own value there).
TEST_P(SpineFootTest, AtEveryMainRootTheNeckIsWiderThanTheTrunk) {
    suit::SuitType const suit = GetParam();
    std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
    double const radius = render::k_thruster_stalk_radius_mm + 1.0;
    double const neck_value = radius - k_spine_foot_neck_radius_mm;
    double const plane = rearPlane(suit);
    double const bottom = spineRidgeBottomMm(suit);
    int checked = 0;
    for (auto const& [point, tangent] : mainRoots(suit)) {
        V3 const e1 = perpendicular(tangent);
        V3 const e2{(tangent[1] * e1[2]) - (tangent[2] * e1[1]),
                    (tangent[2] * e1[0]) - (tangent[0] * e1[2]),
                    (tangent[0] * e1[1]) - (tangent[1] * e1[0])};
        for (int k = 0; k < 16; ++k) {
            double const a = 2.0 * std::numbers::pi * static_cast<double>(k) / 16.0;
            V3 p{};
            for (std::size_t j = 0; j < 3; ++j) {
                p[j] = point[j] + (radius * ((std::cos(a) * e1[j]) + (std::sin(a) * e2[j])));
            }
            double const c =
                exhaustCarveMm(rays, Vec3<double>{std::fabs(p[0]), p[1], p[2]}) + k_pack_cell_mm;
            if (c > neck_value - (2.0 * k_pack_shell_mm) || p[1] < plane || p[2] < bottom) {
                continue;
            }
            ++checked;
            EXPECT_LT(spineRidgeDrawnOutsideMm(suit, p[0], p[1], p[2]), 0.0)
                << p[0] << " " << p[1] << " " << p[2];
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(SpineFootTest, TheDrawnRidgeMirrorsExactlyAndIsDeterministic) {
    suit::SuitType const suit = GetParam();
    for (double const inset : insets(suit)) {
        forDrawnGrid(suit, k_step, [&](double r, double f, double u) {
            double const value = spineRidgeDrawnOutsideMm(suit, r, f, u, inset);
            ASSERT_EQ(value, spineRidgeDrawnOutsideMm(suit, -r, f, u, inset));
            ASSERT_EQ(value, spineRidgeDrawnOutsideMm(suit, r, f, u, inset));
        });
    }
}

// --- spineRidgeDrawnBounds ---

TEST_P(SpineFootTest, TheDrawnBoundsHoldTheRidgeAndEveryFilletSegmentAndMirror) {
    suit::SuitType const suit = GetParam();
    PackBounds const drawn = spineRidgeDrawnBounds(suit);
    PackBounds const ridge = spineRidgeBounds(suit);
    EXPECT_EQ(drawn.low[0], -drawn.high[0]);
    for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_LE(drawn.low[k], ridge.low[k]) << k;
        EXPECT_GE(drawn.high[k], ridge.high[k]) << k;
    }
    double const grow = k_spine_foot_fillet_radius_mm + (2.0 * k_spine_foot_fillet_blend_mm);
    for (auto const& [point, tangent] : mainRoots(suit)) {
        for (double const along : {0.0, k_spine_foot_fillet_length_mm}) {
            for (std::size_t k = 0; k < 3; ++k) {
                double const end = point[k] + (along * tangent[k]);
                EXPECT_LE(drawn.low[k], end - grow + 1e-9) << k;
                EXPECT_GE(drawn.high[k], end + grow - 1e-9) << k;
            }
        }
    }
    PackBounds const again = spineRidgeDrawnBounds(suit);
    EXPECT_EQ(again.low, drawn.low);
    EXPECT_EQ(again.high, drawn.high);
}

TEST_P(SpineFootTest, NoPointOutsideTheDrawnBoundsIsInside) {
    suit::SuitType const suit = GetParam();
    PackBounds const box = spineRidgeDrawnBounds(suit);
    int inside = 0;
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        forDrawnGrid(suit, 7.0, [&](double r, double f, double u) {
            double const value = spineRidgeDrawnOutsideMm(suit, r, f, u, inset);
            bool const in_box = r >= box.low[0] && r <= box.high[0] && f >= box.low[1] &&
                                f <= box.high[1] && u >= box.low[2] && u <= box.high[2];
            if (!in_box) ASSERT_GE(value, 0.0) << r << " " << f << " " << u;
            if (value < 0.0) ++inside;
        });
    }
    EXPECT_GT(inside, 0);
}

// --- buildDrawnSpineRidgeMesh ---

void expectClosed(EntityMeshData const& m) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            ++edges[{m.indices[t + k], m.indices[t + ((k + 1) % 3)]}];
        }
    }
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        ASSERT_TRUE(reverse != edges.end()) << "open edge";
        EXPECT_EQ(reverse->second, count);
    }
}

TEST_P(SpineFootTest, TheMeshIsClosedNonEmptyAndDeterministic) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = chestJoint(suit);
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        EntityMeshData const mesh = buildDrawnSpineRidgeMesh(suit, chest, inset);
        ASSERT_FALSE(mesh.vertices.empty());
        ASSERT_FALSE(mesh.indices.empty());
        expectClosed(mesh);
        EntityMeshData const again = buildDrawnSpineRidgeMesh(suit, chest, inset);
        ASSERT_EQ(again.vertices.size(), mesh.vertices.size());
        EXPECT_EQ(again.indices, mesh.indices);
        for (std::size_t v = 0; v < mesh.vertices.size(); ++v) {
            ASSERT_EQ(again.vertices[v].position, mesh.vertices[v].position) << v;
            ASSERT_EQ(again.vertices[v].normal, mesh.vertices[v].normal) << v;
        }
    }
}

TEST_P(SpineFootTest, EveryMeshVertexIsPrimaryOnTheDrawnZeroSetAndAboveTheBottom) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = chestJoint(suit);
    double const lowest = spineRidgeBottomMm(suit) - k_pack_cell_mm;
    for (double const inset : insets(suit)) {
        SCOPED_TRACE(inset);
        for (EntityVertex const& v : buildDrawnSpineRidgeMesh(suit, chest, inset).vertices) {
            V3 const p = bodyPoint(v, chest);
            EXPECT_EQ(v.tone, static_cast<std::uint32_t>(MeshTone::k_primary));
            EXPECT_LE(std::fabs(spineRidgeDrawnOutsideMm(suit, p[0], p[1], p[2], inset)),
                      k_pack_cell_mm)
                << p[0] << " " << p[1] << " " << p[2];
            EXPECT_GE(p[2], lowest - 1e-3);
        }
    }
}

// The flare drawn: below the stow floor some vertex lies past the foot's half width there.
TEST_P(SpineFootTest, TheMeshDrawsTheFlareBelowTheFloor) {
    suit::SuitType const suit = GetParam();
    FrameOffsetMm const chest = chestJoint(suit);
    double const floor = floorOf(suit);
    double const foot = k_spine_foot_half_width_mm[static_cast<std::size_t>(suit)];
    EntityMeshData const mesh = buildDrawnSpineRidgeMesh(suit, chest, 0.0);
    EXPECT_TRUE(std::ranges::any_of(mesh.vertices, [&](EntityVertex const& v) {
        V3 const p = bodyPoint(v, chest);
        return p[2] < floor && std::fabs(p[0]) > foot;
    }));
}

// --- tubeRootSockets ---

// The DEEP inset `k_plate_seat_gap + 3 plate_thickness` of `suit`.
double deepInset(suit::SuitType suit) {
    return whole(k_plate_seat_gap) + (3.0 * whole(armorLayout(suit).plate_thickness));
}

// The room `spineRidgeRearMm`'s precondition leaves `suit`'s inset.
double insetRoom(suit::SuitType suit) {
    return std::min(coreBack(suit, topOf(suit)), coreBack(suit, floorOf(suit))) +
           k_spine_ridge_sink_mm - rearPlane(suit);
}

// The right tube of `suit`'s `slot` row.
TubeArmGeometry const& rowTube(suit::SuitType suit, StowSlot slot) {
    return k_tube_rows[static_cast<std::size_t>(suit)]
        .slots[static_cast<std::size_t>(slot)]
        ->right_tube;
}

// The 72 rim points of the row's inner end disc on side `sign` (+1 right, -1 left).
std::vector<V3> discRim(TubeArmGeometry const& tube, double sign) {
    std::vector<V3> rim;
    double const radius = whole(tube.radius);
    for (int k = 0; k < 72; ++k) {
        double const a = 2.0 * std::numbers::pi * k / 72.0;
        rim.push_back({sign * whole(tube.base.right),
                       whole(tube.base.forward) + (radius * std::cos(a)),
                       whole(tube.base.up) + (radius * std::sin(a))});
    }
    return rim;
}

V3 discCentre(TubeArmGeometry const& tube, double sign) {
    return {sign * whole(tube.base.right), whole(tube.base.forward), whole(tube.base.up)};
}

bool holds(TubeRootSocket const& box, V3 const& p) {
    for (std::size_t i = 0; i < 3; ++i) {
        if (p[i] < box.low[i] || p[i] > box.high[i]) return false;
    }
    return true;
}

constexpr std::array<suit::SuitType, 2> k_socketed = {suit::SuitType::k_medium,
                                                      suit::SuitType::k_heavy};

TEST_P(SpineFootTest, NoSocketAtInsetZero) {
    EXPECT_TRUE(tubeRootSockets(GetParam(), 0.0).empty());
}

TEST(TubeRootSocketsTest, TheLightHasNoSocketAtAnyLegalInset) {
    suit::SuitType const suit = suit::SuitType::k_light;
    double const room = insetRoom(suit);
    std::vector<double> legal{room / 2.0};
    if (deepInset(suit) < room) legal.push_back(deepInset(suit));
    for (double const inset : legal) {
        SCOPED_TRACE(inset);
        EXPECT_TRUE(tubeRootSockets(suit, inset).empty());
    }
}

TEST(TubeRootSocketsTest, AtTheDeepInsetTheMediumAndHeavyHaveTheMediumSlotRowsSocketOnly) {
    for (suit::SuitType const suit : k_socketed) {
        SCOPED_TRACE(static_cast<int>(suit));
        std::vector<TubeRootSocket> const sockets = tubeRootSockets(suit, deepInset(suit));
        ASSERT_EQ(sockets.size(), 1u);
        TubeRootSocket const& box = sockets[0];
        for (double const sign : {1.0, -1.0}) {
            for (V3 const& p : discRim(rowTube(suit, StowSlot::k_medium), sign)) {
                EXPECT_TRUE(holds(box, p)) << p[0] << " " << p[1] << " " << p[2];
            }
            EXPECT_FALSE(holds(box, discCentre(rowTube(suit, StowSlot::k_small), sign)));
        }
    }
}

TEST(TubeRootSocketsTest, EverySocketIsMirrorSymmetricRearOnThePackPlaneAndInsideTheRidgeBounds) {
    for (suit::SuitType const suit : k_socketed) {
        SCOPED_TRACE(static_cast<int>(suit));
        PackBounds const bounds = spineRidgeBounds(suit);
        std::vector<TubeRootSocket> const sockets = tubeRootSockets(suit, deepInset(suit));
        ASSERT_FALSE(sockets.empty());
        for (TubeRootSocket const& box : sockets) {
            EXPECT_EQ(box.low[0], -box.high[0]);
            EXPECT_DOUBLE_EQ(box.low[1], rearPlane(suit));
            for (std::size_t i = 0; i < 3; ++i) {
                EXPECT_LT(box.low[i], box.high[i]);
                EXPECT_GE(box.low[i], bounds.low[i]) << i;
                EXPECT_LE(box.high[i], bounds.high[i]) << i;
            }
        }
    }
}

TEST(TubeRootSocketsTest, IsDeterministic) {
    for (suit::SuitType const suit : k_socketed) {
        std::vector<TubeRootSocket> const a = tubeRootSockets(suit, deepInset(suit));
        std::vector<TubeRootSocket> const b = tubeRootSockets(suit, deepInset(suit));
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].low, b[i].low);
            EXPECT_EQ(a[i].high, b[i].high);
        }
    }
}

// --- spineRidgeDrawnOutsideMm with sockets ---

TEST(SocketedRidgeTest, TheMediumSlotRootDiscsSitInTheDrawnRidge) {
    for (suit::SuitType const suit : k_socketed) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const inset = deepInset(suit);
        TubeArmGeometry const& tube = rowTube(suit, StowSlot::k_medium);
        for (double const sign : {1.0, -1.0}) {
            for (V3 const& p : discRim(tube, sign)) {
                EXPECT_LE(spineRidgeDrawnOutsideMm(suit, p[0], p[1], p[2], inset), 2.0)
                    << p[0] << " " << p[1] << " " << p[2];
            }
            V3 const c = discCentre(tube, sign);
            EXPECT_LT(spineRidgeDrawnOutsideMm(suit, c[0], c[1], c[2], inset), 0.0);
        }
    }
}

// Samples `check(r, f, u)` over each socket box of `suit` at its DEEP inset grown by `grow`.
template <typename Check>
void forSocketGrid(suit::SuitType suit, double grow, double step, Check const& check) {
    for (TubeRootSocket const& box : tubeRootSockets(suit, deepInset(suit))) {
        for (double r = box.low[0] - grow; r <= box.high[0] + grow; r += step) {
            for (double f = box.low[1] - grow; f <= box.high[1] + grow; f += step) {
                for (double u = box.low[2] - grow; u <= box.high[2] + grow; u += step) {
                    check(r, f, u);
                }
            }
        }
    }
}

TEST(SocketedRidgeTest, NothingBehindTheRearPlaneIsInside) {
    for (suit::SuitType const suit : k_socketed) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const inset = deepInset(suit);
        double const behind = rearPlane(suit) - 1.0;
        std::vector<TubeRootSocket> const sockets = tubeRootSockets(suit, inset);
        ASSERT_FALSE(sockets.empty());
        for (TubeRootSocket const& box : sockets) {
            for (double r = box.low[0]; r <= box.high[0]; r += 2.0) {
                for (double u = box.low[2]; u <= box.high[2]; u += 2.0) {
                    ASSERT_GE(spineRidgeDrawnOutsideMm(suit, r, behind, u, inset), 0.0)
                        << r << " " << u;
                }
            }
        }
        int checked = 0;
        forSocketGrid(suit, 2.0 * k_pack_shell_mm, 3.0, [&](double r, double f, double u) {
            if (f >= rearPlane(suit)) return;
            ++checked;
            ASSERT_GE(spineRidgeDrawnOutsideMm(suit, r, f, u, inset), 0.0)
                << r << " " << f << " " << u;
        });
        EXPECT_GT(checked, 0);
    }
}

TEST(SocketedRidgeTest, NoSocketReachesIntoAFirableColumn) {
    for (suit::SuitType const suit : k_socketed) {
        SCOPED_TRACE(static_cast<int>(suit));
        double const inset = deepInset(suit);
        std::vector<ExhaustRay> const rays = suitExhaustRays(suit);
        forSocketGrid(suit, 2.0 * k_pack_shell_mm, 3.0, [&](double r, double f, double u) {
            if (exhaustCarveMm(rays, Vec3<double>{std::fabs(r), f, u}) <= -k_pack_cell_mm) return;
            ASSERT_GE(spineRidgeDrawnOutsideMm(suit, r, f, u, inset), 0.0)
                << r << " " << f << " " << u;
        });
    }
}

TEST(SocketedRidgeTest, TheSocketedRidgeMirrorsExactly) {
    for (suit::SuitType const suit : k_socketed) {
        double const inset = deepInset(suit);
        forSocketGrid(suit, 2.0 * k_pack_shell_mm, 3.0, [&](double r, double f, double u) {
            ASSERT_EQ(spineRidgeDrawnOutsideMm(suit, r, f, u, inset),
                      spineRidgeDrawnOutsideMm(suit, -r, f, u, inset))
                << r << " " << f << " " << u;
        });
    }
}

}  // namespace
}  // namespace unbound::render3d
