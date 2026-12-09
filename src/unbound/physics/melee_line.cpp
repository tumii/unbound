/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/melee_line.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/world/jet_clearance.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/speed_lance.hpp"
#include "unbound/kinematics/suit.hpp"

namespace unbound {

namespace {

/// \brief An agent's capsule core segment and radius in double millimetres.
struct CoreSegment {
    Vec3<double> bottom;
    double length = 0.0;
    double radius = 0.0;
};

/// \brief The vertical core segment of `agent`'s suit capsule: from feet + radius up by the
///   segment length.
CoreSegment coreSegment(PlayerState const& agent) {
    Capsule const capsule = suitCapsule(agent.spawn.suit_type);
    double const radius = capsule.radius_mm.numerical_value_in(mm);
    auto const& p = agent.live.body.position;
    return CoreSegment{Vec3<double>{static_cast<double>(p.x.numerical_value_in(mm)),
                                    static_cast<double>(p.y.numerical_value_in(mm)),
                                    static_cast<double>(p.z.numerical_value_in(mm)) + radius},
                       capsule.segment_length_mm.numerical_value_in(mm), radius};
}

/// \brief The point of `segment`'s core nearest `point` (the vertical clamp of its height).
Vec3<double> nearestOnCore(CoreSegment const& segment, Vec3<double> const& point) {
    double const along = std::clamp(point.z - segment.bottom.z, 0.0, segment.length);
    return Vec3<double>{segment.bottom.x, segment.bottom.y, segment.bottom.z + along};
}

/// \brief Euclidean length of `v`.
double lengthOf(Vec3<double> const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

/// \brief `v` scaled by `factor`.
Vec3<double> scaled(Vec3<double> const& v, double factor) {
    return Vec3<double>{v.x * factor, v.y * factor, v.z * factor};
}

}  // namespace

// The origin uses this tick's view look (speedLanceAxis) while an authored swing uses its latched
// look; the origin is clamped into the attacker's capsule, so the difference stays inside the body.
bool meleeLineClear(GameMap const& map, PlayerState const& attacker, PlayerState const& target) {
    Vec3<Length> const butt = speedLanceAxis(attacker).butt;
    Vec3<double> origin{butt.x.numerical_value_in(mm), butt.y.numerical_value_in(mm),
                        butt.z.numerical_value_in(mm)};
    CoreSegment const own = coreSegment(attacker);
    Vec3<double> const own_near = nearestOnCore(own, origin);
    Vec3<double> const offset{origin.x - own_near.x, origin.y - own_near.y, origin.z - own_near.z};
    double const offset_length = lengthOf(offset);
    double const inner = own.radius - 1.0;
    if (offset_length > inner) {
        Vec3<double> const pulled = scaled(offset, inner / offset_length);
        origin = Vec3<double>{own_near.x + pulled.x, own_near.y + pulled.y, own_near.z + pulled.z};
    }

    CoreSegment const other = coreSegment(target);
    Vec3<double> const target_near = nearestOnCore(other, origin);
    Vec3<double> const to_target{target_near.x - origin.x, target_near.y - origin.y,
                                 target_near.z - origin.z};
    double const distance = lengthOf(to_target);
    if (distance <= other.radius) return true;
    return !clearanceAlong(map, origin, scaled(to_target, 1.0 / distance), distance - other.radius,
                           k_melee_line_step_mm, 0.0)
                .hit;
}

}  // namespace unbound
