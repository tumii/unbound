/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/primitives.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>

namespace unbound::render3d {

namespace {

constexpr double k_pi = std::numbers::pi_v<double>;

TerrainVertex makeVertex(double x, double y, double z, double nx, double ny, double nz) {
    TerrainVertex v;
    v.position = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    v.normal = {static_cast<float>(nx), static_cast<float>(ny), static_cast<float>(nz)};
    return v;
}

// Appends a triangle (a, b, c) in that vertex order, or (a, c, b) when
// `reversed` is true. Used to flip winding for the two hemispheres of a
// capsule and the far pole of a UV sphere -- see the .cpp comments at each
// call site for why.
void pushTriangle(std::vector<std::uint32_t>& indices, std::uint32_t a, std::uint32_t b,
                  std::uint32_t c, bool reversed) {
    indices.push_back(a);
    if (reversed) {
        indices.push_back(c);
        indices.push_back(b);
    } else {
        indices.push_back(b);
        indices.push_back(c);
    }
}

}  // namespace

MeshData buildCapsule(float radius_mm, float cylinder_height_mm, int rings, int segments) {
    MeshData mesh;
    if (radius_mm <= 0.0f || rings < 1 || segments < 3) {
        return mesh;
    }

    double const r = radius_mm;
    double const half_h = static_cast<double>(cylinder_height_mm) / 2.0;

    mesh.vertices.reserve(2 * (static_cast<std::size_t>(rings) * segments + 1));
    mesh.indices.reserve(12 * static_cast<std::size_t>(rings) * segments);

    // Two independent hemisphere caps, each parametrized by its own polar
    // angle theta measured from ITS OWN pole (0 = pole, pi/2 = equator).
    // cap 0 = top (+z pole, sign=+1), cap 1 = bottom (-z pole, sign=-1).
    // ring_base[cap][k] is the index of vertex j=0 of ring k (k = 0..rings-1,
    // theta_k = (k+1) * (pi/2) / rings; k = rings-1 is the equator, shared
    // with the matching cylinder rim).
    std::array<std::uint32_t, 2> pole_index{};
    std::array<std::vector<std::uint32_t>, 2> ring_base{
        std::vector<std::uint32_t>(static_cast<std::size_t>(rings)),
        std::vector<std::uint32_t>(static_cast<std::size_t>(rings))};

    for (int cap = 0; cap < 2; ++cap) {
        double const sign = (cap == 0) ? 1.0 : -1.0;
        double const center_z = sign * half_h;

        pole_index[cap] = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(makeVertex(0.0, 0.0, center_z + sign * r, 0.0, 0.0, sign));

        for (int k = 0; k < rings; ++k) {
            double const theta = static_cast<double>(k + 1) * (k_pi / 2.0) / rings;
            double const s = std::sin(theta);
            double const c = std::cos(theta);
            ring_base[static_cast<std::size_t>(cap)][static_cast<std::size_t>(k)] =
                static_cast<std::uint32_t>(mesh.vertices.size());
            for (int j = 0; j < segments; ++j) {
                double const phi = static_cast<double>(j) * (2.0 * k_pi) / segments;
                double const nx = s * std::cos(phi);
                double const ny = s * std::sin(phi);
                double const nz = sign * c;
                mesh.vertices.push_back(makeVertex(r * nx, r * ny, center_z + r * nz, nx, ny, nz));
            }
        }
    }

    // Per-cap fans (pole -> first ring) and bands (ring k -> ring k+1). Both
    // hemispheres are built with the same phi-increasing vertex order; the
    // bottom cap's geometry is the top cap's mirrored through z, which
    // reverses the outward-facing winding, so `reversed` is set to
    // (cap == 1) -- verified against the outward-normal convention in the
    // primitives_test.cc winding tests.
    for (int cap = 0; cap < 2; ++cap) {
        bool const reversed = (cap == 1);
        std::vector<std::uint32_t> const& ring0 = ring_base[static_cast<std::size_t>(cap)];

        for (int j = 0; j < segments; ++j) {
            std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
            pushTriangle(mesh.indices, pole_index[static_cast<std::size_t>(cap)],
                         ring0[0] + static_cast<std::uint32_t>(j), ring0[0] + jn, reversed);
        }

        for (int k = 0; k + 1 < rings; ++k) {
            std::uint32_t const base_i = ring0[static_cast<std::size_t>(k)];
            std::uint32_t const base_ip1 = ring0[static_cast<std::size_t>(k + 1)];
            for (int j = 0; j < segments; ++j) {
                std::uint32_t const jj = static_cast<std::uint32_t>(j);
                std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
                std::uint32_t const a = base_i + jj;
                std::uint32_t const b = base_ip1 + jj;
                std::uint32_t const c = base_i + jn;
                std::uint32_t const d = base_ip1 + jn;
                pushTriangle(mesh.indices, a, b, c, reversed);
                pushTriangle(mesh.indices, c, b, d, reversed);
            }
        }
    }

    // Cylinder side: connects the top hemisphere's equator ring directly to
    // the bottom hemisphere's equator ring (both already have the correct
    // radial normal at theta=pi/2 -- see the header comment). Same pattern
    // as an unreversed (top-cap) band.
    std::uint32_t const top_eq = ring_base[0][static_cast<std::size_t>(rings - 1)];
    std::uint32_t const bot_eq = ring_base[1][static_cast<std::size_t>(rings - 1)];
    for (int j = 0; j < segments; ++j) {
        std::uint32_t const jj = static_cast<std::uint32_t>(j);
        std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
        std::uint32_t const a = top_eq + jj;
        std::uint32_t const b = bot_eq + jj;
        std::uint32_t const c = top_eq + jn;
        std::uint32_t const d = bot_eq + jn;
        pushTriangle(mesh.indices, a, b, c, false);
        pushTriangle(mesh.indices, c, b, d, false);
    }

    return mesh;
}

MeshData buildUvSphere(float radius_mm, int rings, int segments) {
    MeshData mesh;
    if (radius_mm <= 0.0f || rings < 2 || segments < 3) {
        return mesh;
    }

    double const r = radius_mm;
    int const interior_rings = rings - 1;  // theta = i*pi/rings, i = 1..rings-1

    mesh.vertices.reserve(static_cast<std::size_t>(interior_rings) * segments + 2);
    mesh.indices.reserve(6 * static_cast<std::size_t>(segments) * (rings - 1));

    std::uint32_t const north_pole = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(0.0, 0.0, r, 0.0, 0.0, 1.0));

