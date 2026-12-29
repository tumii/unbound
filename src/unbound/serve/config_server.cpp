/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/serve/config_server.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <variant>
#include <vector>

#include "src/unbound/config/connection_limit.hpp"
#include "src/unbound/config/fov_order.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/game_config_fields.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/config/player_set.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/udp_channel.hpp"
#include "src/unbound/overview/overview.hpp"
#include "src/unbound/platform/paths.hpp"
#include "src/unbound/platform/socket.hpp"
#include "src/unbound/platform/socket_os.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/route/route_follow.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/serve/config_page_html.hpp"
#include "src/unbound/serve/first_start.hpp"
#include "src/unbound/serve/info_page_html.hpp"
#include "src/unbound/serve/json_text.hpp"
#include "src/unbound/serve/logo_anim_svg.hpp"
#include "src/unbound/serve/logo_svg.hpp"
#include "src/unbound/serve/map_editor_api.hpp"
#include "src/unbound/serve/request_guard.hpp"
#include "src/unbound/serve/route_view.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/file_kinds.hpp"
#include "unbound/common/game_version.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/deployable_choice.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/game/loadout_stats.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/game/weapon_ttk.hpp"

namespace unbound {

std::string serverInfoText(ServerInfoData const& info) {
    std::string const yours = formatGameVersion(k_game_version);
    bool const same = info.version == k_game_version;
    std::string version_line = "unknown (yours " + yours + ")";
    if (info.version)
        version_line = same ? yours : formatGameVersion(*info.version) + " (yours " + yours + ")";
    char const* prefix = !same ? "other version: " : serverFull(info) ? "full: " : "online: ";
    std::ostringstream out;
    out << prefix << info.server_name << "\nversion: " << version_line << "\nmap: " << info.map_name
        << "\nplayers: " << static_cast<int>(info.player_count) << "/"
        << static_cast<int>(info.max_players);
    if (info.spectator_count > 0 || info.max_spectators > 0)
        out << ", spectators: " << static_cast<int>(info.spectator_count) << "/"
            << static_cast<int>(info.max_spectators);
    out << "\n";
    return out.str();
}

namespace {

constexpr std::size_t k_max_request_bytes = 128 * 1024;  // config text is tiny; be generous

/// \brief One "<key>: <message>" line per HUD grammar error of `config`'s player layout
///   (`hud_element_1..64`) and spectator layout (`spectator_element_1..64`), each set parsed with
///   render::parseHudLayout; "" when both parse cleanly.
std::string hudLayoutReport(GameConfig const& config) {
    std::string report;
    for (std::string_view const prefix :
         {std::string_view("hud_element_"), std::string_view("spectator_element_")}) {
        std::array<std::string, 64> lines;
        for (FieldDescriptor const& field : fieldDescriptors()) {
            if (field.section != ConfigSection::k_hud || !field.key.starts_with(prefix)) continue;
            auto const* string_field = std::get_if<StringField>(&field.spec);
            if (string_field == nullptr) continue;
            std::size_t const number =
                static_cast<std::size_t>(std::stoi(std::string(field.key.substr(prefix.size()))));
            if (number >= 1 && number <= lines.size()) {
                lines[number - 1] = config.*string_field->member;
            }
        }
        for (render::HudParseError const& error : render::parseHudLayout(lines).errors) {
            report += std::string(prefix) + std::to_string(error.line_index + 1) + ": " +
                      error.message + "\n";
        }
    }
    return report;
}

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string("ConfigServer: ") + what + ": " +
                             platform::lastSocketErrorText());
}

struct Request {
    std::string method;
    std::string target;
    std::string headers;  ///< The lines after the request line, each ending in "\r\n", without the
                          ///< blank line that ends them.
    std::string body;
};

// Reads one HTTP/1.1 request (headers + Content-Length body) off a socket
// with a receive timeout already set. Returns false on timeout/overrun/close.
// Headers and body together stay within k_max_request_bytes, except for a map
// save, whose body has its own cap (mapEditorBodyCap) beside the headers.
// ISSUE 26-12-22-01 The configure panel can be stalled by a slow client
bool readRequest(platform::SocketHandle fd, Request* out) {
    std::string data;
    std::size_t header_end = std::string::npos;
    char buf[4096];
    while (true) {
        header_end = data.find("\r\n\r\n");
        if (header_end != std::string::npos) break;
        platform::SocketSSize const n =
            ::recv(fd, platform::recvBuffer(buf), platform::bufferLen(sizeof(buf)), 0);
        if (n <= 0) return false;
        data.append(buf, static_cast<std::size_t>(n));
        if (data.size() > k_max_request_bytes) return false;
    }
    std::size_t const line_end = data.find("\r\n");
    std::istringstream line(data.substr(0, line_end));
    line >> out->method >> out->target;
    if (out->method.empty() || out->target.empty()) return false;
    out->headers = data.substr(line_end + 2, header_end - line_end);
    std::size_t const body_start = header_end + 4;
    std::size_t const body_cap = mapEditorBodyCap(out->method, out->target, k_max_request_bytes);
    std::size_t const data_cap =
        body_cap == k_max_request_bytes ? k_max_request_bytes : body_start + body_cap;
    std::size_t content_length = 0;
    {
        std::string lowered = data.substr(0, header_end);
        for (char& c : lowered) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        std::size_t const pos = lowered.find("content-length:");
        if (pos != std::string::npos) {
            content_length = static_cast<std::size_t>(
                std::strtoul(lowered.c_str() + pos + std::strlen("content-length:"), nullptr, 10));
            if (content_length > body_cap) return false;
        }
    }
    while (data.size() - body_start < content_length) {
        platform::SocketSSize const n =
            ::recv(fd, platform::recvBuffer(buf), platform::bufferLen(sizeof(buf)), 0);
        if (n <= 0) return false;
        data.append(buf, static_cast<std::size_t>(n));
        if (data.size() > data_cap) return false;
    }
    out->body = data.substr(body_start, content_length);
    return true;
}

// Sends the whole response: send() is looped until every byte is out, retried on EINTR, and
// abandoned when the socket fails. Every answer carries Content-Type, Content-Length,
// Cache-Control: no-store, X-Frame-Options: SAMEORIGIN, X-Content-Type-Options: nosniff and
// Connection: close.
void respond(platform::SocketHandle fd, char const* status, char const* content_type,
             std::string const& body) {
    std::ostringstream out;
    out << "HTTP/1.1 " << status << "\r\nContent-Type: " << content_type
        << "\r\nContent-Length: " << body.size()
        << "\r\nCache-Control: no-store\r\nX-Frame-Options: SAMEORIGIN"
        << "\r\nX-Content-Type-Options: nosniff\r\nConnection: close\r\n\r\n"
        << body;
    std::string const text = out.str();
    std::size_t sent = 0;
    while (sent < text.size()) {
        platform::SocketSSize const n =
            ::send(fd, platform::sendBuffer(text.data() + sent),
                   platform::bufferLen(text.size() - sent), platform::k_send_no_signal);
        if (n > 0) {
            sent += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && platform::lastSocketError() == platform::SocketError::k_interrupted) continue;
        return;
    }
}

std::string trimmed(std::string const& s) {
    std::size_t begin = 0;
    std::size_t end = s.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(s[begin])) != 0) ++begin;
    while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1])) != 0) --end;
    return s.substr(begin, end - begin);
}

// GET /config's "merged current selection" convenience view: whatever
// the nine active domain files resolve to, as one full-format blob. Writes nothing.
std::string mergedConfigText(std::string const& config_dir) {
    return serializeGameConfig(readGameConfigFromDomains(config_dir));
}

// GET /configs: {domain: [discovered names...]}.
std::string configsJson(std::string const& config_dir) {
    std::ostringstream out;
    out << "{";
    bool first_domain = true;
    for (ConfigSection const domain : allConfigSections()) {
        if (!first_domain) out << ",";
        first_domain = false;
        out << jsonString(std::string(configSectionName(domain))) << ":[";
        std::vector<std::string> const names = discoverConfigNames(config_dir, domain);
        for (std::size_t i = 0; i < names.size(); ++i) {
            if (i != 0) out << ",";
            out << jsonString(names[i]);
        }
        out << "]";
    }
    out << "}";
    return out.str();
}

// GET /configs/active: {domain: active name} for all nine domains, from readActiveSelection.
std::string activeSelectionJson(std::string const& config_dir) {
    std::map<ConfigSection, std::string> const selection = readActiveSelection(config_dir);
    std::ostringstream out;
    out << "{";
    bool first = true;
    for (ConfigSection const domain : allConfigSections()) {
        if (!first) out << ",";
        first = false;
        out << jsonString(std::string(configSectionName(domain))) << ":"
            << jsonString(selection.at(domain));
    }
    out << "}";
    return out.str();
}

// GET /crosshairs: ["default","mine",...] -- discoverCrosshairNames's own sorted, de-duplicated,
// "default"-always-included contract.
std::string crosshairsJson(std::string const& config_dir) {
    std::ostringstream out;
    out << "[";
    std::vector<std::string> const names = discoverCrosshairNames(config_dir);
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (i != 0) out << ",";
        out << jsonString(names[i]);
    }
    out << "]";
    return out.str();
}

// GET /crosshair_selectors: the browser's own copy of the crosshair cascade
// (render/hud_layout.hpp's crosshairCandidates), one row per weapon::WeaponType but k_none, in enum
// order.
std::string crosshairSelectorsJson() {
    std::ostringstream out;
    out << "{\"weapons\":[";
    bool first_weapon = true;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (type == weapon::WeaponType::k_none) continue;
        if (!first_weapon) out << ",";
        first_weapon = false;
        weapon::WeaponDescription const& spec = weapon::describe(type);
        out << "{\"token\":" << jsonString(std::string(weapon::name(type)))
            << ",\"family\":" << jsonString(std::string(weapon::describe(type).family))
            << ",\"kind\":";
        if (spec.firing.pellets > 0) {
            out << jsonString(std::string(weapon::name(weapon::projectile(spec.type))));
        } else {
            out << "null";
        }
        out << ",\"name\":" << jsonString(std::string(spec.display_name))
            << ",\"melee\":" << (weapon::isMeleeWeapon(type) ? "true" : "false") << "}";
    }
    out << "]}";
    return out.str();
}

