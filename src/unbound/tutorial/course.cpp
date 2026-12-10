/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/tutorial/course.hpp"

#include <algorithm>
#include <cmath>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/rubber_patch.hpp"
#include "unbound/kinematics/rubber_patch.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound::tutorial {

namespace {

constexpr std::array<BlockKind, 1> k_plain_one = {BlockKind::k_plain};
constexpr std::array<BlockKind, 1> k_shielded_one = {BlockKind::k_shielded};
constexpr std::array<BlockKind, 2> k_plain_and_shielded = {BlockKind::k_plain,
                                                           BlockKind::k_shielded};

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
        auto const name = targetZoneName(static_cast<Phase>(p));
        if (!name.has_value()) continue;
        if (std::ranges::any_of(out, [&](RequiredZone const& r) { return r.name == *name; })) {
            continue;
        }
        out.push_back(RequiredZone{std::string(*name), true, std::nullopt});
    }
    out.push_back(RequiredZone{std::string(k_start_zone_name), false, std::nullopt});
    out.push_back(RequiredZone{std::string(k_boss_zone_name), false, std::nullopt});
    out.push_back(RequiredZone{std::string(k_valley_zone_name), true, std::nullopt});
    out.push_back(RequiredZone{std::string(k_bowl_zone_name), true, std::nullopt});
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        out.push_back(RequiredZone{std::string(blockerZoneName(g)), true, g});
    }
    for (Booth const& b : booths()) {
        out.push_back(RequiredZone{boothZoneName(b), true, std::nullopt});
    }
    for (std::string_view const name : {k_bot_heavy_zone_name, k_bot_medium_a_zone_name,
                                        k_bot_medium_b_zone_name, k_bot_ring_zone_name}) {
        out.push_back(RequiredZone{std::string(name), true, std::nullopt});
    }
    out.push_back(RequiredZone{std::string(k_crater_glow_zone_name), true, std::nullopt});
    out.push_back(RequiredZone{std::string(k_core_stand_zone_name), false, std::nullopt});
    out.push_back(RequiredZone{std::string(k_deep_stand_zone_name), false, std::nullopt});
    out.push_back(RequiredZone{std::string(k_pipe_hole_zone_name), true, std::nullopt});
    return out;
}

static_assert(static_cast<std::size_t>(weapon::WeaponType::k_flag_throw) + 1 ==
                  static_cast<std::size_t>(weapon::WeaponType::k_count),
              "k_flag_throw is the last WeaponType, so every weapon booth lies before it");

/// \brief The number of weapon booths: every WeaponType after k_none and before k_flag_throw.
constexpr std::size_t k_weapon_booth_count =
    static_cast<std::size_t>(weapon::WeaponType::k_flag_throw) - 1;

/// \brief The number of k_arm_weapon booths: every small-category weapon.
constexpr std::size_t countSmallWeapons() {
    std::size_t n = 0;
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        if (weapon::category(static_cast<weapon::WeaponType>(i)) ==
            weapon::WeaponCategoryType::k_small) {
            ++n;
        }
    }
    return n;
}

/// \brief The number of booths: the weapon booths, the three armours, the arm-weapon booths.
constexpr std::size_t k_booth_count = k_weapon_booth_count + 3 + countSmallWeapons();

/// \brief The booths() table: every weapon from k_sword up to (not including) k_flag_throw, then
///   the three armours, then one arm booth per small-category weapon.
constexpr std::array<Booth, k_booth_count> makeBooths() {
    std::array<Booth, k_booth_count> out{};
    for (std::size_t i = 0; i < k_weapon_booth_count; ++i) {
        out[i] = Booth{BoothKind::k_weapon, static_cast<weapon::WeaponType>(i + 1),
                       suit::SuitType::k_light};
    }
    out[k_weapon_booth_count] =
        Booth{BoothKind::k_suit, weapon::WeaponType::k_none, suit::SuitType::k_light};
    out[k_weapon_booth_count + 1] =
        Booth{BoothKind::k_suit, weapon::WeaponType::k_none, suit::SuitType::k_medium};
    out[k_weapon_booth_count + 2] =
        Booth{BoothKind::k_suit, weapon::WeaponType::k_none, suit::SuitType::k_heavy};
    std::size_t next = k_weapon_booth_count + 3;
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (weapon::category(w) == weapon::WeaponCategoryType::k_small) {
            out[next++] = Booth{BoothKind::k_arm_weapon, w, suit::SuitType::k_light};
        }
    }
    return out;
}

