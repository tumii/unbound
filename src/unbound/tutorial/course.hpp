/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/tutorial/steps.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/rubber_patch.hpp"

// The tutorial course's map side: the names of the map zones it reacts to, the blocker groups,
// the boss's loadout and the agent ids. Every place the course cares about -- targets, respawn
// anchors, entrances to fill with blocks, the valley, the boss's spot -- is a named `k_course` zone
// (or a spawn zone linked to one) in the map maps/ubd_tutorial_source/gen_tutorial.py generates, so
// the map is reshaped there without touching code. This header carries no world coordinate.
namespace unbound::tutorial {

/// \brief The last enemy's roster name: the one string constant the director passes to wherever
///   the boss's `AgentIdentity` is built (session/local_session.cpp's `publish_local_tag`).
inline constexpr std::string_view k_boss_name = "BOSS_2D";

/// \brief Skiing ticks (any phase) k_ski needs before it completes.
inline constexpr std::int32_t k_ski_ticks_to_advance = 100;
/// \brief Consecutive grounded ticks inside the valley zone during k_gap before the valley hint.
inline constexpr std::int32_t k_valley_stuck_ticks = 100;

/// The server-assigned id the director spawns the scripted heavy on -- above any bot id
/// spawnBots mints (1..N).
inline constexpr std::uint64_t k_boss_agent_id = 100;
/// \brief The server-assigned id the tutor speaks as -- above the boss (100) and any bot id.
inline constexpr std::uint64_t k_tutor_agent_id = 101;

/// \brief The team the boss plays for: CORE (world/team_palette.hpp's team 1).
inline constexpr std::uint8_t k_core_team = 1;
/// \brief The team the ego plays for from its first spawn: DEEP (world/team_palette.hpp's team 2).
inline constexpr std::uint8_t k_deep_team = 2;

/// \brief The tutorial session's rules: rulesFor(ModeKind::k_roam) with team_count 2, so the ego
///   can play for DEEP and the boss and bots for CORE. Every other field is roam's. Pure.
[[nodiscard]] constexpr ModeRules tutorialModeRules() {
    ModeRules rules = rulesFor(ModeKind::k_roam);
    rules.team_count = 2;
    return rules;
}

/// \brief The name of the course zone whose linked spawn zone is the course's first respawn anchor.
inline constexpr std::string_view k_start_zone_name = "start";
/// \brief The name of the course zone whose linked spawn zone is where the boss spawns.
inline constexpr std::string_view k_boss_zone_name = "boss";
/// \brief The name of the course zone that is the valley for k_gap's stuck hint.
inline constexpr std::string_view k_valley_zone_name = "valley";
/// \brief The name of the course zone that is the bowl for k_leg_c's energy hint.
inline constexpr std::string_view k_bowl_zone_name = "bowl";
/// \brief The course zone whose centre anchors the heavy target bot.
inline constexpr std::string_view k_bot_heavy_zone_name = "bot_heavy";
/// \brief The course zone whose centre anchors the first medium target bot.
inline constexpr std::string_view k_bot_medium_a_zone_name = "bot_medium_a";
/// \brief The course zone whose centre anchors the second medium target bot.
inline constexpr std::string_view k_bot_medium_b_zone_name = "bot_medium_b";
/// \brief The course zone whose centre is the centre of the light target bots' ring.
inline constexpr std::string_view k_bot_ring_zone_name = "bot_ring";
/// \brief The course zone whose footprint is the crater floor's glowing disc.
inline constexpr std::string_view k_crater_glow_zone_name = "crater_glow";
/// \brief The crater glow's colour, red, green, blue in [0, 1] (engineering choice: a lava
///   orange).
inline constexpr std::array<float, 3> k_crater_glow_rgb = {1.0F, 0.45F, 0.1F};
/// \brief The course zone a dash must happen in for k_in_zone_after_dash: the whole leaky pipe.
inline constexpr std::string_view k_pipe_hole_zone_name = "pipe_hole";
/// \brief The course zone about the CORE flag stand (a respawn facing target).
inline constexpr std::string_view k_core_stand_zone_name = "core_stand";
/// \brief The course zone about the DEEP flag stand (a respawn facing target).
inline constexpr std::string_view k_deep_stand_zone_name = "deep_stand";
/// \brief The least horizontal distance from the respawn anchor to the face zone's centre for a
///   respawn heading, mm (engineering choice: below that the heading is noise).
inline constexpr double k_respawn_face_min_mm = 1000.0;
/// \brief The energy share at or below which k_leg_c's bowl hint counts the pool as empty.
inline constexpr double k_bowl_hint_energy_fraction = 0.05;
/// \brief How far past a rubber patch's radius the ego's feet may be on the tick its fall turns
///   into a rise, mm.
inline constexpr double k_rubber_touch_margin_mm = 1000.0;
/// \brief Number of blocker groups (course zones the director fills with blocks).
inline constexpr std::size_t k_blocker_group_count = 5;

/// \brief The tutorial's spawn hold, seconds: fixed, independent of respawn_delay_s, because
///   the course's pacing was built on it.
inline constexpr double k_tutorial_spawn_hold_s = 1.0;

/// \brief "entry_1", "entry_2", "entry_3", "grenade_targets", "entry_4" for group 0..4.
/// \pre group < k_blocker_group_count.
[[nodiscard]] constexpr std::string_view blockerZoneName(std::size_t group) {
    constexpr std::array<std::string_view, k_blocker_group_count> k_names = {
        "entry_1", "entry_2", "entry_3", "grenade_targets", "entry_4"};
    return k_names[group];
}

/// \brief What a block in a blocker group is: a plain one-hit block or a shielded one.
enum class BlockKind : std::uint8_t { k_plain, k_shielded };

/// \brief The blocks group `group` is filled with, west to east: group 0 {plain}, 1 {plain},
///   2 {shielded}, 3 {plain, shielded}, 4 {plain}. Pure.
/// \pre group < k_blocker_group_count.
[[nodiscard]] std::span<BlockKind const> blockerSet(std::size_t group);

/// \brief Half of a block's x extent, mm.
inline constexpr double k_block_half_thickness_mm = 1000.0;
/// \brief A shielded block's hitpoints (current and max).
inline constexpr std::int32_t k_shielded_block_hitpoints = 60;
/// \brief A shielded block's shield (current and max): the suits' 500.
inline constexpr std::int32_t k_shielded_block_shield = 500;

/// \brief The deployables that fill blocker group `group` inside `box` (x/y) and `span` (z).
/// \detail n = blockerSet(group).size() blocks, in blockerSet order; block i has centre x =
///   box.min_x_mm + (i + 0.5) * (box.max_x_mm - box.min_x_mm) / n, centre y = the box's y midpoint,
///   centre z = the span's midpoint, half_extents (k_block_half_thickness_mm, half the box's y
///   size, half the span), yaw 0, team 0, owner 0, id 0 (GameServer::addDeployable mints ids).
///   Positions and extents are rounded to whole millimetres (the fixed-point state). Plain:
///   hitpoints 1/1, shield 0/0. Shielded: hitpoints k_shielded_block_hitpoints both, shield
///   k_shielded_block_shield both. Pure.
/// \pre group < k_blocker_group_count; box.max_x_mm - box.min_x_mm >= n * 2 *
///   k_block_half_thickness_mm (resolveCourseMap reports a narrower zone); span.min_mm <
///   span.max_mm.
[[nodiscard]] std::vector<DeployableState> blockerDeployables(std::size_t group,
                                                              RegionAabbMm const& box,
                                                              ZSpanMm const& span);

/// \brief Whether the melee swing `swing` of an agent wearing `suit` with melee weapon `melee`
///   reaches `block`.
/// \detail p = swing.position raised by suitCapsule(suit).heightMm() / 2 (the capsule centre);
///   f = aimDirFromYawPitch(yawFromQuantum(swing.yaw), pitchFromQuantum(swing.pitch)); q = the
///   point of the block's box (centre +- half_extents; its yaw is 0 for every block the tutorial
///   places) nearest to p; v = q - p. True iff |v| <= meleeOf(melee).range and (|v| < 1 mm or
///   dot(f, v) >= meleeOf(melee).half_angle_cos * |v|). So a block out of reach, behind the
///   swing or outside its arc is not reached; a block overlapping the capsule centre always is.
///   Pure.
/// \pre `melee` is a melee weapon (meleeOf has a row); block.spawn.yaw == 0.
[[nodiscard]] bool meleeReachesBlock(MeleeSwingEvent const& swing, suit::SuitType suit,
                                     weapon::WeaponType melee, DeployableState const& block);

/// \brief Whether the ego used the technique `rule` asks for on this tick.
/// \detail k_in_zone_after_wall_ride: ego.live.body.ski_locked. k_in_zone_after_blast_jump:
///   `damage` holds an event with source DamageSource::k_explosion and source_owner ==
///   target_agent == ego.spawn.agent_id (any own blast: disc or grenade); another agent's blast on
///   the ego, the ego's blast on another agent and a self event of any other source do not count.
///   k_in_zone_after_rubber_bounce: `prev` is set, prev's vz <= -k_rubber_min_bounce_speed, ego's
///   vz > 0, and for some patch p of `patches` with rubberPatchActive(p, now) the distance from
///   ego's feet (body.position) to p.center is <= rubberPatchRadius(p) +
///   k_rubber_touch_margin_mm. k_in_zone_after_grapple: ego.live.grapple.phase ==
///   GrapplePhase::k_attached (any target). k_in_zone_after_dash: `prev` is set, the ego's
///   live.vitals.overcharge_remaining_ns rose from prev's (a dash raises it, see state/agent.hpp),
///   and `damage` holds no event with target_agent == ego.spawn.agent_id (a shock hit raises it
///   too and comes with a DamageEvent on the ego, unless it removes no hitpoints: such a fringe
///   shock counts as a dash); the zone condition is the director's (see
///   TutorialDirector::afterTick). Every other rule: false. Pure.
/// \pre `prev`, when set, is the same agent's state one tick earlier.
[[nodiscard]] bool techniqueUsed(CompletionRule rule, std::optional<PlayerState> const& prev,
                                 PlayerState const& ego, std::span<DamageEvent const> damage,
                                 std::span<RubberPatch const> patches, TickPoint now);

/// \brief How many consecutive ticks the ego must stand grounded outside a technique row's
///   target zone before the technique latch clears (a release from a wall or a bounce on
///   landing is shorter).
inline constexpr std::int32_t k_technique_clear_ground_ticks = 50;

/// \brief The technique latch after one tick: true when `used_now`; else false when
///   `grounded_outside_target`; else `latch`. Pure.
[[nodiscard]] constexpr bool nextTechniqueLatch(bool latch, bool used_now,
                                                bool grounded_outside_target) {
    return used_now || (latch && !grounded_outside_target);
}

/// \brief What a booth hands out.
/// \detail k_weapon: a weapon into the slot its category selects; k_suit: an armour;
///   k_arm_weapon: a small-category weapon into the arm (InventorySlot::k_arm).
enum class BoothKind : std::uint8_t { k_weapon, k_suit, k_arm_weapon };

/// \brief One booth: a weapon (kind k_weapon or k_arm_weapon) or an armour (kind k_suit).
struct Booth {
    BoothKind kind = BoothKind::k_weapon;
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    suit::SuitType suit = suit::SuitType::k_light;
};

/// \brief Every booth of the armory: one k_weapon booth per WeaponType except k_none and
///   k_flag_throw, in WeaponType order; then the light, medium and heavy armour (k_suit); then
///   one k_arm_weapon booth per weapon whose weapon::category is k_small, in WeaponType order.
///   Pure.
[[nodiscard]] std::span<Booth const> booths();

/// \brief "booth_" + weapon::name(b.weapon) for a k_weapon booth, "booth_arm_" +
///   weapon::name(b.weapon) for a k_arm_weapon booth, "booth_suit_" + suit::name(b.suit)
///   ("light", "medium", "heavy") for a k_suit booth. Pure.
[[nodiscard]] std::string boothZoneName(Booth const& b);

/// \brief Why a weapon booth refused.
enum class BoothRefusal : std::uint8_t { k_none, k_needs_medium, k_needs_heavy };

/// \brief A booth's result: the set to apply and the slot to equip, or a refusal.
struct BoothResult {
    BoothRefusal refusal = BoothRefusal::k_none;
    std::array<weapon::WeaponType, k_inventory_slot_count> weapons{};
    std::uint8_t current_slot = 0;
};

/// \brief Weapon booth `booth.weapon` taken by a `suit` holding `weapons` (loadout form: the
///   k_arm entry is the arm weapon, k_none for the default throw) with `current_slot` equipped.
/// \detail The slot: k_arm for a k_arm_weapon booth; for a k_weapon booth by weapon::category:
///   side arm the lowest of k_weapon_1..4 already holding a side-arm-category weapon, else
///   k_weapon_1; small k_weapon_2, medium k_weapon_3, large k_weapon_4, melee k_melee, arm k_arm.
///   new = weapons with that slot set to
///   booth.weapon. validateLoadout(Loadout{suit, new}): refusal k_none, weapons new, current_slot
///   the booth's slot (unchanged `current_slot` for k_arm). Otherwise: weapons and current_slot
///   unchanged, refusal k_needs_medium when validateLoadout(Loadout{k_medium, new}) holds, else
///   k_needs_heavy (so large weapons on light or medium, and the protector, whose grenade slots
///   only heavy carries, on light or medium). Taking the weapon already in that slot is a valid
///   equip. Pure.
/// \pre booth.kind is k_weapon or k_arm_weapon; validateLoadout(Loadout{suit, weapons});
///   weapons[current_slot] != k_none.
[[nodiscard]] BoothResult boothEquip(
    Booth const& booth, suit::SuitType suit,
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons,
    std::uint8_t current_slot);

/// \brief The teaching popup applying `booth` raises, or nullopt.
/// \detail k_boom_blaster for a k_weapon booth of weapon::WeaponType::k_boom_blaster;
///   k_shock_payload for k_shock_baton and for a weapon with weapon::isArmThrowable and payload
///   k_shock; k_impulse_payload for an arm throwable with payload k_impulse; k_protector
///   for k_protector; k_marker for k_marker; k_arm_weapons for a booth whose weapon goes into the
///   arm (boothEquip's slot k_arm) with armItemForWeapon ArmItem::k_weapon or ArmItem::k_grapple
///   (railgun, grapple, every k_arm_weapon booth); nullopt for every other weapon (the melee
///   blade included) and every k_suit booth. Pure.
[[nodiscard]] std::optional<ui::TutorialPopupKind> boothPopup(Booth const& booth);

/// \brief Whether applying `booth` also raises ui::TutorialPopupKind::k_laser_aim (after
///   boothPopup(booth), when that is set).
/// \detail True for a BoothKind::k_weapon booth whose weapon has
///   weapon::category(booth.weapon) == weapon::WeaponCategoryType::k_large (the boom blaster
///   included); false for every k_suit and k_arm_weapon booth and every other weapon. Pure.
[[nodiscard]] bool boothRaisesLaserPopup(Booth const& booth);

/// \brief The set and slot after swapping to `suit`: every position k_weapon_n with n >
///   suit::weaponPositionCount(suit) emptied; then, if validateLoadout(Loadout{suit, set}) still
///   fails, the k_arm entry emptied too; current slot = `current_slot` when it is still occupied
///   and not k_arm, else defaultSpawnSlot(set). refusal is always k_none. The result validates for
///   `suit` whenever the input set validated for some suit. Pure.
/// \pre The k_arm entry is k_none or fitsArmSlot; melee is occupied; current_slot <
///   k_inventory_slot_count.
[[nodiscard]] BoothResult suitSwapWeapons(
    std::array<weapon::WeaponType, k_inventory_slot_count> const& weapons, suit::SuitType suit,
    std::uint8_t current_slot);

/// \brief The course as found in a map: indices into map.zones / map.spawn_zones, plus problems.
struct CourseMap {
    /// Per phase: index into map.zones of the zone named targetZoneName(phase).
    std::array<std::optional<std::size_t>, k_phase_count> target_zone{};
    /// Per phase: index into map.spawn_zones of the first spawn zone linked to target_zone.
    std::array<std::optional<std::size_t>, k_phase_count> respawn_after{};
    /// Per phase: index into map.zones of the zone named faceZoneName(phase), nullopt without
    /// one.
    std::array<std::optional<std::size_t>, k_phase_count> face_zone{};
    /// Per blocker group: index into map.zones of the zone named blockerZoneName(group).
    std::array<std::size_t, k_blocker_group_count> blocker_zone{};
    /// Index into map.zones of the zone named k_valley_zone_name.
    std::size_t valley_zone = 0;
    /// Index into map.zones of the zone named k_bowl_zone_name.
    std::size_t bowl_zone = 0;
    /// Index into map.spawn_zones of the first spawn zone linked to the "start" zone.
    std::size_t start_spawn = 0;
    /// Index into map.spawn_zones of the first spawn zone linked to the "boss" zone.
    std::size_t boss_spawn = 0;
    /// Per booths() entry, in that order: index into map.zones of the zone named boothZoneName.
    std::vector<std::size_t> booth_zone;
    /// Index into map.zones of the zone named k_bot_heavy_zone_name.
    std::size_t bot_heavy = 0;
    /// Index into map.zones of the zone named k_bot_medium_a_zone_name.
    std::size_t bot_medium_a = 0;
    /// Index into map.zones of the zone named k_bot_medium_b_zone_name.
    std::size_t bot_medium_b = 0;
    /// Index into map.zones of the zone named k_bot_ring_zone_name.
    std::size_t bot_ring = 0;
    /// Index into map.zones of the zone named k_crater_glow_zone_name.
    std::size_t glow_zone = 0;
    /// Index into map.zones of the zone named k_pipe_hole_zone_name.
    std::size_t pipe_hole_zone = 0;
    /// Per phase: index into map.signs of the first k_text sign whose text is step(p).sign;
    /// nullopt for rows without a sign (or when the map lacks it).
    std::array<std::optional<std::size_t>, k_phase_count> lit_sign{};
    /// Empty iff the map carries a complete course; the indices above mean nothing otherwise.
    std::vector<std::string> problems;
};

/// \brief Finds every course zone and spawn zone the tutorial needs in `map`.
/// \detail target_zone[p] = index of the (first) zone named targetZoneName(p) (nullopt for
///   phases without one). respawn_after[p] = the first spawn zone (map order) whose zone_index is
///   target_zone[p], else nullopt. face_zone[p] = index of the (first) zone named
///   faceZoneName(p) (nullopt for phases without one or when it is missing). start_spawn/boss_spawn
///   = the first spawn zone linked to the zone named "start"/"boss"; valley_zone/bowl_zone = the
///   zone named "valley"/"bowl". Required names, in this order: every targetZoneName in phase order
///   (each name once, at its first occurrence: "roof_edge", "pillar_a".."pillar_d" and "roof" among
///   them), then "start", "boss", "valley", "bowl", then blockerZoneName(0..4) ("entry_1",
///   "entry_2", "entry_3", "grenade_targets", "entry_4"), then boothZoneName of every booths()
///   entry in that order, then "bot_heavy", "bot_medium_a", "bot_medium_b", "bot_ring", then
///   "crater_glow", then "core_stand", "deep_stand" (checked by passes 1 and 2 only), then
///   "pipe_hole". booth_zone[b] = the zone named boothZoneName(booths()[b]) (0 when missing);
///   bot_heavy, bot_medium_a, bot_medium_b, bot_ring, glow_zone and pipe_hole_zone = the zone of
///   that name (0 when missing). One `problems`
///   line per defect;
///   the checks run as passes in this order, each over the required names in that order:
///   (1) no zone with that name -> "course zone \"<name>\" missing"; (2) present but not
///   k_course -> "zone \"<name>\" is not a course zone"; (3) a target, valley, bowl or blocker
///   zone, a booth zone, a bot zone, the glow zone or pipe_hole without z_span ->
///   "course zone \"<name>\" needs a z span"; (4) a blocker zone whose footprint AABB is
///   narrower in x than n * 2 *
///   k_block_half_thickness_mm (n = blockerSet size)
///   -> "course zone \"<name>\" is too narrow for its <n> blocks"; (5) no spawn zone linked to
///   start / boss -> "no spawn zone linked to \"start\"" / "no spawn zone linked to \"boss\""
///   (skipped for a zone that is missing); (6) per row with a non-empty Step::sign (phase order,
///   each text once) without a k_text map sign of that text -> "sign \"<text>\" missing".
///   lit_sign[p] = the index of the first k_text sign in map.signs whose text equals
///   step(p).sign, nullopt for rows without a sign or when none matches. A missing zone produces
///   only its pass-1 line. Pure.
[[nodiscard]] CourseMap resolveCourseMap(GameMap const& map);

/// \brief The zone owners that make exactly `pickable_spawn_zones` pickable among the course's
///   anchors.
/// \detail One entry per map.zones, in map order. A zone of kind k_course to which at least one
///   spawn zone links (spawn_zones[s].zone_index) is k_zone_closed unless some spawn zone linked
///   to it is in `pickable_spawn_zones`, in which case it keeps its authored owner_team. Every
///   other zone keeps its authored owner_team. Indices in `pickable_spawn_zones` that are out of
///   range or unlinked are ignored. Pure.
[[nodiscard]] std::vector<std::uint8_t> pickableZoneOwners(
    GameMap const& map, std::span<std::size_t const> pickable_spawn_zones);

/// \brief The boss's loadout: heavy, {sword, shotgun, grenade_launcher_s, disc_launcher_m,
///   mortar} (the draft's "mortar, medium disc, light grenade, shotgun"), arm grenade
///   {k_sticky, k_impulse} (the behind-the-player branch alternates sticky kinetic grenades with
///   the shotgun). Satisfies validateLoadout.
[[nodiscard]] constexpr Loadout bossLoadout() {
    return Loadout{suit::SuitType::k_heavy,
                   {weapon::WeaponType::k_sword, weapon::WeaponType::k_shotgun,
                    weapon::WeaponType::k_grenade_launcher_s, weapon::WeaponType::k_disc_launcher_m,
                    weapon::WeaponType::k_mortar, weapon::WeaponType::k_grenade_sticky_impulse}};
}

}  // namespace unbound::tutorial
