#include "src/unbound/render/helmet_style_mesh.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <sstream>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/thruster_layout_check.hpp"
#include "src/unbound/render/anatomy_mesh.hpp"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "src/unbound/render/surface_hit.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/anatomy.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// buildHelmetStyleMeshes, coreHelmetDomes, mercStitchRights and helmetStyleOutsideMm against their
// Doxygen: relations per suit, no literal geometry.
namespace unbound::render3d {
namespace {

using render::HelmetStyle;
using V3 = std::array<double, 3>;

constexpr HelmetStyle k_domes = HelmetStyle::k_twin_domes;
constexpr HelmetStyle k_compound = HelmetStyle::k_compound_optics;

V3 sub(V3 const& a, V3 const& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(V3 const& a, V3 const& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double dist(V3 const& a, V3 const& b) { return std::sqrt(dot(sub(a, b), sub(a, b))); }
double mmOf(MilliMeterI32 v) { return static_cast<double>(v.numerical_value_in(mm)); }
V3 rfu(FrameOffsetMm const& o) { return {mmOf(o.right), mmOf(o.forward), mmOf(o.up)}; }
V3 mirrored(V3 const& a) { return {-a[0], a[1], a[2]}; }

FrameOffsetMm headJoint(suit::SuitType suit) {
    return suitSkeleton(suit).joint[toUnderlying(Bone::k_head)];
}

// Vertex position in the body frame `(right, forward, up)`.
V3 bodyPoint(EntityVertex const& v, suit::SuitType suit) {
    FrameOffsetMm const j = headJoint(suit);
    return {v.position[0] + mmOf(j.right), v.position[2] + mmOf(j.forward),
            v.position[1] + mmOf(j.up)};
}

double outside(suit::SuitType suit, HelmetStyle style, V3 const& p) {
    return helmetStyleOutsideMm(suit, style, p[0], p[1], p[2]);
}

BodyLandmarks landmarks(suit::SuitType suit) {
    return bodyLandmarks(suitGeometry(suit).body_proportions);
}

BodyPart const& coreHead(suit::SuitType suit) {
    return suitCoreBody(suit)[toUnderlying(BodyPartKind::k_head)];
}

double lowestUp(EntityMeshData const& m, suit::SuitType suit) {
    double low = std::numeric_limits<double>::max();
    for (EntityVertex const& v : m.vertices) low = std::min(low, bodyPoint(v, suit)[2]);
    return low;
}

double volume6(EntityMeshData const& m) {
    double total = 0.0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        auto const at = [&](std::size_t k) {
            auto const& p = m.vertices[m.indices[t + k]].position;
            return V3{p[0], p[1], p[2]};
        };
        V3 const a = at(0);
        V3 const b = at(1);
        V3 const c = at(2);
        total += dot(
            a, {b[1] * c[2] - b[2] * c[1], b[2] * c[0] - b[0] * c[2], b[0] * c[1] - b[1] * c[0]});
    }
    return total;
}

// Every edge between positions (rounded to 1e-3 mm) has one triangle each way.
void expectClosed(EntityMeshData const& m) {
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        auto const& p = m.vertices[i].position;
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            Key const a = key(m.indices[t + k]);
            Key const b = key(m.indices[t + ((k + 1) % 3)]);
            if (a != b) ++edges[{a, b}];
        }
    }
    int bad = 0;
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        if (count != 1 || reverse == edges.end() || reverse->second != 1) ++bad;
    }
    EXPECT_EQ(bad, 0);
}

void expectUnitNormals(EntityMeshData const& m) {
    for (EntityVertex const& v : m.vertices) {
        V3 const n{v.normal[0], v.normal[1], v.normal[2]};
        EXPECT_NEAR(dot(n, n), 1.0, 1e-3);
    }
}

void expectTone(EntityMeshData const& m, MeshTone tone) {
    for (EntityVertex const& v : m.vertices) EXPECT_EQ(v.tone, static_cast<std::uint32_t>(tone));
}

void expectIdentical(EntityMeshData const& a, EntityMeshData const& b) {
    ASSERT_EQ(a.vertices.size(), b.vertices.size());
    EXPECT_EQ(a.indices, b.indices);
    for (std::size_t i = 0; i < a.vertices.size(); ++i) {
        EXPECT_EQ(a.vertices[i].position, b.vertices[i].position) << i;
        EXPECT_EQ(a.vertices[i].normal, b.vertices[i].normal) << i;
        EXPECT_EQ(a.vertices[i].tone, b.vertices[i].tone) << i;
    }
}

// Every vertex mirrored in `x` lies within `tolerance` of some vertex of `m`.
void expectMirrored(EntityMeshData const& m, double tolerance) {
    using Cell = std::tuple<long long, long long, long long>;
    double const edge = std::max(tolerance, 1.0);
    auto const cell = [&](V3 const& p) {
        return Cell{std::llround(std::floor(p[0] / edge)), std::llround(std::floor(p[1] / edge)),
                    std::llround(std::floor(p[2] / edge))};
    };
    auto const at = [](EntityVertex const& v) {
        return V3{v.position[0], v.position[1], v.position[2]};
    };
    std::map<Cell, std::vector<V3>> grid;
    for (EntityVertex const& v : m.vertices) grid[cell(at(v))].push_back(at(v));
    double worst = 0.0;
    for (EntityVertex const& v : m.vertices) {
        V3 const q = mirrored(at(v));
        auto const [cx, cy, cz] = cell(q);
        double best = std::numeric_limits<double>::max();
        for (long long x = cx - 1; x <= cx + 1; ++x) {
            for (long long y = cy - 1; y <= cy + 1; ++y) {
                for (long long z = cz - 1; z <= cz + 1; ++z) {
                    auto const found = grid.find({x, y, z});
                    if (found == grid.end()) continue;
                    for (V3 const& p : found->second) best = std::min(best, dist(p, q));
                }
            }
        }
        worst = std::max(worst, best);
    }
    EXPECT_LE(worst, tolerance);
}