// weapon::WeaponCategoryType/weapon::DamageProfile carry no physics-owned config token of their own
// (unlike weapon::WeaponType/ ArmItem/weapon::ImpactBehavior/weapon::PayloadType) -- these two
// mirror the enumerators' own names for loadoutTablesJson's "category"/"profile" fields only.
std::string_view slotCategoryToken(weapon::WeaponCategoryType category) {
    return weapon::name(category);
}

std::string_view damageProfileToken(weapon::DamageProfile profile) {
    switch (profile) {
        case weapon::DamageProfile::k_explosive:
            return "explosive";
        case weapon::DamageProfile::k_direct_impact:
            return "direct_impact";
        case weapon::DamageProfile::k_sustained:
            return "sustained";
        case weapon::DamageProfile::k_alpha:
            return "alpha";
        default:  // k_none: an unrated row
            return "none";
    }
}

// GET /loadout_tables: the browser panel's own copy of the suit/weapon/
// melee/arm-item/grenade tables the in-game loadout screen reads, built entirely from
// unbound/game/loadout_stats.hpp's loadoutStats/weaponStats, the suit table's
// suit::describe(suit).capacity, unbound/common/weapon/melee_table.hpp's meleeOf and
// physics/flag.hpp's armCanHandleFlag -- no number typed here.
std::string loadoutTablesJson() {
    std::ostringstream out;
    out << "{\"suits\":[";
    bool first_suit = true;
    for (suit::SuitDescription const& suit_row : suit::k_suits) {
        suit::SuitType const suit = suit_row.type;
        if (!first_suit) out << ",";
        first_suit = false;
        LoadoutStats const stats = loadoutStats(defaultLoadout(suit));
        suit::WeaponCapacity const cap = suit::describe(suit).capacity;
        out << "{\"token\":" << jsonString(std::string(suit::name(suit)))
            << ",\"name\":" << jsonString(std::string(suit::displayName(suit)))
            << ",\"hitpoints\":" << stats.armor_max << ",\"shield\":" << stats.shield_max
            << ",\"energy\":" << stats.energy_max << ",\"regen\":" << stats.energy_regen_per_s
            << ",\"mass_kg\":" << stats.mass_kg << ",\"thrusters\":" << stats.thruster_count
            << ",\"grenades\":" << static_cast<int>(suit::describe(suit).grenades)
            << ",\"slots\":" << static_cast<int>(stats.weapon_slot_count)
            << ",\"radius_mm\":" << suit::describe(suit).radius.numerical_value_in(mm)
            << ",\"capacity\":{"
            << "\"sidearm\":" << static_cast<int>(cap.sidearm)
            << ",\"small\":" << static_cast<int>(cap.small)
            << ",\"medium\":" << static_cast<int>(cap.medium)
            << ",\"large\":" << static_cast<int>(cap.large) << "}";
        LoadoutTokens const defaults = loadoutTokens(defaultLoadout(suit));
        out << ",\"default_loadout\":{\"melee\":" << jsonString(defaults.melee)
            << ",\"weapon_1\":" << jsonString(defaults.weapon_1)
            << ",\"weapon_2\":" << jsonString(defaults.weapon_2)
            << ",\"weapon_3\":" << jsonString(defaults.weapon_3)
            << ",\"weapon_4\":" << jsonString(defaults.weapon_4)
            << ",\"arm_item\":" << jsonString(defaults.arm_item)
            << ",\"grenade_chassis\":" << jsonString(defaults.grenade_chassis)
            << ",\"grenade_payload\":" << jsonString(defaults.grenade_payload)
            << ",\"arm_weapon\":" << jsonString(defaults.arm_weapon) << "}}";
    }
    // The capacity classes in rank order (sidearm lowest), each with its pip count.
    out << "],\"categories\":[";
    for (weapon::WeaponCategoryType const category :
         {weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
          weapon::WeaponCategoryType::k_medium, weapon::WeaponCategoryType::k_large}) {
        if (category != weapon::WeaponCategoryType::k_side_arm) out << ",";
        out << "{\"token\":" << jsonString(std::string(slotCategoryToken(category))) << ",\"rank\":"
            << toUnderlying(category) - toUnderlying(weapon::WeaponCategoryType::k_side_arm)
            << ",\"pips\":" << static_cast<int>(capacityPipCount(category)) << "}";
    }
    out << "],\"weapons\":[";
    bool first_weapon = true;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        // `weaponStats`' own \pre requires `pellets > 0` -- every melee-category row (the blade,
        // the shock baton) has none, so this list excludes the whole
        // category the same way it already excluded `k_sword`, plus an arm throwable
        // (`weapon::isArmThrowable`)/`k_none`. The melee-category rows get their own
        // "melee_weapons" list below instead.
        if (weapon::describe(type).category == weapon::WeaponCategoryType::k_melee ||
            weapon::isArmItemWeapon(type) || type == weapon::WeaponType::k_none) {
            continue;
        }
        if (!first_weapon) out << ",";
        first_weapon = false;
        WeaponStats const w = weaponStats(type);
        out << "{\"token\":" << jsonString(std::string(weapon::name(type)))
            << ",\"name\":" << jsonString(std::string(w.name))
            << ",\"category\":" << jsonString(std::string(slotCategoryToken(w.category)))
            << ",\"profile\":" << jsonString(std::string(damageProfileToken(w.profile)))
            << ",\"dps\":" << shownDps(w.dps) << ",\"splash_dps\":" << shownDps(w.splash_dps)
            << ",\"hits_to_kill\":[";
        for (std::size_t s = 0; s < w.hits_to_kill.size(); ++s) {
            out << (s > 0 ? "," : "") << w.hits_to_kill[s];
        }
        out << "],\"refill_s\":" << w.pouch_refill_s << ",\"shot_damage\":" << w.shot_damage
            << ",\"knockback_ns\":" << w.knockback_ns << ",\"rate\":" << w.shots_per_second
            << ",\"cooldown_s\":" << w.cooldown_s << ",\"speed_kph\":" << w.muzzle_speed_kph
            << ",\"splash_m\":" << w.splash_radius_m
            << ",\"magazine\":" << static_cast<int>(w.magazine)
            << ",\"reload_s\":" << w.magazine_reload_s
            << ",\"arm_only\":" << (w.arm_only ? "true" : "false") << "}";
    }
    // The melee slot's own choice list -- every row whose own catalogue
    // category is melee, EXCLUDING an arm throwable (`weapon::isArmThrowable`)/`k_none` (both also
    // carry the neutral `weapon::WeaponCategoryType::k_melee` filler value on their own row,
    // without being real melee-slot occupants -- see their own rows' comments in weapon_table.hpp;
    // today the remaining set is exactly the blade and the shock baton), token/name plus the shock
    // branch's own numbers (energy_cost/shock_damage_percent/overcharge_s), 0 for the blade's own
    // `shock == false` row.
    out << "],\"melee_weapons\":[";
    bool first_melee = true;
    for (weapon::WeaponDescription const& row : weapon::k_weapons) {
        if (row.category != weapon::WeaponCategoryType::k_melee) continue;
        if (weapon::isArmItemWeapon(row.type) || row.type == weapon::WeaponType::k_none) continue;
        if (!first_melee) out << ",";
        first_melee = false;
        weapon::Melee const& spec = meleeOf(row.type);
        double const overcharge_s = static_cast<double>(toNanos(k_overcharge_ns)) * 1e-9;
        out << "{\"token\":" << jsonString(std::string(weapon::name(row.type)))
            << ",\"name\":" << jsonString(std::string(row.display_name))
            << ",\"shock\":" << (meleeIsShock(row.type) ? "true" : "false")
            << ",\"energy_cost\":" << spec.energy_cost << ",\"shock_damage_percent\":"
            << (meleeIsShock(row.type) ? k_shock_damage_percent_of_energy : 0)
            << ",\"overcharge_s\":" << (meleeIsShock(row.type) ? overcharge_s : 0.0)
            << ",\"armor_damage\":" << meleeHitArmorDamage(row.type)
            << ",\"knockback_ns\":" << spec.hit_impulse.numerical_value_in(kg * m / s) << "}";
    }
    out << "],\"arm_items\":[";
    bool first_arm_item = true;
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret,
                               ArmItem::k_marker_turret, ArmItem::k_weapon, ArmItem::k_grapple}) {
        if (!first_arm_item) out << ",";
        first_arm_item = false;
        out << "{\"token\":" << jsonString(std::string(armItemToken(item)))
            << ",\"name\":" << jsonString(std::string(armItemName(item)))
            << ",\"flag_capable\":" << (armCanHandleFlag(item) ? "true" : "false")
            << ",\"deployable\":" << (isDeployableArmItem(item) ? "true" : "false");
        if (isDeployableArmItem(item)) {
            out << ",\"deployable_label\":{";
            bool first_label = true;
            for (suit::SuitType const suit :
                 {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
                if (!first_label) out << ",";
                first_label = false;
                out << jsonString(std::string(suit::name(suit))) << ":"
                    << jsonString(std::string(deployableLabel(suit, item)));
            }
            out << "}";
        }
        out << ",\"capacity\":{";
        bool first_capacity = true;
        for (suit::SuitType const suit :
             {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
            if (!first_capacity) out << ",";
            first_capacity = false;
            out << jsonString(std::string(suit::name(suit))) << ":"
                << static_cast<int>(armCapacity(suit, item));
        }
        out << "}}";
    }
    out << "],\"chassis\":[";
    bool first_chassis = true;
    for (weapon::ImpactBehavior const chassis : armThrowBehaviors()) {
        if (!first_chassis) out << ",";
        first_chassis = false;
        out << "{\"token\":" << jsonString(std::string(weapon::name(chassis)))
            << ",\"description\":" << jsonString(grenadeChassisDescription(chassis)) << "}";
    }
    out << "],\"payloads\":[";
    bool first_payload = true;
    for (weapon::PayloadType const payload : armThrowPayloads()) {
        if (!first_payload) out << ",";
        first_payload = false;
        out << "{\"token\":" << jsonString(std::string(weapon::name(payload)))
            << ",\"description\":" << jsonString(grenadePayloadDescription(payload)) << "}";
    }
    out << "],\"grenade_blasts\":[";
    bool first_blast = true;
    for (weapon::ImpactBehavior const chassis : armThrowBehaviors()) {
        for (weapon::PayloadType const payload : armThrowPayloads()) {
            if (!first_blast) out << ",";
            first_blast = false;
            out << "{\"chassis\":" << jsonString(std::string(weapon::name(chassis)))
                << ",\"payload\":" << jsonString(std::string(weapon::name(payload))) << ",\"name\":"
                << jsonString(std::string(
                       weapon::describe(weapon::armThrowWeapon(chassis, payload)).display_name))
                << ",\"line\":" << jsonString(grenadeBlastLine(chassis, payload)) << "}";
        }
    }
    out << "],\"default_deployable\":" << jsonString(std::string(armItemToken(defaultDeployable())))
        << ",\"warning\":" << jsonString(std::string(k_arm_flag_warning)) << "}";
    return out.str();
}

// Splits "/crosshairs/<name>" into `name`. False on anything else (missing segment, nested path).
bool parseCrosshairsPath(std::string const& target, std::string* name) {
    static constexpr std::string_view k_prefix = "/crosshairs/";
    if (target.rfind(k_prefix, 0) != 0) return false;
    std::string const rest = target.substr(k_prefix.size());
    if (rest.empty() || rest.find('/') != std::string::npos) return false;
    *name = rest;
    return true;
}

// Splits "/configs/<domain>/<name>" into its two path segments. False on
// anything else (missing segment, extra nesting) -- the caller 404s.
bool parseConfigsPath(std::string const& target, std::string* domain, std::string* name) {
    static constexpr std::string_view k_prefix = "/configs/";
    if (target.rfind(k_prefix, 0) != 0) return false;
    std::string const rest = target.substr(k_prefix.size());
    std::size_t const slash = rest.find('/');
    if (slash == std::string::npos || slash == 0 || slash + 1 >= rest.size()) return false;
    if (rest.find('/', slash + 1) != std::string::npos) return false;  // no nested paths
    *domain = rest.substr(0, slash);
    *name = rest.substr(slash + 1);
    return true;
}

// Parses active.cfg-format text ("domain = name" per line) into a full
// nine-domain selection, defaulting every domain to "default" first so a
// partial body still yields a complete selection to write.
std::map<ConfigSection, std::string> parseActiveSelectionText(std::string const& text) {
    std::map<ConfigSection, std::string> selection;
    for (ConfigSection const domain : allConfigSections()) selection[domain] = "default";
    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        std::string const stripped = trimmed(line);
        if (stripped.empty() || stripped[0] == '#') continue;
        std::size_t const eq = stripped.find('=');
        if (eq == std::string::npos) continue;
        std::optional<ConfigSection> const domain =
            configSectionFromName(trimmed(stripped.substr(0, eq)));
        std::string const name = trimmed(stripped.substr(eq + 1));
        if (domain.has_value() && isValidConfigName(name)) selection[*domain] = name;
    }
    return selection;
}

