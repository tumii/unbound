/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/deployable_fall.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

#include "src/unbound/physics/entity.hpp"
#include "src/unbound/physics/impact_damage.hpp"
#include "src/unbound/physics/solid_set.hpp"
#include "src/unbound/world/floor_under.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_section.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/game/contact.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief Whether the point (`x`, `y`, `z`) mm lies in map solid or one of `solids` (the map's
///   structures and the other deployables).
/// \detail Only the solids whose grid box meets the point's padded box are tested: a solid that
///   contains the point has its bounding sphere, and so its grid box, around it.
bool blockedAt(GameMap const& map, SolidSet const& solids, double x, double y, double z) {
    if (pointInSolidColumn(map, x * mm, y * mm, z * mm)) return true;
    Vec3<double> const p{x, y, z};
    StructureBox const query{
        Vec3<double>{x - k_solid_query_pad_mm, y - k_solid_query_pad_mm, z - k_solid_query_pad_mm},
        Vec3<double>{x + k_solid_query_pad_mm, y + k_solid_query_pad_mm, z + k_solid_query_pad_mm}};
    bool blocked = false;
    forEachSolidCandidate(solids, query, [&](std::size_t i) {
        if (!blocked && structureContainsPoint(solids[i], p)) blocked = true;
    });
    return blocked;
}

/// \brief The floor below height `z` mm on the vertical line through (`x`, `y`): the highest of
///   floorUnder and the tops of `solids` (the map's structures and the other deployables) whose
///   column span there lies wholly at or below `z`; nullopt when none exists.
/// \detail Only the solids whose grid box meets the padded vertical line from far below up to `z`
///   are tested: a span at or below `z` lies inside its solid's bounding sphere, and so inside its
///   grid box. The highest top does not depend on the order the solids are visited in.
std::optional<double> floorBelowMm(GameMap const& map, SolidSet const& solids, double x, double y,
                                   double z) {
    std::optional<double> best;
    std::optional<IntervalBound> const floor = floorUnder(map, x * mm, y * mm, z * mm);
    if (floor.has_value()) best = floor->height_mm.numerical_value_in(mm);
    double const far_below_mm = -std::numeric_limits<double>::max();
    StructureBox const query{
        Vec3<double>{x - k_solid_query_pad_mm, y - k_solid_query_pad_mm, far_below_mm},
        Vec3<double>{x + k_solid_query_pad_mm, y + k_solid_query_pad_mm, z + k_solid_query_pad_mm}};
    forEachSolidCandidate(solids, query, [&](std::size_t i) {
        std::optional<ColumnSpan> const span = structureColumnSpan(solids[i], x, y);
        if (!span.has_value() || span->bottom_mm > z || span->top_mm > z) return;
        if (!best.has_value() || span->top_mm > *best) best = span->top_mm;
    });
    return best;
}

/// \brief `v` mm/s rounded to whole mm/s.
ExactSpeed exactSpeedFromMmPerS(double v) {
    return static_cast<std::int64_t>(std::llround(v)) * (mm / s);
}

/// \brief The whole-mm centre for (`x`, `y`, `z`) mm: the per-axis llround when that point is not
///   blocked, else the first unblocked of the eight floor/ceil corners around it (x outermost, z
///   innermost, floor before ceil), else the llround.
/// \detail A centre stopped just short of a surface-inclusive face would otherwise round onto
///   the face, and every later move from it would test as blocked.
Vec3Point<ExactLength> freeWholeMmCentre(GameMap const& map, SolidSet const& others, double x,
                                         double y, double z) {
    auto const exact = [](double a, double b, double c) {
        return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(a)),
                                      exactLengthFromMm(static_cast<std::int64_t>(b)),
                                      exactLengthFromMm(static_cast<std::int64_t>(c))};
    };
    double const rx = static_cast<double>(std::llround(x));
    double const ry = static_cast<double>(std::llround(y));
    double const rz = static_cast<double>(std::llround(z));
    if (!blockedAt(map, others, rx, ry, rz)) return exact(rx, ry, rz);
    for (double const ax : {std::floor(x), std::ceil(x)}) {
        for (double const ay : {std::floor(y), std::ceil(y)}) {
            for (double const az : {std::floor(z), std::ceil(z)}) {
                if (!blockedAt(map, others, ax, ay, az)) return exact(ax, ay, az);
            }
        }
    }
    return exact(rx, ry, rz);
}

}  // namespace

KilogramF64 deployableMass(DeployableState const& d) {
    return static_cast<double>(d.spawn.hitpoints_max) / k_deployable_hitpoints_per_kg * kg;
}