// What keeps `m` from being closed, empty when it is: every edge between positions (rounded to 1e-3
// mm) needs one triangle each way. Names the first bad edges by their distance off the nearer dome.
std::string twinDomesClosureFailure(EntityMeshData const& m, suit::SuitType suit) {
    using Key = std::tuple<long long, long long, long long>;
    auto const key = [&](std::uint32_t i) {
        auto const& p = m.vertices[i].position;
        return Key{std::llround(p[0] * 1000.0), std::llround(p[1] * 1000.0),
                   std::llround(p[2] * 1000.0)};
    };
    std::map<std::pair<Key, Key>, int> edges;
    std::map<std::pair<Key, Key>, std::uint32_t> corner;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        for (std::size_t k = 0; k < 3; ++k) {
            Key const a = key(m.indices[t + k]);
            Key const b = key(m.indices[t + ((k + 1) % 3)]);
            if (a == b) continue;
            ++edges[{a, b}];
            corner[{a, b}] = m.indices[t + k];
        }
    }
    auto const domes = coreHelmetDomes(suit);
    int open = 0;
    int crowded = 0;
    std::ostringstream where;
    for (auto const& [edge, count] : edges) {
        auto const reverse = edges.find({edge.second, edge.first});
        bool const is_open = reverse == edges.end();
        if (!is_open && count == 1 && reverse->second == 1) continue;
        (is_open ? open : crowded) += 1;
        if (open + crowded > 5) continue;
        V3 const p = bodyPoint(m.vertices[corner[edge]], suit);
        double const nearest = std::min(dist(p, domes[0].center), dist(p, domes[1].center));
        where << "\n  " << (is_open ? "open" : "crowded") << " edge at (right, forward, up) = ("
              << p[0] << ", " << p[1] << ", " << p[2] << "), " << nearest - domes[0].radius
              << " mm off the nearer dome";
    }
    if (open + crowded == 0) return {};
    std::ostringstream report;
    report << "the k_twin_domes shell of suit " << static_cast<int>(suit)
           << " is not closed: " << open << " open edges, " << crowded
           << " edges with more than two faces, of " << edges.size() << "; k_core_shell_cell_mm "
           << k_core_shell_cell_mm << ", dome radius " << domes[0].radius << "." << where.str();
    return report.str();
}

// How many connected pieces the triangles of `m` form, joining equal positions.
std::size_t components(EntityMeshData const& m) {
    std::vector<std::size_t> parent(m.vertices.size());
    std::iota(parent.begin(), parent.end(), std::size_t{0});
    auto const find = [&](std::size_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    std::map<std::array<float, 3>, std::size_t> first;
    for (std::size_t v = 0; v < m.vertices.size(); ++v) {
        auto const [it, fresh] = first.try_emplace(m.vertices[v].position, v);
        if (!fresh) parent[find(v)] = find(it->second);
    }
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        parent[find(m.indices[t + 1])] = find(m.indices[t]);
        parent[find(m.indices[t + 2])] = find(m.indices[t]);
    }
    std::size_t roots = 0;
    for (std::size_t v = 0; v < parent.size(); ++v) roots += find(v) == v ? 1 : 0;
    return roots;
}

// A point a small step under the compound chin, on the centre line.
V3 justBelowTheCompoundChin(suit::SuitType suit) {
    EntityMeshData const shell = buildHelmetShellMesh(suit);
    V3 low = bodyPoint(shell.vertices.front(), suit);
    for (EntityVertex const& v : shell.vertices) {
        V3 const p = bodyPoint(v, suit);
        if (p[2] < low[2]) low = p;
    }
    V3 p{0.0, low[1], low[2]};
    while (helmetShellOutsideMm(suit, p[0], p[1], p[2]) <= 0.0) p[2] -= 0.5;
    p[2] -= 0.5;
    return p;
}

class HelmetStyleTest : public ::testing::TestWithParam<suit::SuitType> {
   protected:
    suit::SuitType suit() const { return GetParam(); }
};

INSTANTIATE_TEST_SUITE_P(EverySuit, HelmetStyleTest,
                         ::testing::Values(suit::SuitType::k_light, suit::SuitType::k_medium,
                                           suit::SuitType::k_heavy));

// One build per suit; the vertex loops below share it.
HelmetMeshes const& twinDomes(suit::SuitType suit) {
    static std::array<HelmetMeshes, 3> const k_meshes{
        buildHelmetStyleMeshes(suit::SuitType::k_light, k_domes),
        buildHelmetStyleMeshes(suit::SuitType::k_medium, k_domes),
        buildHelmetStyleMeshes(suit::SuitType::k_heavy, k_domes)};
    return k_meshes[static_cast<std::size_t>(suit)];
}

HelmetMeshes const& twinDomesUltra(suit::SuitType suit) {
    static std::array<HelmetMeshes, 3> const k_meshes{
        buildHelmetStyleMeshes(suit::SuitType::k_light, k_domes, render::MeshQuality::k_ultra),
        buildHelmetStyleMeshes(suit::SuitType::k_medium, k_domes, render::MeshQuality::k_ultra),
        buildHelmetStyleMeshes(suit::SuitType::k_heavy, k_domes, render::MeshQuality::k_ultra)};
    return k_meshes[static_cast<std::size_t>(suit)];
}

// The unit central-difference gradient of the twin-domes solid at `p`.
V3 twinDomesGradient(suit::SuitType suit, V3 const& p) {
    constexpr double k_h = 0.5;
    V3 g{};
    for (std::size_t k = 0; k < 3; ++k) {
        V3 a = p;
        V3 b = p;
        a[k] += k_h;
        b[k] -= k_h;
        g[k] = outside(suit, k_domes, a) - outside(suit, k_domes, b);
    }
    double const len = std::sqrt(dot(g, g));
    return {g[0] / len, g[1] / len, g[2] / len};
}

// --- coreHelmetDomes ---

TEST_P(HelmetStyleTest, TheRightDomeComesFirstAndTheLeftIsItsExactMirror) {
    auto const [right, left] = coreHelmetDomes(suit());
    EXPECT_GT(right.center[0], 0.0);
    EXPECT_EQ(left.center[0], -right.center[0]);
    EXPECT_EQ(left.center[1], right.center[1]);
    EXPECT_EQ(left.center[2], right.center[2]);
    EXPECT_EQ(left.radius, right.radius);
}

// The cast's hit lies on the line of the share of the grown head's half width at the eye height,
// and the centre is the hit moved by `R (1 - k_core_dome_proud_share)`, whatever the normal.
TEST_P(HelmetStyleTest, EachDomeIsCastFromItsShareOfTheGrownHeadAtTheEyeHeight) {
    auto const& body = suitGeometry(suit()).body_proportions;
    double const grown = mmOf(body.helmet_half.right) + mmOf(body.inflation) -
                         mmOf(armorLayout(suit()).plate_thickness);
    double const cast_right = k_core_dome_right_share * grown;
    double const eye = mmOf(body.eye_up);
    auto const [right, left] = coreHelmetDomes(suit());
    double const moved = right.radius * (1.0 - k_core_dome_proud_share);
    EXPECT_LE(std::hypot(right.center[0] - cast_right, right.center[2] - eye), moved + 1e-3);
    EXPECT_LE(std::hypot(left.center[0] + cast_right, left.center[2] - eye), moved + 1e-3);
}

TEST_P(HelmetStyleTest, TheDomesAreLargerThanTheSmallOpticsAndDisjoint) {
    auto const [right, left] = coreHelmetDomes(suit());
    EXPECT_GT(right.radius, 2.0 * mmOf(k_eye_orb_radius));
    EXPECT_GT(dist(right.center, left.center), 2.0 * right.radius);
}

