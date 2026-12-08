/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/explosion_cover.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

#include "src/unbound/world/segment_solid.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {

CoverColumn agentCoverColumn(PlayerState const& agent) {
    Capsule const capsule = suitCapsule(agent.spawn.suit_type);
    double const r = capsule.radius_mm.numerical_value_in(mm);
    double const h = capsule.heightMm().numerical_value_in(mm);
    Vec3<double> const feet{static_cast<double>(agent.live.body.position.x.numerical_value_in(mm)),
                            static_cast<double>(agent.live.body.position.y.numerical_value_in(mm)),
                            static_cast<double>(agent.live.body.position.z.numerical_value_in(mm))};
    return CoverColumn{feet + Vec3<double>{0.0, 0.0, r}, feet + Vec3<double>{0.0, 0.0, h - r}, r};
}

double agentBlastDistanceMm(PlayerState const& agent, Vec3<double> const& centre_mm) {
    CoverColumn const col = agentCoverColumn(agent);
    Vec3<double> const axis_point{col.bottom_mm.x, col.bottom_mm.y,
                                  std::clamp(centre_mm.z, col.bottom_mm.z, col.top_mm.z)};
    Vec3<double> const offset = centre_mm - axis_point;
    return std::max(0.0, std::sqrt(dot(offset, offset)) - col.half_width_mm);
}

CoverColumn deployableCoverColumn(DeployableState const& deployable) {
    Vec3<double> const c{static_cast<double>(deployable.live.center.x.numerical_value_in(mm)),
                         static_cast<double>(deployable.live.center.y.numerical_value_in(mm)),
                         static_cast<double>(deployable.live.center.z.numerical_value_in(mm))};
    double const hx = static_cast<double>(deployable.spawn.half_extents.x.numerical_value_in(mm));
    double const hy = static_cast<double>(deployable.spawn.half_extents.y.numerical_value_in(mm));
    double const hz = static_cast<double>(deployable.spawn.half_extents.z.numerical_value_in(mm));
    return CoverColumn{c - Vec3<double>{0.0, 0.0, hz / 2.0}, c + Vec3<double>{0.0, 0.0, hz / 2.0},
                       std::min(hx, hy) / 2.0};
}

namespace {

/// \brief blastLineClear with the map's region plan boxes given (regionPlanBoxes(map)).
bool blastLineClearWith(GameMap const& map, std::span<RegionPlanBox const> region_boxes,
                        Vec3<double> const& centre_mm, Vec3<double> const& point_mm) {
    return segmentSolidLength(map, region_boxes, centre_mm, point_mm, k_cover_min_solid_mm) <
           k_cover_min_solid_mm;
}

}  // namespace

bool blastLineClear(GameMap const& map, Vec3<double> const& centre_mm,
                    Vec3<double> const& point_mm) {
    return blastLineClearWith(map, {}, centre_mm, point_mm);
}

double blastCoverage(GameMap const& map, Vec3<double> const& centre_mm, CoverColumn const& column) {
    double const wx = column.bottom_mm.x - centre_mm.x;
    double const wy = column.bottom_mm.y - centre_mm.y;
    double const w = std::hypot(wx, wy);
    Vec3<double> const side =
        w > 1.0 ? Vec3<double>{-wy / w, wx / w, 0.0} : Vec3<double>{1.0, 0.0, 0.0};
    Vec3<double> const rise = column.top_mm - column.bottom_mm;
    std::vector<RegionPlanBox> const region_boxes = regionPlanBoxes(map);
    int clear = 0;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            Vec3<double> const point = column.bottom_mm + rise * (static_cast<double>(i) / 2.0) +
                                       side * (static_cast<double>(j - 1) * column.half_width_mm);
            if (blastLineClearWith(map, region_boxes, centre_mm, point)) ++clear;
        }
    }
    return static_cast<double>(clear) / 9.0;
}

}  // namespace unbound
