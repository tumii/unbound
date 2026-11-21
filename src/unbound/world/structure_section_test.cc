#include "src/unbound/world/structure_section.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <optional>
#include <random>
#include <utility>
#include <vector>

#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/structure_frame.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Sections of a box or wedge in any orientation (structure_section.hpp): the column span against
// structureContainsPoint, the slice polygon against the solid's cross-section, and the spawn
// surface that reads the column span for a tilted shape.
namespace unbound {
namespace {

using V = Vec3<double>;
using P2 = std::pair<double, double>;
constexpr double k_pi = std::numbers::pi;
constexpr double k_column_margin_mm = 1e-3;
constexpr double k_slice_margin_mm = 1e-2;
constexpr double k_mm_tol = 1e-6;

StructurePrimitive box(double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 1200.0;
    s.center_y_mm = -700.0;
    s.center_z_mm = 3000.0;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

StructurePrimitive wedge(double hx, double hy, double hz) {
    StructurePrimitive s = box(hx, hy, hz);
    s.kind = StructureKind::k_wedge;
    return s;
}

StructurePrimitive taperedBox(double inset) {
    StructurePrimitive s = box(2000.0, 1500.0, 1000.0);
    s.top_inset_neg_x_mm = inset;
    s.top_inset_pos_x_mm = inset * 0.5;
    s.top_inset_neg_y_mm = inset * 0.75;
    s.top_inset_pos_y_mm = inset;
    return s;
}

StructurePrimitive tilted(StructurePrimitive s, double yaw, double pitch, double roll) {
    s.yaw_rad = yaw;
    s.pitch_rad = pitch;
    s.roll_rad = roll;
    return s;
}

std::vector<StructurePrimitive> otherKinds() {
    StructurePrimitive arc;
    arc.kind = StructureKind::k_arc;
    arc.radius_mm = 2000.0;
    arc.sweep_rad = k_pi / 2;
    arc.length_mm = 3000.0;
    StructurePrimitive bend = arc;
    bend.kind = StructureKind::k_bend;
    bend.bend_radius_mm = 4000.0;
    bend.bend_rad = k_pi / 2;
    StructurePrimitive frustum;
    frustum.kind = StructureKind::k_frustum;
    frustum.radius_mm = 1500.0;
    frustum.top_radius_mm = 500.0;
    frustum.half_z_mm = 1000.0;
    StructurePrimitive sphere;
    sphere.kind = StructureKind::k_sphere;
    sphere.radius_mm = 1000.0;
    return {arc, bend, frustum, sphere};
}

std::vector<StructurePrimitive> tiltableShapes() {
    return {box(2000.0, 1500.0, 1000.0), taperedBox(400.0), taperedBox(-300.0),
            wedge(2000.0, 1500.0, 1000.0)};
}

struct Angles {
    double yaw;
    double pitch;
    double roll;
};

// Random angles over the authored ranges, plus the range boundaries.
std::vector<Angles> sampleAngles(unsigned seed, int n) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> yaw(-2 * k_pi, 2 * k_pi);
    std::uniform_real_distribution<double> pitch(-k_pi / 2, k_pi / 2);
    std::uniform_real_distribution<double> roll(-k_pi, k_pi);
    std::vector<Angles> out = {{0.3, k_pi / 2, 0.0}, {0.3, -k_pi / 2, 0.0}, {-1.1, 0.0, k_pi},
                               {-1.1, 0.0, -k_pi},   {2.0, k_pi / 2, k_pi}, {0.0, -k_pi / 2, -k_pi},
                               {0.7, 0.4, -1.3}};
    for (int i = 0; i < n; ++i) {
        out.push_back({yaw(rng), pitch(rng), roll(rng)});
    }
    return out;
}

// --- structureColumnSpan ---------------------------------------------------------------------

TEST(StructureColumnSpan, AgreesWithContainsPointForTiltedShapes) {
    unsigned seed = 1000u;
    int hits = 0;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 12)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructureBounds const b = structureBounds(s);
            std::mt19937 rng(seed++);
            std::uniform_real_distribution<double> ux(b.min_mm.x, b.max_mm.x);
            std::uniform_real_distribution<double> uy(b.min_mm.y, b.max_mm.y);
            for (int c = 0; c < 25; ++c) {
                double const x = ux(rng);
                double const y = uy(rng);
                std::optional<ColumnSpan> const span = structureColumnSpan(s, x, y);
                if (span) {
                    ++hits;
                    EXPECT_LE(span->bottom_mm, span->top_mm);
                }
                for (int k = 0; k <= 60; ++k) {
                    double const z = b.min_mm.z + (b.max_mm.z - b.min_mm.z) * k / 60.0;
                    bool const in = structureContainsPoint(s, V{x, y, z});
                    if (!span) {
                        EXPECT_FALSE(in) << x << " " << y << " " << z;
                        continue;
                    }
                    if (z > span->bottom_mm + k_column_margin_mm &&
                        z < span->top_mm - k_column_margin_mm) {
                        EXPECT_TRUE(in) << x << " " << y << " " << z;
                    } else if (z < span->bottom_mm - k_column_margin_mm ||
                               z > span->top_mm + k_column_margin_mm) {
                        EXPECT_FALSE(in) << x << " " << y << " " << z;
                    }
                }
            }
        }
    }
    EXPECT_GT(hits, 100);
}