TEST_P(HelmetStyleTest, TheDomeRadiusIsItsShareOfTheHelmetHalfWidth) {
    double const half_right = mmOf(suitGeometry(suit()).body_proportions.helmet_half.right);
    for (HelmetDome const& dome : coreHelmetDomes(suit())) {
        EXPECT_DOUBLE_EQ(dome.radius, k_core_dome_radius_share * half_right);
    }
}

TEST_P(HelmetStyleTest, TwoDomeCastsAreIdentical) {
    auto const a = coreHelmetDomes(suit());
    auto const b = coreHelmetDomes(suit());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].center, b[i].center);
        EXPECT_EQ(a[i].radius, b[i].radius);
    }
}

// "Around it": a ring one shell cell past the dome's radius, the finest the shell resolves.
TEST_P(HelmetStyleTest, EachDomeStandsOutOfTheShellAroundIt) {
    double const ring = k_core_shell_cell_mm;
    double const axis =
        mmOf(bodyLandmarks(suitGeometry(suit()).body_proportions).head_center.forward);
    for (HelmetDome const& dome : coreHelmetDomes(suit())) {
        int hits = 0;
        double const span = std::hypot(dome.center[0], dome.center[1] - axis);
        V3 const out{dome.center[0] / span, (dome.center[1] - axis) / span, 0.0};
        V3 const across{-out[1], out[0], 0.0};
        double const pole =
            dot(V3{dome.center[0], dome.center[1], dome.center[2]}, out) + dome.radius;
        V3 const tip{dome.center[0] + dome.radius * out[0], dome.center[1] + dome.radius * out[1],
                     dome.center[2]};
        EXPECT_GT(outside(suit(), k_domes, tip), 0.0);
        for (auto const [dr, du] : {std::pair{1.0, 0.0}, std::pair{-1.0, 0.0}, std::pair{0.0, 1.0},
                                    std::pair{0.0, -1.0}}) {
            double const away = dome.radius + ring;
            V3 const origin{dome.center[0] + (dr * away * across[0]) + (1000.0 * out[0]),
                            dome.center[1] + (dr * away * across[1]) + (1000.0 * out[1]),
                            dome.center[2] + (du * away)};
            std::optional<SurfaceHit> const hit =
                surfaceHit([&](V3 const& q) { return outside(suit(), k_domes, q); }, origin,
                           {-out[0], -out[1], 0.0}, 2000.0);
            if (!hit.has_value()) continue;
            EXPECT_LT(dot(hit->point, out), pole);
            ++hits;
        }
        EXPECT_GE(hits, 3);
    }
}

TEST_P(HelmetStyleTest, EachDomeCentreIsInsideTheSolidAndItsOutwardPoleOutside) {
    for (HelmetDome const& dome : coreHelmetDomes(suit())) {
        EXPECT_LT(outside(suit(), k_domes, dome.center), 0.0);
        V3 const n = twinDomesGradient(suit(), dome.center);
        V3 const pole{dome.center[0] + dome.radius * n[0], dome.center[1] + dome.radius * n[1],
                      dome.center[2] + dome.radius * n[2]};
        EXPECT_GT(outside(suit(), k_domes, pole), 0.0);
    }
}

// The rim is where the dome's sphere meets the solid's zero set. Along each half great circle from
// the outward pole the first crossing is bisected; two opposite directions about the gradient axis
// give two opposite rim points, half their distance the cap's width.
TEST_P(HelmetStyleTest, EachCapOutsideTheShellIsAtLeastTheDocumentedShareWide) {
    double const half_right = mmOf(suitGeometry(suit()).body_proportions.helmet_half.right);
    for (HelmetDome const& dome : coreHelmetDomes(suit())) {
        V3 const n = twinDomesGradient(suit(), dome.center);
        V3 const seed = std::fabs(n[2]) < 0.9 ? V3{0.0, 0.0, 1.0} : V3{1.0, 0.0, 0.0};
        V3 u{n[1] * seed[2] - n[2] * seed[1], n[2] * seed[0] - n[0] * seed[2],
             n[0] * seed[1] - n[1] * seed[0]};
        double const ul = std::sqrt(dot(u, u));
        u = {u[0] / ul, u[1] / ul, u[2] / ul};
        V3 const v{n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0]};
        auto const on_sphere = [&](V3 const& w, double phi) {
            double const c = std::cos(phi);
            double const s = std::sin(phi);
            return V3{dome.center[0] + dome.radius * (c * n[0] + s * w[0]),
                      dome.center[1] + dome.radius * (c * n[1] + s * w[1]),
                      dome.center[2] + dome.radius * (c * n[2] + s * w[2])};
        };
        auto const rim = [&](V3 const& w) -> std::optional<V3> {
            constexpr int k_steps = 360;
            double prev = 0.0;
            for (int i = 1; i <= k_steps; ++i) {
                double const phi = std::numbers::pi * i / k_steps;
                if (outside(suit(), k_domes, on_sphere(w, phi)) > 0.0) {
                    prev = phi;
                    continue;
                }
                double lo = prev;
                double hi = phi;
                for (int b = 0; b < 40; ++b) {
                    double const mid = (lo + hi) / 2.0;
                    (outside(suit(), k_domes, on_sphere(w, mid)) > 0.0 ? lo : hi) = mid;
                }
                return on_sphere(w, (lo + hi) / 2.0);
            }
            return std::nullopt;
        };
        double narrowest = std::numeric_limits<double>::max();
        for (int k = 0; k < 18; ++k) {
            double const theta = std::numbers::pi * k / 18;
            V3 const w{std::cos(theta) * u[0] + std::sin(theta) * v[0],
                       std::cos(theta) * u[1] + std::sin(theta) * v[1],
                       std::cos(theta) * u[2] + std::sin(theta) * v[2]};
            std::optional<V3> const a = rim(w);
            std::optional<V3> const b = rim({-w[0], -w[1], -w[2]});
            ASSERT_TRUE(a.has_value() && b.has_value()) << theta;
            narrowest = std::min(narrowest, dist(*a, *b) / 2.0);
        }
        EXPECT_GE(narrowest, 0.47 * half_right);
    }
}

// --- helmetStyleOutsideMm ---

TEST_P(HelmetStyleTest, TheCompoundDistanceIsTheHelmetShells) {
    V3 const head = rfu(landmarks(suit()).head_center);
    double const far = mmOf(landmarks(suit()).head_reach) * 4.0;
    for (V3 const& p :
         {head, V3{head[0] + far, head[1], head[2]}, justBelowTheCompoundChin(suit())}) {
        EXPECT_EQ(outside(suit(), k_compound, p), helmetShellOutsideMm(suit(), p[0], p[1], p[2]));
    }
}