    std::vector<std::uint32_t> ring_base(static_cast<std::size_t>(interior_rings));
    for (int i = 0; i < interior_rings; ++i) {
        double const theta = static_cast<double>(i + 1) * k_pi / rings;
        double const s = std::sin(theta);
        double const c = std::cos(theta);
        ring_base[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int j = 0; j < segments; ++j) {
            double const phi = static_cast<double>(j) * (2.0 * k_pi) / segments;
            double const nx = s * std::cos(phi);
            double const ny = s * std::sin(phi);
            double const nz = c;
            mesh.vertices.push_back(makeVertex(r * nx, r * ny, r * nz, nx, ny, nz));
        }
    }

    std::uint32_t const south_pole = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(0.0, 0.0, -r, 0.0, 0.0, -1.0));

    // North fan: unreversed (theta increases away from the pole, same
    // orientation as the ring-to-ring bands below).
    for (int j = 0; j < segments; ++j) {
        std::uint32_t const jj = static_cast<std::uint32_t>(j);
        std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
        pushTriangle(mesh.indices, north_pole, ring_base[0] + jj, ring_base[0] + jn, false);
    }

    // Middle bands: theta increases monotonically pole-to-pole through a
    // single continuous parametrization, so every band shares the same
    // (unreversed) orientation -- unlike the capsule's two independent,
    // mirrored hemisphere parametrizations.
    for (int i = 0; i + 1 < interior_rings; ++i) {
        std::uint32_t const base_i = ring_base[static_cast<std::size_t>(i)];
        std::uint32_t const base_ip1 = ring_base[static_cast<std::size_t>(i + 1)];
        for (int j = 0; j < segments; ++j) {
            std::uint32_t const jj = static_cast<std::uint32_t>(j);
            std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
            std::uint32_t const a = base_i + jj;
            std::uint32_t const b = base_ip1 + jj;
            std::uint32_t const c = base_i + jn;
            std::uint32_t const d = base_ip1 + jn;
            pushTriangle(mesh.indices, a, b, c, false);
            pushTriangle(mesh.indices, c, b, d, false);
        }
    }

    // South fan: reversed relative to the north fan -- the south pole is the
    // "far" end of the same monotonic sweep, so its fan orientation flips
    // (mirrors the capsule's bottom-cap fan derivation).
    std::uint32_t const last_ring = ring_base[static_cast<std::size_t>(interior_rings - 1)];
    for (int j = 0; j < segments; ++j) {
        std::uint32_t const jj = static_cast<std::uint32_t>(j);
        std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
        pushTriangle(mesh.indices, south_pole, last_ring + jj, last_ring + jn, true);
    }

    return mesh;
}