// "ip" or "ip:port" -> host + port (default from the config file).
void splitAddress(std::string const& address, int default_port, std::string* host, int* port) {
    std::size_t const colon = address.rfind(':');
    if (colon == std::string::npos) {
        *host = address;
        *port = default_port;
        return;
    }
    *host = address.substr(0, colon);
    *port = std::atoi(address.c_str() + colon + 1);
    if (*port <= 0 || *port > 65535) *port = default_port;
}

// The out-of-band wait loop every panel query shares: sends `request` through sendQuery before the
// first 10 ms poll and again every 5th poll while no `want` reply has arrived (the first send only
// draws the server's token challenge, which the channel learns inside receive()), for at most
// `budget_polls` polls. Returns `on_reply`'s result for the first `want` datagram it decodes, or
// nullopt when the budget runs out; a datagram `on_reply` throws on is skipped as stray.
// ISSUE 26-11-03-21 panel queries take two round trips.
std::optional<std::string> awaitQueryReply(
    UdpChannel& channel, std::vector<std::byte> const& request, MessageType want, int budget_polls,
    std::function<std::string(std::vector<std::byte> const&)> const& on_reply) {
    constexpr int k_resend_every_polls = 5;
    for (int i = 0; i < budget_polls; ++i) {
        if (i % k_resend_every_polls == 0) channel.sendQuery(request);
        for (auto const& [from, datagram] : channel.receive()) {
            try {
                if (messageType(datagram) != want) continue;
                return on_reply(datagram);
            } catch (std::exception const&) {
                // stray datagram: keep waiting
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return std::nullopt;
}

// The Play tab's server query: ask the address for k_server_info through awaitQueryReply (~400ms
// budget, two round trips). Plain-text result for the page.
std::string queryGameServer(std::string const& address, int default_port) {
    std::string host;
    int port = 0;
    splitAddress(trimmed(address), default_port, &host, &port);
    if (host.empty()) return "no address given\n";
    try {
        UdpChannel channel;
        channel.connectTo(host, static_cast<std::uint16_t>(port));
        std::optional<std::string> const text =
            awaitQueryReply(channel, encodeServerInfoRequest(), MessageType::k_server_info,
                            /*budget_polls=*/40, [](std::vector<std::byte> const& datagram) {
                                return serverInfoText(decodeServerInfo(datagram));
                            });
        if (text) return *text;
        return "offline: no answer from " + host + ":" + std::to_string(port) + "\n";
    } catch (std::exception const& e) {
        return std::string("query failed: ") + e.what() + "\n";
    }
}

// The browser watch view's own colour: world/team_palette.hpp's canonical effect colour of the team
// (MERC's for team 0 and every id that is not numbered), rendered
// "#rrggbb" -- the canonical colours the HUD minimap's rings and the spawn zones draw, never a
// second table.
std::string overviewAgentColorHex(std::uint8_t team_id) {
    Color const c = canonicalTeamColors(team_id).effect;
    char buf[8];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", static_cast<unsigned>(c.r),
                  static_cast<unsigned>(c.g), static_cast<unsigned>(c.b));
    return std::string(buf);
}

// The page's `overviewProjectileRgb` JS array, one `[r, g, b]` row per weapon::ProjectileType byte
// in ascending order: unbound/common/weapon/projectile_palette.hpp's projectileColor bytes, the
// "0-255 per channel" shape the JS side already expects, never a second, hand-duplicated table.
std::string overviewProjectileRgbJs() {
    std::ostringstream out;
    for (std::size_t kind = 0; kind < toUnderlying(weapon::ProjectileType::k_count); ++kind) {
        if (kind != 0) out << ", ";
        Color const c = projectileColor(static_cast<weapon::ProjectileType>(kind));
        out << "[" << static_cast<int>(c.r) << ", " << static_cast<int>(c.g) << ", "
            << static_cast<int>(c.b) << "]";
    }
    return out.str();
}

// The configure page (config_page/config_page.html): tabs over the same `key = value` config text.
// Fields are placed and typed from GET /schema (player/serve/bindings get a dedicated tab by
// section; everything else, including keys the schema doesn't know yet, falls into settings), so
// config growth never loses fields. Bindings capture real key/mouse presses (KeyboardEvent.code ->
// SDL scancode name).
//
// The served page: k_config_page_html with its `overviewProjectileRgb` marker filled in from the
// leaf above, and the animated shield mark (logo_anim_svg.hpp), the wordmark and the icons
// (logo_svg.hpp) put in place of their markers.
// Computed once (the palette is compile-time data), not per-request.
std::string const& pageHtml() {
    static std::string const k_page_html = [] {
        std::string text = k_config_page_html;
        std::string const marker = "/*__OVERVIEW_PROJECTILE_RGB__*/";
        std::size_t const pos = text.find(marker);
        if (pos != std::string::npos) text.replace(pos, marker.size(), overviewProjectileRgbJs());
        struct SvgMarker {
            std::string_view marker;
            char const* svg;
        };
        std::string const version_marker = "<!--__GAME_VERSION__-->";
        std::size_t const version_pos = text.find(version_marker);
        if (version_pos != std::string::npos) {
            text.replace(version_pos, version_marker.size(), formatGameVersion(k_game_version));
        }
        std::array<SvgMarker, 8> const svg_markers = {{
            {"<!--__LOGO_ANIM_SVG__-->", k_logo_anim_svg},
            {"<!--__LOGO_WORD_SVG__-->", k_logo_word_svg},
            {"<!--__ICON_PLAY_SVG__-->", k_icon_play_svg},
            {"<!--__ICON_RECORD_SVG__-->", k_icon_record_svg},
            {"<!--__ICON_SETTINGS_SVG__-->", k_icon_settings_svg},
            {"<!--__ICON_LOADOUTS_SVG__-->", k_icon_loadouts_svg},
            {"<!--__ICON_INFO_SVG__-->", k_icon_info_svg},
            {"<!--__ICON_MAP_SVG__-->", k_icon_map_svg},
        }};
        for (SvgMarker const& entry : svg_markers) {
            std::size_t const svg_pos = text.find(entry.marker);
            if (svg_pos != std::string::npos) text.replace(svg_pos, entry.marker.size(), entry.svg);
        }
        return text;
    }();
    return k_page_html;
}

// `{"ok":true,"tick_ns":N,"map_w_mm":N,"map_d_mm":N,"agents":[...],"shots":[...],"blasts":[...],
// "flags":[...]}` -- the Play tab's watch canvas draws directly from this, at whatever tick rate
// it polls at.
std::string overviewJson(OverviewFrame const& frame) {
    std::ostringstream out;
    out << "{\"ok\":true,\"tick_ns\":" << frame.tick_ns << ",\"map_w_mm\":" << frame.map_width_mm
        << ",\"map_d_mm\":" << frame.map_depth_mm << ",\"agents\":[";
    for (std::size_t i = 0; i < frame.agents.size(); ++i) {
        if (i != 0) out << ",";
        OverviewAgent const& agent = frame.agents[i];
        out << "{\"id\":" << agent.agent_id << ",\"x\":" << agent.x_mm << ",\"y\":" << agent.y_mm
            << ",\"hx\":" << agent.heading_milli_x << ",\"hy\":" << agent.heading_milli_y
            << ",\"team\":" << static_cast<int>(agent.team_id)
            << ",\"suit\":" << static_cast<int>(agent.suit)
            << ",\"color\":" << jsonString(overviewAgentColorHex(agent.team_id)) << "}";
    }
    out << "],\"shots\":[";
    for (std::size_t i = 0; i < frame.shots.size(); ++i) {
        if (i != 0) out << ",";
        OverviewShot const& shot = frame.shots[i];
        out << "{\"x\":" << shot.x_mm << ",\"y\":" << shot.y_mm
            << ",\"kind\":" << static_cast<int>(shot.kind) << "}";
    }
    out << "],\"blasts\":[";
    for (std::size_t i = 0; i < frame.blasts.size(); ++i) {
        if (i != 0) out << ",";
        OverviewBlast const& blast = frame.blasts[i];
        out << "{\"x\":" << blast.x_mm << ",\"y\":" << blast.y_mm << ",\"r\":" << blast.radius_mm
            << ",\"age_ns\":" << blast.age_ns << ",\"kind\":" << static_cast<int>(blast.kind)
            << "}";
    }
    out << "],\"flags\":[";
    for (std::size_t i = 0; i < frame.flags.size(); ++i) {
        if (i != 0) out << ",";
        OverviewFlag const& flag = frame.flags[i];
        out << "{\"x\":" << flag.x_mm << ",\"y\":" << flag.y_mm << ",\"sx\":" << flag.stand_x_mm
            << ",\"sy\":" << flag.stand_y_mm << ",\"team\":" << static_cast<int>(flag.team_id)
            << ",\"home\":" << (flag.at_home ? 1 : 0)
            << ",\"color\":" << jsonString(overviewAgentColorHex(flag.team_id)) << "}";
    }
    out << "]}";
    return out.str();
}

// `{"ok":true,"map_w_mm":N,"map_d_mm":N,"cols":N,"rows":N,"shade_hex":"<2*cols*rows hex chars>"}`.
std::string overviewTerrainJson(OverviewTerrain const& terrain) {
    std::ostringstream out;
    out << "{\"ok\":true,\"map_w_mm\":" << terrain.map_width_mm
        << ",\"map_d_mm\":" << terrain.map_depth_mm << ",\"cols\":" << terrain.cols
        << ",\"rows\":" << terrain.rows << ",\"shade_hex\":\"";
    char buf[3];
    for (std::uint8_t const shade : terrain.shade) {
        std::snprintf(buf, sizeof(buf), "%02x", shade);
        out << buf;
    }
    out << "\"}";
    return out.str();
}

// `{"ok":false,"error":"..."}` -- `error_text` is the same wording queryGameServer's plain-text
// answer would give (trailing newline stripped), so the panel's watch info line reads the same
// whether it came from /query or from here.
std::string overviewFailureJson(std::string error_text) {
    while (!error_text.empty() && error_text.back() == '\n') error_text.pop_back();
    return "{\"ok\":false,\"error\":" + jsonString(error_text) + "}";
}

// Shared by queryOverview/queryOverviewTerrain: splitAddress + awaitQueryReply, generalized over
// the request/reply message types and a decode-to-JSON callback so each caller only names its own
// wire pair. `budget_polls` * 10ms is the wait budget (40 => ~400ms for both, matching /query's).
std::string queryOutOfBand(
    std::string const& address, int default_port, std::vector<std::byte> const& request,
    MessageType want, int budget_polls,
    std::function<std::string(std::vector<std::byte> const&)> const& on_reply) {
    std::string host;
    int port = 0;
    splitAddress(trimmed(address), default_port, &host, &port);
    if (host.empty()) return overviewFailureJson("no address given");
    try {
        UdpChannel channel;
        channel.connectTo(host, static_cast<std::uint16_t>(port));
        std::optional<std::string> const json =
            awaitQueryReply(channel, request, want, budget_polls, on_reply);
        if (json) return *json;
        return overviewFailureJson("offline: no answer from " + host + ":" + std::to_string(port));
    } catch (std::exception const& e) {
        return overviewFailureJson(std::string("query failed: ") + e.what());
    }
}

std::string queryOverview(std::string const& address, int default_port) {
    return queryOutOfBand(address, default_port, encodeOverviewRequest(), MessageType::k_overview,
                          /*budget_polls=*/40, [](std::vector<std::byte> const& datagram) {
                              return overviewJson(decodeOverview(datagram));
                          });
}

std::string queryOverviewTerrain(std::string const& address, int default_port) {
    return queryOutOfBand(address, default_port, encodeOverviewTerrainRequest(),
                          MessageType::k_overview_terrain, /*budget_polls=*/40,
                          [](std::vector<std::byte> const& datagram) {
                              return overviewTerrainJson(decodeOverviewTerrain(datagram));
                          });
}

std::optional<StartAction> parseStartAction(std::string const& body) {
    std::string const text = trimmed(body);
    if (text == "local") return StartAction{StartAction::Mode::k_local, {}, {}};
    if (text == "host") return StartAction{StartAction::Mode::k_host, {}, {}};
    if (text == "serve") return StartAction{StartAction::Mode::k_serve, {}, {}};
    if (text == "tutorial") return StartAction{StartAction::Mode::k_tutorial, {}, {}};
    if (text.rfind("connect ", 0) == 0) {
        std::string const address = trimmed(text.substr(std::strlen("connect ")));
        if (address.empty()) return std::nullopt;
        return StartAction{StartAction::Mode::k_connect, address, {}};
    }
    if (text == "replay") return StartAction{StartAction::Mode::k_replay, {}, {}};
    if (text.rfind("replay ", 0) == 0) {
        return StartAction{
            StartAction::Mode::k_replay, {}, trimmed(text.substr(std::strlen("replay ")))};
    }
    return std::nullopt;
}

/// \brief What identifies one version of a replay file on disk: its size and modification time.
struct ReplayFileStamp {
    std::uintmax_t bytes = 0;
    std::filesystem::file_time_type modified{};
    bool operator==(ReplayFileStamp const&) const = default;
};

/// \brief One cached `scanReplay` result: the stamp it was taken at, and the scan or the reason
///   the file could not be scanned.
struct CachedReplayScan {
    ReplayFileStamp stamp;
    std::optional<replay::ReplayScan> scan;
    std::string error;
};

/// \brief The one replay kept open for previews: its name, stamp, reader and map.
struct OpenReplay {
    std::string file;
    ReplayFileStamp stamp;
    std::unique_ptr<replay::ReplayReader> reader;
    std::unique_ptr<GameMap> map;
};

/// \brief The panel's replay state across requests: the directories, the scan cache and the
///   open preview.
struct ReplayPanel {
    std::string replays_dir;
    std::string maps_dir;
    std::string routes_dir;
    std::map<std::string, CachedReplayScan> scans;
    std::optional<OpenReplay> open;
};

/// \brief `{"ok":false,"error":"bad replay name"}`.
std::string badReplayNameJson() { return overviewFailureJson("bad replay name"); }

/// \brief The directory the replay routes read: the panel's own, or
///   platform::resolveRuntimePath("replays") (re-resolved per request) when it is empty.
std::filesystem::path replaysDirectory(ReplayPanel const& panel) {
    if (!panel.replays_dir.empty()) return panel.replays_dir;
    return platform::resolveRuntimePath("replays");
}

/// \brief The size and modification time of `path`; nullopt when either cannot be read.
std::optional<ReplayFileStamp> stampOf(std::filesystem::path const& path) {
    std::error_code ec;
    std::uintmax_t const bytes = std::filesystem::file_size(path, ec);
    if (ec) return std::nullopt;
    std::filesystem::file_time_type const modified = std::filesystem::last_write_time(path, ec);
    if (ec) return std::nullopt;
    return ReplayFileStamp{bytes, modified};
}

/// \brief The path of replay `name` in the panel's directory when `name` passes
///   isReplayFileName and names a regular file there; nullopt otherwise.
std::optional<std::filesystem::path> replayFilePath(ReplayPanel const& panel,
                                                    std::string const& name) {
    if (!isReplayFileName(name)) return std::nullopt;
    std::filesystem::path const path = replaysDirectory(panel) / name;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
    return path;
}

/// \brief The whole file at `path`.
/// \throws std::runtime_error when it cannot be opened or read.
std::vector<std::byte> readFileBytes(std::filesystem::path const& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot open " + path.filename().string());
    file.seekg(0, std::ios::end);
    std::streamoff const size = file.tellg();
    if (size < 0) throw std::runtime_error("cannot read " + path.filename().string());
    file.seekg(0, std::ios::beg);
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    if (!bytes.empty() &&
        !file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
        throw std::runtime_error("cannot read " + path.filename().string());
    }
    return bytes;
}

/// \brief The scan of replay `name` at `path`, from the cache when its stamp is unchanged, else
///   read and scanned now (a failure is cached as its error text, "replay: ..." as scanReplay
///   words it, or the read error).
CachedReplayScan const& cachedScan(ReplayPanel* panel, std::string const& name,
                                   std::filesystem::path const& path) {
    std::optional<ReplayFileStamp> const stamp = stampOf(path);
    auto const found = panel->scans.find(name);
    if (stamp.has_value() && found != panel->scans.end() && found->second.stamp == *stamp) {
        return found->second;
    }
    CachedReplayScan entry;
    entry.stamp = stamp.value_or(ReplayFileStamp{});
    if (!stamp.has_value()) {
        entry.error = "cannot read " + name;
    } else {
        try {
            std::vector<std::byte> const bytes = readFileBytes(path);
            entry.scan = replay::scanReplay(bytes);
        } catch (std::exception const& e) {
            entry.error = e.what();
        }
    }
    CachedReplayScan& slot = panel->scans[name];
    slot = std::move(entry);
    return slot;
}

/// \brief The map file of `stem`, or nullopt when the stem is empty, holds '/', '\\' or "..",
///   or names no regular file.
std::optional<std::string> replayMapPath(ReplayPanel const& panel, std::string const& stem) {
    if (stem.empty() || stem.find('/') != std::string::npos ||
        stem.find('\\') != std::string::npos || stem.find("..") != std::string::npos) {
        return std::nullopt;
    }
    std::string const path = panel.maps_dir.empty()
                                 ? platform::resolveRuntimePath(mapFilePath(stem))
                                 : panel.maps_dir + "/" + stem + std::string(k_map_file_suffix);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
    return path;
}

/// \brief `{"ok":false,"error":"map '<stem>' not found"}`.
std::string mapNotFoundJson(std::string const& stem) {
    return overviewFailureJson("map '" + stem + "' not found");
}

/// \brief GET /replays: every replay file of the panel's directory, scanned through the cache
///   (entries of files no longer present are dropped from it), in the header comment's order.
std::string replaysJson(ReplayPanel* panel) {
    std::filesystem::path const dir = replaysDirectory(*panel);
    std::vector<std::string> names;
    std::error_code ec;
    for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code type_ec;
        if (!it->is_regular_file(type_ec)) continue;
        std::string const name = it->path().filename().string();
        if (isReplayFileName(name)) names.push_back(name);
    }
    std::erase_if(panel->scans, [&](auto const& entry) {
        return std::find(names.begin(), names.end(), entry.first) == names.end();
    });
    struct Entry {
        std::string name;
        CachedReplayScan const* cached = nullptr;
    };
    std::vector<Entry> entries;
    entries.reserve(names.size());
    for (std::string const& name : names) {
        entries.push_back(Entry{name, &cachedScan(panel, name, dir / name)});
    }
    std::sort(entries.begin(), entries.end(), [](Entry const& a, Entry const& b) {
        bool const a_ok = a.cached->scan.has_value();
        bool const b_ok = b.cached->scan.has_value();
        if (a_ok != b_ok) return a_ok;
        if (a_ok) {
            std::int64_t const a_start = a.cached->scan->header.started_unix_s;
            std::int64_t const b_start = b.cached->scan->header.started_unix_s;
            if (a_start != b_start) return a_start > b_start;
        }
        return a.name < b.name;
    });
    std::ostringstream out;
    out << "{\"ok\":true,\"dir\":" << jsonString(dir.string()) << ",\"replays\":[";
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (i != 0) out << ",";
        Entry const& entry = entries[i];
        out << "{\"file\":" << jsonString(entry.name);
        if (!entry.cached->scan.has_value()) {
            out << ",\"ok\":false,\"error\":" << jsonString(entry.cached->error) << "}";
            continue;
        }
        replay::ReplayScan const& scan = *entry.cached->scan;
        double const duration_s =
            static_cast<double>(toNanos(scan.world_end - scan.world_start)) / 1e9;
        out << ",\"ok\":true,\"map\":" << jsonString(scan.header.map_stem)
            << ",\"role\":" << jsonString(std::string(replay::roleName(scan.header.role)))
            << ",\"fidelity\":"
            << jsonString(std::string(replay::fidelityName(scan.header.fidelity)))
            << ",\"started_unix_s\":" << scan.header.started_unix_s
            << ",\"duration_s\":" << std::fixed << std::setprecision(3) << duration_s
            << std::defaultfloat << ",\"bytes\":" << entry.cached->stamp.bytes
            << ",\"truncated\":" << (scan.truncated ? "true" : "false") << "}";
    }
    out << "]}";
    return out.str();
}