TEST_P(HelmetStyleTest, TheTwinDomesShellHoldsTheHeadCentreAndNotTheFarOutside) {
    V3 const head = rfu(landmarks(suit()).head_center);
    double const far = mmOf(landmarks(suit()).head_reach) * 4.0;
    EXPECT_LT(outside(suit(), k_domes, head), 0.0);
    EXPECT_GT(outside(suit(), k_domes, {head[0] + far, head[1], head[2]}), 0.0);
    EXPECT_GT(outside(suit(), k_domes, {head[0], head[1] + far, head[2]}), 0.0);
    EXPECT_GT(outside(suit(), k_domes, {head[0], head[1], head[2] + far}), 0.0);
}

TEST_P(HelmetStyleTest, EveryCoreHeadPointIsInside) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach);
    double const step = reach / 8.0;
    int checked = 0;
    for (double r = -reach; r <= reach; r += step) {
        for (double f = -reach; f <= reach; f += step) {
            for (double u = -reach; u <= reach; u += step) {
                V3 const p{c[0] + r, c[1] + f, c[2] + u};
                if (bodyPartOutsideMm(coreHead(suit()), p[0], p[1], p[2]) >= 0.0) continue;
                ++checked;
                EXPECT_LT(outside(suit(), k_domes, p), 0.0);
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST_P(HelmetStyleTest, TheChinReachesBelowTheCompoundShell) {
    V3 const p = justBelowTheCompoundChin(suit());
    EXPECT_GT(helmetShellOutsideMm(suit(), p[0], p[1], p[2]), 0.0);
    EXPECT_LT(outside(suit(), k_domes, p), 0.0);
}

TEST_P(HelmetStyleTest, TheTwinDomesDistanceNeverGrowsFasterThanTheDistanceMoved) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach) * 1.5;
    constexpr int k_steps = 7;
    std::vector<V3> points;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                auto const at = [&](int n) { return reach * ((2.0 * n / k_steps) - 1.0); };
                points.push_back({c[0] + at(i), c[1] + at(j), c[2] + at(k)});
            }
        }
    }
    std::vector<double> values;
    values.reserve(points.size());
    for (V3 const& p : points) values.push_back(outside(suit(), k_domes, p));
    for (std::size_t a = 0; a < points.size(); ++a) {
        for (std::size_t b = a + 1; b < points.size(); ++b) {
            ASSERT_LE(std::fabs(values[a] - values[b]), dist(points[a], points[b]) + 1e-6)
                << a << " " << b;
        }
    }
}

TEST_P(HelmetStyleTest, ACastOntoTheTwinDomesShellLandsOnItsSurface) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach);
    auto const f = [&](V3 const& q) { return outside(suit(), k_domes, q); };
    std::optional<SurfaceHit> const hit =
        surfaceHit(f, {c[0], c[1] + (reach * 4.0), c[2]}, {0.0, -1.0, 0.0}, reach * 8.0);
    ASSERT_TRUE(hit.has_value());
    EXPECT_LE(std::fabs(f(hit->point)), 0.01);
}

// --- buildHelmetStyleMeshes: k_compound_optics ---

TEST_P(HelmetStyleTest, TheCompoundHelmetIsTheHelmetShellWithNoOptics) {
    HelmetMeshes const helmet = buildHelmetStyleMeshes(suit(), k_compound);
    expectIdentical(helmet.shell, buildHelmetShellMesh(suit()));
    EXPECT_TRUE(helmet.optics.vertices.empty());
    EXPECT_TRUE(helmet.optics.indices.empty());
}

// --- buildHelmetStyleMeshes: k_twin_domes shell ---

TEST_P(HelmetStyleTest, TheShellIsClosed) {
    EntityMeshData const& shell = twinDomes(suit()).shell;
    ASSERT_FALSE(shell.vertices.empty());
    std::string const failure = twinDomesClosureFailure(shell, suit());
    EXPECT_TRUE(failure.empty()) << failure;
}

// The report is proved on a shell with a hole cut in it.
TEST_P(HelmetStyleTest, AHoleInTheShellIsReportedWithItsEdgesAndTheTuning) {
    EntityMeshData holed = twinDomes(suit()).shell;
    ASSERT_GE(holed.indices.size(), 3u);
    holed.indices.resize(holed.indices.size() - 3);
    std::string const failure = twinDomesClosureFailure(holed, suit());
    EXPECT_NE(failure.find("3 open edges"), std::string::npos) << failure;
    EXPECT_NE(failure.find("k_core_shell_cell_mm"), std::string::npos) << failure;
    EXPECT_NE(failure.find("mm off the nearer dome"), std::string::npos) << failure;
}

TEST_P(HelmetStyleTest, TheShellIsOutwardAndPrimary) {
    EntityMeshData const& shell = twinDomes(suit()).shell;
    ASSERT_FALSE(shell.vertices.empty());
    expectTone(shell, MeshTone::k_primary);
    expectUnitNormals(shell);
    EXPECT_GT(volume6(shell), 0.0);
}

TEST_P(HelmetStyleTest, EveryShellVertexLiesWithinOneCellOfTheShell) {
    double const cell = k_core_shell_cell_mm;
    double worst = 0.0;
    for (EntityVertex const& v : twinDomes(suit()).shell.vertices) {
        worst = std::max(worst, std::fabs(outside(suit(), k_domes, bodyPoint(v, suit()))));
    }
    EXPECT_LE(worst, cell);
}

TEST_P(HelmetStyleTest, TheShellIsMirrorSymmetricWithinOneCell) {
    expectMirrored(twinDomes(suit()).shell, k_core_shell_cell_mm);
}

TEST_P(HelmetStyleTest, TheShellsLowestVertexIsBelowTheCompoundShells) {
    EXPECT_LT(lowestUp(twinDomes(suit()).shell, suit()),
              lowestUp(buildHelmetShellMesh(suit()), suit()));
}

// --- buildHelmetStyleMeshes: k_twin_domes at k_ultra ---

TEST_P(HelmetStyleTest, TheDefaultQualityIsHigh) {
    HelmetMeshes const high = buildHelmetStyleMeshes(suit(), k_domes, render::MeshQuality::k_high);
    expectIdentical(high.shell, twinDomes(suit()).shell);
    expectIdentical(high.optics, twinDomes(suit()).optics);
}

TEST_P(HelmetStyleTest, TheUltraShellIsClosedOutwardAndPrimary) {
    EntityMeshData const& shell = twinDomesUltra(suit()).shell;
    ASSERT_FALSE(shell.vertices.empty());
    std::string const failure = twinDomesClosureFailure(shell, suit());
    EXPECT_TRUE(failure.empty()) << failure;
    expectTone(shell, MeshTone::k_primary);
    expectUnitNormals(shell);
    EXPECT_GT(volume6(shell), 0.0);
}

