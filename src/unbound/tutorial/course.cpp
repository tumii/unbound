#include "src/unbound/tutorial/course.hpp"

#include <algorithm>
#include <cmath>

#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound::tutorial {

namespace {

constexpr std::array<BlockKind, 3> k_blockers_1 = {BlockKind::k_plain, BlockKind::k_plain,
                                                   BlockKind::k_plain};
constexpr std::array<BlockKind, 1> k_blockers_2 = {BlockKind::k_shielded};
constexpr std::array<BlockKind, 4> k_blockers_3 = {BlockKind::k_plain, BlockKind::k_shielded,
                                                   BlockKind::k_plain, BlockKind::k_shielded};

/// \brief `value_mm` rounded to the nearest whole millimetre as an ExactLength.
ExactLength roundedMm(double value_mm) { return exactLengthFromMm(std::llround(value_mm)); }

/// \brief The index of the first zone in `map.zones` named `name`, or nullopt.
std::optional<std::size_t> findZone(GameMap const& map, std::string_view name) {
    for (std::size_t i = 0; i < map.zones.size(); ++i) {
        if (map.zones[i].name == name) return i;
    }
    return std::nullopt;
}

/// \brief The index of the first spawn zone in `map.spawn_zones` linked to zone `zone_index`.
std::optional<std::size_t> firstLinkedSpawn(GameMap const& map, std::size_t zone_index) {
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        if (map.spawn_zones[i].zone_index == static_cast<std::int32_t>(zone_index)) return i;
    }
    return std::nullopt;
}

/// \brief One name the course needs, and whether that zone must carry a z span.
struct RequiredZone {
    std::string name;
    bool needs_span = false;
    std::optional<std::size_t> blocker_group;
};

/// \brief Every required course zone name in resolveCourseMap's documented order.
std::vector<RequiredZone> requiredZones() {
    std::vector<RequiredZone> out;
    for (std::size_t p = 0; p < k_phase_count; ++p) {
        if (auto const name = targetZoneName(static_cast<Phase>(p))) {
            out.push_back(RequiredZone{std::string(*name), true, std::nullopt});
        }
    }
    out.push_back(RequiredZone{std::string(k_start_zone_name), false, std::nullopt});
    out.push_back(RequiredZone{std::string(k_boss_zone_name), false, std::nullopt});
    out.push_back(RequiredZone{std::string(k_valley_zone_name), true, std::nullopt});
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        out.push_back(RequiredZone{std::string(blockerZoneName(g)), true, g});
    }
    return out;
}

}  // namespace

std::span<BlockKind const> blockerSet(std::size_t group) {
    switch (group) {
        case 0:
            return k_blockers_1;
        case 1:
            return k_blockers_2;
        default:
            return k_blockers_3;
    }
}

std::vector<DeployableState> blockerDeployables(std::size_t group, RegionAabbMm const& box,
                                                ZSpanMm const& span) {
    std::span<BlockKind const> const kinds = blockerSet(group);
    double const n = static_cast<double>(kinds.size());
    double const pitch_mm = (box.max_x_mm - box.min_x_mm) / n;
    double const center_y_mm = 0.5 * (box.min_y_mm + box.max_y_mm);
    double const center_z_mm = 0.5 * (span.min_mm + span.max_mm);
    double const half_y_mm = 0.5 * (box.max_y_mm - box.min_y_mm);
    double const half_z_mm = 0.5 * (span.max_mm - span.min_mm);
    std::vector<DeployableState> out;
    out.reserve(kinds.size());
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        DeployableState state;
        double const center_x_mm = box.min_x_mm + (static_cast<double>(i) + 0.5) * pitch_mm;
        state.spawn.center = Vec3Point<ExactLength>{roundedMm(center_x_mm), roundedMm(center_y_mm),
                                                    roundedMm(center_z_mm)};
        state.spawn.half_extents = Vec3<ExactLength>{roundedMm(k_block_half_thickness_mm),
                                                     roundedMm(half_y_mm), roundedMm(half_z_mm)};
        state.spawn.yaw = 0;
        state.spawn.team_id = 0;
        state.spawn.owner = 0;
        bool const shielded = kinds[i] == BlockKind::k_shielded;
        state.live.hitpoints = shielded ? k_shielded_block_hitpoints : 1;
        state.spawn.hitpoints_max = state.live.hitpoints;
        state.live.shield = shielded ? k_shielded_block_shield : 0;
        state.spawn.shield_max = state.live.shield;
        out.push_back(state);
    }
    return out;
}