constexpr std::array<Booth, k_booth_count> k_booths = makeBooths();

/// \brief The inventory slot a weapon booth fills: by weapon::category; a side arm the lowest
///   numbered position of `weapons` already holding a side arm, else k_weapon_1.
std::size_t boothSlot(weapon::WeaponType w,
                      std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons) {
    switch (weapon::category(w)) {
        case weapon::WeaponCategoryType::k_side_arm: {
            std::size_t const first = static_cast<std::size_t>(InventorySlot::k_weapon_1);
            std::size_t const last = static_cast<std::size_t>(InventorySlot::k_weapon_4);
            for (std::size_t i = first; i <= last; ++i) {
                if (weapons[i] != weapon::WeaponType::k_none &&
                    weapon::category(weapons[i]) == weapon::WeaponCategoryType::k_side_arm) {
                    return i;
                }
            }
            return first;
        }
        case weapon::WeaponCategoryType::k_small:
            return static_cast<std::size_t>(InventorySlot::k_weapon_2);
        case weapon::WeaponCategoryType::k_medium:
            return static_cast<std::size_t>(InventorySlot::k_weapon_3);
        case weapon::WeaponCategoryType::k_large:
            return static_cast<std::size_t>(InventorySlot::k_weapon_4);
        case weapon::WeaponCategoryType::k_arm:
            return static_cast<std::size_t>(InventorySlot::k_arm);
        default:
            return static_cast<std::size_t>(InventorySlot::k_melee);
    }
}

}  // namespace

std::span<Booth const> booths() { return k_booths; }

std::string boothZoneName(Booth const& b) {
    if (b.kind == BoothKind::k_suit) return "booth_suit_" + std::string(suit::name(b.suit));
    if (b.kind == BoothKind::k_arm_weapon)
        return "booth_arm_" + std::string(weapon::name(b.weapon));
    return "booth_" + std::string(weapon::name(b.weapon));
}

BoothResult boothEquip(Booth const& booth, suit::SuitType suit,
                       std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
                       std::uint8_t current_slot) {
    std::size_t const slot = booth.kind == BoothKind::k_arm_weapon
                                 ? static_cast<std::size_t>(InventorySlot::k_arm)
                                 : boothSlot(booth.weapon, weapons);
    std::array<weapon::WeaponType, k_inventory_slot_count> next = weapons;
    next[slot] = booth.weapon;
    if (validateLoadout(Loadout{suit, next})) {
        bool const arm = slot == static_cast<std::size_t>(InventorySlot::k_arm);
        return BoothResult{BoothRefusal::k_none, next,
                           arm ? current_slot : static_cast<std::uint8_t>(slot)};
    }
    BoothRefusal const reason = validateLoadout(Loadout{suit::SuitType::k_medium, next})
                                    ? BoothRefusal::k_needs_medium
                                    : BoothRefusal::k_needs_heavy;
    return BoothResult{reason, weapons, current_slot};
}

// ISSUE 26-12-11-01 Arm weapon booths never explain the guided toggle
bool boothRaisesLaserPopup(Booth const& booth) {
    return booth.kind == BoothKind::k_weapon &&
           weapon::category(booth.weapon) == weapon::WeaponCategoryType::k_large;
}