TEST_P(HelmetStyleTest, EveryUltraShellVertexLiesWithinOneUltraCellOfTheShell) {
    double const cell = k_core_shell_cell_mm * render::meshCellScale(render::MeshQuality::k_ultra);
    double worst = 0.0;
    for (EntityVertex const& v : twinDomesUltra(suit()).shell.vertices) {
        worst = std::max(worst, std::fabs(outside(suit(), k_domes, bodyPoint(v, suit()))));
    }
    EXPECT_LE(worst, cell);
}

TEST_P(HelmetStyleTest, TheUltraShellIsMirrorSymmetricWithinOneUltraCell) {
    expectMirrored(twinDomesUltra(suit()).shell,
                   k_core_shell_cell_mm * render::meshCellScale(render::MeshQuality::k_ultra));
}

TEST_P(HelmetStyleTest, TheUltraShellHasMoreTrianglesThanTheHighShell) {
    EXPECT_GT(twinDomesUltra(suit()).shell.indices.size(), twinDomes(suit()).shell.indices.size());
}

TEST_P(HelmetStyleTest, TheOpticsAreTheSameAtBothQualities) {
    expectIdentical(twinDomesUltra(suit()).optics, twinDomes(suit()).optics);
}

TEST_P(HelmetStyleTest, TheOtherStylesAreTheSameAtBothQualities) {
    for (HelmetStyle const style : {k_compound, HelmetStyle::k_slit_visor}) {
        HelmetMeshes const high =
            buildHelmetStyleMeshes(suit(), style, render::MeshQuality::k_high);
        HelmetMeshes const ultra =
            buildHelmetStyleMeshes(suit(), style, render::MeshQuality::k_ultra);
        expectIdentical(ultra.shell, high.shell);
        expectIdentical(ultra.optics, high.optics);
    }
}

// --- buildHelmetStyleMeshes: k_twin_domes optics ---

TEST_P(HelmetStyleTest, TheOpticsAreTwoClosedOutwardEmissiveSpheres) {
    EntityMeshData const& optics = twinDomes(suit()).optics;
    ASSERT_FALSE(optics.vertices.empty());
    expectClosed(optics);
    expectTone(optics, MeshTone::k_emissive);
    expectUnitNormals(optics);
    EXPECT_GT(volume6(optics), 0.0);
    EXPECT_EQ(components(optics), 2u);
}

TEST_P(HelmetStyleTest, EachOpticsVertexLiesOnItsDomeTheRightOneFirst) {
    auto const domes = coreHelmetDomes(suit());
    EntityMeshData const& optics = twinDomes(suit()).optics;
    ASSERT_EQ(optics.vertices.size() % 2, 0u);
    for (std::size_t v = 0; v < optics.vertices.size(); ++v) {
        HelmetDome const& dome = domes[v < optics.vertices.size() / 2 ? 0 : 1];
        EXPECT_NEAR(dist(bodyPoint(optics.vertices[v], suit()), dome.center), dome.radius, 1e-3);
    }
}

TEST_P(HelmetStyleTest, EachSphereReachesItsPolesAndItsFrontLiesAHalfRadiusBeforeItsCentre) {
    auto const domes = coreHelmetDomes(suit());
    EntityMeshData const& optics = twinDomes(suit()).optics;
    std::size_t const half = optics.vertices.size() / 2;
    for (std::size_t d = 0; d < domes.size(); ++d) {
        double top = -std::numeric_limits<double>::max();
        double bottom = std::numeric_limits<double>::max();
        double front = -std::numeric_limits<double>::max();
        for (std::size_t v = d * half; v < (d + 1) * half; ++v) {
            V3 const p = bodyPoint(optics.vertices[v], suit());
            top = std::max(top, p[2]);
            bottom = std::min(bottom, p[2]);
            front = std::max(front, p[1]);
        }
        EXPECT_NEAR(top, domes[d].center[2] + domes[d].radius, 1e-3);
        EXPECT_NEAR(bottom, domes[d].center[2] - domes[d].radius, 1e-3);
        EXPECT_GE(front - domes[d].center[1], domes[d].radius / 2.0);
    }
}

TEST_P(HelmetStyleTest, TheOpticsAreMirrorSymmetric) {
    expectMirrored(twinDomes(suit()).optics, 1e-3);
}

// --- clearance ---

TEST_P(HelmetStyleTest, EveryShellVertexAboveTheJawLiesWithinHeadReach) {
    BodyProportions const& p = suitGeometry(suit()).body_proportions;
    double const jaw_top = mmOf(p.chin_up) + 2.0 * mmOf(p.jaw_half.up);
    V3 const c = rfu(landmarks(suit()).head_center);
    for (EntityVertex const& v : twinDomes(suit()).shell.vertices) {
        V3 const q = bodyPoint(v, suit());
        if (q[2] < jaw_top) continue;
        EXPECT_LE(dist(q, c), mmOf(landmarks(suit()).head_reach));
    }
}

TEST_P(HelmetStyleTest, TheChinTipIsNarrowerThanTheCompoundChinTip) {
    double const forward = mmOf(suitGeometry(suit()).body_proportions.jaw_forward);
    auto const tip_half_width = [&](HelmetStyle style, EntityMeshData const& shell) {
        double const up = lowestUp(shell, suit()) + 5.0;
        double width = 0.0;
        for (double r = 0.0; r < 200.0; r += 0.5) {
            if (outside(suit(), style, {r, forward, up}) < 0.0) width = r;
        }
        return width;
    };
    double const compound =
        tip_half_width(HelmetStyle::k_compound_optics,
                       buildHelmetStyleMeshes(suit(), HelmetStyle::k_compound_optics).shell);
    EXPECT_GT(compound, 0.0);
    EXPECT_LT(tip_half_width(k_domes, twinDomes(suit()).shell), compound);
}

TEST_P(HelmetStyleTest, EveryOpticsVertexLiesWithinHeadReach) {
    BodyLandmarks const land = landmarks(suit());
    for (EntityVertex const& v : twinDomes(suit()).optics.vertices) {
        EXPECT_LE(dist(bodyPoint(v, suit()), rfu(land.head_center)), mmOf(land.head_reach));
    }
}

TEST_P(HelmetStyleTest, EveryVertexOfBothMeshesKeepsTheStowGap) {
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit());
    double const gap = mmOf(k_stow_gap) - 1.0;
    HelmetMeshes const& helmet = twinDomes(suit());
    for (EntityMeshData const* mesh : {&helmet.shell, &helmet.optics}) {
        double nearest = std::numeric_limits<double>::max();
        for (EntityVertex const& v : mesh->vertices) {
            V3 const p = bodyPoint(v, suit());
            for (ArmLayoutStow const& stow : stows) {
                for (std::size_t k = 0; k < stow.solid_count; ++k) {
                    nearest = std::min(nearest, weaponBoxOutsideMm(stow.solids[k],
                                                                   Vec3<double>{p[0], p[1], p[2]}));
                }
            }
        }
        EXPECT_GE(nearest, gap);
    }
}