bool meleeReachesBlock(MeleeSwingEvent const& swing, suit::SuitType suit, weapon::WeaponType melee,
                       DeployableState const& block) {
    double const px = static_cast<double>(toMillimeters(swing.position.x));
    double const py = static_cast<double>(toMillimeters(swing.position.y));
    double const pz = static_cast<double>(toMillimeters(swing.position.z)) +
                      0.5 * toMillimetersF64(suitCapsule(suit).heightMm());
    auto const nearest = [](double p, ExactLength center, ExactLength half) {
        double const c = static_cast<double>(toMillimeters(center));
        double const h = static_cast<double>(toMillimeters(half));
        return std::clamp(p, c - h, c + h);
    };
    double const vx = nearest(px, block.spawn.center.x, block.spawn.half_extents.x) - px;
    double const vy = nearest(py, block.spawn.center.y, block.spawn.half_extents.y) - py;
    double const vz = nearest(pz, block.spawn.center.z, block.spawn.half_extents.z) - pz;
    double const dist = std::sqrt(vx * vx + vy * vy + vz * vz);
    weapon::Melee const& spec = meleeOf(melee);
    if (dist > toMillimetersF64(spec.range)) return false;
    if (dist < 1.0) return true;
    Vec3<double> const f =
        aimDirFromYawPitch(yawFromQuantum(swing.yaw), pitchFromQuantum(swing.pitch));
    return f.x * vx + f.y * vy + f.z * vz >= spec.half_angle_cos * dist;
}

CourseMap resolveCourseMap(GameMap const& map) {
    CourseMap course;
    std::vector<RequiredZone> const required = requiredZones();
    std::vector<std::optional<std::size_t>> found;
    found.reserve(required.size());
    for (RequiredZone const& r : required) {
        found.push_back(findZone(map, r.name));
        if (!found.back().has_value()) {
            course.problems.push_back("course zone \"" + r.name + "\" missing");
        }
    }
    for (std::size_t i = 0; i < required.size(); ++i) {
        if (found[i].has_value() && map.zones[*found[i]].kind != MapZoneKind::k_course) {
            course.problems.push_back("zone \"" + required[i].name + "\" is not a course zone");
        }
    }
    for (std::size_t i = 0; i < required.size(); ++i) {
        if (found[i].has_value() && required[i].needs_span &&
            !map.zones[*found[i]].z_span.has_value()) {
            course.problems.push_back("course zone \"" + required[i].name + "\" needs a z span");
        }
    }
    for (std::size_t i = 0; i < required.size(); ++i) {
        if (!found[i].has_value() || !required[i].blocker_group.has_value()) continue;
        std::size_t const n = blockerSet(*required[i].blocker_group).size();
        RegionAabbMm const box = planShapeAabbMm(map.zones[*found[i]].footprint, map.region_points);
        if (box.max_x_mm - box.min_x_mm <
            static_cast<double>(n) * 2.0 * k_block_half_thickness_mm) {
            course.problems.push_back("course zone \"" + required[i].name +
                                      "\" is too narrow for its " + std::to_string(n) + " blocks");
        }
    }

    for (std::size_t p = 0; p < k_phase_count; ++p) {
        if (auto const name = targetZoneName(static_cast<Phase>(p))) {
            course.target_zone[p] = findZone(map, *name);
            if (course.target_zone[p].has_value()) {
                course.respawn_after[p] = firstLinkedSpawn(map, *course.target_zone[p]);
            }
        }
    }
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        course.blocker_zone[g] = findZone(map, blockerZoneName(g)).value_or(0);
    }
    course.valley_zone = findZone(map, k_valley_zone_name).value_or(0);

    for (std::string_view const name : {k_start_zone_name, k_boss_zone_name}) {
        std::optional<std::size_t> const zone = findZone(map, name);
        if (!zone.has_value()) continue;
        std::optional<std::size_t> const spawn = firstLinkedSpawn(map, *zone);
        if (!spawn.has_value()) {
            course.problems.push_back("no spawn zone linked to \"" + std::string(name) + "\"");
            continue;
        }
        if (name == k_start_zone_name) {
            course.start_spawn = *spawn;
        } else {
            course.boss_spawn = *spawn;
        }
    }
    return course;
}

}  // namespace unbound::tutorial