/// \brief POST /replay_terrain: the shading of the map named by replay `body`'s header.
std::string replayTerrainJson(ReplayPanel* panel, std::string const& body) {
    std::string const name = trimmed(body);
    std::optional<std::filesystem::path> const path = replayFilePath(*panel, name);
    if (!path.has_value()) return badReplayNameJson();
    CachedReplayScan const& cached = cachedScan(panel, name, *path);
    if (!cached.scan.has_value()) return overviewFailureJson(cached.error);
    std::string const& stem = cached.scan->header.map_stem;
    std::optional<std::string> const map_path = replayMapPath(*panel, stem);
    if (!map_path.has_value()) return mapNotFoundJson(stem);
    try {
        GameMap const map = loadMap(*map_path);
        return overviewTerrainJson(
            buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells));
    } catch (std::exception const& e) {
        return overviewFailureJson(e.what());
    }
}

/// \brief The directory the routes tab reads: the panel's own, or
///   platform::resolveRuntimePath("routes") (re-resolved per request) when it is empty.
std::filesystem::path routesDirectory(ReplayPanel const& panel) {
    if (!panel.routes_dir.empty()) return panel.routes_dir;
    return platform::resolveRuntimePath("routes");
}

/// \brief POST /route_map: the terrain JSON of map `body` (trimmed) with its stands appended
///   (see the header's endpoint list).
std::string routeMapJson(ReplayPanel const& panel, std::string const& body) {
    std::string const stem = trimmed(body);
    std::optional<std::string> const map_path = replayMapPath(panel, stem);
    if (!map_path.has_value()) return mapNotFoundJson(stem);
    try {
        GameMap const map = loadMap(*map_path);
        std::string json = overviewTerrainJson(
            buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells));
        json.pop_back();
        return json + ",\"stands\":" + serve::routeStandsJson(map) + ",\"team_colors\":[" +
               jsonString(overviewAgentColorHex(1)) + "," + jsonString(overviewAgentColorHex(2)) +
               "]}";
    } catch (std::exception const& e) {
        return overviewFailureJson(e.what());
    }
}