// --- determinism ---

TEST_P(HelmetStyleTest, TwoBuildsAreIdentical) {
    HelmetMeshes const again = buildHelmetStyleMeshes(suit(), k_domes);
    expectIdentical(again.shell, twinDomes(suit()).shell);
    expectIdentical(again.optics, twinDomes(suit()).optics);
}

// --- k_slit_visor ---

constexpr HelmetStyle k_slit = HelmetStyle::k_slit_visor;
// A blade is two triangles and three quads, each face with its own corners.
constexpr std::size_t k_blade_vertices = 18;

HelmetMeshes const& slitVisor(suit::SuitType suit) {
    static std::array<HelmetMeshes, 3> const k_meshes{
        buildHelmetStyleMeshes(suit::SuitType::k_light, k_slit),
        buildHelmetStyleMeshes(suit::SuitType::k_medium, k_slit),
        buildHelmetStyleMeshes(suit::SuitType::k_heavy, k_slit)};
    return k_meshes[static_cast<std::size_t>(suit)];
}

// The body-frame vertices of the shell in `[first, last)`.
std::vector<V3> shellPoints(suit::SuitType suit, std::size_t first, std::size_t last) {
    std::vector<V3> points;
    for (std::size_t i = first; i < last; ++i) {
        points.push_back(bodyPoint(slitVisor(suit).shell.vertices[i], suit));
    }
    return points;
}

std::vector<V3> polytopePoints(suit::SuitType suit) {
    return shellPoints(suit, 0, slitVisor(suit).shell.vertices.size() - (2 * k_blade_vertices));
}

// side 0: the right blade, side 1: the left.
std::vector<V3> bladePoints(suit::SuitType suit, std::size_t side) {
    std::size_t const n = slitVisor(suit).shell.vertices.size();
    std::size_t const first = n - ((2 - side) * k_blade_vertices);
    return shellPoints(suit, first, first + k_blade_vertices);
}

double rearmost(std::vector<V3> const& points) {
    double back = std::numeric_limits<double>::max();
    for (V3 const& p : points) back = std::min(back, p[1]);
    return back;
}

// Each triangle's corners share one normal, the direction its winding gives. Slivers below 1 mm^2
// of doubled area are left out of the direction check: theirs is float noise.
void expectFlatNormalsMatchWinding(EntityMeshData const& m) {
    double worst = 1.0;
    int mixed = 0;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        EntityVertex const& a = m.vertices[m.indices[t]];
        EntityVertex const& b = m.vertices[m.indices[t + 1]];
        EntityVertex const& c = m.vertices[m.indices[t + 2]];
        if (a.normal != b.normal || a.normal != c.normal) ++mixed;
        V3 const pa{a.position[0], a.position[1], a.position[2]};
        V3 const u = sub({b.position[0], b.position[1], b.position[2]}, pa);
        V3 const w = sub({c.position[0], c.position[1], c.position[2]}, pa);
        V3 const cross{u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2],
                       u[0] * w[1] - u[1] * w[0]};
        double const twice_area = std::sqrt(dot(cross, cross));
        if (twice_area < 1.0) continue;
        worst = std::min(worst, dot(cross, {a.normal[0], a.normal[1], a.normal[2]}) / twice_area);
    }
    EXPECT_EQ(mixed, 0);
    EXPECT_GT(worst, 0.99);
}

// The facet normals `helmetStyleOutsideMm` documents.
std::vector<V3> facetNormals() {
    std::vector<V3> normals{{0.0, 0.0, 1.0}, {0.0, 0.0, -1.0}};
    for (double const e_deg : {60.0, 30.0, 0.0, -30.0, -60.0}) {
        for (int k = 0; k < k_merc_helmet_azimuths; ++k) {
            double const a = 2.0 * std::numbers::pi * k / k_merc_helmet_azimuths;
            double const e = e_deg * std::numbers::pi / 180.0;
            normals.push_back({std::sin(a) * std::cos(e), std::cos(a) * std::cos(e), std::sin(e)});
        }
    }
    return normals;
}

TEST(MercStitchTest, TheCountGivesTheClass) {
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_light).size(), 1u);
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_medium).size(), 2u);
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_heavy).size(), 4u);
}

TEST(MercStitchTest, TheLightsStitchIsOnTheCentreLine) {
    EXPECT_EQ(mercStitchRights(suit::SuitType::k_light).front(), 0.0);
}

TEST(MercStitchTest, TheMediumsStitchesSitAtTheDocumentedOffset) {
    std::vector<double> const rights = mercStitchRights(suit::SuitType::k_medium);
    ASSERT_EQ(rights.size(), 2u);
    EXPECT_EQ(rights[0], -k_merc_stitch_right_mm);
    EXPECT_EQ(rights[1], k_merc_stitch_right_mm);
}

TEST(MercStitchTest, TheHeavysPairsStraddleTheMediumsPositions) {
    std::vector<double> const medium = mercStitchRights(suit::SuitType::k_medium);
    std::vector<double> const heavy = mercStitchRights(suit::SuitType::k_heavy);
    ASSERT_EQ(heavy.size(), 4u);
    for (std::size_t pair = 0; pair < 2; ++pair) {
        double const low = heavy[2 * pair];
        double const high = heavy[(2 * pair) + 1];
        EXPECT_DOUBLE_EQ((low + high) / 2.0, medium[pair]);
        EXPECT_DOUBLE_EQ((high - low) / 2.0, k_merc_stitch_pair_half_gap_mm);
    }
}

TEST_P(HelmetStyleTest, TheStitchesAscendAndMirrorAboutTheCentreLine) {
    std::vector<double> const rights = mercStitchRights(suit());
    EXPECT_TRUE(std::is_sorted(rights.begin(), rights.end()));
    for (std::size_t i = 0; i < rights.size(); ++i) {
        EXPECT_EQ(rights[i], -rights[rights.size() - 1 - i]);
    }
}

TEST_P(HelmetStyleTest, TheSlitVisorHoldsEveryVertexOfTheCompoundShellAndItsMirror) {
    double worst = -std::numeric_limits<double>::max();
    for (EntityVertex const& v : buildHelmetShellMesh(suit()).vertices) {
        V3 const p = bodyPoint(v, suit());
        worst = std::max({worst, outside(suit(), k_slit, p), outside(suit(), k_slit, mirrored(p))});
    }
    EXPECT_LE(worst, 1e-3);
}