MeshData buildBoxMesh(float half_width_mm, float half_height_mm, float half_length_mm) {
    MeshData mesh;
    if (half_width_mm <= 0.0f || half_height_mm <= 0.0f || half_length_mm <= 0.0f) {
        return mesh;
    }

    double const hw = half_width_mm;   // +-x
    double const hh = half_height_mm;  // +-y
    double const hl = half_length_mm;  // +-z

    mesh.vertices.reserve(24);
    mesh.indices.reserve(36);

    // One face per outward normal, each with its own 4 vertices (hard edges,
    // no shared/averaged normals) -- (center, u, v, u_extent, v_extent) with
    // u cross v == normal, so the fixed (p0=-u-v, p1=+u-v, p2=+u+v, p3=-u+v)
    // corner order is CCW as seen from outside for every face alike.
    struct Face {
        double nx, ny, nz;
        double ux, uy, uz;
        double vx, vy, vz;
        double u_extent, v_extent, normal_extent;
    };
    std::array<Face, 6> const faces{{
        {1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, hh, hl, hw},   // +x
        {-1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 1.0, 0.0, hl, hh, hw},  // -x
        {0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 1.0, 0.0, 0.0, hl, hw, hh},   // +y
        {0.0, -1.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, hw, hl, hh},  // -y
        {0.0, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, hw, hh, hl},   // +z
        {0.0, 0.0, -1.0, 0.0, 1.0, 0.0, 1.0, 0.0, 0.0, hh, hw, hl},  // -z
    }};

    for (Face const& f : faces) {
        double const cx = f.nx * f.normal_extent;
        double const cy = f.ny * f.normal_extent;
        double const cz = f.nz * f.normal_extent;
        auto const corner = [&](double u_sign, double v_sign) {
            double const ux = f.ux * u_sign * f.u_extent;
            double const uy = f.uy * u_sign * f.u_extent;
            double const uz = f.uz * u_sign * f.u_extent;
            double const vx = f.vx * v_sign * f.v_extent;
            double const vy = f.vy * v_sign * f.v_extent;
            double const vz = f.vz * v_sign * f.v_extent;
            return makeVertex(cx + ux + vx, cy + uy + vy, cz + uz + vz, f.nx, f.ny, f.nz);
        };
        std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(corner(-1.0, -1.0));
        mesh.vertices.push_back(corner(1.0, -1.0));
        mesh.vertices.push_back(corner(1.0, 1.0));
        mesh.vertices.push_back(corner(-1.0, 1.0));
        pushTriangle(mesh.indices, base + 0, base + 1, base + 2, false);
        pushTriangle(mesh.indices, base + 0, base + 2, base + 3, false);
    }

    return mesh;
}

MeshData buildWedgeMesh(float half_width_mm, float half_height_mm, float half_length_mm) {
    MeshData mesh;
    if (half_width_mm <= 0.0f || half_height_mm <= 0.0f || half_length_mm <= 0.0f) {
        return mesh;
    }

    double const hx = half_width_mm;
    double const hy = half_height_mm;
    double const hz = half_length_mm;
    double const slant_length = std::sqrt((hx * hx) + (hy * hy));

    struct Point {
        double x, y, z;
    };
    Point const bottom_back{-hx, -hy, -hz};
    Point const bottom_front{-hx, -hy, hz};
    Point const inner_top_back{-hx, hy, -hz};
    Point const inner_top_front{-hx, hy, hz};
    Point const outer_top_back{hx, hy, -hz};
    Point const outer_top_front{hx, hy, hz};

    mesh.vertices.reserve(18);
    mesh.indices.reserve(24);

    auto const push_face = [&mesh](std::initializer_list<Point> corners, Point normal) {
        std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (Point const& corner : corners) {
            mesh.vertices.push_back(
                makeVertex(corner.x, corner.y, corner.z, normal.x, normal.y, normal.z));
        }
        std::uint32_t const count = static_cast<std::uint32_t>(corners.size());
        for (std::uint32_t k = 1; k + 1 < count; ++k) {
            pushTriangle(mesh.indices, base, base + k, base + k + 1, false);
        }
    };

    push_face({bottom_front, outer_top_front, inner_top_front}, {0.0, 0.0, 1.0});
    push_face({bottom_back, inner_top_back, outer_top_back}, {0.0, 0.0, -1.0});
    push_face({bottom_back, bottom_front, inner_top_front, inner_top_back}, {-1.0, 0.0, 0.0});
    push_face({inner_top_back, inner_top_front, outer_top_front, outer_top_back}, {0.0, 1.0, 0.0});
    push_face({bottom_back, outer_top_back, outer_top_front, bottom_front},
              {hy / slant_length, -hx / slant_length, 0.0});

    return mesh;
}