TEST(StructureColumnSpan, UntiltedBoxSpansItsFullHeight) {
    for (double yaw : {0.0, 0.6, -2.2}) {
        StructurePrimitive const s = tilted(box(2000.0, 1500.0, 1000.0), yaw, 0.0, 0.0);
        for (V const& l : {V{0, 0, 0}, V{1800, 1300, 0}, V{-1900, 200, 0}, V{500, -1400, 0}}) {
            V const w = structureWorldPoint(s, l);
            std::optional<ColumnSpan> const span = structureColumnSpan(s, w.x, w.y);
            ASSERT_TRUE(span.has_value()) << yaw;
            EXPECT_NEAR(span->bottom_mm, s.center_z_mm - s.half_z_mm, k_mm_tol);
            EXPECT_NEAR(span->top_mm, s.center_z_mm + s.half_z_mm, k_mm_tol);
        }
    }
}

TEST(StructureColumnSpan, PitchedBoxTopIsItsTopFaceCentre) {
    StructurePrimitive const s = tilted(box(2000.0, 1500.0, 1000.0), 0.4, 10.0 * k_pi / 180.0, 0.0);
    V const p = structureWorldPoint(s, V{0.0, 0.0, s.half_z_mm});
    std::optional<ColumnSpan> const span = structureColumnSpan(s, p.x, p.y);
    ASSERT_TRUE(span.has_value());
    EXPECT_NEAR(span->top_mm, p.z, k_mm_tol);
}

TEST(StructureColumnSpan, MissesBeyondFootprint) {
    unsigned seed = 1500u;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 8)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructureFootprint const f = structureFootprint(s);
            double cx = 0.0;
            double cy = 0.0;
            for (FootprintPoint const& q : f.corners) {
                cx += q.x_mm / 4;
                cy += q.y_mm / 4;
            }
            // Past each corner of the convex quad along the centroid ray, and past each edge
            // midpoint, lies outside the quad.
            auto const beyond = [&](double px, double py) {
                double const len = std::hypot(px - cx, py - cy);
                return std::pair{cx + (px - cx) * (1.2 + 10.0 / len),
                                 cy + (py - cy) * (1.2 + 10.0 / len)};
            };
            for (int i = 0; i < 4; ++i) {
                FootprintPoint const& q = f.corners[i];
                FootprintPoint const& r = f.corners[(i + 1) % 4];
                auto const [x0, y0] = beyond(q.x_mm, q.y_mm);
                EXPECT_FALSE(structureColumnSpan(s, x0, y0).has_value());
                auto const [x1, y1] = beyond((q.x_mm + r.x_mm) / 2, (q.y_mm + r.y_mm) / 2);
                EXPECT_FALSE(structureColumnSpan(s, x1, y1).has_value());
            }
        }
    }
}

