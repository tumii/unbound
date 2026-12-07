/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// The faction axis of the drawn suit: which faction an agent is drawn as and each faction's style
// choices. Pure constexpr data; a team id comes in as a plain integer. Every `switch` over a style
// enum is exhaustive with no `default`, so a new enumerator is a compile error until handled.

// ISSUE 26-12-08-05 the DEEP light reads black with cyan rings in a replay capture
namespace unbound::render {

/// \brief The faction a suit is drawn as. The values index per-faction arrays (`factionIndex`).
enum class Faction : std::uint8_t { k_merc = 0, k_core = 1, k_deep = 2 };

/// \brief How many `Faction` values there are.
inline constexpr std::size_t k_faction_count = 3;

/// \brief `faction` as an array index: `k_merc` 0, `k_core` 1, `k_deep` 2. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr std::size_t factionIndex(Faction faction) {
    return static_cast<std::size_t>(faction);
}

/// \brief The faction team `team_id` is drawn as: `k_core` for 1, `k_deep` for 2, `k_merc` for
///   every other value (0 the teamless modes, 3 and 4, the spectator sentinel, any other id).
///   Total. Pure.
[[nodiscard]] constexpr Faction factionOfTeam(std::uint8_t team_id) {
    if (team_id == 1) return Faction::k_core;
    if (team_id == 2) return Faction::k_deep;
    return Faction::k_merc;
}

/// \brief The helmet a suit mesh draws. `k_compound_optics`: the dome with the chin guard and
///   `2 * eyes_per_side` small optics (DEEP). `k_twin_domes`: a smooth head tapering into an
///   elongated chin, with two large glowing dome eyes emerging from it (CORE). `k_slit_visor`: a
///   flat-faceted dome with one glowing slit visor, glowing stitch marks across it (light 1, medium
///   2, heavy 4) and one sharp brow edge above the slit that sweeps back into two short ear stumps
///   (MERC).
enum class HelmetStyle : std::uint8_t { k_compound_optics, k_twin_domes, k_slit_visor };

/// \brief The armour layer a suit mesh draws. `k_scale_plates`: DEEP's chevron cascades, hulls,
///   greaves and heavy shells (`armorLayout`). `k_faceted_plates`: MERC's flat faceted plates
///   (`mercArmour`, render/merc_armour_mesh.hpp). `k_grown_muscle`: CORE's; no plates, the
///   undersuit of every anatomy part is grown into muscle forms (`buildCoreSkinPartMesh`,
///   render/core_muscle.hpp).
enum class ArmourStyle : std::uint8_t { k_scale_plates, k_faceted_plates, k_grown_muscle };

/// \brief The pattern on a suit's undersuit (render/mail_pattern.hpp). `k_plate_mail`: DEEP's
///   small staggered plates with a rounded lower edge, each lapping the row below
///   (`mailPatternAt`), on suits whose layout has `scale_mail`. `k_hex_lattice`: MERC's hexagonal
///   cells with glowing seams in the effect colour (`hexLatticeAt`), every suit. `k_rough_skin`:
///   CORE's glistening pebbled skin (`roughSkinAt`), every suit. Each on the parts
///   `scaleMailCovers` names (`skinOnSuit`).
enum class SkinStyle : std::uint8_t { k_plate_mail, k_hex_lattice, k_rough_skin };

/// \brief The style choices the suit's body meshes (`buildSuitMeshes`) depend on. Two factions
///   with equal `SuitMeshStyle` share their uploaded body meshes.
struct SuitMeshStyle {
    HelmetStyle helmet = HelmetStyle::k_compound_optics;
    ArmourStyle armour = ArmourStyle::k_scale_plates;
    SkinStyle skin = SkinStyle::k_plate_mail;
    friend constexpr bool operator==(SuitMeshStyle const&, SuitMeshStyle const&) = default;
};

/// \brief How the utility arm and the large (heavy-weapon) arm are drawn. `k_jointed`: segments,
///   joint balls and the gripper (`addArm`, `addCarrierArms`). `k_tentacle`: a round tube with
///   three glowing stripes along a spline through the arm's joints to the gripper hub, then the
///   same gripper (`addArm`, `addCarrierArms`). `k_telescoping`: conic sleeves along that spline
///   with a glowing ring at every junction, then the same gripper (`addArm`, `addCarrierArms`).
enum class RobotArmStyle : std::uint8_t { k_jointed, k_tentacle, k_telescoping };

/// \brief How the auxiliary (tube) arms are drawn in the mesh model (`addTubeArms`).
///   `k_striped_tube`: the flattened tube with three glowing stripes. `k_telescoping`: round conic
///   sleeves with a glowing ring at every junction.
enum class AuxArmStyle : std::uint8_t { k_striped_tube, k_telescoping };

/// \brief How the thrusters are drawn in the mesh model (`addThrusters`). `k_orb`: the orbs.
///   `k_tentacle_stalk`: a striped tentacle stalk to a turning nozzle (CORE). `k_antenna_stalk`: a
///   ringed telescoping antenna to a turning nozzle (DEEP).
enum class ThrusterStyle : std::uint8_t { k_orb, k_tentacle_stalk, k_antenna_stalk };

/// \brief Every style choice of one faction.
struct FactionStyle {
    SuitMeshStyle mesh;
    RobotArmStyle arms = RobotArmStyle::k_jointed;
    AuxArmStyle aux_arms = AuxArmStyle::k_striped_tube;
    ThrusterStyle thrusters = ThrusterStyle::k_orb;
    friend constexpr bool operator==(FactionStyle const&, FactionStyle const&) = default;
};

/// \brief The style rows in `Faction` order.
inline constexpr std::array<FactionStyle, k_faction_count> k_faction_styles{
    FactionStyle{.mesh = {.helmet = HelmetStyle::k_slit_visor,
                          .armour = ArmourStyle::k_faceted_plates,
                          .skin = SkinStyle::k_hex_lattice}},
    FactionStyle{.mesh = {.helmet = HelmetStyle::k_twin_domes,
                          .armour = ArmourStyle::k_grown_muscle,
                          .skin = SkinStyle::k_rough_skin},
                 .arms = RobotArmStyle::k_tentacle,
                 .thrusters = ThrusterStyle::k_tentacle_stalk},
    FactionStyle{.mesh = {.skin = SkinStyle::k_plate_mail},
                 .arms = RobotArmStyle::k_telescoping,
                 .aux_arms = AuxArmStyle::k_telescoping,
                 .thrusters = ThrusterStyle::k_antenna_stalk},
};

/// \brief `faction`'s style row: `FactionStyle{}` with `mesh.skin` `k_hex_lattice` for `k_merc`,
///   `k_rough_skin` for `k_core`, `k_plate_mail` for `k_deep`; `mesh.helmet` `k_slit_visor` for
///   `k_merc`, `k_twin_domes` for `k_core`; `mesh.armour` `k_faceted_plates` for `k_merc`,
///   `k_grown_muscle` for `k_core`; `arms`
///   `k_tentacle` for `k_core`, `k_telescoping` for `k_deep`; `aux_arms` `k_telescoping` for
///   `k_deep`; `thrusters` `k_tentacle_stalk` for `k_core`, `k_antenna_stalk` for `k_deep`. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr FactionStyle factionStyle(Faction faction) {
    return k_faction_styles[factionIndex(faction)];
}

}  // namespace unbound::render
