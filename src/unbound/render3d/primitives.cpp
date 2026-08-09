#include "src/unbound/render3d/primitives.hpp"

#include <array>
#include <cmath>
#include <cstddef>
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

MeshData buildBillboardQuad() {
    MeshData mesh;
    mesh.vertices = {
        makeVertex(-0.5, 0.0, -0.5, 0.0, 1.0, 0.0),
        makeVertex(-0.5, 0.0, 0.5, 0.0, 1.0, 0.0),
        makeVertex(0.5, 0.0, 0.5, 0.0, 1.0, 0.0),
        makeVertex(0.5, 0.0, -0.5, 0.0, 1.0, 0.0),
    };
    mesh.indices = {0, 1, 2, 0, 2, 3};
    return mesh;
}

}  // namespace unbound::render3d