/// \brief POST /route_rollout: route file `body` (trimmed) rolled out on its map (see the
///   header's endpoint list for the answers).
std::string routeRolloutResponse(ReplayPanel const& panel, std::string const& body) {
    std::string const name = trimmed(body);
    if (!serve::isRouteFileName(name)) return overviewFailureJson("bad route name");
    std::filesystem::path const path = routesDirectory(panel) / name;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return overviewFailureJson("bad route name");
    std::ifstream in(path, std::ios::binary);
    if (!in) return overviewFailureJson("bad route name");
    std::ostringstream text;
    text << in.rdbuf();
    route::RouteParse const parsed = route::parseRouteJson(text.str());
    if (!parsed.route.has_value()) return overviewFailureJson(parsed.error);
    route::Route const& route = *parsed.route;
    std::optional<std::string> const map_path = replayMapPath(panel, route.map_name);
    if (!map_path.has_value()) return mapNotFoundJson(route.map_name);
    GameMap map;
    try {
        map = loadMap(*map_path);
    } catch (std::exception const& e) {
        return overviewFailureJson(e.what());
    }
    buildRegionIndex(&map);
    if (!spawnPickAllowed(map, route.team, {}, static_cast<double>(route.spawn_x_mm),
                          static_cast<double>(route.spawn_y_mm), {}, 0.0)) {
        return overviewFailureJson("route spawn is not a legal spawn point");
    }
    if (!route::routeStands(map, route.team).has_value()) {
        return overviewFailureJson("map has no two stands for team " +
                                   std::to_string(int{route.team}));
    }
    return serve::routeRolloutJson(name, serve::runRouteForView(map, route));
}

/// \brief The open preview for replay `name` at `path`: the kept one when its name and stamp
///   match, else the file decoded, indexed and its map loaded now (replacing the kept one).
/// \throws std::runtime_error with the reason when the file or its map cannot be opened;
///   nothing stays open then.
OpenReplay& openReplay(ReplayPanel* panel, std::string const& name,
                       std::filesystem::path const& path) {
    std::optional<ReplayFileStamp> const stamp = stampOf(path);
    if (panel->open.has_value() && stamp.has_value() && panel->open->file == name &&
        panel->open->stamp == *stamp) {
        return *panel->open;
    }
    panel->open.reset();
    if (!stamp.has_value()) throw std::runtime_error("cannot read " + name);
    auto reader = std::make_unique<replay::ReplayReader>(replay::decodeReplay(readFileBytes(path)));
    std::string const stem = reader->header().map_stem;
    std::optional<std::string> const map_path = replayMapPath(*panel, stem);
    if (!map_path.has_value()) throw std::runtime_error("map '" + stem + "' not found");
    auto map = std::make_unique<GameMap>(loadMap(*map_path));
    dropSkyboxPixels(*map);  // only overview frames read this map, never the sky
    panel->open = OpenReplay{name, *stamp, std::move(reader), std::move(map)};
    return *panel->open;
}

/// \brief POST /replay_overview: body "<file> <ms>", split at its last space.
std::string replayOverviewJson(ReplayPanel* panel, std::string const& body) {
    std::string const text = trimmed(body);
    std::size_t const space = text.rfind(' ');
    std::string const name = trimmed(space == std::string::npos ? text : text.substr(0, space));
    std::optional<std::filesystem::path> const path = replayFilePath(*panel, name);
    if (!path.has_value()) return badReplayNameJson();
    if (space == std::string::npos) return overviewFailureJson("bad position");
    std::string const ms_text = trimmed(text.substr(space + 1));
    std::int64_t requested_ms = 0;
    auto const [end, parse_error] =
        std::from_chars(ms_text.data(), ms_text.data() + ms_text.size(), requested_ms);
    if (ms_text.empty() || parse_error != std::errc{} || end != ms_text.data() + ms_text.size()) {
        return overviewFailureJson("bad position");
    }
    try {
        OpenReplay& open = openReplay(panel, name, *path);
        std::int64_t const duration_ms =
            toNanos(open.reader->end() - open.reader->start()) / 1'000'000;
        std::int64_t const position_ms = std::clamp<std::int64_t>(requested_ms, 0, duration_ms);
        NanosecondI64 const at = open.reader->start() + (position_ms * 1'000'000) * ns;
        std::string json = overviewJson(
            buildOverviewFrame(open.reader->worldAt(at), *open.map, open.reader->viewerAt(at)));
        json.pop_back();
        json += ",\"position_ms\":" + std::to_string(position_ms) +
                ",\"duration_ms\":" + std::to_string(duration_ms) + "}";
        return json;
    } catch (std::exception const& e) {
        panel->open.reset();
        return overviewFailureJson(e.what());
    }
}