MeshData buildCone(float base_radius_mm, float height_mm, int segments) {
    MeshData mesh;
    if (base_radius_mm <= 0.0f || height_mm <= 0.0f || segments < 3) {
        return mesh;
    }

    double const r = base_radius_mm;
    double const h = height_mm;

    mesh.vertices.reserve(static_cast<std::size_t>(segments) * 6);
    mesh.indices.reserve(static_cast<std::size_t>(segments) * 6);

    for (int j = 0; j < segments; ++j) {
        double const phi0 = static_cast<double>(j) * (2.0 * k_pi) / segments;
        double const phi1 = static_cast<double>((j + 1) % segments) * (2.0 * k_pi) / segments;
        double const x0 = r * std::cos(phi0);
        double const y0 = r * std::sin(phi0);
        double const x1 = r * std::cos(phi1);
        double const y1 = r * std::sin(phi1);

        // Lateral face (apex, base[j], base[j+1]): the flat normal is cross(base[j] - apex,
        // base[j+1] - apex), which for increasing phi is a positive multiple of the cone's own
        // outward slant normal normalize(cos phi, sin phi, r/h) -- this vertex order is therefore
        // already CCW-outward, no reversal needed.
        double const ax = x0, ay = y0, az = -h;
        double const bx = x1, by = y1, bz = -h;
        double nx = ay * bz - az * by;
        double ny = az * bx - ax * bz;
        double nz = ax * by - ay * bx;
        double const nlen = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (nlen > 1e-12) {
            nx /= nlen;
            ny /= nlen;
            nz /= nlen;
        }

        std::uint32_t const side_base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(makeVertex(0.0, 0.0, h, nx, ny, nz));
        mesh.vertices.push_back(makeVertex(x0, y0, 0.0, nx, ny, nz));
        mesh.vertices.push_back(makeVertex(x1, y1, 0.0, nx, ny, nz));
        mesh.indices.push_back(side_base);
        mesh.indices.push_back(side_base + 1);
        mesh.indices.push_back(side_base + 2);

        // Base cap (center, base[j+1], base[j]): the reversed sweep direction relative to the
        // lateral face above flips the flat normal to point straight down (0, 0, -1), the cap's
        // own outward direction.
        std::uint32_t const cap_base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(makeVertex(0.0, 0.0, 0.0, 0.0, 0.0, -1.0));
        mesh.vertices.push_back(makeVertex(x1, y1, 0.0, 0.0, 0.0, -1.0));
        mesh.vertices.push_back(makeVertex(x0, y0, 0.0, 0.0, 0.0, -1.0));
        mesh.indices.push_back(cap_base);
        mesh.indices.push_back(cap_base + 1);
        mesh.indices.push_back(cap_base + 2);
    }

    return mesh;
}