TEST(StructureColumnSpan, OtherKindsGiveNothing) {
    for (StructurePrimitive const& s : otherKinds()) {
        EXPECT_FALSE(structureColumnSpan(s, 0.0, 0.0).has_value());
        EXPECT_FALSE(structureColumnSpan(tilted(s, 0.3, 0.4, 0.5), 0.0, 0.0).has_value());
    }
}

// --- structureSlicePoints --------------------------------------------------------------------

V planePoint(Slice const& slice, P2 const& p) {
    return V{slice.origin.x + slice.direction.x * p.first,
             slice.origin.y + slice.direction.y * p.first, p.second};
}

P2 meanOf(std::vector<P2> const& pts) {
    P2 m{0.0, 0.0};
    for (P2 const& p : pts) {
        m.first += p.first / static_cast<double>(pts.size());
        m.second += p.second / static_cast<double>(pts.size());
    }
    return m;
}

double cross2(P2 const& o, P2 const& a, P2 const& b) {
    return (a.first - o.first) * (b.second - o.second) -
           (a.second - o.second) * (b.first - o.first);
}

// Counter-clockwise convex hull (Andrew's monotone chain), collinear points dropped.
std::vector<P2> hull(std::vector<P2> pts) {
    std::sort(pts.begin(), pts.end());
    pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
    if (pts.size() < 3) return pts;
    std::vector<P2> h(2 * pts.size());
    std::size_t k = 0;
    for (P2 const& p : pts) {
        while (k >= 2 && cross2(h[k - 2], h[k - 1], p) <= 0) --k;
        h[k++] = p;
    }
    for (std::size_t i = pts.size() - 1, t = k + 1; i-- > 0;) {
        while (k >= t && cross2(h[k - 2], h[k - 1], pts[i]) <= 0) --k;
        h[k++] = pts[i];
    }
    h.resize(k - 1);
    return h;
}

// Signed distance of `p` inside the CCW hull `h` (positive inside, negative outside).
double insideDistance(std::vector<P2> const& h, P2 const& p) {
    double d = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < h.size(); ++i) {
        P2 const& a = h[i];
        P2 const& b = h[(i + 1) % h.size()];
        double const len = std::hypot(b.first - a.first, b.second - a.second);
        if (len > 0.0) d = std::min(d, cross2(a, b, p) / len);
    }
    return d;
}

// A vertical slice through a random point near the solid at a random heading.
Slice randomSlice(std::mt19937& rng, StructurePrimitive const& s) {
    std::uniform_real_distribution<double> off(-2500.0, 2500.0);
    std::uniform_real_distribution<double> heading(-k_pi, k_pi);
    double const h = heading(rng);
    Slice slice;
    slice.origin = Vec3d{s.center_x_mm + off(rng), s.center_y_mm + off(rng), 0.0};
    slice.direction = Vec3d{std::cos(h), std::sin(h), 0.0};
    return slice;
}