std::optional<ui::TutorialPopupKind> boothPopup(Booth const& booth) {
    if (booth.kind == BoothKind::k_suit) return std::nullopt;
    weapon::WeaponType const w = booth.weapon;
    if (booth.kind == BoothKind::k_weapon && w == weapon::WeaponType::k_boom_blaster) {
        return ui::TutorialPopupKind::k_boom_blaster;
    }
    if (w == weapon::WeaponType::k_shock_baton) return ui::TutorialPopupKind::k_shock_payload;
    if (weapon::isArmThrowable(w)) {
        if (weapon::payload(w) == weapon::PayloadType::k_shock) {
            return ui::TutorialPopupKind::k_shock_payload;
        }
        if (weapon::payload(w) == weapon::PayloadType::k_impulse) {
            return ui::TutorialPopupKind::k_impulse_payload;
        }
        return std::nullopt;
    }
    if (w == weapon::WeaponType::k_protector) return ui::TutorialPopupKind::k_protector;
    if (w == weapon::WeaponType::k_marker) return ui::TutorialPopupKind::k_marker;
    bool const to_arm = booth.kind == BoothKind::k_arm_weapon ||
                        weapon::category(w) == weapon::WeaponCategoryType::k_arm;
    ArmItem const item = armItemForWeapon(w);
    if (to_arm && (item == ArmItem::k_weapon || item == ArmItem::k_grapple)) {
        return ui::TutorialPopupKind::k_arm_weapons;
    }
    return std::nullopt;
}

BoothResult suitSwapWeapons(std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
                            suit::SuitType suit, std::uint8_t current_slot) {
    constexpr auto k_arm_index = static_cast<std::size_t>(InventorySlot::k_arm);
    std::array<weapon::WeaponType, k_inventory_slot_count> next = weapons;
    std::size_t const positions = suit::weaponPositionCount(suit);
    for (std::size_t n = positions + 1; n < k_arm_index; ++n) next[n] = weapon::WeaponType::k_none;
    if (!validateLoadout(Loadout{suit, next})) next[k_arm_index] = weapon::WeaponType::k_none;
    bool const keep = current_slot < k_inventory_slot_count && current_slot != k_arm_index &&
                      next[current_slot] != weapon::WeaponType::k_none;
    return BoothResult{BoothRefusal::k_none, next, keep ? current_slot : defaultSpawnSlot(next)};
}