DeployableFallTick stepDeployableFall(DeployableState const& d, GameMap const& map,
                                      std::span<StructurePrimitive const> other_solids,
                                      TickPoint now, NanosecondI64 dt) {
    DeployableFallTick out{d, 0};
    if (!d.live.falling) return out;
    SolidSet const solids{map, other_solids};

    double const dt_s = mp_units::value_cast<double>(dt).numerical_value_in(s);
    double const hz = static_cast<double>(d.spawn.half_extents.z.numerical_value_in(mm));
    double cx = static_cast<double>(d.live.center.x.numerical_value_in(mm));
    double cy = static_cast<double>(d.live.center.y.numerical_value_in(mm));
    double cz = static_cast<double>(d.live.center.z.numerical_value_in(mm));
    double const vx = static_cast<double>(d.live.fall_velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(d.live.fall_velocity.y.numerical_value_in(mm / s));
    double const vz = static_cast<double>(d.live.fall_velocity.z.numerical_value_in(mm / s));

    Vec3<Acceleration> const drag = airDragAccel(
        k_deployable_air_drag, Vec3<Speed>{vx * (mm / s), vy * (mm / s), vz * (mm / s)});
    double const g = k_gravity.numerical_value_in(mm / (s * s));
    double v1x = vx + drag.x.numerical_value_in(mm / (s * s)) * dt_s;
    double v1y = vy + drag.y.numerical_value_in(mm / (s * s)) * dt_s;
    double v1z = vz + (drag.z.numerical_value_in(mm / (s * s)) - g) * dt_s;

    double const mx = v1x * dt_s;
    double const my = v1y * dt_s;
    double const mz = v1z * dt_s;
    double const length = std::sqrt(mx * mx + my * my + mz * mz);
    int const parts =
        std::max(1, static_cast<int>(std::ceil(length / k_deployable_fall_substep_mm)));
    double const px = mx / parts;
    double const py = my / parts;
    double const pz = mz / parts;

    bool move_x = true;
    bool move_y = true;
    bool move_z = true;
    bool falling = true;
    std::vector<double> contacts;
    for (int i = 0; i < parts && falling; ++i) {
        double const dx = move_x ? px : 0.0;
        double const dy = move_y ? py : 0.0;
        double const dz = move_z ? pz : 0.0;
        if (dx != 0.0 || dy != 0.0) {
            if (blockedAt(map, solids, cx + dx, cy + dy, cz)) {
                if (dx != 0.0) {
                    if (blockedAt(map, solids, cx + dx, cy, cz)) {
                        contacts.push_back(std::abs(v1x));
                        v1x = 0.0;
                        move_x = false;
                    } else {
                        cx += dx;
                    }
                }
                if (dy != 0.0) {
                    if (blockedAt(map, solids, cx, cy + dy, cz)) {
                        contacts.push_back(std::abs(v1y));
                        v1y = 0.0;
                        move_y = false;
                    } else {
                        cy += dy;
                    }
                }
            } else {
                cx += dx;
                cy += dy;
            }
        }
        double const bottom = cz - hz;
        std::optional<double> const floor = floorBelowMm(map, solids, cx, cy, bottom);
        if (!floor.has_value()) {
            falling = false;
            v1x = v1y = v1z = 0.0;
            break;
        }
        if (bottom + dz <= *floor) {
            cz = *floor + hz;
            contacts.push_back(std::max(0.0, -v1z));
            falling = false;
            v1x = v1y = v1z = 0.0;
            break;
        }
        if (dz > 0.0 && blockedAt(map, solids, cx, cy, cz + hz + dz)) {
            contacts.push_back(v1z);
            v1z = 0.0;
            move_z = false;
        } else {
            cz += dz;
        }
    }

    DeployableState& next = out.next;
    next.live.center = freeWholeMmCentre(map, solids, cx, cy, cz);
    next.live.falling = falling;
    next.live.fall_velocity =
        falling ? Vec3<ExactSpeed>{exactSpeedFromMmPerS(v1x), exactSpeedFromMmPerS(v1y),
                                   exactSpeedFromMmPerS(v1z)}
                : Vec3<ExactSpeed>{};

    KilogramF64 const mass = deployableMass(d);
    double demand = 0.0;
    for (double const w : contacts) demand += contactHitpoints(mass, 0.0, w * (mm / s));
    std::int32_t const removed =
        std::max(0, std::min(d.live.hitpoints, contactArmorHitpoints(demand)));
    if (removed > 0) {
        next.live.hitpoints -= removed;
        next.live.last_damage = now;
    }
    out.contact_hitpoints = removed;
    return out;
}

}  // namespace unbound
