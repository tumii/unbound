#include "src/fpsz/physics/layer_contact.hpp"

#include <algorithm>
#include <cmath>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/world/layer_sample.hpp"

namespace fpsz {

namespace {

LayerPlane toPlane(LayerFace const& face) {
    return LayerPlane{face.height_mm, Vec3<double>{face.normal_x, face.normal_y, face.normal_z}};
}

// Two outward normals this aligned line the same physical face -- the rim cells
// of one shaft wall carry a bit-identical baked normal, so this only has to
// absorb the arithmetic of re-normalizing it.
constexpr double k_same_face_cos = 0.999999;

// The vertical plane one wall cell presents: `offset_mm` is dot(p, normal) for
// every p on it.
struct WallPlane {
    Vec3<double> normal;
    double offset_mm = 0.0;
};

// The solve treats a face as VERTICAL: only the horizontal part of the baked
// normal defines the plane, and the cell-boundary offset below assumes the same.
// map_compile enforces horizontal wall normals, so this is exact today; a tilted
// record would silently flatten here. nullopt for a degenerate normal, which
// presents no vertical face to resolve against.
std::optional<WallPlane> wallPlane(FootprintWallHit const& hit, double half_cell_mm) {
    double const nx = hit.face.normal_x;
    double const ny = hit.face.normal_y;
    double const horizontal = std::sqrt(nx * nx + ny * ny);
    if (horizontal <= 1e-6) return std::nullopt;

    Vec3<double> const normal{nx / horizontal, ny / horizontal, 0.0};
    double const column_x = hit.column_x_mm.numerical_value_in(mm);
    double const column_y = hit.column_y_mm.numerical_value_in(mm);
    // The column owns half a cell each way, so this is how far along the normal
    // the tightest plane containing that square sits.
    double const reach = half_cell_mm * (std::abs(normal.x) + std::abs(normal.y));
    return WallPlane{normal, column_x * normal.x + column_y * normal.y + reach};
}

double planeDistanceMm(WallPlane const& plane, Vec3<Length> const& p) {
    return p.x.numerical_value_in(mm) * plane.normal.x +
           p.y.numerical_value_in(mm) * plane.normal.y - plane.offset_mm;
}

double halfCellMm(GameMap const& map) { return map.cell_size_m * 500.0; }

}  // namespace

LayerContact classifyLayerContact(GameMap const& map, MilliMeterF64 x_mm, MilliMeterF64 y_mm,
                                  MilliMeterF64 z_mm, std::optional<std::size_t> bearing_layer) {
    // The same tolerance step() calls a body grounded within: a face the sim
    // treats as underfoot must classify as the support, never as a ceiling.
    ColumnSample const column =
        sampleColumn(map, x_mm, y_mm, z_mm, k_ground_epsilon_mm * mm, bearing_layer);

    LayerContact contact;
    if (column.support.has_value()) {
        contact.ground = toPlane(*column.support);
        contact.ground_layer = column.support->layer;
        if (column.ceiling.has_value()) {
            LayerPlane ceiling = toPlane(*column.ceiling);
            ceiling.normal = -ceiling.normal;  // the void, and the body, are below it
            contact.ceiling = ceiling;
        }
    }
    return contact;
}

std::vector<WallContact> sweepWallContacts(GameMap const& map, Vec3<Length> const& start,
                                           Vec3<Length> const& end, WallFootprint const& footprint,
                                           double* hit_t) {
    double const start_x = start.x.numerical_value_in(mm);
    double const start_y = start.y.numerical_value_in(mm);
    double const end_x = end.x.numerical_value_in(mm);
    double const end_y = end.y.numerical_value_in(mm);
    double const radius_mm = footprint.radius.numerical_value_in(mm);

    // One probe covering the whole swept path: centred on the motion, widened by
    // half its length, and spanning the z the footprint occupies at either end.
    double const half_span = 0.5 * std::hypot(end_x - start_x, end_y - start_y);
    MilliMeterF64 const z_low = std::min(start.z, end.z) - footprint.drop;
    MilliMeterF64 const z_high = std::max(start.z, end.z) + footprint.rise;
    std::vector<FootprintWallHit> const hits =
        sampleFootprintWalls(map, (0.5 * (start_x + end_x)) * mm, (0.5 * (start_y + end_y)) * mm,
                             (radius_mm + half_span) * mm, z_low, z_high);
    if (hits.empty()) return {};

    struct Candidate {
        Vec3<double> normal;
        double distance_start = 0.0;
        double distance_end = 0.0;
        double travel = 0.0;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(hits.size());
    double const half_cell_mm = halfCellMm(map);
    double earliest = 1.0;
    for (FootprintWallHit const& hit : hits) {
        std::optional<WallPlane> const plane = wallPlane(hit, half_cell_mm);
        if (!plane.has_value()) continue;
        double const distance_start = planeDistanceMm(*plane, start);
        if (distance_start < 0.0) continue;  // behind a one-sided face
        double const distance_end = planeDistanceMm(*plane, end);
        if (distance_end >= radius_mm) continue;

        double const travel = distance_start <= radius_mm
                                  ? 0.0
                                  : (distance_start - radius_mm) / (distance_start - distance_end);
        candidates.push_back(Candidate{plane->normal, distance_start, distance_end, travel});
        earliest = std::min(earliest, travel);
    }

    std::vector<WallContact> contacts;
    contacts.reserve(candidates.size());
    for (Candidate const& candidate : candidates) {
        // Only the faces met at the earliest crossing: the sweep stops there, so
        // anything reached later this tick is next tick's contact.
        if (candidate.travel > earliest) continue;
        double const distance = candidate.distance_start +
                                (candidate.distance_end - candidate.distance_start) * earliest;
        Length const penetration = std::max(0.0, radius_mm - distance) * mm;
        auto const same = std::find_if(contacts.begin(), contacts.end(), [&](WallContact const& c) {
            return dot(c.normal, candidate.normal) > k_same_face_cos;
        });
        if (same == contacts.end()) {
            contacts.push_back(WallContact{candidate.normal, penetration});
        } else if (penetration > same->penetration) {
            same->penetration = penetration;
        }
    }
    if (contacts.empty()) return {};
    *hit_t = earliest;
    return contacts;
}

WallSupport classifyWallSupport(GameMap const& map, Vec3<Length> const& position,
                                WallFootprint const& footprint, bool ski_held, bool was_attached) {
    double const radius_mm = footprint.radius.numerical_value_in(mm);
    double const band_mm =
        ski_held ? (was_attached ? k_support_detach_mm : k_support_attach_mm) : k_ground_epsilon_mm;
    std::vector<FootprintWallHit> const hits =
        sampleFootprintWalls(map, position.x, position.y, (radius_mm + band_mm) * mm,
                             position.z - footprint.drop, position.z + footprint.rise);

    double const half_cell_mm = halfCellMm(map);
    WallSupport support;
    double best_gap_mm = 0.0;
    for (FootprintWallHit const& hit : hits) {
        std::optional<WallPlane> const plane = wallPlane(hit, half_cell_mm);
        if (!plane.has_value()) continue;
        if (!ski_held && plane->normal.z < k_walk_support_cos) continue;
        if (!was_attached && plane->normal.z < -k_attach_overhang_slack) continue;

        double const distance = planeDistanceMm(*plane, position);
        if (distance < 0.0) continue;  // behind a one-sided face
        double const gap_mm = distance - radius_mm;
        if (gap_mm > band_mm) continue;
        if (support.supported && gap_mm >= best_gap_mm) continue;

        support.supported = true;
        support.normal = plane->normal;
        support.gap_mm = std::max(0.0, gap_mm);
        best_gap_mm = gap_mm;
    }
    return support;
}

}  // namespace fpsz