TEST(StructureSlicePoints, EveryPointLiesOnTheSurface) {
    unsigned seed = 2000u;
    int polygons = 0;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 10)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            std::mt19937 rng(seed++);
            for (int n = 0; n < 10; ++n) {
                Slice const slice = randomSlice(rng, s);
                std::vector<P2> const pts = structureSlicePoints(slice, s);
                std::vector<P2> const h = hull(pts);
                if (h.size() < 3) continue;
                P2 const m = meanOf(pts);
                // A sliver cut cannot hold a 1e-3 mm step on either side; skip it.
                if (insideDistance(h, m) < 1.0) continue;
                ++polygons;
                for (P2 const& p : pts) {
                    double const dx = p.first - m.first;
                    double const dz = p.second - m.second;
                    double const len = std::hypot(dx, dz);
                    ASSERT_GT(len, 0.0);
                    P2 const out{p.first + dx / len * 1e-3, p.second + dz / len * 1e-3};
                    P2 const in{p.first - dx / len * 1e-3, p.second - dz / len * 1e-3};
                    EXPECT_FALSE(structureContainsPoint(s, planePoint(slice, out)));
                    EXPECT_TRUE(structureContainsPoint(s, planePoint(slice, in)));
                }
            }
        }
    }
    EXPECT_GT(polygons, 50);
}

TEST(StructureSlicePoints, HullIsTheCrossSection) {
    unsigned seed = 3000u;
    int checked = 0;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 8)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructureBounds const b = structureBounds(s);
            std::mt19937 rng(seed++);
            for (int n = 0; n < 6; ++n) {
                Slice const slice = randomSlice(rng, s);
                std::vector<P2> const h = hull(structureSlicePoints(slice, s));
                std::uniform_real_distribution<double> uu(-6000.0, 6000.0);
                std::uniform_real_distribution<double> uz(b.min_mm.z - 200.0, b.max_mm.z + 200.0);
                for (int k = 0; k < 200; ++k) {
                    P2 const p{uu(rng), uz(rng)};
                    bool const contained = structureContainsPoint(s, planePoint(slice, p));
                    if (h.size() < 3) {
                        EXPECT_FALSE(contained);
                        continue;
                    }
                    double const d = insideDistance(h, p);
                    if (std::abs(d) < k_slice_margin_mm) continue;
                    ++checked;
                    EXPECT_EQ(d > 0.0, contained) << p.first << " " << p.second;
                }
            }
        }
    }
    EXPECT_GT(checked, 10000);
}

TEST(StructureSlicePoints, PlaneBeyondBoundsIsEmpty) {
    unsigned seed = 4000u;
    for (StructurePrimitive const& shape : tiltableShapes()) {
        for (Angles const& a : sampleAngles(seed++, 4)) {
            StructurePrimitive const s = tilted(shape, a.yaw, a.pitch, a.roll);
            StructureBounds const b = structureBounds(s);
            Slice along_x;
            along_x.origin = Vec3d{0.0, b.max_mm.y + 10.0, 0.0};
            along_x.direction = Vec3d{1.0, 0.0, 0.0};
            EXPECT_TRUE(structureSlicePoints(along_x, s).empty());
            Slice along_y;
            along_y.origin = Vec3d{b.min_mm.x - 10.0, 0.0, 0.0};
            along_y.direction = Vec3d{0.0, -1.0, 0.0};
            EXPECT_TRUE(structureSlicePoints(along_y, s).empty());
        }
    }
}

TEST(StructureSlicePoints, UntiltedBoxAlongLocalXGivesItsFourCorners) {
    for (double yaw : {0.0, 0.9, -2.4}) {
        StructurePrimitive const s = tilted(box(2000.0, 1500.0, 1000.0), yaw, 0.0, 0.0);
        Slice slice;
        slice.origin = Vec3d{s.center_x_mm, s.center_y_mm, 0.0};
        slice.direction = Vec3d{std::cos(yaw), std::sin(yaw), 0.0};
        std::vector<P2> const pts = structureSlicePoints(slice, s);
        std::vector<P2> const corners = {{-s.half_x_mm, s.center_z_mm - s.half_z_mm},
                                         {s.half_x_mm, s.center_z_mm - s.half_z_mm},
                                         {s.half_x_mm, s.center_z_mm + s.half_z_mm},
                                         {-s.half_x_mm, s.center_z_mm + s.half_z_mm}};
        auto const near = [](P2 const& a, P2 const& b) {
            return std::abs(a.first - b.first) < k_mm_tol &&
                   std::abs(a.second - b.second) < k_mm_tol;
        };
        for (P2 const& p : pts) {
            EXPECT_TRUE(std::any_of(corners.begin(), corners.end(),
                                    [&](P2 const& c) { return near(p, c); }))
                << p.first << " " << p.second;
        }
        for (P2 const& c : corners) {
            EXPECT_TRUE(
                std::any_of(pts.begin(), pts.end(), [&](P2 const& p) { return near(p, c); }))
                << c.first << " " << c.second;
        }
    }
}