/// \brief The status line and body a setup or player route answers with.
struct SetupReply {
    char const* status = "200 OK";
    std::string body;
};

/// \brief The 400 "bad setup" reply of a malformed setup request.
SetupReply badSetup() { return {.status = "400 Bad Request", .body = "bad setup\n"}; }

/// \brief The 409 reply while the active player name is protected.
SetupReply noPlayerSelected() { return {.status = "409 Conflict", .body = "no player selected\n"}; }

/// \brief A setup POST body: one `key=value` per line (a trailing '\r' stripped, empty lines
///   skipped); nullopt on a line without '=' or a key outside `allowed_keys`. A repeated key
///   keeps its last value.
std::optional<std::map<std::string, std::string>> parseSetupBody(
    std::string const& body, std::vector<std::string_view> const& allowed_keys) {
    std::map<std::string, std::string> fields;
    std::istringstream lines(body);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        std::size_t const eq = line.find('=');
        if (eq == std::string::npos) return std::nullopt;
        std::string const key = line.substr(0, eq);
        if (std::ranges::find(allowed_keys, key) == allowed_keys.end()) return std::nullopt;
        fields[key] = line.substr(eq + 1);
    }
    return fields;
}

/// \brief "#RRGGBB" (hex digits of either case) as three channels; nullopt for anything else.
std::optional<std::array<int, 3>> parseSetupColor(std::string const& text) {
    if (text.size() != 7 || text[0] != '#') return std::nullopt;
    std::array<int, 3> rgb{};
    for (std::size_t channel = 0; channel < rgb.size(); ++channel) {
        char const* const begin = text.data() + 1 + (channel * 2);
        auto const [end, error] = std::from_chars(begin, begin + 2, rgb[channel], 16);
        if (error != std::errc{} || end != begin + 2) return std::nullopt;
    }
    return rgb;
}

/// \brief A whole decimal int filling all of `text`; nullopt for empty, partial or overflowing
///   text.
std::optional<int> parseSetupInt(std::string const& text) {
    int value = 0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

/// \brief The player domain's active name, or nullopt unless it is a known player
///   (`isKnownPlayer`: valid, not protected, its `.player.cfg` present).
std::optional<std::string> activePlayerSet(std::string const& config_dir) {
    std::string const name = readActiveSelection(config_dir).at(ConfigSection::k_player);
    if (!isKnownPlayer(config_dir, name)) return std::nullopt;
    return name;
}

/// \brief The text a save of `posted` writes to the player file `config_dir`/<name>.player.cfg: a
///   uid the file already stores is not lost to a text without one.
/// \detail When `posted` parses to an empty `player_uid` (no such line, or an empty value) and the
///   file stores one, the result is `posted` without its `player_uid` lines, ending in
///   "player_uid = <the stored one>\n". In every other case it is `posted`, byte for byte. Reads
///   the file, writes nothing.
std::string playerTextKeepingUid(std::string const& config_dir, std::string const& name,
                                 std::string const& posted) {
    auto const uid_in = [](std::string const& text) {
        return parseGameConfigDomain(ConfigSection::k_player, text).config.player_uid;
    };
    if (!uid_in(posted).empty()) return posted;
    std::string const stored_uid = uid_in(
        readConfigDomainFile(config_dir, name, ConfigSection::k_player).value_or(std::string()));
    if (stored_uid.empty()) return posted;
    std::string kept;
    std::istringstream lines(posted);
    for (std::string line; std::getline(lines, line);) {
        if (trimmed(line.substr(0, line.find('='))) != "player_uid") kept += line + "\n";
    }
    return kept + "player_uid = " + stored_uid + "\n";
}

/// \brief Writes `domains` of `config` to `config_dir`/<name>.<domain>.cfg; false on the first
///   file that cannot be opened (files written before it stay); false, writing nothing, when any
///   of the files is read-only (isReadOnlyConfigFile).
bool writeSetDomains(std::string const& config_dir, std::string const& name,
                     GameConfig const& config, std::vector<ConfigSection> const& domains) {
    if (std::ranges::any_of(
            domains, [&](ConfigSection domain) { return isReadOnlyConfigFile(name, domain); })) {
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(config_dir, ec);
    for (ConfigSection const domain : domains) {
        std::ofstream file(config_dir + "/" + domainFileName(name, domain), std::ios::trunc);
        if (!file) return false;
        file << serializeGameConfigDomain(domain, config);
    }
    return true;
}

/// \brief 200 "saved" when `written`, else 500 "could not write config".
SetupReply savedOrFailed(bool written) {
    if (written) return {.status = "200 OK", .body = "saved\n"};
    return {.status = "500 Internal Server Error", .body = "could not write config\n"};
}

/// \brief POST /setup/player: parses the body and creates the player set.
SetupReply setupPlayer(std::string const& config_dir, std::string const& body) {
    std::optional<std::map<std::string, std::string>> const fields =
        parseSetupBody(body, {"name", "suit", "effect", "gender"});
    if (!fields || !fields->contains("name") || !fields->contains("suit") ||
        !fields->contains("effect")) {
        return badSetup();
    }
    std::optional<std::array<int, 3>> const suit = parseSetupColor(fields->at("suit"));
    std::optional<std::array<int, 3>> const effect = parseSetupColor(fields->at("effect"));
    if (!suit || !effect) return badSetup();
    Gender gender = Gender::k_male;
    if (fields->contains("gender")) {
        std::optional<Gender> const picked = genderFromName(fields->at("gender"));
        if (!picked) return badSetup();
        gender = *picked;
    }
    std::optional<std::string> const slug =
        createPlayerSet(config_dir, fields->at("name"), *suit, *effect, gender);
    if (!slug) return badSetup();
    return {.status = "200 OK", .body = *slug + "\n"};
}

/// \brief "low" | "medium" | "high" as a DetailLevel; nullopt for any other token.
std::optional<DetailLevel> detailLevelFromToken(std::string const& token) {
    if (token == "low") return DetailLevel::k_low;
    if (token == "medium") return DetailLevel::k_medium;
    if (token == "high") return DetailLevel::k_high;
    return std::nullopt;
}

/// \brief "true" | "false" as a bool; nullopt for any other token.
std::optional<bool> parseSetupBool(std::string const& text) {
    if (text == "true") return true;
    if (text == "false") return false;
    return std::nullopt;
}

/// \brief POST /setup/display: applies the display answers to the active set.
SetupReply setupDisplay(std::string const& config_dir, std::string const& body) {
    std::optional<std::map<std::string, std::string>> const fields =
        parseSetupBody(body, {"width", "height", "window_mode", "detail", "ui_scale_percent",
                              "vsync", "max_render_fps"});
    if (!fields) return badSetup();
    for (char const* const key : {"width", "height", "window_mode", "detail", "ui_scale_percent"}) {
        if (!fields->contains(key)) return badSetup();
    }
    std::optional<bool> vsync;
    if (fields->contains("vsync")) {
        vsync = parseSetupBool(fields->at("vsync"));
        if (!vsync) return badSetup();
    }
    std::optional<int> max_render_fps;
    if (fields->contains("max_render_fps")) {
        max_render_fps = parseSetupInt(fields->at("max_render_fps"));
        if (!max_render_fps || *max_render_fps < k_min_render_fps ||
            *max_render_fps > k_max_render_fps) {
            return badSetup();
        }
    }
    std::optional<int> const width = parseSetupInt(fields->at("width"));
    std::optional<int> const height = parseSetupInt(fields->at("height"));
    std::optional<WindowMode> const mode = windowModeFromToken(fields->at("window_mode"));
    std::optional<DetailLevel> const detail = detailLevelFromToken(fields->at("detail"));
    std::optional<int> const ui_scale_percent = parseSetupInt(fields->at("ui_scale_percent"));
    if (!width || !height || !mode || !detail || !ui_scale_percent) return badSetup();
    if (*ui_scale_percent < k_min_ui_scale_percent || *ui_scale_percent > k_max_ui_scale_percent) {
        return badSetup();
    }
    if (*width < k_setup_min_width || *width > k_setup_max_width || *height < k_setup_min_height ||
        *height > k_setup_max_height) {
        return {.status = "400 Bad Request", .body = k_setup_display_range_text};
    }
    std::optional<std::string> const name = activePlayerSet(config_dir);
    if (!name) return noPlayerSelected();
    GameConfig updated = applyDisplaySetup(loadGameConfigNamedSet(config_dir, *name), *width,
                                           *height, *mode, *detail, *ui_scale_percent);
    if (vsync) updated.vsync = *vsync;
    if (max_render_fps) updated.max_render_fps = *max_render_fps;
    return savedOrFailed(writeSetDomains(config_dir, *name, updated,
                                         {ConfigSection::k_graphics, ConfigSection::k_hud}));
}

/// \brief One key-step answer: true for exactly "yes", false for exactly "no", nullopt otherwise.
std::optional<bool> keyAnswer(std::map<std::string, std::string> const& fields,
                              std::string const& key) {
    auto const it = fields.find(key);
    if (it == fields.end()) return std::nullopt;
    if (it->second == "yes") return true;
    if (it->second == "no") return false;
    return std::nullopt;
}

/// \brief POST /setup/keys: applies the four key answers to the active set's input domain.
SetupReply setupKeys(std::string const& config_dir, std::string const& body) {
    std::optional<std::map<std::string, std::string>> const fields =
        parseSetupBody(body, {"jet_up", "jet_jump", "down_jet", "ski_down"});
    if (!fields) return badSetup();
    std::optional<bool> const jet_up = keyAnswer(*fields, "jet_up");
    std::optional<bool> const jet_jump = keyAnswer(*fields, "jet_jump");
    std::optional<bool> const down_jet = keyAnswer(*fields, "down_jet");
    std::optional<bool> const ski_down = keyAnswer(*fields, "ski_down");
    if (!jet_up || !jet_jump || !down_jet || !ski_down) return badSetup();
    std::optional<std::string> const name = activePlayerSet(config_dir);
    if (!name) return noPlayerSelected();
    GameConfig const defaults =
        loadGameConfigNamedSet(config_dir, std::string(k_protected_config_name));
    GameConfig const updated = applyKeyWizard(loadGameConfigNamedSet(config_dir, *name), defaults,
                                              KeyWizardAnswers{.jet_up = *jet_up,
                                                               .jet_jump = *jet_jump,
                                                               .down_jet = *down_jet,
                                                               .ski_down = *ski_down});
    return savedOrFailed(writeSetDomains(config_dir, *name, updated, {ConfigSection::k_input}));
}

/// \brief POST /setup/finish "skip": applyVeteranSetup on the active set against the shipped
///   tutorial and default sets; the player and loadouts domains are written.
SetupReply setupSkipTutorial(std::string const& config_dir, std::string const& name) {
    GameConfig const updated =
        applyVeteranSetup(loadGameConfigNamedSet(config_dir, name),
                          loadGameConfigNamedSet(config_dir, std::string(k_tutorial_loadouts_name)),
                          loadGameConfigNamedSet(config_dir, std::string(k_protected_config_name)));
    return savedOrFailed(writeSetDomains(config_dir, name, updated,
                                         {ConfigSection::k_player, ConfigSection::k_loadouts}));
}

/// \brief Three 0..255 channels as upper-case "#RRGGBB".
std::string hexColor(std::array<int, 3> const& rgb) {
    std::ostringstream out;
    out << '#' << std::uppercase << std::hex << std::setfill('0');
    for (int const channel : rgb) out << std::setw(2) << channel;
    return out.str();
}

/// \brief GET /players: the active slug (or null) and every listPlayers entry as JSON.
std::string playersJson(std::string const& config_dir) {
    std::optional<std::string> const active = activePlayerSet(config_dir);
    std::ostringstream out;
    out << "{\"active\":" << (active ? jsonString(*active) : std::string("null"))
        << ",\"players\":[";
    bool first = true;
    for (PlayerEntry const& player : listPlayers(config_dir)) {
        if (!first) out << ",";
        first = false;
        out << "{\"config\":" << jsonString(player.config_name)
            << ",\"name\":" << jsonString(player.player_name)
            << ",\"color\":" << jsonString(hexColor(player.suit_rgb))
            << ",\"effect\":" << jsonString(hexColor(player.effect_rgb)) << "}";
    }
    out << "]}";
    return out.str();
}

/// \brief The model viewer's memory across requests: the last PNG and the render count.
struct ModelViewState {
    std::string png_path;
    int renders = 0;
};

/// \brief One POST /model_view answer.
struct ModelViewReply {
    char const* status = "200 OK";
    char const* content_type = "application/json";
    std::string body;
};

/// \brief Answers POST /model_view with `body` (see the endpoint table in the header).
/// \detail Parses first, so a bad spec answers 400 whether or not a renderer exists.
ModelViewReply postModelView(ModelViewState* state,
                             std::function<ModelRenderResult(ModelShotSpec const&)> const& render,
                             std::string const& body) {
    std::variant<ModelShotSpec, std::string> const parsed = parseModelShotText(body);
    if (std::string const* error = std::get_if<std::string>(&parsed)) {
        return {"400 Bad Request", "text/plain", *error + "\n"};
    }
    if (!render) {
        return {"503 Service Unavailable", "application/json",
                "{\"error\":\"model viewer unavailable\"}"};
    }
    ModelRenderResult const result = render(std::get<ModelShotSpec>(parsed));
    if (!result.ok) {
        return {"500 Internal Server Error", "application/json",
                "{\"error\":" + jsonString(result.message) + "}"};
    }
    state->png_path = result.png_path;
    ++state->renders;
    return {"200 OK", "application/json",
            "{\"image\":\"/model_view.png?v=" + std::to_string(state->renders) + "\"}"};
}

/// \brief The remembered PNG's bytes, nullopt before the first render or when unreadable.
std::optional<std::string> readModelViewPng(ModelViewState const& state) {
    if (state.png_path.empty()) return std::nullopt;
    std::ifstream in(state.png_path, std::ios::binary);
    if (!in) return std::nullopt;
    std::ostringstream bytes;
    bytes << in.rdbuf();
    return bytes.str();
}

/// \brief The map editor's setup for a panel on `port` that was given none: the working directory's
///   checkout or the runtime maps, with the bake log in the system's temporary directory (the
///   working directory when there is none).
MapEditorSetup runtimeMapEditorSetup(std::uint16_t port) {
    std::error_code ignored;
    std::filesystem::path const log = std::filesystem::temp_directory_path(ignored) /
                                      ("unbound-map-bake-" + std::to_string(port) + ".log");
    return defaultMapEditorSetup(".", platform::resolveRuntimePath("maps"),
                                 platform::executableDir(), log.string());
}

}  // namespace

std::string mapListJson(MapCatalog const& catalog) {
    std::ostringstream out;
    out << "{\"maps\":[";
    for (std::size_t i = 0; i < catalog.listed.size(); ++i) {
        if (i != 0) out << ",";
        out << jsonString(catalog.listed[i]);
    }
    out << "]}";
    return out.str();
}

bool isReplayFileName(std::string_view name) {
    if (name.size() <= k_replay_file_suffix.size() || !name.ends_with(k_replay_file_suffix)) {
        return false;
    }
    return name.find('/') == std::string_view::npos && name.find('\\') == std::string_view::npos &&
           name.find("..") == std::string_view::npos;
}

ConfigServer::ConfigServer(std::uint16_t port) {
    platform::initSockets();
    m_listen_fd = platform::openTcpSocketNoInherit();
    if (!platform::isValidSocket(m_listen_fd)) fail("socket");
    int const on = 1;
    ::setsockopt(m_listen_fd, SOL_SOCKET, SO_REUSEADDR, platform::sendBuffer(&on),
                 static_cast<platform::SocketLen>(sizeof(on)));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);  // a LOCAL control panel, loopback only
    addr.sin_port = htons(port);
    if (::bind(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) fail("bind");
    if (::listen(m_listen_fd, 4) < 0) fail("listen");
}

ConfigServer::~ConfigServer() { platform::closeSocket(m_listen_fd); }

std::uint16_t ConfigServer::port() const {
    sockaddr_in addr{};
    platform::SocketLen len = sizeof(addr);
    if (::getsockname(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), &len) < 0)
        fail("getsockname");
    return ntohs(addr.sin_port);
}