MeshData buildCylinder(float radius_mm, float half_length_mm, int segments) {
    MeshData mesh;
    if (radius_mm <= 0.0f || half_length_mm <= 0.0f || segments < 3) {
        return mesh;
    }

    double const r = radius_mm;
    double const h = half_length_mm;

    mesh.vertices.reserve(static_cast<std::size_t>(segments) * 4 +
                          2 * (static_cast<std::size_t>(segments) + 1));
    mesh.indices.reserve(static_cast<std::size_t>(segments) * 12);

    // Side: one hard-edged quad per segment, unshared even with its neighbours (4 vertices, own
    // radial normal each) -- (top0, bot0, top1, bot1) matches buildCapsule's own cylinder-band
    // convention (a=top_j, b=bot_j, c=top_j+1, d=bot_j+1; triangles (a,b,c),(c,b,d)), already
    // verified outward-CCW there.
    for (int j = 0; j < segments; ++j) {
        double const phi0 = static_cast<double>(j) * (2.0 * k_pi) / segments;
        double const phi1 = static_cast<double>((j + 1) % segments) * (2.0 * k_pi) / segments;
        double const x0 = r * std::cos(phi0);
        double const y0 = r * std::sin(phi0);
        double const x1 = r * std::cos(phi1);
        double const y1 = r * std::sin(phi1);
        double const nx0 = std::cos(phi0);
        double const ny0 = std::sin(phi0);
        double const nx1 = std::cos(phi1);
        double const ny1 = std::sin(phi1);

        std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(makeVertex(x0, y0, h, nx0, ny0, 0.0));
        mesh.vertices.push_back(makeVertex(x0, y0, -h, nx0, ny0, 0.0));
        mesh.vertices.push_back(makeVertex(x1, y1, h, nx1, ny1, 0.0));
        mesh.vertices.push_back(makeVertex(x1, y1, -h, nx1, ny1, 0.0));
        pushTriangle(mesh.indices, base + 0, base + 1, base + 2, false);
        pushTriangle(mesh.indices, base + 2, base + 1, base + 3, false);
    }

    // Caps: one fan per end, own unshared center + a perimeter ring shared only within that fan
    // (same pole/ring scheme as buildCapsule's own cap fans) -- reversed for the bottom (sign ==
    // -1) so its flat normal points -z instead of +z.
    for (int cap = 0; cap < 2; ++cap) {
        double const sign = (cap == 0) ? 1.0 : -1.0;
        bool const reversed = (cap == 1);

        std::uint32_t const center_index = static_cast<std::uint32_t>(mesh.vertices.size());
        mesh.vertices.push_back(makeVertex(0.0, 0.0, sign * h, 0.0, 0.0, sign));
        std::uint32_t const ring_base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int j = 0; j < segments; ++j) {
            double const phi = static_cast<double>(j) * (2.0 * k_pi) / segments;
            double const x = r * std::cos(phi);
            double const y = r * std::sin(phi);
            mesh.vertices.push_back(makeVertex(x, y, sign * h, 0.0, 0.0, sign));
        }
        for (int j = 0; j < segments; ++j) {
            std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
            pushTriangle(mesh.indices, center_index, ring_base + static_cast<std::uint32_t>(j),
                         ring_base + jn, reversed);
        }
    }

    return mesh;
}

MeshData buildSphericalCapMesh(float rim_height, int segments, int rings) {
    MeshData mesh;
    if (!(rim_height > 0.0f) || rim_height > 1.0f || segments < 3 || rings < 1) {
        return mesh;
    }
    double const h = rim_height;
    double const sphere_radius = (1.0 + h * h) / (2.0 * h);
    double const max_polar = std::atan2(1.0, sphere_radius - h);

    mesh.vertices.reserve(static_cast<std::size_t>(rings) * segments + 1);
    mesh.indices.reserve(3 * static_cast<std::size_t>(segments) * (2 * rings - 1));

    std::uint32_t const pole = static_cast<std::uint32_t>(mesh.vertices.size());
    mesh.vertices.push_back(makeVertex(0.0, 0.0, 0.0, 0.0, 0.0, -1.0));

    std::vector<std::uint32_t> ring_base(static_cast<std::size_t>(rings));
    for (int i = 0; i < rings; ++i) {
        double const polar = static_cast<double>(i + 1) * max_polar / rings;
        double const s = std::sin(polar);
        double const c = std::cos(polar);
        bool const rim = i + 1 == rings;
        ring_base[static_cast<std::size_t>(i)] = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int j = 0; j < segments; ++j) {
            double const phi = static_cast<double>(j) * (2.0 * k_pi) / segments;
            double const nx = s * std::cos(phi);
            double const ny = s * std::sin(phi);
            double const nz = -c;
            double const x = rim ? std::cos(phi) : sphere_radius * nx;
            double const y = rim ? std::sin(phi) : sphere_radius * ny;
            double const z = rim ? h : sphere_radius * (1.0 - c);
            mesh.vertices.push_back(makeVertex(x, y, z, nx, ny, nz));
        }
    }

    for (int j = 0; j < segments; ++j) {
        std::uint32_t const jj = static_cast<std::uint32_t>(j);
        std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
        pushTriangle(mesh.indices, pole, ring_base[0] + jj, ring_base[0] + jn, true);
    }
    for (int i = 0; i + 1 < rings; ++i) {
        std::uint32_t const base_i = ring_base[static_cast<std::size_t>(i)];
        std::uint32_t const base_ip1 = ring_base[static_cast<std::size_t>(i + 1)];
        for (int j = 0; j < segments; ++j) {
            std::uint32_t const jj = static_cast<std::uint32_t>(j);
            std::uint32_t const jn = static_cast<std::uint32_t>((j + 1) % segments);
            std::uint32_t const a = base_i + jj;
            std::uint32_t const b = base_ip1 + jj;
            std::uint32_t const c = base_i + jn;
            std::uint32_t const d = base_ip1 + jn;
            pushTriangle(mesh.indices, a, b, c, true);
            pushTriangle(mesh.indices, c, b, d, true);
        }
    }
    return mesh;
}

}  // namespace unbound::render3d