TEST(StructureSlicePoints, OtherKindsGiveNothing) {
    Slice slice;
    for (StructurePrimitive const& s : otherKinds()) {
        EXPECT_TRUE(structureSlicePoints(slice, s).empty());
        EXPECT_TRUE(structureSlicePoints(slice, tilted(s, 0.3, 0.4, 0.5)).empty());
    }
}

// --- spawnSurfaceHeight on a tilted box ------------------------------------------------------

double spawnAt(GameMap const& map, double x, double y) {
    return spawnSurfaceHeight(map, x * mm, y * mm).numerical_value_in(mm);
}

GameMap mapWith(StructurePrimitive const& s) {
    GameMap map = flatGroundMap(8);
    map.structures = {s};
    return map;
}

TEST(SpawnSurfaceTilted, PitchedBoxGivesItsColumnTop) {
    StructurePrimitive s = tilted(box(2000.0, 1500.0, 1000.0), 0.5, 10.0 * k_pi / 180.0, 0.0);
    s.center_x_mm = 0.0;
    s.center_y_mm = 0.0;
    GameMap const map = mapWith(s);
    for (V const& l : {V{0, 0, 0}, V{1500, 1000, 0}, V{-1700, -1200, 0}, V{1900, -1400, 0}}) {
        V const w = structureWorldPoint(s, l);
        std::optional<ColumnSpan> const span = structureColumnSpan(s, w.x, w.y);
        ASSERT_TRUE(span.has_value());
        ASSERT_GT(span->top_mm, 0.0);  // above the flat floor at z = 0
        EXPECT_NEAR(spawnAt(map, w.x, w.y), span->top_mm, k_mm_tol);
    }
}

TEST(SpawnSurfaceTilted, BesideTheBoxIsTheTerrain) {
    StructurePrimitive s = tilted(box(2000.0, 1500.0, 1000.0), 0.5, 10.0 * k_pi / 180.0, 0.0);
    s.center_x_mm = 0.0;
    s.center_y_mm = 0.0;
    GameMap const map = mapWith(s);
    ASSERT_FALSE(structureColumnSpan(s, 9000.0, 0.0).has_value());
    EXPECT_NEAR(spawnAt(map, 9000.0, 0.0), 0.0, k_mm_tol);
}

TEST(SpawnSurfaceTilted, BoxRolledUpsideDownGivesItsTop) {
    for (StructurePrimitive shape : {box(2000.0, 1500.0, 1000.0), taperedBox(400.0)}) {
        shape.center_x_mm = 0.0;
        shape.center_y_mm = 0.0;
        StructurePrimitive const s = tilted(shape, 0.3, 0.0, k_pi);
        GameMap const map = mapWith(s);
        for (V const& l : {V{0, 0, 0}, V{1000, 800, 0}, V{-1200, -500, 0}}) {
            V const w = structureWorldPoint(s, l);
            std::optional<ColumnSpan> const span = structureColumnSpan(s, w.x, w.y);
            ASSERT_TRUE(span.has_value());
            EXPECT_NEAR(spawnAt(map, w.x, w.y), span->top_mm, k_mm_tol);
        }
        // The flipped footprint face (local z = -half_z) is now the top at the centre.
        EXPECT_NEAR(spawnAt(map, 0.0, 0.0), s.center_z_mm + s.half_z_mm, k_mm_tol);
    }
}

}  // namespace
}  // namespace unbound