void ConfigServer::servePanel(std::string const& config_dir,
                              std::function<std::string(StartAction const&)> launch,
                              std::string const& replays_dir, std::string const& maps_dir,
                              std::function<ModelRenderResult(ModelShotSpec const&)> render_model,
                              std::string const& routes_dir, std::function<void()> on_request,
                              MapEditorSetup const& map_editor) {
    ModelViewState model_view;
    ReplayPanel replay_panel;
    replay_panel.replays_dir = replays_dir;
    replay_panel.maps_dir = maps_dir;
    replay_panel.routes_dir = routes_dir;
    MapEditorApi map_editor_api(map_editor.maps_dir.empty() ? runtimeMapEditorSetup(port())
                                                            : map_editor);
    while (true) {
        platform::SocketHandle const fd = platform::acceptNoInherit(m_listen_fd);
        if (!platform::isValidSocket(fd)) {
            if (platform::lastSocketError() == platform::SocketError::k_interrupted) continue;
            return;  // listen socket broke
        }
        if (on_request) on_request();
        // A stuck client must not hang the panel: bounded per-request time.
        (void)platform::setReceiveTimeout(fd, std::chrono::seconds(2));

        Request request;
        if (!readRequest(fd, &request)) {
            platform::closeSocket(fd);
            continue;
        }
        if (!isOwnPanelRequest(request.headers)) {
            respond(fd, "403 Forbidden", "text/plain", "request from another page refused\n");
            platform::closeSocket(fd);
            continue;
        }
        std::string domain_name;
        std::string config_name;
        std::string crosshair_name;
        if (request.method == "GET" && request.target == "/") {
            respond(fd, "200 OK", "text/html", pageHtml());
        } else if (request.method == "GET" &&
                   (request.target == "/info" || request.target.starts_with("/info?"))) {
            respond(fd, "200 OK", "text/html; charset=utf-8", k_info_page_html);
        } else if (request.method == "GET" && request.target == "/favicon.ico") {
            respond(fd, "204 No Content", "text/plain", "");
        } else if (request.method == "GET" && request.target == "/config") {
            respond(fd, "200 OK", "text/plain", mergedConfigText(config_dir));
        } else if (request.method == "GET" && request.target == "/schema") {
            respond(fd, "200 OK", "application/json", configSchemaJson());
        } else if (request.method == "GET" && request.target == "/configs") {
            respond(fd, "200 OK", "application/json", configsJson(config_dir));
        } else if (request.method == "GET" && request.target == "/crosshairs") {
            respond(fd, "200 OK", "application/json", crosshairsJson(config_dir));
        } else if (request.method == "GET" && request.target == "/maps") {
            respond(fd, "200 OK", "application/json",
                    mapListJson(discoverMapCatalog(
                        maps_dir.empty() ? platform::resolveRuntimePath("maps") : maps_dir)));
        } else if (request.method == "GET" && request.target == "/crosshair_selectors") {
            respond(fd, "200 OK", "application/json", crosshairSelectorsJson());
        } else if (request.method == "GET" && request.target == "/loadout_tables") {
            respond(fd, "200 OK", "application/json", loadoutTablesJson());
        } else if (request.method == "GET" && request.target == "/configs/active") {
            respond(fd, "200 OK", "application/json", activeSelectionJson(config_dir));
        } else if (request.method == "POST" && request.target == "/configs/active") {
            writeActiveSelection(config_dir, parseActiveSelectionText(request.body));
            respond(fd, "200 OK", "text/plain", "saved active selection\n");
        } else if ((request.method == "GET" || request.method == "POST") &&
                   parseConfigsPath(request.target, &domain_name, &config_name)) {
            std::optional<ConfigSection> const domain = configSectionFromName(domain_name);
            if (!isValidConfigName(config_name) || !domain.has_value()) {
                respond(fd, "404 Not Found", "text/plain", "unknown config\n");
            } else if (request.method == "POST" && isReadOnlyConfigFile(config_name, *domain)) {
                respond(fd, "403 Forbidden", "text/plain",
                        config_name + " is read-only; save under another name\n");
            } else if (request.method == "GET") {
                std::string const path = config_dir + "/" + domainFileName(config_name, *domain);
                std::ifstream file(path);
                if (!file) {
                    respond(fd, "404 Not Found", "text/plain", "not found: " + path);
                } else {
                    std::ostringstream contents;
                    contents << file.rdbuf();
                    respond(fd, "200 OK", "text/plain", contents.str());
                }
            } else {  // POST: validate through the domain-scoped parser first
                DomainParseResult const result = parseGameConfigDomain(*domain, request.body);
                if (!result.errors.empty()) {
                    std::string report;
                    for (std::string const& error : result.errors) report += error + "\n";
                    respond(fd, "400 Bad Request", "text/plain", report);
                } else {
                    std::error_code ec;
                    std::filesystem::create_directories(config_dir, ec);
                    std::string const path =
                        config_dir + "/" + domainFileName(config_name, *domain);
                    std::string const text =
                        *domain == ConfigSection::k_player
                            ? playerTextKeepingUid(config_dir, config_name, request.body)
                            : request.body;
                    std::ofstream file(path, std::ios::trunc);
                    if (!file) {
                        respond(fd, "500 Internal Server Error", "text/plain",
                                "could not write " + path);
                    } else {
                        file << text;
                        std::string report = "saved " + path + "\n";
                        for (std::string const& warning : result.warnings) report += warning + "\n";
                        if (*domain == ConfigSection::k_game) {
                            std::optional<std::string> const fov_warning =
                                fovOrderWarning(result.config.fov_min_deg, result.config.fov_deg,
                                                result.config.fov_max_deg);
                            if (fov_warning) report += *fov_warning + "\n";
                        }
                        if (*domain == ConfigSection::k_server) {
                            std::optional<std::string> const places_warning =
                                connectionLimitWarning(result.config.max_players,
                                                       result.config.max_spectators);
                            if (places_warning) report += *places_warning + "\n";
                        }
                        if (*domain == ConfigSection::k_hud)
                            report += hudLayoutReport(result.config);
                        respond(fd, "200 OK", "text/plain", report);
                    }
                }
            }
        } else if ((request.method == "GET" || request.method == "POST") &&
                   parseCrosshairsPath(request.target, &crosshair_name)) {
            if (!isValidConfigName(crosshair_name)) {
                respond(fd, "404 Not Found", "text/plain", "unknown crosshair\n");
            } else if (request.method == "POST" && isProtectedConfigName(crosshair_name)) {
                respond(fd, "403 Forbidden", "text/plain",
                        "default is read-only; save under another name\n");
            } else if (request.method == "GET") {
                std::string const path = config_dir + "/" + crosshairFileName(crosshair_name);
                std::ifstream file(path);
                if (!file && isProtectedConfigName(crosshair_name)) {
                    respond(fd, "200 OK", "text/plain", std::string(defaultCrosshairFileText()));
                } else if (!file) {
                    respond(fd, "404 Not Found", "text/plain", "not found: " + path);
                } else {
                    std::ostringstream contents;
                    contents << file.rdbuf();
                    respond(fd, "200 OK", "text/plain", contents.str());
                }
            } else {  // POST: written verbatim regardless of parse errors, like a hud_element line
                std::error_code ec;
                std::filesystem::create_directories(config_dir, ec);
                std::string const path = config_dir + "/" + crosshairFileName(crosshair_name);
                std::ofstream file(path, std::ios::trunc);
                if (!file) {
                    respond(fd, "500 Internal Server Error", "text/plain",
                            "could not write " + path);
                } else {
                    file << request.body;
                    render::CrosshairSet const parsed = render::parseCrosshairFile(request.body);
                    std::string report = "saved " + path + "\n";
                    for (render::HudParseError const& error : parsed.errors) {
                        report += "line " + std::to_string(error.line_index + 1) + ": " +
                                  error.message + "\n";
                    }
                    respond(fd, "200 OK", "text/plain", report);
                }
            }
        } else if (request.method == "GET" && request.target == "/setup") {
            respond(fd, "200 OK", "application/json",
                    firstStartNeeded(config_dir) ? "{\"needed\":true}" : "{\"needed\":false}");
        } else if (request.method == "GET" && request.target == "/players") {
            respond(fd, "200 OK", "application/json", playersJson(config_dir));
        } else if (request.method == "POST" && request.target == "/setup/player") {
            SetupReply const reply = setupPlayer(config_dir, request.body);
            respond(fd, reply.status, "text/plain", reply.body);
        } else if (request.method == "POST" && request.target == "/setup/display") {
            SetupReply const reply = setupDisplay(config_dir, request.body);
            respond(fd, reply.status, "text/plain", reply.body);
        } else if (request.method == "POST" && request.target == "/setup/keys") {
            SetupReply const reply = setupKeys(config_dir, request.body);
            respond(fd, reply.status, "text/plain", reply.body);
        } else if (request.method == "POST" && request.target == "/setup/finish") {
            std::string const choice = trimmed(request.body);
            std::optional<std::string> const name = activePlayerSet(config_dir);
            if (choice != "tutorial" && choice != "skip") {
                SetupReply const reply = badSetup();
                respond(fd, reply.status, "text/plain", reply.body);
            } else if (!name) {
                SetupReply const reply = noPlayerSelected();
                respond(fd, reply.status, "text/plain", reply.body);
            } else if (choice == "tutorial") {
                StartAction const action{StartAction::Mode::k_tutorial, {}, {}};
                respond(fd, "200 OK", "text/plain", launch(action) + "\n");
            } else {
                SetupReply const reply = setupSkipTutorial(config_dir, *name);
                respond(fd, reply.status, "text/plain", reply.body);
            }
        } else if (request.method == "POST" && request.target == "/players/select") {
            std::string const slug = trimmed(request.body);
            if (!isKnownPlayer(config_dir, slug)) {
                respond(fd, "404 Not Found", "text/plain", "unknown player\n");
            } else if (selectPlayer(config_dir, slug)) {
                respond(fd, "200 OK", "text/plain", "selected " + slug + "\n");
            } else {
                respond(fd, "500 Internal Server Error", "text/plain", "could not write config\n");
            }
        } else if (request.method == "POST" && request.target == "/query") {
            GameConfig const config = parseGameConfig(mergedConfigText(config_dir));
            respond(fd, "200 OK", "text/plain", queryGameServer(request.body, config.net_port));
        } else if (request.method == "POST" && request.target == "/overview") {
            GameConfig const config = parseGameConfig(mergedConfigText(config_dir));
            respond(fd, "200 OK", "application/json", queryOverview(request.body, config.net_port));
        } else if (request.method == "POST" && request.target == "/overview_terrain") {
            GameConfig const config = parseGameConfig(mergedConfigText(config_dir));
            respond(fd, "200 OK", "application/json",
                    queryOverviewTerrain(request.body, config.net_port));
        } else if (request.method == "GET" && request.target == "/replays") {
            respond(fd, "200 OK", "application/json", replaysJson(&replay_panel));
        } else if (request.method == "POST" && request.target == "/replay_terrain") {
            respond(fd, "200 OK", "application/json",
                    replayTerrainJson(&replay_panel, request.body));
        } else if (request.method == "POST" && request.target == "/replay_overview") {
            respond(fd, "200 OK", "application/json",
                    replayOverviewJson(&replay_panel, request.body));
        } else if (request.method == "GET" && request.target == "/routes") {
            respond(fd, "200 OK", "application/json",
                    serve::routeListingJson(routesDirectory(replay_panel)));
        } else if (request.method == "POST" && request.target == "/route_map") {
            respond(fd, "200 OK", "application/json", routeMapJson(replay_panel, request.body));
        } else if (request.method == "POST" && request.target == "/route_rollout") {
            respond(fd, "200 OK", "application/json",
                    routeRolloutResponse(replay_panel, request.body));
        } else if (request.method == "POST" && request.target == "/model_view") {
            ModelViewReply const reply = postModelView(&model_view, render_model, request.body);
            respond(fd, reply.status, reply.content_type, reply.body);
        } else if (request.method == "GET" && (request.target == "/model_view.png" ||
                                               request.target.starts_with("/model_view.png?"))) {
            std::optional<std::string> const png = readModelViewPng(model_view);
            if (png) {
                respond(fd, "200 OK", "image/png", *png);
            } else {
                respond(fd, "404 Not Found", "text/plain", "no model view\n");
            }
        } else if (request.method == "POST" && request.target == "/start") {
            if (trimmed(request.body) == "quit") {
                respond(fd, "200 OK", "text/plain", "panel closed\n");
                platform::closeSocket(fd);
                return;
            }
            std::optional<StartAction> const action = parseStartAction(request.body);
            if (!action) {
                respond(fd, "400 Bad Request", "text/plain", "unknown start action\n");
            } else if (action->mode == StartAction::Mode::k_replay &&
                       !replayFilePath(replay_panel, action->replay_file).has_value()) {
                respond(fd, "400 Bad Request", "text/plain", "bad replay name\n");
            } else {
                // Launch and KEEP SERVING -- the panel is a launcher, not a
                // one-shot gate.
                respond(fd, "200 OK", "text/plain", launch(*action) + "\n");
            }
        } else if (isMapEditorTarget(request.target)) {
            EditorReply const reply =
                map_editor_api.handle(request.method, request.target, request.body);
            respond(fd, reply.status, reply.content_type, reply.body);
        } else {
            respond(fd, "404 Not Found", "text/plain", "unknown endpoint\n");
        }
        platform::closeSocket(fd);
    }
}

}  // namespace unbound