std::span<BlockKind const> blockerSet(std::size_t group) {
    switch (group) {
        case 2:
            return k_shielded_one;
        case 3:
            return k_plain_and_shielded;
        default:
            return k_plain_one;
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
        state.live.center = Vec3Point<ExactLength>{roundedMm(center_x_mm), roundedMm(center_y_mm),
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
    double const vx = nearest(px, block.live.center.x, block.spawn.half_extents.x) - px;
    double const vy = nearest(py, block.live.center.y, block.spawn.half_extents.y) - py;
    double const vz = nearest(pz, block.live.center.z, block.spawn.half_extents.z) - pz;
    double const dist = std::sqrt(vx * vx + vy * vy + vz * vz);
    weapon::Melee const& spec = meleeOf(melee);
    if (dist > toMillimetersF64(spec.range)) return false;
    if (dist < 1.0) return true;
    Vec3<double> const f =
        aimDirFromYawPitch(yawFromQuantum(swing.yaw), pitchFromQuantum(swing.pitch));
    return f.x * vx + f.y * vy + f.z * vz >= spec.half_angle_cos * dist;
}

bool techniqueUsed(CompletionRule rule, std::optional<PlayerState> const& prev,
                   PlayerState const& ego, std::span<DamageEvent const> damage,
                   std::span<RubberPatch const> patches, TickPoint now) {
    switch (rule) {
        case CompletionRule::k_in_zone_after_wall_ride:
            return ego.live.body.ski_locked;
        case CompletionRule::k_in_zone_after_blast_jump:
            return std::ranges::any_of(damage, [&](DamageEvent const& d) {
                return d.source == DamageSource::k_explosion &&
                       d.source_owner == ego.spawn.agent_id && d.target_agent == ego.spawn.agent_id;
            });
        case CompletionRule::k_in_zone_after_rubber_bounce: {
            if (!prev.has_value()) return false;
            double const min_bounce_mm_s = k_rubber_min_bounce_speed.numerical_value_in(mm / s);
            double const prev_vz =
                static_cast<double>(prev->live.body.velocity.z.numerical_value_in(mm / s));
            if (prev_vz > -min_bounce_mm_s) return false;
            if (ego.live.body.velocity.z.numerical_value_in(mm / s) <= 0) return false;
            Vec3Point<ExactLength> const& feet = ego.live.body.position;
            return std::ranges::any_of(patches, [&](RubberPatch const& p) {
                if (!rubberPatchActive(p, now)) return false;
                double const dx = static_cast<double>(toMillimeters(feet.x - p.center.x));
                double const dy = static_cast<double>(toMillimeters(feet.y - p.center.y));
                double const dz = static_cast<double>(toMillimeters(feet.z - p.center.z));
                double const reach =
                    rubberPatchRadius(p).numerical_value_in(mm) + k_rubber_touch_margin_mm;
                return dx * dx + dy * dy + dz * dz <= reach * reach;
            });
        }
        case CompletionRule::k_in_zone_after_grapple:
            return ego.live.grapple.phase == GrapplePhase::k_attached;
        case CompletionRule::k_in_zone_after_dash:
            return prev.has_value() &&
                   ego.live.vitals.overcharge_remaining_ns >
                       prev->live.vitals.overcharge_remaining_ns &&
                   std::ranges::none_of(damage, [&](DamageEvent const& d) {
                       return d.target_agent == ego.spawn.agent_id;
                   });
        default:
            return false;
    }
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
        if (auto const name = faceZoneName(static_cast<Phase>(p))) {
            course.face_zone[p] = findZone(map, *name);
        }
    }
    for (std::size_t g = 0; g < k_blocker_group_count; ++g) {
        course.blocker_zone[g] = findZone(map, blockerZoneName(g)).value_or(0);
    }
    course.valley_zone = findZone(map, k_valley_zone_name).value_or(0);
    course.bowl_zone = findZone(map, k_bowl_zone_name).value_or(0);
    for (Booth const& b : booths())
        course.booth_zone.push_back(findZone(map, boothZoneName(b)).value_or(0));
    course.bot_heavy = findZone(map, k_bot_heavy_zone_name).value_or(0);
    course.bot_medium_a = findZone(map, k_bot_medium_a_zone_name).value_or(0);
    course.bot_medium_b = findZone(map, k_bot_medium_b_zone_name).value_or(0);
    course.bot_ring = findZone(map, k_bot_ring_zone_name).value_or(0);
    course.glow_zone = findZone(map, k_crater_glow_zone_name).value_or(0);
    course.pipe_hole_zone = findZone(map, k_pipe_hole_zone_name).value_or(0);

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

    std::vector<std::string_view> reported;
    for (std::size_t p = 0; p < k_phase_count; ++p) {
        std::string_view const text = step(static_cast<Phase>(p)).sign;
        if (text.empty()) continue;
        for (std::size_t i = 0; i < map.signs.size(); ++i) {
            SignContent const& content = map.signs[i].content;
            if (content.source == SignSource::k_text && content.text == text) {
                course.lit_sign[p] = i;
                break;
            }
        }
        if (course.lit_sign[p].has_value() ||
            std::find(reported.begin(), reported.end(), text) != reported.end()) {
            continue;
        }
        reported.push_back(text);
        course.problems.push_back("sign \"" + std::string(text) + "\" missing");
    }
    return course;
}

std::vector<std::uint8_t> pickableZoneOwners(GameMap const& map,
                                             std::span<std::size_t const> pickable_spawn_zones) {
    std::vector<std::uint8_t> owners;
    owners.reserve(map.zones.size());
    for (MapZone const& zone : map.zones) owners.push_back(zone.owner_team);
    std::vector<bool> anchored(map.zones.size(), false);
    std::vector<bool> open(map.zones.size(), false);
    for (std::size_t s = 0; s < map.spawn_zones.size(); ++s) {
        std::int32_t const linked = map.spawn_zones[s].zone_index;
        if (linked < 0 || static_cast<std::size_t>(linked) >= map.zones.size()) continue;
        auto const zone = static_cast<std::size_t>(linked);
        anchored[zone] = true;
        if (std::ranges::find(pickable_spawn_zones, s) != pickable_spawn_zones.end()) {
            open[zone] = true;
        }
    }
    for (std::size_t z = 0; z < map.zones.size(); ++z) {
        if (map.zones[z].kind == MapZoneKind::k_course && anchored[z] && !open[z]) {
            owners[z] = k_zone_closed;
        }
    }
    return owners;
}

}  // namespace unbound::tutorial