TEST_P(HelmetStyleTest, TheSlitVisorHoldsTheHeadCentreAndNotTheFarOutside) {
    V3 const head = rfu(landmarks(suit()).head_center);
    double const far = mmOf(landmarks(suit()).head_reach) * 4.0;
    EXPECT_LT(outside(suit(), k_slit, head), 0.0);
    EXPECT_GT(outside(suit(), k_slit, {head[0] + far, head[1], head[2]}), 0.0);
    EXPECT_GT(outside(suit(), k_slit, {head[0], head[1] - far, head[2]}), 0.0);
    EXPECT_GT(outside(suit(), k_slit, {head[0], head[1], head[2] + far}), 0.0);
}

TEST_P(HelmetStyleTest, TheSlitVisorDistanceNeverGrowsFasterThanTheDistanceMoved) {
    V3 const c = rfu(landmarks(suit()).head_center);
    double const reach = mmOf(landmarks(suit()).head_reach) * 1.5;
    constexpr int k_steps = 7;
    std::vector<V3> points;
    for (int i = 0; i <= k_steps; ++i) {
        for (int j = 0; j <= k_steps; ++j) {
            for (int k = 0; k <= k_steps; ++k) {
                auto const at = [&](int n) { return reach * ((2.0 * n / k_steps) - 1.0); };
                points.push_back({c[0] + at(i), c[1] + at(j), c[2] + at(k)});
            }
        }
    }
    std::vector<double> values;
    values.reserve(points.size());
    for (V3 const& p : points) values.push_back(outside(suit(), k_slit, p));
    for (std::size_t a = 0; a < points.size(); ++a) {
        for (std::size_t b = a + 1; b < points.size(); ++b) {
            ASSERT_LE(std::fabs(values[a] - values[b]), dist(points[a], points[b]) + 1e-6)
                << a << " " << b;
        }
    }
}

TEST_P(HelmetStyleTest, EverySlitVisorShellVertexLiesInOrOnItsDistance) {
    double worst = -std::numeric_limits<double>::max();
    for (EntityVertex const& v : slitVisor(suit()).shell.vertices) {
        worst = std::max(worst, outside(suit(), k_slit, bodyPoint(v, suit())));
    }
    EXPECT_LE(worst, 1e-3);
}

TEST_P(HelmetStyleTest, TheSlitVisorShellIsClosedOutwardFlatAndPrimary) {
    EntityMeshData const& shell = slitVisor(suit()).shell;
    ASSERT_GT(shell.vertices.size(), 2 * k_blade_vertices);
    expectClosed(shell);
    expectTone(shell, MeshTone::k_primary);
    expectUnitNormals(shell);
    expectFlatNormalsMatchWinding(shell);
    EXPECT_GT(volume6(shell), 0.0);
}

// The mesh frame is `(right, up, forward)`, the normals' `(right, forward, up)`.
TEST_P(HelmetStyleTest, EveryFacetVertexCarriesADocumentedFacetNormal) {
    EntityMeshData const& shell = slitVisor(suit()).shell;
    std::vector<V3> const normals = facetNormals();
    double worst = 1.0;
    for (std::size_t i = 0; i + (2 * k_blade_vertices) < shell.vertices.size(); ++i) {
        auto const& n = shell.vertices[i].normal;
        double best = -1.0;
        for (V3 const& facet : normals) best = std::max(best, dot({n[0], n[2], n[1]}, facet));
        worst = std::min(worst, best);
    }
    EXPECT_GT(worst, 1.0 - 1e-5);
}

TEST_P(HelmetStyleTest, TheSlitVisorShellIsMirrorSymmetric) {
    expectMirrored(slitVisor(suit()).shell, 1e-3);
}

TEST_P(HelmetStyleTest, EachBladeTipLiesBehindTheFacetsOnItsOwnSide) {
    double const back = rearmost(polytopePoints(suit()));
    for (std::size_t side = 0; side < 2; ++side) {
        std::vector<V3> const blade = bladePoints(suit(), side);
        double const tip_forward = rearmost(blade);
        EXPECT_LE(tip_forward, back - 40.0);
        for (V3 const& p : blade) {
            if (p[1] != tip_forward) continue;
            EXPECT_EQ(p[0] > 0.0, side == 0);
        }
    }
}

TEST_P(HelmetStyleTest, EachBladeTipSitsAtTheReachShareOfTheHeadCentre) {
    BodyLandmarks const land = landmarks(suit());
    double const tip_reach = k_merc_blade_reach_share * mmOf(land.head_reach);
    for (std::size_t side = 0; side < 2; ++side) {
        double nearest = std::numeric_limits<double>::max();
        for (V3 const& p : bladePoints(suit(), side)) {
            nearest = std::min(nearest, std::fabs(dist(p, rfu(land.head_center)) - tip_reach));
        }
        EXPECT_LE(nearest, 1e-3);
    }
}

TEST_P(HelmetStyleTest, EveryBladeCornerLiesWithinTheBladesOwnBound) {
    BodyLandmarks const land = landmarks(suit());
    double const bound =
        (k_merc_blade_reach_share * mmOf(land.head_reach)) + k_merc_blade_thickness_mm;
    for (std::size_t side = 0; side < 2; ++side) {
        for (V3 const& p : bladePoints(suit(), side)) {
            EXPECT_LE(dist(p, rfu(land.head_center)), bound);
        }
    }
}

TEST_P(HelmetStyleTest, TheBladeIsPartOfTheDistanceBehindTheFacets) {
    double const back = rearmost(polytopePoints(suit()));
    for (std::size_t side = 0; side < 2; ++side) {
        for (V3 const& p : bladePoints(suit(), side)) {
            EXPECT_LE(outside(suit(), k_slit, p), 1e-3);
            if (p[1] < back) {
                V3 const behind{p[0], p[1] - mmOf(landmarks(suit()).head_reach), p[2]};
                EXPECT_GT(outside(suit(), k_slit, behind), 0.0);
            }
        }
    }
}

TEST_P(HelmetStyleTest, TheSlitVisorOpticsAreClosedOutwardFlatAndEmissive) {
    EntityMeshData const& optics = slitVisor(suit()).optics;
    ASSERT_FALSE(optics.vertices.empty());
    expectClosed(optics);
    expectTone(optics, MeshTone::k_emissive);
    expectUnitNormals(optics);
    expectFlatNormalsMatchWinding(optics);
    EXPECT_GT(volume6(optics), 0.0);
}

TEST_P(HelmetStyleTest, TheSlitVisorOpticsAreMirrorSymmetric) {
    expectMirrored(slitVisor(suit()).optics, 1e-3);
}

TEST_P(HelmetStyleTest, EveryOpticsVertexSeatsWithinTheProudOffsetOfTheFacets) {
    double lowest = std::numeric_limits<double>::max();
    double highest = -std::numeric_limits<double>::max();
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        double const f = outside(suit(), k_slit, bodyPoint(v, suit()));
        lowest = std::min(lowest, f);
        highest = std::max(highest, f);
    }
    EXPECT_GE(lowest, -1e-3);
    EXPECT_LE(highest, k_merc_optics_proud_mm + 1e-3);
}

TEST_P(HelmetStyleTest, EveryOpticsVertexStaysInTheBandAboutTheEyeLine) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const bound = k_merc_slit_half_height_mm + k_merc_stitch_height_mm + 1e-3;
    double worst = 0.0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        worst = std::max(worst, std::fabs(bodyPoint(v, suit())[2] - eye));
    }
    EXPECT_LE(worst, bound);
}

TEST_P(HelmetStyleTest, EachStitchHasAMarkAboveAndBelowTheSlitReachingItsHeight) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const half = k_merc_stitch_half_width_mm + k_merc_optics_proud_mm + 1e-3;
    for (double const x : mercStitchRights(suit())) {
        double top = eye;
        double bottom = eye;
        for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
            V3 const p = bodyPoint(v, suit());
            if (std::fabs(p[0] - x) > half) continue;
            top = std::max(top, p[2]);
            bottom = std::min(bottom, p[2]);
        }
        double const tip = k_merc_slit_half_height_mm + k_merc_stitch_height_mm;
        EXPECT_NEAR(top, eye + tip, 1e-3);
        EXPECT_NEAR(bottom, eye - tip, 1e-3);
    }
}

TEST_P(HelmetStyleTest, EveryVertexOutsideTheSlitBelongsToAStitch) {
    double const eye = mmOf(suitGeometry(suit()).body_proportions.eye_up);
    double const half = k_merc_stitch_half_width_mm + k_merc_optics_proud_mm + 1e-3;
    std::vector<double> const rights = mercStitchRights(suit());
    int marks = 0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        V3 const p = bodyPoint(v, suit());
        if (std::fabs(p[2] - eye) <= k_merc_slit_half_height_mm + 1e-3) continue;
        ++marks;
        double nearest = std::numeric_limits<double>::max();
        for (double const x : rights) nearest = std::min(nearest, std::fabs(p[0] - x));
        EXPECT_LE(nearest, half);
    }
    EXPECT_GT(marks, 0);
}

TEST_P(HelmetStyleTest, TheSlitWrapsToItsHalfAngleOnBothSidesAtBothEdges) {
    BodyProportions const& proportions = suitGeometry(suit()).body_proportions;
    double const eye = mmOf(proportions.eye_up);
    double const center_forward = mmOf(landmarks(suit()).head_center.forward);
    double widest = 0.0;
    double top = eye;
    double bottom = eye;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        V3 const p = bodyPoint(v, suit());
        if (std::fabs(p[2] - eye) > k_merc_slit_half_height_mm + 1e-3) continue;
        double const azimuth = std::atan2(std::fabs(p[0]), p[1] - center_forward);
        widest = std::max(widest, azimuth * 180.0 / std::numbers::pi);
        top = std::max(top, p[2]);
        bottom = std::min(bottom, p[2]);
    }
    EXPECT_NEAR(widest, k_merc_slit_half_angle_deg, k_merc_cast_step_deg);
    EXPECT_NEAR(top, eye + k_merc_slit_half_height_mm, 1e-3);
    EXPECT_NEAR(bottom, eye - k_merc_slit_half_height_mm, 1e-3);
}

TEST_P(HelmetStyleTest, EverySlitVisorShellVertexAboveTheJawLiesWithinHeadReach) {
    BodyProportions const& p = suitGeometry(suit()).body_proportions;
    double const jaw_top = mmOf(p.chin_up) + 2.0 * mmOf(p.jaw_half.up);
    V3 const c = rfu(landmarks(suit()).head_center);
    double farthest = 0.0;
    for (V3 const& q : polytopePoints(suit())) {
        if (q[2] >= jaw_top) farthest = std::max(farthest, dist(q, c));
    }
    EXPECT_LE(farthest, mmOf(landmarks(suit()).head_reach));
}

TEST_P(HelmetStyleTest, EverySlitVisorOpticsVertexLiesWithinHeadReach) {
    BodyLandmarks const land = landmarks(suit());
    double farthest = 0.0;
    for (EntityVertex const& v : slitVisor(suit()).optics.vertices) {
        farthest = std::max(farthest, dist(bodyPoint(v, suit()), rfu(land.head_center)));
    }
    EXPECT_LE(farthest, mmOf(land.head_reach));
}

// Points every at most 4 mm across each triangle of `m`, edges and interior.
std::vector<V3> surfaceSamples(EntityMeshData const& m, suit::SuitType suit) {
    std::vector<V3> points;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
        V3 const a = bodyPoint(m.vertices[m.indices[t]], suit);
        V3 const b = bodyPoint(m.vertices[m.indices[t + 1]], suit);
        V3 const c = bodyPoint(m.vertices[m.indices[t + 2]], suit);
        double const longest = std::max({dist(a, b), dist(b, c), dist(c, a)});
        int const steps = std::max(1, static_cast<int>(std::ceil(longest / 4.0)));
        for (int i = 0; i <= steps; ++i) {
            for (int j = 0; i + j <= steps; ++j) {
                double const u = static_cast<double>(i) / steps;
                double const w = static_cast<double>(j) / steps;
                double const v = 1.0 - u - w;
                points.push_back({(u * a[0]) + (w * b[0]) + (v * c[0]),
                                  (u * a[1]) + (w * b[1]) + (v * c[1]),
                                  (u * a[2]) + (w * b[2]) + (v * c[2])});
            }
        }
    }
    return points;
}

TEST_P(HelmetStyleTest, EverySlitVisorSurfacePointOfBothMeshesKeepsTheStowGap) {
    std::vector<ArmLayoutStow> const stows = armLayoutStows(suit());
    double const gap = mmOf(k_stow_gap) - 1.0;
    HelmetMeshes const& helmet = slitVisor(suit());
    for (EntityMeshData const* mesh : {&helmet.shell, &helmet.optics}) {
        double nearest = std::numeric_limits<double>::max();
        for (V3 const& p : surfaceSamples(*mesh, suit())) {
            for (ArmLayoutStow const& stow : stows) {
                for (std::size_t k = 0; k < stow.solid_count; ++k) {
                    nearest = std::min(nearest, weaponBoxOutsideMm(stow.solids[k],
                                                                   Vec3<double>{p[0], p[1], p[2]}));
                }
            }
        }
        EXPECT_GE(nearest, gap);
    }
}

TEST_P(HelmetStyleTest, TwoSlitVisorBuildsAreIdentical) {
    HelmetMeshes const again = buildHelmetStyleMeshes(suit(), k_slit);
    expectIdentical(again.shell, slitVisor(suit()).shell);
    expectIdentical(again.optics, slitVisor(suit()).optics);
}

}  // namespace
}  // namespace unbound::render3d
