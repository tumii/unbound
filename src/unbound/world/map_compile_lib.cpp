/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/map_compile_lib.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <numbers>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "json.hpp"
#include "src/unbound/world/box_section.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/paint_outline.hpp"
#include "src/unbound/world/pipe_bend.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/structure_reflect.hpp"
#include "src/unbound/world/terrain_refine.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "stb_image.h"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/sign_text.hpp"

namespace unbound {
namespace {

using nlohmann::json;

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_deg_to_rad = k_pi / 180.0;

// The weapon and suit tokens a sign names, taken from `k_weapons` and `k_suits` at compile time.
// The baker reads only these name tables at run time, so the tuning columns of the rows never
// reach the map_compile binary and a tuning edit leaves the tool, and every baked map, as it is.
constexpr auto k_weapon_names = [] {
    std::array<std::string_view, weapon::k_weapons.size()> names{};
    for (std::size_t i = 0; i < names.size(); ++i) names[i] = weapon::k_weapons[i].name;
    return names;
}();
constexpr auto k_suit_names = [] {
    std::array<std::string_view, suit::k_suits.size()> names{};
    for (std::size_t i = 0; i < names.size(); ++i) names[i] = suit::k_suits[i].name;
    return names;
}();

/// \brief `weapon::weaponFromName(token)` over `k_weapon_names`; the static_assert below holds the
///   two lookups to the same answer on every row name and on a name no row has.
constexpr std::optional<weapon::WeaponType> weaponFromToken(std::string_view token) {
    for (std::size_t i = 0; i < k_weapon_names.size(); ++i) {
        if (k_weapon_names[i] == token) return static_cast<weapon::WeaponType>(i);
    }
    return std::nullopt;
}

/// \brief `suit::suitFromName(token)` over `k_suit_names`; the static_assert below holds the two
///   lookups to the same answer on every row name and on a name no row has.
constexpr std::optional<suit::SuitType> suitFromToken(std::string_view token) {
    for (std::size_t i = 0; i < k_suit_names.size(); ++i) {
        if (k_suit_names[i] == token) return static_cast<suit::SuitType>(i);
    }
    return std::nullopt;
}

static_assert(
    [] {
        for (weapon::WeaponDescription const& d : weapon::k_weapons) {
            if (weaponFromToken(d.name) != weapon::weaponFromName(d.name)) return false;
        }
        for (suit::SuitDescription const& d : suit::k_suits) {
            if (suitFromToken(d.name) != suit::suitFromName(d.name)) return false;
        }
        return weaponFromToken("no such row") == weapon::weaponFromName("no such row") &&
               suitFromToken("no such row") == suit::suitFromName("no such row");
    }(),
    "the baker's name lookups answer as weaponFromName and suitFromName");

[[noreturn]] void fail(std::string const& message) {
    throw std::runtime_error("map_compile: " + message);
}

json const& requireMember(json const& obj, char const* key, char const* ctx) {
    if (!obj.is_object() || !obj.contains(key)) {
        fail(std::string(ctx) + ": missing required field \"" + key + "\"");
    }
    return obj.at(key);
}

double readNumber(json const& value, char const* ctx) {
    if (!value.is_number()) fail(std::string(ctx) + ": expected a number");
    return value.get<double>();
}

// Integer-millimetre scale/offset: required exact so height quantization is
// exact. A fractional JSON number is rejected here, not silently truncated.
std::int64_t readInteger(json const& value, char const* ctx) {
    if (!value.is_number_integer()) fail(std::string(ctx) + ": expected an integer");
    return value.get<std::int64_t>();
}

std::string readString(json const& value, char const* ctx) {
    if (!value.is_string()) fail(std::string(ctx) + ": expected a string");
    return value.get<std::string>();
}

void readVec3Mm(json const& value, char const* ctx, double out[3]) {
    if (!value.is_array() || value.size() != 3) {
        fail(std::string(ctx) + ": expected an array of 3 numbers");
    }
    for (int i = 0; i < 3; ++i) out[i] = readNumber(value[i], ctx);
}

double optNumber(json const& obj, char const* key, double dflt, char const* ctx) {
    return obj.contains(key) ? readNumber(obj.at(key), ctx) : dflt;
}

bool optBool(json const& obj, char const* key, bool dflt, char const* ctx) {
    if (!obj.contains(key)) return dflt;
    json const& value = obj.at(key);
    if (!value.is_boolean()) fail(std::string(ctx) + ": expected a boolean");
    return value.get<bool>();
}

std::string optString(json const& obj, char const* key, std::string const& dflt, char const* ctx) {
    return obj.contains(key) ? readString(obj.at(key), ctx) : dflt;
}

// A layer colour key: an array of exactly four numbers, each in [0, 1].
LayerRgba parseLayerRgba(json const& value, std::string const& ctx) {
    if (!value.is_array() || value.size() != 4) {
        fail(ctx + ": expected [r, g, b, a] in [0, 1]");
    }
    float components[4];
    for (int i = 0; i < 4; ++i) {
        if (!value[i].is_number()) fail(ctx + ": expected [r, g, b, a] in [0, 1]");
        double const v = value[i].get<double>();
        if (v < 0.0 || v > 1.0) fail(ctx + ": expected [r, g, b, a] in [0, 1]");
        components[i] = static_cast<float>(v);
    }
    return LayerRgba{components[0], components[1], components[2], components[3]};
}

// A layer's optional fill_color/grid_color/height_line_color keys and the fade_color /
// fade_heights_mm pair; a missing key keeps LayerStyle's own default.
LayerStyle parseLayerStyle(json const& layer) {
    LayerStyle style;
    if (layer.contains("fill_color")) {
        style.fill_color = parseLayerRgba(layer.at("fill_color"), "layer.fill_color");
    }
    if (layer.contains("grid_color")) {
        style.grid_color = parseLayerRgba(layer.at("grid_color"), "layer.grid_color");
    }
    if (layer.contains("height_line_color")) {
        style.height_line_color =
            parseLayerRgba(layer.at("height_line_color"), "layer.height_line_color");
    }
    bool const has_fade_color = layer.contains("fade_color");
    bool const has_fade_heights = layer.contains("fade_heights_mm");
    if (has_fade_color && !has_fade_heights) fail("layer.fade_color: requires fade_heights_mm");
    if (has_fade_heights && !has_fade_color) fail("layer.fade_heights_mm: requires fade_color");
    if (has_fade_color) {
        style.fade_color = parseLayerRgba(layer.at("fade_color"), "layer.fade_color");
        json const& heights = layer.at("fade_heights_mm");
        char const* const heights_error =
            "layer.fade_heights_mm: expected [start, full] with start < full";
        if (!heights.is_array() || heights.size() != 2 || !heights[0].is_number() ||
            !heights[1].is_number()) {
            fail(heights_error);
        }
        float const start = static_cast<float>(heights[0].get<double>());
        float const full = static_cast<float>(heights[1].get<double>());
        if (!std::isfinite(start) || !std::isfinite(full) || !(start < full)) fail(heights_error);
        style.fade_start_mm = start;
        style.fade_full_mm = full;
    }
    return style;
}

// The top-level "play_bounds" object (optional): the play-area rectangle or circle plus its
// style. A rectangle's x_mm/y_mm are given together or not at all; either given alone is rejected
// so an author can never end up with a rectangle unbounded on one axis by a typo. A circle needs
// both center_mm and radius_mm, and each shape rejects the other shape's keys.
void parsePlayBounds(json const& doc, ManifestSpec* spec) {
    if (!doc.contains("play_bounds")) return;
    json const& b = doc.at("play_bounds");
    if (!b.is_object()) fail("manifest.play_bounds must be an object");

    std::string const shape = optString(b, "shape", "rectangle", "manifest.play_bounds.shape");
    if (shape != "rectangle" && shape != "circle") {
        fail("manifest.play_bounds.shape: unknown value \"" + shape +
             "\" (expected rectangle|circle)");
    }
    bool const has_x = b.contains("x_mm");
    bool const has_y = b.contains("y_mm");
    bool const has_center = b.contains("center_mm");
    bool const has_radius = b.contains("radius_mm");
    if (shape == "circle") {
        if (has_x || has_y) {
            fail("manifest.play_bounds: a circle takes center_mm and radius_mm, not x_mm/y_mm");
        }
        if (!has_center || !has_radius) {
            fail("manifest.play_bounds: a circle needs center_mm and radius_mm");
        }
        json const& center = b.at("center_mm");
        if (!center.is_array() || center.size() != 2 || !center[0].is_number() ||
            !center[1].is_number()) {
            fail("manifest.play_bounds.center_mm: expected [x, y]");
        }
        double const radius = readNumber(b.at("radius_mm"), "manifest.play_bounds.radius_mm");
        if (!(radius > 0.0)) fail("manifest.play_bounds.radius_mm must be > 0");
        spec->play_bounds = circleBounds(center[0].get<double>(), center[1].get<double>(), radius);
    } else {
        if (has_center || has_radius) {
            fail("manifest.play_bounds: center_mm and radius_mm need \"shape\": \"circle\"");
        }
        if (has_x != has_y) {
            fail("manifest.play_bounds: x_mm and y_mm must be given together");
        }
        if (has_x && has_y) {
            auto const read_axis = [](json const& arr, char const* ctx) {
                if (!arr.is_array() || arr.size() != 2 || !arr[0].is_number() ||
                    !arr[1].is_number()) {
                    fail(std::string(ctx) + ": expected [min, max] with min < max");
                }
                double const lo = arr[0].get<double>();
                double const hi = arr[1].get<double>();
                if (!(lo < hi)) fail(std::string(ctx) + ": expected [min, max] with min < max");
                return std::pair<double, double>{lo, hi};
            };
            auto const [min_x, max_x] = read_axis(b.at("x_mm"), "manifest.play_bounds.x_mm");
            auto const [min_y, max_y] = read_axis(b.at("y_mm"), "manifest.play_bounds.y_mm");
            spec->play_bounds = PlayBoundsMm{min_x, max_x, min_y, max_y};
        }
    }

    if (b.contains("color")) {
        spec->bounds_style.color = parseLayerRgba(b.at("color"), "manifest.play_bounds.color");
    }
    if (b.contains("grid_spacing_mm")) {
        double const spacing =
            readNumber(b.at("grid_spacing_mm"), "manifest.play_bounds.grid_spacing_mm");
        if (!(spacing > 0.0)) fail("manifest.play_bounds.grid_spacing_mm must be > 0");
        spec->bounds_style.grid_spacing_mm = spacing;
    }
}

// manifest.rotate_quarter_turns: an integer in [0, 3], default 0.
int parseRotateQuarterTurns(json const& doc) {
    if (!doc.contains("rotate_quarter_turns")) return 0;
    json const& value = doc.at("rotate_quarter_turns");
    if (!value.is_number_integer()) {
        fail("manifest.rotate_quarter_turns: expected an integer in [0, 3]");
    }
    std::int64_t const turns = value.get<std::int64_t>();
    if (turns < 0 || turns > 3)
        fail("manifest.rotate_quarter_turns: expected an integer in [0, 3]");
    return static_cast<int>(turns);
}

MirrorMode parseMirror(std::string const& text) {
    if (text == "none") return MirrorMode::k_none;
    if (text == "n") return MirrorMode::k_n;
    if (text == "e") return MirrorMode::k_e;
    if (text == "s") return MirrorMode::k_s;
    if (text == "w") return MirrorMode::k_w;
    if (text == "ne") return MirrorMode::k_ne;
    if (text == "nw") return MirrorMode::k_nw;
    if (text == "se") return MirrorMode::k_se;
    if (text == "sw") return MirrorMode::k_sw;
    fail("manifest.mirror: unknown value \"" + text + "\" (expected none|n|e|s|w|ne|nw|se|sw)");
}

/// \brief A structure's "outline_color" into the placement: the string "team" sets `outline_team`,
///   a colour sets `outline_color`; any other value fails `structure.outline_color: expected
///   [r, g, b, a] in [0, 1] or "team"`.
void parseStructureOutline(json const& value, StructurePlacement* placement) {
    if (value == "team") {
        placement->outline_team = true;
        return;
    }
    try {
        placement->outline_color = parseLayerRgba(value, "structure.outline_color");
    } catch (std::runtime_error const&) {
        fail("structure.outline_color: expected [r, g, b, a] in [0, 1] or \"team\"");
    }
}

/// \brief An arc's "bowl_ends" (none|start|end|both) into the placement's two bowl flags; any
///   other value fails `structure.bowl_ends: unknown value "<v>" (expected none|start|end|both)`.
void parseBowlEnds(std::string const& text, StructurePlacement* placement) {
    if (text != "none" && text != "start" && text != "end" && text != "both") {
        fail("structure.bowl_ends: unknown value \"" + text + "\" (expected none|start|end|both)");
    }
    placement->bowl_start = text == "start" || text == "both";
    placement->bowl_end = text == "end" || text == "both";
}

/// \brief Fails with the first bend validity rule `b` breaks (the messages parseManifest
///   documents); returns normally for a valid bend.
void validateBend(StructurePrimitive const& b) {
    constexpr double k_angle_tol = 1e-9;
    if (!(b.radius_mm > 0.0)) fail("structure.radius_mm must be > 0");
    if (!(b.thickness_mm >= 0.0)) fail("structure.thickness_mm must be >= 0 on a bend");
    if (!(b.sweep_rad > 0.0)) fail("structure.sweep_deg must be > 0 on a bend");
    if (!(b.bend_rad > 0.0 && b.bend_rad <= 2.0 * k_pi + k_angle_tol)) {
        fail("structure.bend_deg must be in (0, 360]");
    }
    if (!(b.bend_radius_mm >= 0.0)) fail("structure.bend_radius_mm must be >= 0");
    if (b.bend_radius_mm > 0.0) {
        double const reach = b.radius_mm + (b.arc_concave ? b.thickness_mm : 0.0);
        if (b.bend_radius_mm < reach) {
            fail(
                "structure.bend_radius_mm must be >= radius_mm (+ thickness_mm when concave): "
                "the tube may not cross its own axis");
        }
        return;
    }
    double const end = b.sweep_start_rad + b.sweep_rad;
    bool const u_side = b.sweep_start_rad >= -k_angle_tol && end <= k_pi + k_angle_tol;
    bool const minus_u_side = b.sweep_start_rad >= -k_pi - k_angle_tol && end <= k_angle_tol;
    if (!u_side && !minus_u_side) {
        fail(
            "structure: a bowl (bend_radius_mm 0) needs its cross-section on one side of its "
            "axis (sweep_start_deg to sweep_start_deg + sweep_deg within [0, 180] or [-180, 0])");
    }
}

ArcEdge parseEdge(std::string const& text) {
    if (text == "straight") return ArcEdge::k_straight;
    if (text == "rounded") return ArcEdge::k_rounded;
    fail("structure.edge: unknown value \"" + text + "\" (expected straight|rounded)");
}

RegionShape parseRegionShape(std::string const& text) {
    if (text == "circle") return RegionShape::k_circle;
    if (text == "polygon") return RegionShape::k_polygon;
    if (text == "wall") return RegionShape::k_wall;
    fail("region.shape: unknown value \"" + text + "\" (expected circle|polygon|wall)");
}

RegionSign parseRegionSign(std::string const& text) {
    if (text == "void") return RegionSign::k_void;
    if (text == "solid") return RegionSign::k_solid;
    fail("region.sign: unknown value \"" + text + "\" (expected void|solid)");
}

RegionExtent parseRegionExtent(std::string const& text) {
    if (text == "layer_gap") return RegionExtent::k_layer_gap;
    if (text == "layer_offset") return RegionExtent::k_layer_offset;
    if (text == "z_span") return RegionExtent::k_z_span;
    fail("region.extent: unknown value \"" + text + "\" (expected layer_gap|layer_offset|z_span)");
}

// The footprint half of a region/zone record: "shape" plus that shape's own
// fields, one authoring vocabulary for both. `ctx` names the owning record in
// error messages ("region", "spawn_zone").
PlanShape parsePlanShape(json const& j, std::string const& ctx, std::vector<RegionPoint>* points) {
    PlanShape out;
    std::string const shape_ctx = ctx + ".shape";
    out.shape =
        parseRegionShape(readString(requireMember(j, "shape", ctx.c_str()), shape_ctx.c_str()));
    switch (out.shape) {
        case RegionShape::k_circle: {
            json const& c = requireMember(j, "center_mm", ctx.c_str());
            if (!c.is_array() || c.size() != 2) fail(ctx + ".center_mm: expected [x, y]");
            out.center_x_mm = readNumber(c[0], (ctx + ".center_mm").c_str());
            out.center_y_mm = readNumber(c[1], (ctx + ".center_mm").c_str());
            out.radius_mm = readNumber(requireMember(j, "radius_mm", ctx.c_str()),
                                       (ctx + ".radius_mm").c_str());
            break;
        }
        case RegionShape::k_wall: {
            json const& from = requireMember(j, "from_mm", ctx.c_str());
            json const& to = requireMember(j, "to_mm", ctx.c_str());
            if (!from.is_array() || from.size() != 2) fail(ctx + ".from_mm: expected [x, y]");
            if (!to.is_array() || to.size() != 2) fail(ctx + ".to_mm: expected [x, y]");
            out.ax_mm = readNumber(from[0], (ctx + ".from_mm").c_str());
            out.ay_mm = readNumber(from[1], (ctx + ".from_mm").c_str());
            out.bx_mm = readNumber(to[0], (ctx + ".to_mm").c_str());
            out.by_mm = readNumber(to[1], (ctx + ".to_mm").c_str());
            out.half_width_mm = readNumber(requireMember(j, "half_width_mm", ctx.c_str()),
                                           (ctx + ".half_width_mm").c_str());
            break;
        }
        case RegionShape::k_polygon: {
            json const& pts = requireMember(j, "points_mm", ctx.c_str());
            if (!pts.is_array() || pts.size() < 3) {
                fail(ctx + ".points_mm: must have at least 3 points");
            }
            out.first_point = static_cast<std::uint32_t>(points->size());
            out.point_count = static_cast<std::uint32_t>(pts.size());
            for (json const& p : pts) {
                if (!p.is_array() || p.size() != 2) fail(ctx + ".points_mm: expected [x, y] pairs");
                RegionPoint rp;
                rp.x_mm = readNumber(p[0], (ctx + ".points_mm").c_str());
                rp.y_mm = readNumber(p[1], (ctx + ".points_mm").c_str());
                points->push_back(rp);
            }
            break;
        }
    }
    return out;
}

Region parseRegion(json const& r, std::vector<RegionPoint>* points) {
    Region out;
    out.sign = parseRegionSign(readString(requireMember(r, "sign", "region"), "region.sign"));
    out.extent =
        parseRegionExtent(readString(requireMember(r, "extent", "region"), "region.extent"));
    std::int64_t const base_layer =
        readInteger(requireMember(r, "base_layer", "region"), "region.base_layer");
    if (base_layer < 0) fail("region.base_layer: must be >= 0");
    out.base_layer = static_cast<std::uint32_t>(base_layer);
    out.z_min_mm = optNumber(r, "z_min_mm", 0.0, "region.z_min_mm");
    out.z_max_mm = optNumber(r, "z_max_mm", 0.0, "region.z_max_mm");
    setPlanShape(&out, parsePlanShape(r, "region", points));
    if (r.contains("fill_color") || r.contains("grid_color") || r.contains("outline_color")) {
        StructureStyle style;
        if (r.contains("fill_color")) {
            style.fill_color = parseLayerRgba(r.at("fill_color"), "region.fill_color");
        }
        if (r.contains("grid_color")) {
            style.grid_color = parseLayerRgba(r.at("grid_color"), "region.grid_color");
        }
        if (r.contains("outline_color")) {
            style.outline_color = parseLayerRgba(r.at("outline_color"), "region.outline_color");
        }
        out.style = style;
    }
    return out;
}

/// \brief A team-id-shaped field (0 = any team, otherwise [1, k_max_teams]): `field` is a spawn
///   zone's "team" or a zone's "owner", named `ctx.field` in the failure message.
std::uint8_t parseBoundedTeamField(json const& obj, char const* field, char const* ctx) {
    std::string const field_ctx = std::string(ctx) + "." + field;
    std::int64_t const value =
        obj.contains(field) ? readInteger(obj.at(field), field_ctx.c_str()) : 0;
    if (value < 0 || value > static_cast<std::int64_t>(k_max_teams)) {
        fail(field_ctx + ": " + std::to_string(value) + " is not a team id in [0, " +
             std::to_string(static_cast<int>(k_max_teams)) + "] (0 = any team)");
    }
    return static_cast<std::uint8_t>(value);
}

std::uint8_t parseTeamId(json const& owner, char const* ctx) {
    return parseBoundedTeamField(owner, "team", ctx);
}

/// \brief Parses an optional "z_span_mm": [min, max] member of a zone or spawn-zone record;
///   absent -> nullopt. Ordering is checked at bake (validateZSpan), not here.
std::optional<ZSpanMm> parseZSpan(json const& obj, char const* ctx) {
    if (!obj.contains("z_span_mm")) return std::nullopt;
    std::string const field_ctx = std::string(ctx) + ".z_span_mm";
    json const& span = obj.at("z_span_mm");
    if (!span.is_array() || span.size() != 2) fail(field_ctx + ": expected [min, max]");
    return ZSpanMm{readNumber(span[0], field_ctx.c_str()), readNumber(span[1], field_ctx.c_str())};
}

/// \brief A spawn zone's or an objective's "zone" link, as the record's `zone_index` stores it.
/// \detail Fails via fail(), with `ctx` naming the member: a value that is not a JSON integer
///   `<ctx>: expected an integer`, one above 2147483647 `<ctx>: must be <= 2147483647`, a negative
///   one `<ctx>: must be >= 0`. An unsigned value is range-checked before any signed conversion.
std::int32_t readZoneLink(json const& value, char const* ctx) {
    constexpr std::int32_t k_max_link = std::numeric_limits<std::int32_t>::max();
    std::string const too_large = std::string(ctx) + ": must be <= " + std::to_string(k_max_link);
    if (value.is_number_unsigned() &&
        value.get<std::uint64_t>() > static_cast<std::uint64_t>(k_max_link)) {
        fail(too_large);
    }
    std::int64_t const zone_index = readInteger(value, ctx);
    if (zone_index < 0) fail(std::string(ctx) + ": must be >= 0");
    return static_cast<std::int32_t>(zone_index);
}

SpawnZone parseSpawnZone(json const& z, std::vector<RegionPoint>* points) {
    SpawnZone out;
    out.footprint = parsePlanShape(z, "spawn_zone", points);
    out.team_id = parseTeamId(z, "spawn_zone");
    if (z.contains("zone")) out.zone_index = readZoneLink(z.at("zone"), "spawn_zone.zone");
    out.z_span = parseZSpan(z, "spawn_zone");
    return out;
}

/// \brief Parses a zone's "kind" value: "capture", "course" or "flag".
/// \throws via fail() on any other value.
MapZoneKind parseMapZoneKind(std::string const& text) {
    if (text == "capture") return MapZoneKind::k_capture;
    if (text == "course") return MapZoneKind::k_course;
    if (text == "flag") return MapZoneKind::k_flag;
    fail("zone.kind: unknown value \"" + text + "\" (expected capture|course|flag)");
}

/// \brief Parses one "zones" entry: the footprint keys parsePlanShape reads for its own "shape"
///   (checked against an allow-list computed from that shape, since the set of legal keys depends
///   on it) plus "kind", "owner", "name" and "z_span_mm" -- any other key fails, so "mirror" (zones
///   are never mirror-expanded) is rejected too.
MapZone parseZone(json const& z, std::vector<RegionPoint>* points) {
    MapZone out;
    out.footprint = parsePlanShape(z, "zone", points);

    std::vector<std::string> allowed{"kind", "owner", "name", "z_span_mm"};
    switch (out.footprint.shape) {
        case RegionShape::k_circle:
            allowed.insert(allowed.end(), {"shape", "center_mm", "radius_mm"});
            break;
        case RegionShape::k_wall:
            allowed.insert(allowed.end(), {"shape", "from_mm", "to_mm", "half_width_mm"});
            break;
        case RegionShape::k_polygon:
            allowed.insert(allowed.end(), {"shape", "points_mm"});
            break;
    }
    for (auto const& [key, value] : z.items()) {
        if (std::find(allowed.begin(), allowed.end(), key) == allowed.end()) {
            fail("zone: unknown field \"" + key + "\"");
        }
    }

    if (!z.contains("kind")) fail("zone.kind: missing required field \"kind\"");
    out.kind = parseMapZoneKind(readString(z.at("kind"), "zone.kind"));
    out.owner_team = parseBoundedTeamField(z, "owner", "zone");
    out.name = readString(requireMember(z, "name", "zone"), "zone.name");
    if (out.name.empty()) fail("zone.name must not be empty");
    out.z_span = parseZSpan(z, "zone");
    return out;
}

ObjectiveKind parseObjectiveKind(std::string const& text) {
    if (text == "flag_stand") return ObjectiveKind::k_flag_stand;
    fail("objective.kind: unknown value \"" + text + "\" (expected flag_stand)");
}

MapObjective parseObjective(json const& o, ObjectivePlacement* placement) {
    for (auto const& [key, value] : o.items()) {
        if (key != "kind" && key != "team" && key != "position_mm" && key != "ground_relative" &&
            key != "zone") {
            fail("objective: unknown field \"" + key + "\"");
        }
    }
    MapObjective out;
    out.kind =
        parseObjectiveKind(readString(requireMember(o, "kind", "objective"), "objective.kind"));
    out.team_id = parseTeamId(o, "objective");
    double pos[3];
    readVec3Mm(requireMember(o, "position_mm", "objective"), "objective.position_mm", pos);
    out.x_mm = pos[0];
    out.y_mm = pos[1];
    out.z_mm = pos[2];
    placement->ground_relative = optBool(o, "ground_relative", false, "objective.ground_relative");
    if (o.contains("zone")) out.zone_index = readZoneLink(o.at("zone"), "objective.zone");
    return out;
}

// A sign's failure, "manifest.signs[<index>]: <reason>".
[[noreturn]] void failSign(std::size_t index, std::string const& reason) {
    fail("manifest.signs[" + std::to_string(index) + "]: " + reason);
}

// A literal sign text: non-empty, printable ASCII and '\n' only.
void validateSignText(std::size_t index, std::string const& text) {
    if (text.empty()) failSign(index, "text is empty");
    for (char const c : text) {
        auto const byte = static_cast<unsigned char>(c);
        if (c != '\n' && (byte < 0x20U || byte > 0x7EU)) {
            failSign(index, "text holds a character outside printable ASCII");
        }
    }
}

// A name sign's prefix line: non-empty, printable ASCII without '\n', at most k_sign_wrap_columns
// characters.
void validateSignPrefix(std::size_t index, std::string const& prefix) {
    if (prefix.empty()) failSign(index, "prefix is empty");
    for (char const c : prefix) {
        auto const byte = static_cast<unsigned char>(c);
        if (byte < 0x20U || byte > 0x7EU) {
            failSign(index, "prefix holds a character outside printable ASCII");
        }
    }
    if (prefix.size() > k_sign_wrap_columns) {
        failSign(index,
                 "prefix is longer than " + std::to_string(k_sign_wrap_columns) + " characters");
    }
}

// One "signs" entry: exactly one of text/weapon/suit (weapon and suit with "show"), the text
// block's centre, cap height and the optional yaw, colour and draw distance.
MapSign parseSign(json const& j, std::size_t index) {
    if (!j.is_object()) failSign(index, "expected an object");
    bool const has_text = j.contains("text");
    bool const has_weapon = j.contains("weapon");
    bool const has_suit = j.contains("suit");
    if (static_cast<int>(has_text) + static_cast<int>(has_weapon) + static_cast<int>(has_suit) !=
        1) {
        failSign(index, "needs exactly one of text, weapon, suit");
    }
    for (auto const& [key, value] : j.items()) {
        bool const known = key == "text" || key == "weapon" || key == "suit" ||
                           (key == "show" && !has_text) || (key == "prefix" && !has_text) ||
                           key == "position_mm" || key == "height_mm" || key == "yaw_deg" ||
                           key == "color" || key == "max_distance_mm";
        if (!known) failSign(index, "unknown field \"" + key + "\"");
    }
    std::string const ctx = "manifest.signs[" + std::to_string(index) + "]";
    MapSign out;
    if (has_text) {
        out.content.source = SignSource::k_text;
        out.content.text = readString(j.at("text"), (ctx + ".text").c_str());
        validateSignText(index, out.content.text);
    } else {
        bool stats = false;
        std::string const show = j.contains("show") && j.at("show").is_string()
                                     ? j.at("show").get<std::string>()
                                     : std::string();
        if (show == "stats") {
            stats = true;
        } else if (show != "name") {
            failSign(index, "show must be name or stats");
        }
        if (has_weapon) {
            std::string const token = readString(j.at("weapon"), (ctx + ".weapon").c_str());
            std::optional<weapon::WeaponType> const w = weaponFromToken(token);
            if (!w.has_value() || *w == weapon::WeaponType::k_none) {
                failSign(index, "unknown weapon \"" + token + "\"");
            }
            out.content.source = stats ? SignSource::k_weapon_stats : SignSource::k_weapon_name;
            out.content.weapon = *w;
        } else {
            std::string const token = readString(j.at("suit"), (ctx + ".suit").c_str());
            std::optional<suit::SuitType> const t = suitFromToken(token);
            if (!t.has_value()) failSign(index, "unknown suit \"" + token + "\"");
            out.content.source = stats ? SignSource::k_suit_stats : SignSource::k_suit_name;
            out.content.suit = *t;
        }
        if (j.contains("prefix")) {
            if (stats) failSign(index, "prefix needs show name");
            out.content.text = readString(j.at("prefix"), (ctx + ".prefix").c_str());
            validateSignPrefix(index, out.content.text);
        }
    }
    double pos[3];
    readVec3Mm(requireMember(j, "position_mm", ctx.c_str()), (ctx + ".position_mm").c_str(), pos);
    out.x_mm = pos[0];
    out.y_mm = pos[1];
    out.z_mm = pos[2];
    out.height_mm =
        readNumber(requireMember(j, "height_mm", ctx.c_str()), (ctx + ".height_mm").c_str());
    if (j.contains("yaw_deg")) {
        out.yaw_rad = readNumber(j.at("yaw_deg"), (ctx + ".yaw_deg").c_str()) * k_deg_to_rad;
    }
    if (j.contains("color")) out.color = parseLayerRgba(j.at("color"), ctx + ".color");
    out.max_distance_mm = optNumber(j, "max_distance_mm", 0.0, (ctx + ".max_distance_mm").c_str());
    return out;
}

// One "terrain_paints" entry: layers into layer_mask, points_mm with the optional per-point
// arc_deg sweeps, and the required fill and grid colours. Outline geometry and layer existence are
// bakeMap's checks.
TerrainPaint parseTerrainPaint(json const& j, std::size_t index) {
    std::string const ctx = "manifest.terrain_paints[" + std::to_string(index) + "]";
    if (!j.is_object()) fail(ctx + ": expected an object");
    for (auto const& [key, value] : j.items()) {
        bool const known = key == "layers" || key == "points_mm" || key == "arc_deg" ||
                           key == "fill_color" || key == "grid_color";
        if (!known) fail(ctx + ": unknown field \"" + key + "\"");
    }
    TerrainPaint out;
    std::string const layers_error = ctx +
                                     ": layers must be a non-empty array of distinct integers "
                                     "in [0, " +
                                     std::to_string(k_max_terrain_paint_layer) + "]";
    json const& layers = requireMember(j, "layers", ctx.c_str());
    if (!layers.is_array() || layers.empty()) fail(layers_error);
    for (json const& layer : layers) {
        if (!layer.is_number_integer()) fail(layers_error);
        std::int64_t const k = layer.get<std::int64_t>();
        if (k < 0 || k > static_cast<std::int64_t>(k_max_terrain_paint_layer)) fail(layers_error);
        std::uint32_t const bit = std::uint32_t{1} << static_cast<std::uint32_t>(k);
        if ((out.layer_mask & bit) != 0) fail(layers_error);
        out.layer_mask |= bit;
    }
    std::string const points_ctx = ctx + ".points_mm";
    json const& points = requireMember(j, "points_mm", ctx.c_str());
    if (!points.is_array()) fail(points_ctx + ": expected [x, y] pairs");
    for (json const& p : points) {
        if (!p.is_array() || p.size() != 2) fail(points_ctx + ": expected [x, y] pairs");
        out.outline.push_back(PaintVertex{.x_mm = readNumber(p[0], points_ctx.c_str()),
                                          .y_mm = readNumber(p[1], points_ctx.c_str())});
    }
    if (j.contains("arc_deg")) {
        json const& arcs = j.at("arc_deg");
        if (!arcs.is_array() || arcs.size() != points.size()) {
            fail(ctx + ": arc_deg must have one entry per point");
        }
        std::string const arc_ctx = ctx + ".arc_deg";
        for (std::size_t i = 0; i < arcs.size(); ++i) {
            out.outline[i].sweep_deg = readNumber(arcs[i], arc_ctx.c_str());
        }
    }
    out.fill_color =
        parseLayerRgba(requireMember(j, "fill_color", ctx.c_str()), ctx + ".fill_color");
    out.grid_color =
        parseLayerRgba(requireMember(j, "grid_color", ctx.c_str()), ctx + ".grid_color");
    return out;
}

// One "callouts" entry: exactly "name" (a string) and "points_mm" ([x, y] pairs). Name and vertex
// count rules are bakeMap's checks.
MapCallout parseCallout(json const& j, std::size_t index) {
    std::string const ctx = "manifest.callouts[" + std::to_string(index) + "]";
    if (!j.is_object()) fail(ctx + ": expected an object");
    for (auto const& [key, value] : j.items()) {
        if (key != "name" && key != "points_mm") fail(ctx + ": unknown field \"" + key + "\"");
    }
    MapCallout out;
    json const& name = requireMember(j, "name", ctx.c_str());
    if (!name.is_string()) fail(ctx + ": name must be a string");
    out.name = name.get<std::string>();
    std::string const points_ctx = ctx + ".points_mm";
    json const& points = requireMember(j, "points_mm", ctx.c_str());
    if (!points.is_array()) fail(points_ctx + ": expected [x, y] pairs");
    for (json const& p : points) {
        if (!p.is_array() || p.size() != 2) fail(points_ctx + ": expected [x, y] pairs");
        out.outline.push_back(CalloutVertex{.x_mm = readNumber(p[0], points_ctx.c_str()),
                                            .y_mm = readNumber(p[1], points_ctx.c_str())});
    }
    return out;
}

bool isPowerOfTwoInRange(std::int64_t value, std::int64_t lo, std::int64_t hi) {
    return value >= lo && value <= hi && (value & (value - 1)) == 0;
}

// The skybox's "sun" object: required azimuth and elevation; optional diameter, colour, intensity
// and ambient; nothing else.
SkySunSource parseSkySun(json const& j) {
    if (!j.is_object()) fail("manifest.skybox.sun must be an object");
    for (auto const& [key, value] : j.items()) {
        if (key != "azimuth_deg" && key != "elevation_deg" && key != "diameter_deg" &&
            key != "color" && key != "intensity" && key != "ambient") {
            fail("manifest.skybox.sun: unknown field \"" + key + "\"");
        }
    }
    SkySunSource out;
    out.azimuth_deg = readNumber(requireMember(j, "azimuth_deg", "manifest.skybox.sun"),
                                 "manifest.skybox.sun.azimuth_deg");
    if (!std::isfinite(out.azimuth_deg)) fail("manifest.skybox.sun.azimuth_deg must be finite");
    out.elevation_deg = readNumber(requireMember(j, "elevation_deg", "manifest.skybox.sun"),
                                   "manifest.skybox.sun.elevation_deg");
    if (!(out.elevation_deg >= 0.0 && out.elevation_deg <= 90.0)) {
        fail("manifest.skybox.sun.elevation_deg must be in [0, 90]");
    }
    out.diameter_deg = optNumber(j, "diameter_deg", k_default_sun_diameter_deg,
                                 "manifest.skybox.sun.diameter_deg");
    if (!(out.diameter_deg >= 0.0 && out.diameter_deg <= 10.0)) {
        fail("manifest.skybox.sun.diameter_deg must be in [0, 10]");
    }
    if (j.contains("color")) {
        json const& color = j.at("color");
        char const* const color_msg = "manifest.skybox.sun.color: expected [r, g, b] in [0, 1]";
        if (!color.is_array() || color.size() != 3) fail(color_msg);
        for (std::size_t i = 0; i < 3; ++i) {
            if (!color[i].is_number()) fail(color_msg);
            double const channel = color[i].get<double>();
            if (!(channel >= 0.0 && channel <= 1.0)) fail(color_msg);
            out.color[i] = channel;
        }
    }
    out.intensity = optNumber(j, "intensity", 1.0, "manifest.skybox.sun.intensity");
    if (!(out.intensity >= 0.0 && out.intensity <= 4.0)) {
        fail("manifest.skybox.sun.intensity must be in [0, 4]");
    }
    out.ambient = optNumber(j, "ambient", 1.0, "manifest.skybox.sun.ambient");
    if (!(out.ambient >= 0.0 && out.ambient <= 4.0)) {
        fail("manifest.skybox.sun.ambient must be in [0, 4]");
    }
    return out;
}

// The "skybox" object (optional, top level): optional equirect path + bake params, stars, sun.
// Rejects an unknown field so a typo in the manifest fails loudly rather than
// being silently ignored.
std::optional<SkyboxSource> parseSkybox(json const& doc) {
    if (!doc.contains("skybox")) return std::nullopt;
    json const& s = doc.at("skybox");
    if (!s.is_object()) fail("manifest.skybox must be an object");
    for (auto const& [key, value] : s.items()) {
        if (key != "equirect" && key != "face_size" && key != "yaw_deg" && key != "stars" &&
            key != "sun") {
            fail("manifest.skybox: unknown field \"" + key + "\"");
        }
    }

    SkyboxSource out;
    if (s.contains("equirect")) {
        out.equirect_path = readString(s.at("equirect"), "manifest.skybox.equirect");
    } else {
        for (char const* key : {"face_size", "yaw_deg"}) {
            if (s.contains(key)) {
                fail(std::string("manifest.skybox: \"") + key + "\" needs \"equirect\"");
            }
        }
    }
    std::int64_t const face_size =
        s.contains("face_size") ? readInteger(s.at("face_size"), "manifest.skybox.face_size") : 512;
    if (!isPowerOfTwoInRange(face_size, 64, 2048)) {
        fail("manifest.skybox.face_size must be a power of two in [64, 2048]");
    }
    out.face_size = static_cast<std::uint32_t>(face_size);
    out.yaw_deg = optNumber(s, "yaw_deg", 0.0, "manifest.skybox.yaw_deg");
    if (s.contains("stars")) {
        json const& stars = s.at("stars");
        if (stars.is_boolean()) {
            out.stars = stars.get<bool>() ? 1.0 : 0.0;
        } else if (stars.is_number() && stars.get<double>() >= 0.0 && stars.get<double>() <= 1.0) {
            out.stars = stars.get<double>();
        } else {
            fail("manifest.skybox.stars must be a bool or a number in [0, 1]");
        }
    }
    if (s.contains("sun")) out.sun = parseSkySun(s.at("sun"));
    return out;
}

// A box's optional "top_inset_mm": [neg_x, pos_x, neg_y, pos_y] or "top_scale": s (0 < s; every
// inset becomes (1 - s) * that axis's half extent). Neither key leaves the insets 0.
void parseBoxTopInsets(json const& s, StructurePrimitive* box) {
    if (s.contains("top_inset_mm")) {
        json const& insets = s.at("top_inset_mm");
        if (!insets.is_array() || insets.size() != 4) {
            fail("structure.top_inset_mm must be an array of 4 numbers");
        }
        box->top_inset_neg_x_mm = readNumber(insets[0], "structure.top_inset_mm[0]");
        box->top_inset_pos_x_mm = readNumber(insets[1], "structure.top_inset_mm[1]");
        box->top_inset_neg_y_mm = readNumber(insets[2], "structure.top_inset_mm[2]");
        box->top_inset_pos_y_mm = readNumber(insets[3], "structure.top_inset_mm[3]");
    } else if (s.contains("top_scale")) {
        double const scale = readNumber(s.at("top_scale"), "structure.top_scale");
        if (!(scale > 0.0)) fail("structure.top_scale must be > 0");
        box->top_inset_neg_x_mm = (1.0 - scale) * box->half_x_mm;
        box->top_inset_pos_x_mm = (1.0 - scale) * box->half_x_mm;
        box->top_inset_neg_y_mm = (1.0 - scale) * box->half_y_mm;
        box->top_inset_pos_y_mm = (1.0 - scale) * box->half_y_mm;
    }
}

// A box's "cuts": [{"center_mm": [x, y, z], "half_mm": [hx, hy, hz]}, ...] in host-local mm; every
// half extent must be > 0.
std::vector<BoxCut> parseBoxCuts(json const& cuts) {
    if (!cuts.is_array()) fail("structure.cuts must be an array");
    std::vector<BoxCut> out;
    for (json const& c : cuts) {
        BoxCut cut;
        double center[3];
        double half[3];
        readVec3Mm(requireMember(c, "center_mm", "structure.cuts"), "structure.cuts.center_mm",
                   center);
        readVec3Mm(requireMember(c, "half_mm", "structure.cuts"), "structure.cuts.half_mm", half);
        for (int axis = 0; axis < 3; ++axis) {
            if (!(half[axis] > 0.0)) fail("structure.cuts.half_mm must be > 0");
            cut.center_mm[axis] = center[axis];
            cut.half_mm[axis] = half[axis];
        }
        out.push_back(cut);
    }
    return out;
}

StructurePrimitive parseStructure(json const& s, StructurePlacement* placement) {
    std::string const kind = readString(requireMember(s, "kind", "structure"), "structure.kind");

    StructurePrimitive out;
    double center[3];
    readVec3Mm(requireMember(s, "center_mm", "structure"), "structure.center_mm", center);
    out.center_x_mm = center[0];
    out.center_y_mm = center[1];
    out.center_z_mm = center[2];
    out.yaw_rad = optNumber(s, "yaw_deg", 0.0, "structure.yaw_deg") * k_deg_to_rad;

    placement->ground_relative = optBool(s, "ground_relative", false, "structure.ground_relative");
    placement->mirror = optBool(s, "mirror", true, "structure.mirror");
    placement->carve_terrain = optBool(s, "carve_terrain", false, "structure.carve_terrain");
    if (s.contains("carve_bottom_mm") && !placement->carve_terrain) {
        fail("structure.carve_bottom_mm needs carve_terrain");
    }
    if (s.contains("carve_inset_mm") && !placement->carve_terrain) {
        fail("structure.carve_inset_mm needs carve_terrain");
    }
    placement->carve_bottom_mm = optNumber(s, "carve_bottom_mm", 0.0, "structure.carve_bottom_mm");
    placement->carve_inset_mm = optNumber(s, "carve_inset_mm", 0.0, "structure.carve_inset_mm");
    if (placement->carve_inset_mm < 0.0) fail("structure.carve_inset_mm must be >= 0");
    if (placement->carve_terrain && (kind == "arc" || kind == "bend")) {
        fail("structure.carve_terrain: not supported for an arc or bend");
    }
    if (s.contains("fill_color")) {
        placement->fill_color = parseLayerRgba(s.at("fill_color"), "structure.fill_color");
    }
    if (s.contains("grid_color")) {
        placement->grid_color = parseLayerRgba(s.at("grid_color"), "structure.grid_color");
    }
    if (s.contains("outline_color")) parseStructureOutline(s.at("outline_color"), placement);

    bool const has_top_inset = s.contains("top_inset_mm");
    bool const has_top_scale = s.contains("top_scale");
    if (has_top_inset && has_top_scale) {
        fail("structure.top_inset_mm and structure.top_scale are exclusive");
    }
    if ((has_top_inset || has_top_scale) && kind != "box") {
        fail("structure.top_inset_mm and structure.top_scale apply only to a box");
    }

    if (s.contains("cuts")) {
        if (kind != "box") fail("structure.cuts: only a box can be cut");
        placement->cuts = parseBoxCuts(s.at("cuts"));
    }
    if (s.contains("slope") && kind != "arc") fail("structure.slope: only an arc can slope");
    if (s.contains("bowl_ends") && kind != "arc") {
        fail("structure.bowl_ends: only an arc has bowl ends");
    }

    if (kind == "box" || kind == "wedge") {
        out.kind = kind == "box" ? StructureKind::k_box : StructureKind::k_wedge;
        double half[3];
        readVec3Mm(requireMember(s, "half_mm", "structure"), "structure.half_mm", half);
        out.half_x_mm = half[0];
        out.half_y_mm = half[1];
        out.half_z_mm = half[2];
        if (out.kind == StructureKind::k_box) {
            parseBoxTopInsets(s, &out);
            if (!(out.half_x_mm > 0.0 && out.half_y_mm > 0.0 && out.half_z_mm > 0.0)) {
                fail("structure.half_mm must be > 0 on a box");
            }
            if (!boxShapeValid(out)) fail("structure top face has no area");
        }
    } else if (kind == "arc") {
        out.kind = StructureKind::k_arc;
        out.radius_mm =
            readNumber(requireMember(s, "radius_mm", "structure"), "structure.radius_mm");
        out.length_mm =
            readNumber(requireMember(s, "length_mm", "structure"), "structure.length_mm");
        out.sweep_rad =
            readNumber(requireMember(s, "sweep_deg", "structure"), "structure.sweep_deg") *
            k_deg_to_rad;
        out.sweep_start_rad =
            optNumber(s, "sweep_start_deg", 0.0, "structure.sweep_start_deg") * k_deg_to_rad;
        out.arc_concave = optBool(s, "concave", true, "structure.concave");
        out.thickness_mm = optNumber(s, "thickness_mm", 300.0, "structure.thickness_mm");
        out.arc_edge = parseEdge(optString(s, "edge", "straight", "structure.edge"));
        out.slope = optNumber(s, "slope", 0.0, "structure.slope");
        parseBowlEnds(optString(s, "bowl_ends", "none", "structure.bowl_ends"), placement);
        if (placement->bowl_start || placement->bowl_end) {
            if (out.slope != 0.0) fail("structure.bowl_ends needs a level pipe");
            if (std::abs(out.sweep_start_rad + 0.5 * out.sweep_rad) > 1e-9) {
                fail("structure.bowl_ends needs a sweep centred below the axis");
            }
            if (out.sweep_rad > k_pi + 1e-9) {
                fail("structure.bowl_ends needs a sweep of at most 180 degrees");
            }
        }
    } else if (kind == "bend") {
        out.kind = StructureKind::k_bend;
        out.radius_mm =
            readNumber(requireMember(s, "radius_mm", "structure"), "structure.radius_mm");
        out.sweep_rad =
            readNumber(requireMember(s, "sweep_deg", "structure"), "structure.sweep_deg") *
            k_deg_to_rad;
        out.sweep_start_rad =
            optNumber(s, "sweep_start_deg", 0.0, "structure.sweep_start_deg") * k_deg_to_rad;
        out.arc_concave = optBool(s, "concave", true, "structure.concave");
        out.thickness_mm = optNumber(s, "thickness_mm", 300.0, "structure.thickness_mm");
        out.arc_edge = parseEdge(optString(s, "edge", "straight", "structure.edge"));
        out.bend_radius_mm =
            readNumber(requireMember(s, "bend_radius_mm", "structure"), "structure.bend_radius_mm");
        out.bend_rad = readNumber(requireMember(s, "bend_deg", "structure"), "structure.bend_deg") *
                       k_deg_to_rad;
        validateBend(out);
    } else if (kind == "frustum") {
        out.kind = StructureKind::k_frustum;
        out.radius_mm = readNumber(requireMember(s, "bottom_radius_mm", "structure"),
                                   "structure.bottom_radius_mm");
        out.top_radius_mm =
            readNumber(requireMember(s, "top_radius_mm", "structure"), "structure.top_radius_mm");
        out.half_z_mm =
            readNumber(requireMember(s, "half_height_mm", "structure"), "structure.half_height_mm");
        if (!(out.radius_mm > 0.0)) fail("structure.bottom_radius_mm must be > 0");
        if (!(out.top_radius_mm >= 0.0)) fail("structure.top_radius_mm must be >= 0");
        if (!(out.half_z_mm > 0.0)) fail("structure.half_height_mm must be > 0");
    } else if (kind == "sphere") {
        out.kind = StructureKind::k_sphere;
        out.radius_mm =
            readNumber(requireMember(s, "radius_mm", "structure"), "structure.radius_mm");
        if (!(out.radius_mm > 0.0)) fail("structure.radius_mm must be > 0");
    } else if (kind == "capsule") {
        out.kind = StructureKind::k_capsule;
        if (s.contains("yaw_deg")) fail("structure.yaw_deg: a capsule takes tilt_toward_deg");
        out.radius_mm =
            readNumber(requireMember(s, "radius_mm", "structure"), "structure.radius_mm");
        out.half_z_mm = optNumber(s, "half_length_mm", 0.0, "structure.half_length_mm");
        double const tilt_deg = optNumber(s, "tilt_deg", 0.0, "structure.tilt_deg");
        double const toward_deg = optNumber(s, "tilt_toward_deg", 0.0, "structure.tilt_toward_deg");
        if (!(out.radius_mm > 0.0)) fail("structure.radius_mm must be > 0");
        if (!(out.half_z_mm >= 0.0)) fail("structure.half_length_mm must be >= 0");
        if (!(tilt_deg >= 0.0 && tilt_deg <= 90.0)) fail("structure.tilt_deg must be in [0, 90]");
        if (placement->carve_terrain) fail("structure.carve_terrain: not supported for a capsule");
        out.pitch_rad = tilt_deg * k_deg_to_rad;
        out.yaw_rad = toward_deg * k_deg_to_rad;
    } else {
        fail("structure.kind: unknown value \"" + kind +
             "\" (expected box|wedge|arc|frustum|sphere|bend|capsule)");
    }
    if (s.contains("grid_offset_mm")) {
        double grid_offset[3];
        readVec3Mm(s.at("grid_offset_mm"), "structure.grid_offset_mm", grid_offset);
        out.grid_offset_x_mm = grid_offset[0];
        out.grid_offset_y_mm = grid_offset[1];
        out.grid_offset_z_mm = grid_offset[2];
    }
    if (out.kind != StructureKind::k_capsule &&
        (s.contains("tilt_deg") || s.contains("tilt_toward_deg"))) {
        fail("structure.tilt_deg and structure.tilt_toward_deg apply only to a capsule");
    }
    bool const has_tilt_key = s.contains("pitch_deg") || s.contains("roll_deg");
    if (has_tilt_key && out.kind != StructureKind::k_box && out.kind != StructureKind::k_wedge) {
        fail("structure.pitch_deg and structure.roll_deg apply only to a box or wedge");
    }
    double const pitch_deg = optNumber(s, "pitch_deg", 0.0, "structure.pitch_deg");
    double const roll_deg = optNumber(s, "roll_deg", 0.0, "structure.roll_deg");
    if (!(pitch_deg >= -90.0 && pitch_deg <= 90.0))
        fail("structure.pitch_deg must be in [-90, 90]");
    if (!(roll_deg >= -180.0 && roll_deg <= 180.0)) {
        fail("structure.roll_deg must be in [-180, 180]");
    }
    if (out.kind != StructureKind::k_capsule) out.pitch_rad = pitch_deg * k_deg_to_rad;
    out.roll_rad = roll_deg * k_deg_to_rad;
    if (pitch_deg != 0.0 || roll_deg != 0.0) {
        if (placement->carve_terrain) {
            fail("structure.carve_terrain: not supported on a tilted box or wedge");
        }
        if (!placement->cuts.empty()) fail("structure.cuts: not supported on a tilted box");
        if (out.kind == StructureKind::k_wedge &&
            !(out.half_x_mm > 0.0 && out.half_y_mm > 0.0 && out.half_z_mm > 0.0)) {
            fail("structure.half_mm must be > 0 on a tilted wedge");
        }
    }
    return out;
}

// The message of a map_compile failure without its "map_compile: " prefix.
std::string failureReason(std::runtime_error const& e) {
    std::string const prefix = "map_compile: ";
    std::string message = e.what();
    if (message.starts_with(prefix)) message.erase(0, prefix.size());
    return message;
}

// parseStructure on `s`, any failure rethrown as `<ctx>: <its message>`.
StructurePrimitive parseStructureIn(json const& s, StructurePlacement* placement,
                                    std::string const& ctx) {
    try {
        return parseStructure(s, placement);
    } catch (std::runtime_error const& e) {
        fail(ctx + ": " + failureReason(e));
    }
}

// The feature look named by `j`, or nullopt for a non-string or another name.
std::optional<FeatureLook> parseFeatureLook(json const& j) {
    if (!j.is_string()) return std::nullopt;
    std::string const text = j.get<std::string>();
    if (text == "rock") return FeatureLook::k_rock;
    if (text == "cliff") return FeatureLook::k_cliff;
    if (text == "crystal") return FeatureLook::k_crystal;
    return std::nullopt;
}

// A cliff's plan points: 2 to 64 [x, y] number pairs, else ctx's point-count failure.
std::vector<std::array<double, 2>> parseCliffPoints(json const& j, std::string const& ctx) {
    std::string const message = ctx + ": cliff needs 2 to 64 points";
    if (!j.contains("points_mm")) fail(message);
    json const& points = j.at("points_mm");
    if (!points.is_array() || points.size() < 2 || points.size() > 64) fail(message);
    std::vector<std::array<double, 2>> out;
    for (json const& p : points) {
        if (!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number()) {
            fail(message);
        }
        out.push_back({p[0].get<double>(), p[1].get<double>()});
    }
    return out;
}

// A cliff's stadium polyline as blocks: a round cap (frustum) per point and a yawed box per
// segment, in the order point 0, segment 0, point 1, ..., point n - 1.
void expandCliff(json const& j, std::string const& ctx, FeatureSource* feature) {
    std::vector<std::array<double, 2>> const points = parseCliffPoints(j, ctx);
    if (!j.contains("half_width_mm") || !j.at("half_width_mm").is_number() ||
        !(j.at("half_width_mm").get<double>() > 0.0)) {
        fail(ctx + ": half_width_mm must be > 0");
    }
    double const w = j.at("half_width_mm").get<double>();
    std::string const z_message = ctx + ": z_mm must be [bottom, top] with bottom < top";
    if (!j.contains("z_mm")) fail(z_message);
    json const& z = j.at("z_mm");
    if (!z.is_array() || z.size() != 2 || !z[0].is_number() || !z[1].is_number()) fail(z_message);
    double const bottom = z[0].get<double>();
    double const top = z[1].get<double>();
    if (!(bottom < top)) fail(z_message);
    for (std::size_t k = 0; k + 1 < points.size(); ++k) {
        if (points[k] == points[k + 1]) {
            fail(ctx + ": cliff points " + std::to_string(k) + " and " + std::to_string(k + 1) +
                 " coincide");
        }
    }
    double const zc = 0.5 * (bottom + top);
    double const hz = 0.5 * (top - bottom);
    for (std::size_t k = 0; k < points.size(); ++k) {
        StructurePrimitive cap;
        cap.kind = StructureKind::k_frustum;
        cap.center_x_mm = points[k][0];
        cap.center_y_mm = points[k][1];
        cap.center_z_mm = zc;
        cap.radius_mm = w;
        cap.top_radius_mm = w;
        cap.half_z_mm = hz;
        feature->blocks.push_back(cap);
        if (k + 1 == points.size()) break;
        double const dx = points[k + 1][0] - points[k][0];
        double const dy = points[k + 1][1] - points[k][1];
        StructurePrimitive box;
        box.kind = StructureKind::k_box;
        box.center_x_mm = 0.5 * (points[k][0] + points[k + 1][0]);
        box.center_y_mm = 0.5 * (points[k][1] + points[k + 1][1]);
        box.center_z_mm = zc;
        box.yaw_rad = std::atan2(dy, dx);
        box.half_x_mm = 0.5 * std::hypot(dx, dy);
        box.half_y_mm = w;
        box.half_z_mm = hz;
        feature->blocks.push_back(box);
    }
    feature->block_placements.resize(feature->blocks.size());
}

// One "features" entry (see parseManifest's Doxygen for the forms and the failure order).
FeatureSource parseFeature(json const& j, std::size_t index) {
    std::string const ctx = "manifest.features[" + std::to_string(index) + "]";
    if (!j.is_object()) fail(ctx + ": expected an object");
    std::optional<FeatureLook> const look =
        j.contains("look") ? parseFeatureLook(j.at("look")) : std::nullopt;
    if (!look) fail(ctx + ": look must be rock, cliff or crystal");
    bool const blocks_form = j.contains("blocks");
    bool const cliff_form = !blocks_form && *look == FeatureLook::k_cliff;
    static constexpr std::array<char const*, 6> k_common = {
        "look", "seed", "mirror", "fill_color", "grid_color", "outline_color"};
    static constexpr std::array<char const*, 6> k_capsule = {"center_mm",       "radius_mm",
                                                             "half_length_mm",  "tilt_deg",
                                                             "tilt_toward_deg", "ground_relative"};
    static constexpr std::array<char const*, 3> k_cliff = {"points_mm", "half_width_mm", "z_mm"};
    for (auto const& [key, value] : j.items()) {
        auto const is_key = [&key](char const* k) { return key == k; };
        bool allowed = std::ranges::any_of(k_common, is_key);
        if (blocks_form) {
            allowed = allowed || key == "blocks";
        } else if (cliff_form) {
            allowed = allowed || std::ranges::any_of(k_cliff, is_key);
        } else {
            allowed = allowed || std::ranges::any_of(k_capsule, is_key);
        }
        if (!allowed) fail(ctx + ": unknown field \"" + key + "\"");
    }
    FeatureSource out;
    out.look = *look;
    out.seed = static_cast<std::uint32_t>(index);
    if (j.contains("seed")) {
        json const& seed = j.at("seed");
        bool const in_range =
            seed.is_number_unsigned()
                ? seed.get<std::uint64_t>() <= std::numeric_limits<std::uint32_t>::max()
                : seed.is_number_integer() && seed.get<std::int64_t>() >= 0;
        if (!in_range) fail(ctx + ": seed must be an integer in [0, 4294967295]");
        out.seed = static_cast<std::uint32_t>(seed.get<std::uint64_t>());
    }
    StructurePlacement colours;
    try {
        out.mirror = optBool(j, "mirror", true, "structure.mirror");
        if (j.contains("fill_color")) {
            colours.fill_color = parseLayerRgba(j.at("fill_color"), "structure.fill_color");
        }
        if (j.contains("grid_color")) {
            colours.grid_color = parseLayerRgba(j.at("grid_color"), "structure.grid_color");
        }
        if (j.contains("outline_color")) {
            colours.outline_color =
                parseLayerRgba(j.at("outline_color"), "structure.outline_color");
        }
    } catch (std::runtime_error const& e) {
        fail(ctx + ": " + failureReason(e));
    }

    if (blocks_form) {
        json const& blocks = j.at("blocks");
        if (!blocks.is_array() || blocks.empty()) fail(ctx + ": blocks must be a non-empty array");
        static constexpr std::array<char const*, 7> k_refused = {
            "mirror", "carve_terrain", "carve_bottom_mm", "carve_inset_mm",
            "cuts",   "slope",         "bowl_ends"};
        for (std::size_t b = 0; b < blocks.size(); ++b) {
            json const& block = blocks[b];
            std::string const block_ctx = ctx + ".blocks[" + std::to_string(b) + "]";
            if (block.is_object() && block.contains("kind") && block.at("kind").is_string()) {
                std::string const kind = block.at("kind").get<std::string>();
                if (kind == "arc" || kind == "bend") {
                    fail(block_ctx + ": kind " + kind + " cannot be a feature block");
                }
            }
            for (char const* key : k_refused) {
                if (block.is_object() && block.contains(key)) {
                    fail(block_ctx + ": \"" + key + "\" is not supported in a feature block");
                }
            }
            if (block.is_object() && block.contains("outline_color") &&
                block.at("outline_color").is_string()) {
                fail(block_ctx + ": \"outline_color\" must be a colour in a feature block");
            }
            StructurePlacement placement;
            out.blocks.push_back(parseStructureIn(block, &placement, block_ctx));
            out.block_placements.push_back(placement);
        }
    } else if (cliff_form) {
        expandCliff(j, ctx, &out);
    } else {
        json capsule = {{"kind", "capsule"}};
        for (char const* key : k_capsule) {
            if (j.contains(key)) capsule[key] = j.at(key);
        }
        StructurePlacement placement;
        out.blocks.push_back(parseStructureIn(capsule, &placement, ctx));
        out.block_placements.push_back(placement);
    }
    for (StructurePlacement& placement : out.block_placements) {
        if (!placement.fill_color) placement.fill_color = colours.fill_color;
        if (!placement.grid_color) placement.grid_color = colours.grid_color;
        if (!placement.outline_color) placement.outline_color = colours.outline_color;
    }
    return out;
}

// Central difference along one axis, degrading to a one-sided difference at a
// grid edge or another absent neighbour (either side absent). Height inputs
// are in millimetres; the result is a dimensionless slope (mm rise per mm run).
double slopeAxis(std::optional<double> lo, std::optional<double> hi, double center,
                 double cell_mm) {
    if (lo && hi) return (*hi - *lo) / (2.0 * cell_mm);
    if (hi) return (*hi - center) / cell_mm;
    if (lo) return (center - *lo) / cell_mm;
    return 0.0;
}

// Mirror expansion -----------------------------------------------------------

struct MirrorAxes {
    bool x = false;            // reflect horizontally (x)
    bool y = false;            // reflect vertically (y)
    bool x_seam_high = false;  // the authored east edge is the x seam
    bool y_seam_high = false;  // the authored north edge is the y seam
};

MirrorAxes mirrorAxes(MirrorMode mode) {
    switch (mode) {
        case MirrorMode::k_none:
            return {};
        case MirrorMode::k_e:
            return {true, false, true, false};
        case MirrorMode::k_w:
            return {true, false, false, false};
        case MirrorMode::k_n:
            return {false, true, false, true};
        case MirrorMode::k_s:
            return {false, true, false, false};
        case MirrorMode::k_ne:
            return {true, true, true, true};
        case MirrorMode::k_nw:
            return {true, true, false, true};
        case MirrorMode::k_se:
            return {true, true, true, false};
        case MirrorMode::k_sw:
            return {true, true, false, false};
    }
    return {};
}

// Authored grid index a final index samples from, given the seam edge. The seam
// row/column is shared (final extent = 2n - 1), so it is never duplicated.
std::uint32_t authoredIndex(std::uint32_t final_j, std::uint32_t authored_n, bool mirror_axis,
                            bool seam_at_high) {
    if (!mirror_axis) return final_j;
    std::int64_t const center = static_cast<std::int64_t>(authored_n) - 1;
    std::int64_t const off = std::abs(static_cast<std::int64_t>(final_j) - center);
    return static_cast<std::uint32_t>(seam_at_high ? center - off : off);
}

// A piece of a cut host in host-local coordinates: its z range and, per side, either a cut plane
// (a vertical face) or nullopt for the host's own (possibly sloped) side.
struct CutPiece {
    double z0 = 0.0;
    double z1 = 0.0;
    std::optional<double> min_x;
    std::optional<double> max_x;
    std::optional<double> min_y;
    std::optional<double> max_y;
};

// The section of a piece at one host-local height.
struct PieceSection {
    double min_x = 0.0;
    double max_x = 0.0;
    double min_y = 0.0;
    double max_y = 0.0;
};

PieceSection pieceSectionAt(StructurePrimitive const& host, CutPiece const& p, double z) {
    BoxSectionMm const h = boxSectionAt(host, z);
    return {p.min_x.value_or(h.min_x_mm), p.max_x.value_or(h.max_x_mm),
            p.min_y.value_or(h.min_y_mm), p.max_y.value_or(h.max_y_mm)};
}

// Narrows the open z interval (*lo, *hi) to where a + b * z > 0.
void narrowPositive(double a, double b, double* lo, double* hi) {
    if (b == 0.0) {
        if (!(a > 0.0)) *hi = *lo;
        return;
    }
    double const root = -a / b;
    if (b > 0.0) {
        *lo = std::max(*lo, root);
    } else {
        *hi = std::min(*hi, root);
    }
}

// The cut box as host-local bounds (x0, x1, y0, y1, z0, z1).
std::array<double, 6> cutBounds(BoxCut const& cut) {
    return {cut.center_mm[0] - cut.half_mm[0], cut.center_mm[0] + cut.half_mm[0],
            cut.center_mm[1] - cut.half_mm[1], cut.center_mm[1] + cut.half_mm[1],
            cut.center_mm[2] - cut.half_mm[2], cut.center_mm[2] + cut.half_mm[2]};
}

// Whether piece `p` and the cut box `c` share positive volume: some z strictly inside both z
// ranges where p's section strictly overlaps the cut's rectangle. Every side is linear in z.
bool pieceOverlapsCut(StructurePrimitive const& host, CutPiece const& p,
                      std::array<double, 6> const& c) {
    double lo = std::max(p.z0, c[4]);
    double hi = std::min(p.z1, c[5]);
    if (!(lo < hi)) return false;
    PieceSection const s0 = pieceSectionAt(host, p, 0.0);
    PieceSection const s1 = pieceSectionAt(host, p, 1.0);
    narrowPositive(c[1] - s0.min_x, -(s1.min_x - s0.min_x), &lo, &hi);
    narrowPositive(s0.max_x - c[0], s1.max_x - s0.max_x, &lo, &hi);
    narrowPositive(c[3] - s0.min_y, -(s1.min_y - s0.min_y), &lo, &hi);
    narrowPositive(s0.max_y - c[2], s1.max_y - s0.max_y, &lo, &hi);
    return lo < hi;
}

std::string formatMm(double v) {
    std::ostringstream out;
    out.precision(17);
    out << v;
    return out.str();
}

// The planes among `planes` that split the band [z_a, z_b] of a piece on one horizontal axis,
// ascending; `side_lo`/`side_hi` give the piece's two sides on that axis at a height. A plane
// inside at one band end and not at the other crosses a sloped side and fails the bake.
template <typename SideLo, typename SideHi>
std::vector<double> bandPlanes(std::vector<double> const& planes, double z_a, double z_b,
                               SideLo side_lo, SideHi side_hi, char axis, std::size_t structure,
                               std::size_t cut) {
    std::vector<double> used;
    for (double const c : planes) {
        bool const inside_lo_a = c > side_lo(z_a);
        bool const inside_lo_b = c > side_lo(z_b);
        bool const inside_hi_a = c < side_hi(z_a);
        bool const inside_hi_b = c < side_hi(z_b);
        if (inside_lo_a != inside_lo_b || inside_hi_a != inside_hi_b) {
            fail("structure " + std::to_string(structure) + " cut " + std::to_string(cut) +
                 ": plane " + axis + " = " + formatMm(c) +
                 " mm crosses the host's sloped side between z = " + formatMm(z_a) + " and " +
                 formatMm(z_b) + " mm");
        }
        if (inside_lo_a && inside_hi_a) used.push_back(c);
    }
    std::ranges::sort(used);
    return used;
}

// Splits piece `p` by the cut box `c` into the cells outside the cut, ordered by band
// (bottom-up), then x, then y.
std::vector<CutPiece> splitPiece(StructurePrimitive const& host, CutPiece const& p,
                                 std::array<double, 6> const& c, std::size_t structure,
                                 std::size_t cut) {
    PieceSection const bottom = pieceSectionAt(host, p, p.z0);
    PieceSection const top = pieceSectionAt(host, p, p.z1);
    double const extent_min_x = std::min(bottom.min_x, top.min_x);
    double const extent_max_x = std::max(bottom.max_x, top.max_x);
    double const extent_min_y = std::min(bottom.min_y, top.min_y);
    double const extent_max_y = std::max(bottom.max_y, top.max_y);
    std::vector<double> x_planes;
    std::vector<double> y_planes;
    std::vector<double> z_bounds{p.z0};
    for (double const v : {c[0], c[1]}) {
        if (extent_min_x < v && v < extent_max_x) x_planes.push_back(v);
    }
    for (double const v : {c[2], c[3]}) {
        if (extent_min_y < v && v < extent_max_y) y_planes.push_back(v);
    }
    for (double const v : {c[4], c[5]}) {
        if (p.z0 < v && v < p.z1) z_bounds.push_back(v);
    }
    z_bounds.push_back(p.z1);
    std::ranges::sort(z_bounds);

    auto const section = [&](double z) { return pieceSectionAt(host, p, z); };
    std::vector<CutPiece> out;
    for (std::size_t band = 0; band + 1 < z_bounds.size(); ++band) {
        double const z_a = z_bounds[band];
        double const z_b = z_bounds[band + 1];
        std::vector<double> const xs = bandPlanes(
            x_planes, z_a, z_b, [&](double z) { return section(z).min_x; },
            [&](double z) { return section(z).max_x; }, 'x', structure, cut);
        std::vector<double> const ys = bandPlanes(
            y_planes, z_a, z_b, [&](double z) { return section(z).min_y; },
            [&](double z) { return section(z).max_y; }, 'y', structure, cut);
        std::vector<std::optional<double>> x_bounds{p.min_x};
        x_bounds.insert(x_bounds.end(), xs.begin(), xs.end());
        x_bounds.push_back(p.max_x);
        std::vector<std::optional<double>> y_bounds{p.min_y};
        y_bounds.insert(y_bounds.end(), ys.begin(), ys.end());
        y_bounds.push_back(p.max_y);
        double const z_mid = 0.5 * (z_a + z_b);
        PieceSection const mid = section(z_mid);
        for (std::size_t ix = 0; ix + 1 < x_bounds.size(); ++ix) {
            for (std::size_t iy = 0; iy + 1 < y_bounds.size(); ++iy) {
                CutPiece const cell{
                    z_a, z_b, x_bounds[ix], x_bounds[ix + 1], y_bounds[iy], y_bounds[iy + 1]};
                double const x_mid =
                    0.5 * (cell.min_x.value_or(mid.min_x) + cell.max_x.value_or(mid.max_x));
                double const y_mid =
                    0.5 * (cell.min_y.value_or(mid.min_y) + cell.max_y.value_or(mid.max_y));
                bool const inside_cut = c[0] < x_mid && x_mid < c[1] && c[2] < y_mid &&
                                        y_mid < c[3] && c[4] < z_mid && z_mid < c[5];
                if (!inside_cut) out.push_back(cell);
            }
        }
    }
    return out;
}

// The world box of one host-local piece (see expandBoxCuts).
StructurePrimitive pieceToBox(StructurePrimitive const& host, CutPiece const& p) {
    PieceSection const bottom = pieceSectionAt(host, p, p.z0);
    PieceSection const top = pieceSectionAt(host, p, p.z1);
    double const local_x = 0.5 * (bottom.min_x + bottom.max_x);
    double const local_y = 0.5 * (bottom.min_y + bottom.max_y);
    double const local_z = 0.5 * (p.z0 + p.z1);
    double const cos_yaw = std::cos(host.yaw_rad);
    double const sin_yaw = std::sin(host.yaw_rad);
    StructurePrimitive piece = host;
    piece.center_x_mm = host.center_x_mm + cos_yaw * local_x - sin_yaw * local_y;
    piece.center_y_mm = host.center_y_mm + sin_yaw * local_x + cos_yaw * local_y;
    piece.center_z_mm = host.center_z_mm + local_z;
    piece.half_x_mm = 0.5 * (bottom.max_x - bottom.min_x);
    piece.half_y_mm = 0.5 * (bottom.max_y - bottom.min_y);
    piece.half_z_mm = 0.5 * (p.z1 - p.z0);
    piece.top_inset_neg_x_mm = top.min_x - bottom.min_x;
    piece.top_inset_pos_x_mm = bottom.max_x - top.max_x;
    piece.top_inset_neg_y_mm = top.min_y - bottom.min_y;
    piece.top_inset_pos_y_mm = bottom.max_y - top.max_y;
    piece.grid_offset_x_mm = host.grid_offset_x_mm + local_x;
    piece.grid_offset_y_mm = host.grid_offset_y_mm + local_y;
    piece.grid_offset_z_mm = host.grid_offset_z_mm + local_z;
    return piece;
}

}  // namespace

std::vector<StructurePrimitive> expandBoxCuts(StructurePrimitive const& host,
                                              std::vector<BoxCut> const& cuts,
                                              std::size_t structure_index) {
    if (cuts.empty()) return {host};
    std::vector<CutPiece> pieces{CutPiece{-host.half_z_mm, host.half_z_mm}};
    for (std::size_t k = 0; k < cuts.size(); ++k) {
        std::array<double, 6> const c = cutBounds(cuts[k]);
        std::vector<CutPiece> next;
        bool hit = false;
        for (CutPiece const& p : pieces) {
            if (!pieceOverlapsCut(host, p, c)) {
                next.push_back(p);
                continue;
            }
            hit = true;
            std::vector<CutPiece> const split = splitPiece(host, p, c, structure_index, k);
            next.insert(next.end(), split.begin(), split.end());
        }
        if (!hit) {
            fail("structure " + std::to_string(structure_index) + " cut " + std::to_string(k) +
                 " misses its host");
        }
        pieces = std::move(next);
    }
    if (pieces.empty())
        fail("structure " + std::to_string(structure_index) + " is cut away entirely");
    std::vector<StructurePrimitive> out;
    out.reserve(pieces.size());
    for (CutPiece const& p : pieces) out.push_back(pieceToBox(host, p));
    return out;
}

std::vector<StructurePrimitive> bowlEndsFor(StructurePrimitive const& arc, bool at_start,
                                            bool at_end) {
    double const half_len = 0.5 * arc.length_mm;
    double const axis_x = -std::sin(arc.yaw_rad);
    double const axis_y = std::cos(arc.yaw_rad);
    auto const bowl_at = [&](double along_mm, bool minus_side) {
        StructurePrimitive b = arc;
        b.kind = StructureKind::k_bend;
        b.center_x_mm = arc.center_x_mm + axis_x * along_mm;
        b.center_y_mm = arc.center_y_mm + axis_y * along_mm;
        b.length_mm = 0.0;
        b.slope = 0.0;
        b.bend_radius_mm = 0.0;
        b.bend_rad = std::numbers::pi;
        b.sweep_rad = 0.5 * arc.sweep_rad;
        b.sweep_start_rad = minus_side ? -b.sweep_rad : 0.0;
        b.grid_offset_x_mm = 0.0;
        b.grid_offset_y_mm = 0.0;
        b.grid_offset_z_mm = 0.0;
        b.start_joined = false;
        b.end_joined = false;
        return b;
    };
    std::vector<StructurePrimitive> out;
    if (at_start) out.push_back(bowl_at(-half_len, true));
    if (at_end) out.push_back(bowl_at(half_len, false));
    return out;
}

namespace {

/// \brief One pipe end the join pass can match: the end cross-section's centre, the direction the
///   pipe leaves through it, the section's local +x and its angle range in that frame, the shape
///   keys that must agree, and the grid bookkeeping (the along-grid value there minus the
///   structure's grid_offset_y_mm, and whether it grows leaving through this end;
///   `grid_continues` false where the grid cannot be carried on).
struct PipeEnd {
    std::size_t structure = 0;
    bool marks_start = false;
    bool marks_end = false;
    std::array<double, 3> center{};
    std::array<double, 2> outward{};
    std::array<double, 2> local_x{};
    double angle_lo = 0.0;
    double angle_hi = 0.0;
    bool closed = false;
    bool grid_continues = false;
    double grid_own = 0.0;
    bool grid_grows_outward = false;
};

/// \brief Every end of `structures` the join pass considers (markJoinedPipeEnds), as PipeEnd
///   records.
std::vector<PipeEnd> collectPipeEnds(std::vector<StructurePrimitive> const& structures) {
    constexpr double k_two_pi = 2.0 * std::numbers::pi;
    std::vector<PipeEnd> ends;
    for (std::size_t i = 0; i < structures.size(); ++i) {
        StructurePrimitive const& s = structures[i];
        if (s.kind != StructureKind::k_arc && s.kind != StructureKind::k_bend) continue;
        if (s.kind == StructureKind::k_arc && s.slope != 0.0) continue;
        PipeEnd base;
        base.structure = i;
        base.angle_lo = s.sweep_start_rad;
        base.angle_hi = s.sweep_start_rad + s.sweep_rad;
        base.closed = s.sweep_rad >= k_two_pi - 1e-9;
        if (s.kind == StructureKind::k_arc) {
            double const half_len = 0.5 * s.length_mm;
            std::array<double, 2> const x_dir{std::cos(s.yaw_rad), std::sin(s.yaw_rad)};
            std::array<double, 2> const y_dir{-std::sin(s.yaw_rad), std::cos(s.yaw_rad)};
            for (double const sign : {-1.0, 1.0}) {
                PipeEnd e = base;
                e.marks_start = sign < 0.0;
                e.marks_end = sign > 0.0;
                e.center = {s.center_x_mm + y_dir[0] * sign * half_len,
                            s.center_y_mm + y_dir[1] * sign * half_len, s.center_z_mm};
                e.outward = {y_dir[0] * sign, y_dir[1] * sign};
                e.local_x = x_dir;
                e.grid_continues = true;
                e.grid_own = sign * half_len;
                e.grid_grows_outward = sign > 0.0;
                ends.push_back(e);
            }
            continue;
        }
        double const side = bendSectionSide(s);
        bool const bowl = s.bend_radius_mm == 0.0;
        bool const half_turn_bowl = bowl && std::abs(s.bend_rad - std::numbers::pi) <= 1e-6;
        for (bool const at_start : {true, false}) {
            double const phi = at_start ? 0.0 : s.bend_rad;
            std::array<double, 2> const u{std::cos(s.yaw_rad + phi), std::sin(s.yaw_rad + phi)};
            std::array<double, 2> const t{-u[1], u[0]};
            double const out_sign = at_start ? -side : side;
            PipeEnd e = base;
            e.marks_start = at_start;
            e.marks_end = !at_start;
            e.center = {s.center_x_mm + u[0] * s.bend_radius_mm,
                        s.center_y_mm + u[1] * s.bend_radius_mm, s.center_z_mm};
            e.outward = {t[0] * out_sign, t[1] * out_sign};
            e.local_x = u;
            e.grid_continues = !bowl || half_turn_bowl;
            e.grid_own = bowl || at_start ? 0.0 : s.bend_radius_mm * s.bend_rad;
            e.grid_grows_outward = bowl ? side < 0.0 : !at_start;
            ends.push_back(e);
        }
        bool const touches_axis =
            side > 0.0 ? std::abs(base.angle_lo) <= 1e-6 : std::abs(base.angle_hi) <= 1e-6;
        if (half_turn_bowl && touches_axis) {
            PipeEnd e = ends.back();
            e.marks_start = true;
            e.marks_end = true;
            e.local_x = {std::cos(s.yaw_rad), std::sin(s.yaw_rad)};
            double const reach = side > 0.0 ? base.angle_hi : -base.angle_lo;
            e.angle_lo = -reach;
            e.angle_hi = reach;
            ends.push_back(e);
        }
    }
    return ends;
}

/// \brief Whether `a` and `b` meet as one seamless pipe (the join rule of markJoinedPipeEnds).
bool pipeEndsJoin(PipeEnd const& a, PipeEnd const& b, StructurePrimitive const& sa,
                  StructurePrimitive const& sb) {
    constexpr double k_center_tol_mm = 1.0;
    constexpr double k_tol = 1e-6;
    constexpr double k_two_pi = 2.0 * std::numbers::pi;
    double const dx = a.center[0] - b.center[0];
    double const dy = a.center[1] - b.center[1];
    double const dz = a.center[2] - b.center[2];
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > k_center_tol_mm) return false;
    if (std::hypot(a.outward[0] + b.outward[0], a.outward[1] + b.outward[1]) > k_tol) {
        return false;
    }
    if (std::abs(sa.radius_mm - sb.radius_mm) > k_tol) return false;
    if (std::abs(sa.thickness_mm - sb.thickness_mm) > k_tol) return false;
    if (sa.arc_concave != sb.arc_concave) return false;
    if (a.closed || b.closed) return a.closed && b.closed;
    bool const same_x = a.local_x[0] * b.local_x[0] + a.local_x[1] * b.local_x[1] > 0.0;
    double const b_lo = same_x ? b.angle_lo : -b.angle_hi;
    double const b_hi = same_x ? b.angle_hi : -b.angle_lo;
    if (std::abs((a.angle_hi - a.angle_lo) - (b_hi - b_lo)) > k_tol) return false;
    return std::abs(std::remainder(a.angle_lo - b_lo, k_two_pi)) <= k_tol;
}

}  // namespace

// ISSUE 26-10-11-11 Pipes and bends: join and mesh leftovers
void markJoinedPipeEnds(std::vector<StructurePrimitive>* structures) {
    std::vector<PipeEnd> const ends = collectPipeEnds(*structures);
    std::vector<std::pair<std::size_t, std::size_t>> joins;
    for (std::size_t i = 0; i < ends.size(); ++i) {
        for (std::size_t j = i + 1; j < ends.size(); ++j) {
            if (!pipeEndsJoin(ends[i], ends[j], (*structures)[ends[i].structure],
                              (*structures)[ends[j].structure])) {
                continue;
            }
            joins.emplace_back(i, j);
            for (PipeEnd const* e : {&ends[i], &ends[j]}) {
                StructurePrimitive& s = (*structures)[e->structure];
                if (e->marks_start) s.start_joined = true;
                if (e->marks_end) s.end_joined = true;
            }
        }
    }

    auto const rank = [&](std::size_t index) {
        StructurePrimitive const& s = (*structures)[index];
        if (s.kind == StructureKind::k_arc) return 0;
        return s.bend_radius_mm > 0.0 ? 1 : 2;
    };
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < structures->size(); ++i) order.push_back(i);
    std::ranges::stable_sort(order, {}, rank);

    std::vector<bool> fixed(structures->size(), false);
    for (std::size_t const anchor : order) {
        if (fixed[anchor]) continue;
        fixed[anchor] = true;
        std::vector<std::size_t> queue{anchor};
        while (!queue.empty()) {
            std::size_t const current = queue.back();
            queue.pop_back();
            for (auto const& [i, j] : joins) {
                for (auto const& [from, to] : {std::pair{i, j}, std::pair{j, i}}) {
                    PipeEnd const& known = ends[from];
                    PipeEnd const& next = ends[to];
                    if (known.structure != current || fixed[next.structure]) continue;
                    if (!known.grid_continues || !next.grid_continues) continue;
                    if (known.grid_grows_outward == next.grid_grows_outward) continue;
                    double const target =
                        known.grid_own + (*structures)[known.structure].grid_offset_y_mm;
                    (*structures)[next.structure].grid_offset_y_mm = target - next.grid_own;
                    fixed[next.structure] = true;
                    queue.push_back(next.structure);
                }
            }
        }
    }
}

namespace {

// Whether `s`, if a capsule, has radius_mm > 0 and half_z_mm >= 0 (every other kind passes).
bool capsuleShapeValid(StructurePrimitive const& s) {
    return s.kind != StructureKind::k_capsule || (s.radius_mm > 0.0 && s.half_z_mm >= 0.0);
}

// `s` with its style (spec.structure_style overlaid with the placement's colours) and its
// ground_relative z (topSurfaceHeight of `map` at its centre) resolved. With outline_team the
// style's outline_spawn_zone is 0, a mark that resolveOutlineSpawnZones replaces.
StructurePrimitive resolvePlacement(GameMap const& map, ManifestSpec const& spec,
                                    StructurePrimitive s, StructurePlacement const& placement) {
    s.style = spec.structure_style;
    if (placement.fill_color) s.style.fill_color = *placement.fill_color;
    if (placement.grid_color) s.style.grid_color = *placement.grid_color;
    if (placement.outline_color) s.style.outline_color = *placement.outline_color;
    if (placement.outline_team) s.style.outline_spawn_zone = 0;
    if (placement.ground_relative) {
        s.center_z_mm +=
            topSurfaceHeight(map, s.center_x_mm * mm, s.center_y_mm * mm).numerical_value_in(mm);
    }
    return s;
}

// A structure whose placement has carve_terrain, resolved (style, ground_relative z) but
// neither cut nor mirrored, with its authored index.
struct CarveHost {
    std::size_t index = 0;
    StructurePrimitive host;
};

// Resolve ground_relative z against the top surface (topSurfaceHeight of the mirror-expanded
// layers and authored regions) at the host's centre,
// split a cut box into its pieces (expandBoxCuts, named by the authored index), then emit each
// piece followed by its reflected copies across the active seams.
// A carving structure's resolved host (before cuts and mirror copies) is appended to
// *carve_hosts with its authored index.
std::vector<StructurePrimitive> placeStructures(GameMap const& map, ManifestSpec const& spec,
                                                MirrorAxes const& axes, std::ostream& warnings,
                                                std::vector<CarveHost>* carve_hosts) {
    constexpr double k_seam_eps_mm = 1.0;
    std::vector<StructurePrimitive> out;
    for (std::size_t i = 0; i < spec.structures.size(); ++i) {
        StructurePlacement const& placement = spec.placements[i];
        if (!capsuleShapeValid(spec.structures[i])) {
            fail("bake: structure " + std::to_string(i) +
                 ": a capsule needs radius_mm > 0 and half_z_mm >= 0");
        }
        StructurePrimitive s = resolvePlacement(map, spec, spec.structures[i], placement);
        if (s.kind != StructureKind::k_box && !placement.cuts.empty()) {
            fail("structure.cuts: only a box can be cut");
        }
        if (placement.carve_terrain) carve_hosts->push_back({i, s});
        std::vector<StructurePrimitive> pieces = s.kind == StructureKind::k_box
                                                     ? expandBoxCuts(s, placement.cuts, i)
                                                     : std::vector<StructurePrimitive>{s};
        if (s.kind == StructureKind::k_arc && (placement.bowl_start || placement.bowl_end)) {
            std::vector<StructurePrimitive> const bowls =
                bowlEndsFor(s, placement.bowl_start, placement.bowl_end);
            pieces.insert(pieces.end(), bowls.begin(), bowls.end());
        }
        if (!placement.mirror) {
            out.insert(out.end(), pieces.begin(), pieces.end());
            continue;
        }

        bool const on_x_seam = std::abs(s.center_x_mm) < k_seam_eps_mm;
        bool const on_y_seam = std::abs(s.center_y_mm) < k_seam_eps_mm;
        if ((axes.x && on_x_seam) || (axes.y && on_y_seam)) {
            warnings << "map_compile: warning: structure " << i
                     << " lies on a mirror seam; its reflected copy coincides with it "
                        "(set \"mirror\": false to suppress)\n";
        }
        for (StructurePrimitive const& piece : pieces) {
            out.push_back(piece);
            if (axes.x) out.push_back(reflectStructureX(piece));
            if (axes.y) out.push_back(reflectStructureY(piece));
            if (axes.x && axes.y) out.push_back(reflectStructureY(reflectStructureX(piece)));
        }
    }
    return out;
}

// Appends each spec.features entry to *structures as one run of unstructured blocks (style and
// ground_relative z resolved like a structure's), then, for a mirrored feature, one run per active
// mirror copy in the order X, Y, X then Y; each run is pushed onto *features.
void placeFeatures(GameMap const& map, ManifestSpec const& spec, MirrorAxes const& axes,
                   std::vector<StructurePrimitive>* structures, std::vector<MapFeature>* features) {
    for (std::size_t i = 0; i < spec.features.size(); ++i) {
        FeatureSource const& feature = spec.features[i];
        std::string const ctx = "bake: features[" + std::to_string(i) + "]";
        if (feature.block_placements.size() != feature.blocks.size()) {
            fail(ctx + ": needs one block placement per block");
        }
        std::vector<StructurePrimitive> run;
        for (std::size_t b = 0; b < feature.blocks.size(); ++b) {
            if (!capsuleShapeValid(feature.blocks[b])) {
                fail(ctx + ".blocks[" + std::to_string(b) +
                     "]: a capsule needs radius_mm > 0 and half_z_mm >= 0");
            }
            StructurePrimitive s =
                resolvePlacement(map, spec, feature.blocks[b], feature.block_placements[b]);
            s.surface = StructureSurface::k_unstructured;
            run.push_back(s);
        }
        auto const emit = [&](auto const& transform) {
            features->push_back({.look = feature.look,
                                 .first_structure = static_cast<std::uint32_t>(structures->size()),
                                 .structure_count = static_cast<std::uint32_t>(run.size()),
                                 .seed = feature.seed});
            for (StructurePrimitive const& s : run) structures->push_back(transform(s));
        };
        emit([](StructurePrimitive const& s) { return s; });
        if (!feature.mirror) continue;
        if (axes.x) emit([](StructurePrimitive const& s) { return reflectStructureX(s); });
        if (axes.y) emit([](StructurePrimitive const& s) { return reflectStructureY(s); });
        if (axes.x && axes.y) {
            emit([](StructurePrimitive const& s) {
                return reflectStructureY(reflectStructureX(s));
            });
        }
    }
}

// Reflects a plan-view footprint across x = 0 (or y = 0 via reflectPlanShapeY).
// A polygon's reflected vertices append to *points in reverse authored order --
// reflection flips orientation, so reversing the winding here keeps the copy
// consistently wound.
PlanShape reflectPlanShapeX(PlanShape s, std::vector<RegionPoint>* points) {
    switch (s.shape) {
        case RegionShape::k_circle:
            s.center_x_mm = -s.center_x_mm;
            break;
        case RegionShape::k_wall:
            s.ax_mm = -s.ax_mm;
            s.bx_mm = -s.bx_mm;
            break;
        case RegionShape::k_polygon: {
            std::uint32_t const first = static_cast<std::uint32_t>(points->size());
            for (std::uint32_t i = s.point_count; i > 0; --i) {
                RegionPoint const& p = points->at(s.first_point + i - 1);
                points->push_back({-p.x_mm, p.y_mm});
            }
            s.first_point = first;
            break;
        }
    }
    return s;
}

PlanShape reflectPlanShapeY(PlanShape s, std::vector<RegionPoint>* points) {
    switch (s.shape) {
        case RegionShape::k_circle:
            s.center_y_mm = -s.center_y_mm;
            break;
        case RegionShape::k_wall:
            s.ay_mm = -s.ay_mm;
            s.by_mm = -s.by_mm;
            break;
        case RegionShape::k_polygon: {
            std::uint32_t const first = static_cast<std::uint32_t>(points->size());
            for (std::uint32_t i = s.point_count; i > 0; --i) {
                RegionPoint const& p = points->at(s.first_point + i - 1);
                points->push_back({p.x_mm, -p.y_mm});
            }
            s.first_point = first;
            break;
        }
    }
    return s;
}

// A region's z/layer span (extent, base_layer, z_min/max_mm) is invariant
// under a horizontal reflection, so only its footprint moves.
Region reflectRegionX(Region r, std::vector<RegionPoint>* points) {
    setPlanShape(&r, reflectPlanShapeX(planShapeOf(r), points));
    return r;
}

Region reflectRegionY(Region r, std::vector<RegionPoint>* points) {
    setPlanShape(&r, reflectPlanShapeY(planShapeOf(r), points));
    return r;
}

// Emits each authored region plus its reflected copies across the active
// mirror seams, following the structure convention: a per-region opt-out, and
// (for a circle, the one shape with a single natural seam-distance point) the
// same on-seam warning structures get.
std::vector<Region> placeRegions(ManifestSpec const& spec, MirrorAxes const& axes,
                                 std::vector<RegionPoint>* points, std::ostream& warnings) {
    constexpr double k_seam_eps_mm = 1.0;
    std::vector<Region> out;
    for (std::size_t i = 0; i < spec.regions.size(); ++i) {
        Region const& r = spec.regions[i];
        RegionPlacement const& placement = spec.region_placements[i];
        out.push_back(r);
        if (!placement.mirror) continue;

        if (r.shape == RegionShape::k_circle) {
            bool const on_x_seam = std::abs(r.center_x_mm) < k_seam_eps_mm;
            bool const on_y_seam = std::abs(r.center_y_mm) < k_seam_eps_mm;
            if ((axes.x && on_x_seam) || (axes.y && on_y_seam)) {
                warnings << "map_compile: warning: region " << i
                         << " lies on a mirror seam; its reflected copy coincides with it "
                            "(set \"mirror\": false to suppress)\n";
            }
        }

        Region rx = r;
        if (axes.x) {
            rx = reflectRegionX(r, points);
            out.push_back(rx);
        }
        if (axes.y) out.push_back(reflectRegionY(r, points));
        if (axes.x && axes.y) out.push_back(reflectRegionY(rx, points));
    }
    return out;
}

// The highest height sample of any layer of `map` (heights_m times 1000), in mm; lowest()
// for a map without one.
double highestLayerSampleMm(GameMap const& map) {
    double top = std::numeric_limits<double>::lowest();
    for (MapLayer const& layer : map.layers) {
        for (float const h_m : layer.heights_m) {
            top = std::max(top, static_cast<double>(h_m) * 1000.0);
        }
    }
    return top;
}

// The lowest and highest layer sample heights (mm, any layer) over every grid cell the
// axis-aligned bounding rectangle of the bottom outline of `s` touches (a box's or wedge's
// yaw-rotated bottom rectangle, a frustum's bottom circle, a sphere's equator circle), corners of
// those cells included and clamped to the grid; so the terrain interpolated anywhere under the
// outline lies in between. Both are clamped to [z_bottom_mm, z_top_mm].
std::array<double, 2> terrainSpanUnderMm(GameMap const& map, StructurePrimitive const& s,
                                         double z_bottom_mm, double z_top_mm) {
    double const cell_mm = map.cell_size_m * 1000.0;
    double const x0_mm = -map.width_m * 500.0;
    double const y0_mm = -map.depth_m * 500.0;
    double reach_x = s.radius_mm;
    double reach_y = s.radius_mm;
    if (s.kind == StructureKind::k_box || s.kind == StructureKind::k_wedge) {
        double const c = std::abs(std::cos(s.yaw_rad));
        double const n = std::abs(std::sin(s.yaw_rad));
        reach_x = s.half_x_mm * c + s.half_y_mm * n;
        reach_y = s.half_x_mm * n + s.half_y_mm * c;
    }
    double lo = std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::lowest();
    for (MapLayer const& layer : map.layers) {
        if (layer.grid_width == 0 || layer.grid_height == 0) continue;
        auto const index = [&](double v_mm, double v0_mm, std::uint32_t n, bool up) {
            double const f = (v_mm - v0_mm) / cell_mm;
            double const i = up ? std::ceil(f) : std::floor(f);
            return static_cast<std::uint32_t>(std::clamp(i, 0.0, static_cast<double>(n - 1)));
        };
        std::uint32_t const ix0 = index(s.center_x_mm - reach_x, x0_mm, layer.grid_width, false);
        std::uint32_t const ix1 = index(s.center_x_mm + reach_x, x0_mm, layer.grid_width, true);
        std::uint32_t const iy0 = index(s.center_y_mm - reach_y, y0_mm, layer.grid_height, false);
        std::uint32_t const iy1 = index(s.center_y_mm + reach_y, y0_mm, layer.grid_height, true);
        for (std::uint32_t iy = iy0; iy <= iy1; ++iy) {
            for (std::uint32_t ix = ix0; ix <= ix1; ++ix) {
                double const h =
                    static_cast<double>(layer.heights_m[iy * layer.grid_width + ix]) * 1000.0;
                lo = std::min(lo, h);
                hi = std::max(hi, h);
            }
        }
    }
    if (lo > hi) return {z_bottom_mm, z_bottom_mm};
    return {std::clamp(lo, z_bottom_mm, z_top_mm), std::clamp(hi, z_bottom_mm, z_top_mm)};
}

// Appends one void z-span region per carve host (the footprint and span bakeMap documents),
// each followed by its mirror copies as placeRegions emits them for an authored region.
void appendCarveRegions(GameMap* map, ManifestSpec const& spec, MirrorAxes const& axes,
                        std::vector<CarveHost> const& carve_hosts) {
    double const z_max_mm = highestLayerSampleMm(*map) + k_carve_sky_margin_mm;
    for (CarveHost const& c : carve_hosts) {
        StructurePrimitive const& s = c.host;
        StructurePlacement const& placement = spec.placements[c.index];
        double const inset = placement.carve_inset_mm;
        Region r;
        r.sign = RegionSign::k_void;
        r.extent = RegionExtent::k_z_span;
        r.base_layer = 0;
        double lowest_mm = s.center_z_mm - s.half_z_mm;
        switch (s.kind) {
            case StructureKind::k_box:
            case StructureKind::k_wedge: {
                double pos_x = s.half_x_mm;
                double neg_x = s.half_x_mm;
                double pos_y = s.half_y_mm;
                double neg_y = s.half_y_mm;
                bool const wedge = s.kind == StructureKind::k_wedge;
                if (wedge || boxIsTapered(s)) {
                    double const bottom = s.center_z_mm - s.half_z_mm;
                    std::array<double, 2> const span =
                        terrainSpanUnderMm(*map, s, bottom, s.center_z_mm + s.half_z_mm);
                    double const t_lo = (span[0] - bottom) / (2.0 * s.half_z_mm);
                    double const t_hi = (span[1] - bottom) / (2.0 * s.half_z_mm);
                    auto const narrowing = [&](double top_inset_mm) {
                        return std::max(t_lo * top_inset_mm, t_hi * top_inset_mm);
                    };
                    if (wedge) {
                        neg_x -= narrowing(2.0 * s.half_x_mm);
                    } else {
                        pos_x -= narrowing(s.top_inset_pos_x_mm);
                        neg_x -= narrowing(s.top_inset_neg_x_mm);
                        pos_y -= narrowing(s.top_inset_pos_y_mm);
                        neg_y -= narrowing(s.top_inset_neg_y_mm);
                    }
                }
                pos_x -= inset;
                neg_x -= inset;
                pos_y -= inset;
                neg_y -= inset;
                if (!(pos_x + neg_x > 0.0 && pos_y + neg_y > 0.0)) {
                    fail("structure.carve_inset_mm leaves no footprint");
                }
                double const cos_yaw = std::cos(s.yaw_rad);
                double const sin_yaw = std::sin(s.yaw_rad);
                r.shape = RegionShape::k_polygon;
                r.first_point = static_cast<std::uint32_t>(map->region_points.size());
                r.point_count = 4;
                std::array<std::array<double, 2>, 4> const corners = {
                    {{pos_x, pos_y}, {-neg_x, pos_y}, {-neg_x, -neg_y}, {pos_x, -neg_y}}};
                for (std::array<double, 2> const& p : corners) {
                    map->region_points.push_back({s.center_x_mm + p[0] * cos_yaw - p[1] * sin_yaw,
                                                  s.center_y_mm + p[0] * sin_yaw + p[1] * cos_yaw});
                }
                break;
            }
            case StructureKind::k_frustum: {
                double const bottom = s.center_z_mm - s.half_z_mm;
                std::array<double, 2> const span =
                    terrainSpanUnderMm(*map, s, bottom, s.center_z_mm + s.half_z_mm);
                auto const radius_at = [&](double z_mm) {
                    return s.radius_mm +
                           (s.top_radius_mm - s.radius_mm) * (z_mm - bottom) / (2.0 * s.half_z_mm);
                };
                r.shape = RegionShape::k_circle;
                r.center_x_mm = s.center_x_mm;
                r.center_y_mm = s.center_y_mm;
                r.radius_mm = std::min(radius_at(span[0]), radius_at(span[1])) - inset;
                if (!(r.radius_mm > 0.0)) fail("structure.carve_inset_mm leaves no footprint");
                break;
            }
            case StructureKind::k_sphere: {
                lowest_mm = s.center_z_mm - s.radius_mm;
                std::array<double, 2> const span =
                    terrainSpanUnderMm(*map, s, lowest_mm, s.center_z_mm + s.radius_mm);
                auto const radius_at = [&](double z_mm) {
                    double const dz = z_mm - s.center_z_mm;
                    return std::sqrt(std::max(0.0, s.radius_mm * s.radius_mm - dz * dz));
                };
                r.shape = RegionShape::k_circle;
                r.center_x_mm = s.center_x_mm;
                r.center_y_mm = s.center_y_mm;
                r.radius_mm = std::min(radius_at(span[0]), radius_at(span[1])) - inset;
                if (!(r.radius_mm > 0.0)) fail("structure.carve_inset_mm leaves no footprint");
                break;
            }
            case StructureKind::k_arc:
            case StructureKind::k_bend:
                fail("structure.carve_terrain: not supported for an arc or bend");
        }
        r.z_min_mm = lowest_mm + placement.carve_bottom_mm;
        r.z_max_mm = z_max_mm;
        if (r.z_min_mm >= r.z_max_mm) {
            fail("bake: structure " + std::to_string(c.index) +
                 " carves nothing: its carve bottom lies above the terrain");
        }
        map->regions.push_back(r);
        if (!placement.mirror) continue;
        Region rx = r;
        if (axes.x) {
            rx = reflectRegionX(r, &map->region_points);
            map->regions.push_back(rx);
        }
        if (axes.y) map->regions.push_back(reflectRegionY(r, &map->region_points));
        if (axes.x && axes.y) map->regions.push_back(reflectRegionY(rx, &map->region_points));
    }
}

// Spawn zones follow the region convention across a mirror seam, with the
// opt-in flipped (ZonePlacement): a reflected copy keeps its team binding, so
// only a zone the author marked "mirror": true is copied at all.
std::vector<SpawnZone> placeSpawnZones(ManifestSpec const& spec, MirrorAxes const& axes,
                                       std::vector<RegionPoint>* points) {
    std::vector<SpawnZone> out;
    for (std::size_t i = 0; i < spec.spawn_zones.size(); ++i) {
        SpawnZone const& z = spec.spawn_zones[i];
        out.push_back(z);
        if (!spec.zone_placements[i].mirror) continue;

        SpawnZone zx = z;
        if (axes.x) {
            zx.footprint = reflectPlanShapeX(z.footprint, points);
            out.push_back(zx);
        }
        if (axes.y) {
            SpawnZone zy = z;
            zy.footprint = reflectPlanShapeY(z.footprint, points);
            out.push_back(zy);
        }
        if (axes.x && axes.y) {
            SpawnZone zxy = z;
            zxy.footprint = reflectPlanShapeY(zx.footprint, points);
            out.push_back(zxy);
        }
    }
    return out;
}

// Layers stack bottom-up, and the sim reads that off heights alone: a column's
// support is the highest face at or below the body and its ceiling the lowest at
// or above. Two layers may TOUCH -- that is how a cavern closes, and how
// ubd_cave.map.ubd's ceiling meets its floor -- but a layer authored BELOW the one
// beneath it inverts the pair, handing the sim a "ground" under the floor with
// an up normal that resolves a body downward into it. Nothing downstream can
// detect that from a face, so it fails here rather than rot silently.
//
// Slack absorbs the float round-trip of two layers decoded from different
// integer-mm affines onto the same height; a real crossing is orders of
// magnitude deeper.
constexpr double k_layer_cross_slack_m = 1e-4;

/// \brief Fails when a present layer lies more than k_layer_cross_slack_m under the present
///   layer below it at some sample.
/// \detail Present at a sample: layer 0, then each odd layer with the layer above it (a trailing
///   ceiling alone), except a bounded pair whose sample is not in use (pairSampleInUse).
///   Every sample of a cell a footprint touches is in use by its pair, so a footprint never rests
///   on inverted samples, whose wall would have no solid behind it.
///   Layers of differing grid size are left to the dimension check.
/// \pre buildRegionIndex has run on `map`.
void validateLayerOrder(GameMap const& map) {
    std::size_t const n = map.layers.size();
    if (n < 2) return;
    MapLayer const& grid = map.layers[0];
    for (std::size_t li = 1; li < n; ++li) {
        if (map.layers[li].grid_width != grid.grid_width ||
            map.layers[li].heights_m.size() != grid.heights_m.size()) {
            return;
        }
    }
    std::vector<std::size_t> present;
    for (std::size_t i = 0; i < grid.heights_m.size(); ++i) {
        std::uint32_t const ix = static_cast<std::uint32_t>(i % grid.grid_width);
        std::uint32_t const iy = static_cast<std::uint32_t>(i / grid.grid_width);
        present.clear();
        present.push_back(0);
        for (std::size_t li = 1; li < n; li += 2) {
            bool const paired = li + 1 < n;
            if (paired && map.layers[li].pair_bounded && !pairSampleInUse(map, li, ix, iy)) {
                continue;
            }
            present.push_back(li);
            if (paired) present.push_back(li + 1);
        }
        for (std::size_t k = 1; k < present.size(); ++k) {
            float const lower = map.layers[present[k - 1]].heights_m[i];
            float const upper = map.layers[present[k]].heights_m[i];
            if (upper >= lower - k_layer_cross_slack_m) continue;
            fail("bake: layer " + std::to_string(present[k]) + " dips below layer " +
                 std::to_string(present[k - 1]) + " at pixel (" + std::to_string(ix) + ", " +
                 std::to_string(iy) + "): " + std::to_string(upper) + " m under " +
                 std::to_string(lower) + " m");
        }
    }
}

// Regions --------------------------------------------------------------------

// True iff segment ab properly crosses segment cd (shared endpoints don't
// count -- callers skip edge pairs that share a vertex before calling this).
bool segmentsCross(double ax, double ay, double bx, double by, double cx, double cy, double dx,
                   double dy) {
    auto const orient = [](double px, double py, double qx, double qy, double rx, double ry) {
        double const val = (qx - px) * (ry - py) - (qy - py) * (rx - px);
        if (val > 1e-9) return 1;
        if (val < -1e-9) return -1;
        return 0;
    };
    int const o1 = orient(ax, ay, bx, by, cx, cy);
    int const o2 = orient(ax, ay, bx, by, dx, dy);
    int const o3 = orient(cx, cy, dx, dy, ax, ay);
    int const o4 = orient(cx, cy, dx, dy, bx, by);
    return o1 != o2 && o3 != o4;
}

// A polygon is simple when no two non-adjacent edges cross. O(n^2) over the
// authored vertex count -- fine for hand-authored footprints.
bool isSimplePolygon(std::vector<RegionPoint> const& pts) {
    std::size_t const n = pts.size();
    for (std::size_t i = 0; i < n; ++i) {
        std::size_t const i2 = (i + 1) % n;
        for (std::size_t j = i + 1; j < n; ++j) {
            std::size_t const j2 = (j + 1) % n;
            if (j == i2 || j2 == i) continue;  // shares a vertex with edge i
            if (segmentsCross(pts[i].x_mm, pts[i].y_mm, pts[i2].x_mm, pts[i2].y_mm, pts[j].x_mm,
                              pts[j].y_mm, pts[j2].x_mm, pts[j2].y_mm)) {
                return false;
            }
        }
    }
    return true;
}

// Two void regions "cover the same interval" when a shared solid/void flip
// would coincide -- same extent + base_layer, and (where the extent reads
// them) the same z bounds.
bool sameInterval(Region const& a, Region const& b) {
    if (a.extent != b.extent || a.base_layer != b.base_layer) return false;
    if (a.extent == RegionExtent::k_layer_gap) return true;
    return a.z_min_mm == b.z_min_mm && a.z_max_mm == b.z_max_mm;
}

// Whether inner's footprint lies entirely inside outer's. Exact for a
// circle-in-circle pair (the common authoring case); any other shape
// combination falls back to AABB-in-AABB, a conservative approximation
// (documented, not exact) that only ever under-warns.
bool regionContains(Region const& outer, Region const& inner,
                    std::vector<RegionPoint> const& points) {
    if (outer.shape == RegionShape::k_circle && inner.shape == RegionShape::k_circle) {
        double const dx = outer.center_x_mm - inner.center_x_mm;
        double const dy = outer.center_y_mm - inner.center_y_mm;
        double const dist = std::sqrt(dx * dx + dy * dy);
        return dist + inner.radius_mm <= outer.radius_mm + 1e-6;
    }
    RegionAabbMm const ob = regionAabbMm(outer, points);
    RegionAabbMm const ib = regionAabbMm(inner, points);
    return ob.min_x_mm <= ib.min_x_mm && ob.max_x_mm >= ib.max_x_mm && ob.min_y_mm <= ib.min_y_mm &&
           ob.max_y_mm >= ib.max_y_mm;
}

// Two footprints closer than this (mm) touch.
constexpr double k_region_touch_mm = 1.0;

// Distance in mm between segments ab and cd; 0 when they cross or touch.
double segmentDistanceMm(RegionPoint a, RegionPoint b, RegionPoint c, RegionPoint d) {
    if (segmentsCross(a.x_mm, a.y_mm, b.x_mm, b.y_mm, c.x_mm, c.y_mm, d.x_mm, d.y_mm)) return 0.0;
    double nx = 0.0;
    double ny = 0.0;
    return std::min(
        {distancePointToSegment(a.x_mm, a.y_mm, c.x_mm, c.y_mm, d.x_mm, d.y_mm, &nx, &ny),
         distancePointToSegment(b.x_mm, b.y_mm, c.x_mm, c.y_mm, d.x_mm, d.y_mm, &nx, &ny),
         distancePointToSegment(c.x_mm, c.y_mm, a.x_mm, a.y_mm, b.x_mm, b.y_mm, &nx, &ny),
         distancePointToSegment(d.x_mm, d.y_mm, a.x_mm, a.y_mm, b.x_mm, b.y_mm, &nx, &ny)});
}

// A footprint as a core grown by a radius: a circle is its centre grown by its radius, a wall its
// segment grown by its half width, a polygon its closed outline (vertices in order) grown by 0.
struct FootprintCore {
    std::vector<RegionPoint> points;
    bool polygon = false;
    double grow_mm = 0.0;
};

FootprintCore footprintCore(GameMap const& map, PlanShape const& s) {
    switch (s.shape) {
        case RegionShape::k_circle:
            return {{{s.center_x_mm, s.center_y_mm}}, false, s.radius_mm};
        case RegionShape::k_wall:
            return {{{s.ax_mm, s.ay_mm}, {s.bx_mm, s.by_mm}}, false, s.half_width_mm};
        case RegionShape::k_polygon:
            return {{map.region_points.begin() + s.first_point,
                     map.region_points.begin() + s.first_point + s.point_count},
                    true,
                    0.0};
    }
    return {};
}

// The core's edges: a polygon's closed outline, a wall's segment, a circle's centre as a
// zero-length segment.
std::vector<std::array<RegionPoint, 2>> coreEdges(FootprintCore const& core) {
    std::vector<std::array<RegionPoint, 2>> edges;
    std::size_t const n = core.points.size();
    if (!core.polygon) {
        edges.push_back({core.points.front(), core.points.back()});
        return edges;
    }
    for (std::size_t i = 0; i < n; ++i) edges.push_back({core.points[i], core.points[(i + 1) % n]});
    return edges;
}

// Whether two closed footprints overlap or lie within k_region_touch_mm of each other: the
// distance between their cores (0 when a point of one core lies in the other polygon) is at most
// the sum of their growths plus k_region_touch_mm.
bool footprintsTouch(GameMap const& map, PlanShape const& a, PlanShape const& b) {
    FootprintCore const ca = footprintCore(map, a);
    FootprintCore const cb = footprintCore(map, b);
    double const reach_mm = ca.grow_mm + cb.grow_mm + k_region_touch_mm;
    auto const point_in_polygon = [&](FootprintCore const& core, PlanShape const& shape,
                                      FootprintCore const& other) {
        return core.polygon && std::ranges::any_of(other.points, [&](RegionPoint const& p) {
                   return pointInOrOnPlanShape(map, shape, p.x_mm, p.y_mm);
               });
    };
    if (point_in_polygon(ca, a, cb) || point_in_polygon(cb, b, ca)) return true;
    for (std::array<RegionPoint, 2> const& ea : coreEdges(ca)) {
        for (std::array<RegionPoint, 2> const& eb : coreEdges(cb)) {
            if (segmentDistanceMm(ea[0], ea[1], eb[0], eb[1]) <= reach_mm) return true;
        }
    }
    return false;
}

// A footprint is well formed (non-degenerate for its shape, a simple polygon)
// and reaches the map at all. `where` names the record in the message.
void validatePlanShape(GameMap const& map, PlanShape const& s, std::string const& where) {
    switch (s.shape) {
        case RegionShape::k_circle:
            if (!(s.radius_mm > 0.0)) fail("bake: " + where + " radius_mm must be > 0");
            break;
        case RegionShape::k_wall:
            if (!(s.half_width_mm > 0.0)) fail("bake: " + where + " half_width_mm must be > 0");
            break;
        case RegionShape::k_polygon: {
            if (s.point_count < 3) fail("bake: " + where + " must have at least 3 points");
            std::vector<RegionPoint> const pts(
                map.region_points.begin() + s.first_point,
                map.region_points.begin() + s.first_point + s.point_count);
            if (!isSimplePolygon(pts)) fail("bake: " + where + " polygon is self-intersecting");
            break;
        }
    }

    RegionAabbMm const box = planShapeAabbMm(s, map.region_points);
    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_h_mm = map.depth_m * 1000.0 / 2.0;
    bool const overlaps_map = box.min_x_mm <= half_w_mm && box.max_x_mm >= -half_w_mm &&
                              box.min_y_mm <= half_h_mm && box.max_y_mm >= -half_h_mm;
    if (!overlaps_map) fail("bake: " + where + " lies entirely outside the map extent");
}

// base_layer/z-span/shape validity, no two touching layer-gap voids of one gap, plus a
// redundant-void-authoring warning.
void validateRegions(GameMap const& map, std::ostream& warnings) {
    std::size_t const layer_count = map.layers.size();

    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        Region const& r = map.regions[i];
        std::string const where = "region " + std::to_string(i);

        if (r.extent == RegionExtent::k_layer_gap || r.extent == RegionExtent::k_layer_offset) {
            if (static_cast<std::size_t>(r.base_layer) + 1 >= layer_count) {
                fail("bake: " + where + " names base_layer " + std::to_string(r.base_layer) +
                     " with no layer " + std::to_string(r.base_layer + 1) + " above it");
            }
        }
        if (r.extent == RegionExtent::k_layer_offset || r.extent == RegionExtent::k_z_span) {
            if (!(r.z_min_mm < r.z_max_mm)) {
                fail("bake: " + where + " must have z_min_mm < z_max_mm");
            }
        }

        validatePlanShape(map, planShapeOf(r), where);
    }

    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        Region const& a = map.regions[i];
        if (a.sign != RegionSign::k_void || a.extent != RegionExtent::k_layer_gap) continue;
        for (std::size_t j = i + 1; j < map.regions.size(); ++j) {
            Region const& b = map.regions[j];
            if (b.sign != RegionSign::k_void || b.extent != RegionExtent::k_layer_gap ||
                b.base_layer != a.base_layer) {
                continue;
            }
            if (footprintsTouch(map, planShapeOf(a), planShapeOf(b))) {
                fail("bake: regions " + std::to_string(i) + " and " + std::to_string(j) +
                     " are layer_gap voids over base_layer " + std::to_string(a.base_layer) +
                     " whose footprints touch; author them as one region");
            }
        }
    }

    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        if (map.regions[i].sign != RegionSign::k_void) continue;
        for (std::size_t j = 0; j < map.regions.size(); ++j) {
            if (i == j || map.regions[j].sign != RegionSign::k_void) continue;
            if (!sameInterval(map.regions[i], map.regions[j])) continue;
            if (regionContains(map.regions[j], map.regions[i], map.region_points)) {
                warnings << "map_compile: warning: region " << i
                         << " (void) lies entirely inside region " << j
                         << " (void) of the same interval; redundant\n";
            }
        }
    }
}

// Zones: a real owner binding, a well-formed footprint that reaches the map, an anchor that
// actually lands inside it, and a name unique among the map's own zones (a mode and the editor
// both address a zone by name).
/// \brief Fails the bake with "bake: <where> z_span_mm needs min < max" when `span` is set and
///   not strictly ordered.
void validateZSpan(std::optional<ZSpanMm> const& span, std::string const& where) {
    if (span.has_value() && !(span->min_mm < span->max_mm)) {
        fail("bake: " + where + " z_span_mm needs min < max");
    }
}

void validateZones(GameMap const& map) {
    if (map.zones.size() > k_max_map_zones) {
        fail("bake: the map declares " + std::to_string(map.zones.size()) + " zones, more than " +
             std::to_string(k_max_map_zones));
    }
    for (std::size_t i = 0; i < map.zones.size(); ++i) {
        MapZone const& z = map.zones[i];
        std::string const where = "zone " + std::to_string(i);
        if (z.owner_team > k_max_teams) {
            fail("bake: " + where + " names team " +
                 std::to_string(static_cast<int>(z.owner_team)) + ", outside [0, " +
                 std::to_string(static_cast<int>(k_max_teams)) + "]");
        }
        validatePlanShape(map, z.footprint, where);
        RegionPoint const anchor = planShapeAnchorMm(z.footprint, map.region_points);
        if (!pointInOrOnPlanShape(map, z.footprint, anchor.x_mm, anchor.y_mm)) {
            fail("bake: " + where + " has its anchor outside its own footprint");
        }
        if (z.name.empty()) fail("bake: " + where + " has an empty name");
        if (z.name.size() > k_max_zone_name_bytes) {
            fail("bake: " + where + " has a name longer than " +
                 std::to_string(k_max_zone_name_bytes) + " bytes");
        }
        validateZSpan(z.z_span, where);
        for (std::size_t j = 0; j < i; ++j) {
            if (map.zones[j].name == z.name) {
                fail("bake: " + where + " duplicates the name \"" + z.name + "\"");
            }
        }
    }
}

/// \brief Fails the bake when `zone_index` is not an index into `map.zones`; `where` names the
///   linking record in the message.
void validateZoneLink(GameMap const& map, std::int32_t zone_index, std::string const& where) {
    if (zone_index < 0 || static_cast<std::size_t>(zone_index) >= map.zones.size()) {
        fail("bake: " + where + " links zone " + std::to_string(zone_index) +
             ", but the map declares " + std::to_string(map.zones.size()) + " zones");
    }
}

// Spawn zones and objectives: a well-formed footprint that reaches the map, a real team binding,
// a link to a declared zone, and an anchor the selection actually lands on -- a zone whose
// representative point falls outside its own footprint would spawn a player next to it rather
// than in it, so it is rejected here.
void validateSpawnZones(GameMap const& map) {
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        SpawnZone const& z = map.spawn_zones[i];
        std::string const where = "spawn_zone " + std::to_string(i);
        if (z.team_id > k_max_teams) {
            fail("bake: " + where + " names team " + std::to_string(static_cast<int>(z.team_id)) +
                 ", outside [0, " + std::to_string(static_cast<int>(k_max_teams)) + "]");
        }
        validatePlanShape(map, z.footprint, where);
        validateZSpan(z.z_span, where);
        RegionPoint const anchor = planShapeAnchorMm(z.footprint, map.region_points);
        if (!pointInOrOnPlanShape(map, z.footprint, anchor.x_mm, anchor.y_mm)) {
            fail("bake: " + where + " has its anchor outside its own footprint");
        }
        if (z.zone_index != k_spawn_zone_unlinked) validateZoneLink(map, z.zone_index, where);
    }

    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_h_mm = map.depth_m * 1000.0 / 2.0;
    for (std::size_t i = 0; i < map.objectives.size(); ++i) {
        MapObjective const& o = map.objectives[i];
        std::string const where = "objective " + std::to_string(i);
        if (o.team_id > k_max_teams) {
            fail("bake: " + where + " names team " + std::to_string(static_cast<int>(o.team_id)) +
                 ", outside [0, " + std::to_string(static_cast<int>(k_max_teams)) + "]");
        }
        if (o.zone_index != k_objective_unlinked) validateZoneLink(map, o.zone_index, where);
        if (std::abs(o.x_mm) > half_w_mm || std::abs(o.y_mm) > half_h_mm) {
            fail("bake: " + where + " stands outside the map extent");
        }
    }
}

// Replaces every marked structure's outline_spawn_zone (>= 0, resolvePlacement) by the index of the
// spawn zone whose anchor is nearest in plan to the structure's own centre, the lowest on a tie.
// Fails, naming the first authored structure with outline_team, when the map has no spawn zones.
void resolveOutlineSpawnZones(GameMap* map, std::vector<StructurePlacement> const& placements) {
    if (map->spawn_zones.empty()) {
        for (std::size_t i = 0; i < placements.size(); ++i) {
            if (!placements[i].outline_team) continue;
            fail("bake: structure " + std::to_string(i) +
                 " has outline_color \"team\", but the map declares no spawn zones");
        }
        return;
    }
    std::vector<RegionPoint> anchors;
    anchors.reserve(map->spawn_zones.size());
    for (SpawnZone const& z : map->spawn_zones) {
        anchors.push_back(planShapeAnchorMm(z.footprint, map->region_points));
    }
    for (StructurePrimitive& s : map->structures) {
        if (s.style.outline_spawn_zone == k_no_outline_spawn_zone) continue;
        auto const nearest = std::ranges::min_element(anchors, {}, [&s](RegionPoint const& anchor) {
            double const dx = anchor.x_mm - s.center_x_mm;
            double const dy = anchor.y_mm - s.center_y_mm;
            return dx * dx + dy * dy;
        });
        s.style.outline_spawn_zone = static_cast<std::int32_t>(nearest - anchors.begin());
    }
}

// Signs: content as parseSign accepts it, a positive cap height, a non-negative draw distance and
// a centre inside the map extent (x, y).
void validateSigns(GameMap const& map) {
    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_h_mm = map.depth_m * 1000.0 / 2.0;
    for (std::size_t i = 0; i < map.signs.size(); ++i) {
        MapSign const& sign = map.signs[i];
        switch (sign.content.source) {
            case SignSource::k_text:
                validateSignText(i, sign.content.text);
                break;
            case SignSource::k_weapon_name:
            case SignSource::k_weapon_stats:
                if (sign.content.weapon == weapon::WeaponType::k_none ||
                    sign.content.weapon >= weapon::WeaponType::k_count) {
                    failSign(i, "unknown weapon \"" +
                                    std::to_string(static_cast<int>(sign.content.weapon)) + "\"");
                }
                break;
            case SignSource::k_suit_name:
            case SignSource::k_suit_stats:
                if (sign.content.suit >= suit::SuitType::k_count) {
                    failSign(i, "unknown suit \"" +
                                    std::to_string(static_cast<int>(sign.content.suit)) + "\"");
                }
                break;
        }
        bool const name_sign = sign.content.source == SignSource::k_weapon_name ||
                               sign.content.source == SignSource::k_suit_name;
        bool const stats_sign = sign.content.source == SignSource::k_weapon_stats ||
                                sign.content.source == SignSource::k_suit_stats;
        if (name_sign && !sign.content.text.empty()) validateSignPrefix(i, sign.content.text);
        if (stats_sign && !sign.content.text.empty()) failSign(i, "stats sign carries text");
        if (!(sign.height_mm > 0.0)) failSign(i, "height_mm must be > 0");
        if (!(sign.max_distance_mm >= 0.0)) failSign(i, "max_distance_mm must be >= 0");
        if (std::abs(sign.x_mm) > half_w_mm || std::abs(sign.y_mm) > half_h_mm) {
            failSign(i, "position outside the map");
        }
    }
}

// Terrain paints, in map order: a valid outline, every masked layer present, and per layer at most
// k_max_terrain_paints_per_layer paints and k_max_terrain_paint_edges_per_layer outline vertices.
// The failing index is the first paint whose outline, layer or running count breaks a rule.
void validateTerrainPaints(GameMap const& map) {
    std::array<std::uint32_t, k_max_terrain_paint_layer + 1> paints_per_layer{};
    std::array<std::size_t, k_max_terrain_paint_layer + 1> edges_per_layer{};
    for (std::size_t i = 0; i < map.terrain_paints.size(); ++i) {
        TerrainPaint const& paint = map.terrain_paints[i];
        std::string const prefix = "bake: terrain_paints[" + std::to_string(i) + "] ";
        if (std::optional<std::string> const error = paintOutlineError(paint.outline)) {
            fail(prefix + *error);
        }
        for (std::uint32_t k = 0; k <= k_max_terrain_paint_layer; ++k) {
            if ((paint.layer_mask & (std::uint32_t{1} << k)) == 0) continue;
            std::string const layer = "layer " + std::to_string(k);
            if (k >= map.layers.size()) fail(prefix + layer + " does not exist");
            paints_per_layer[k] += 1;
            edges_per_layer[k] += paint.outline.size();
            if (paints_per_layer[k] > k_max_terrain_paints_per_layer) {
                fail(prefix + layer + " has more than " +
                     std::to_string(k_max_terrain_paints_per_layer) + " paints");
            }
            if (edges_per_layer[k] > k_max_terrain_paint_edges_per_layer) {
                fail(prefix + layer + " has more than " +
                     std::to_string(k_max_terrain_paint_edges_per_layer) + " paint edges");
            }
        }
    }
}

// Callouts, in map order: a printable-ASCII name of 1 to k_max_callout_name_bytes bytes, distinct
// from every earlier name, and k_min_callout_vertices to k_max_callout_vertices outline vertices.
void validateCallouts(GameMap const& map) {
    for (std::size_t i = 0; i < map.callouts.size(); ++i) {
        MapCallout const& callout = map.callouts[i];
        std::string const prefix = "manifest.callouts[" + std::to_string(i) + "]: ";
        if (callout.name.empty()) fail(prefix + "name is empty");
        for (char const c : callout.name) {
            if (c < 0x20 || c > 0x7E)
                fail(prefix + "name holds a character outside printable ASCII");
        }
        if (callout.name.size() > k_max_callout_name_bytes) {
            fail(prefix + "name is longer than " + std::to_string(k_max_callout_name_bytes) +
                 " bytes");
        }
        if (callout.outline.size() < k_min_callout_vertices) {
            fail(prefix + "needs at least " + std::to_string(k_min_callout_vertices) + " points");
        }
        if (callout.outline.size() > k_max_callout_vertices) {
            fail(prefix + "has more than " + std::to_string(k_max_callout_vertices) + " points");
        }
        for (std::size_t k = 0; k < i; ++k) {
            if (map.callouts[k].name == callout.name) {
                fail(prefix + "duplicate name \"" + callout.name + "\"");
            }
        }
    }
}

// The play area (optional): its bounding rectangle must lie within the (mirror-expanded) map
// extent, and every spawn-zone anchor and objective must lie inside the area itself, so a
// placement never sits somewhere a suit cannot reach. Runs in the authored (pre-flip/rotate)
// frame, on the already mirror-expanded map.
void validatePlayBounds(GameMap const& map) {
    if (!map.play_bounds.has_value()) return;
    PlayBoundsMm const& b = *map.play_bounds;
    PlayBoundsMm const aabb = boundsAabb(b);
    double const half_w_mm = map.width_m * 1000.0 / 2.0;
    double const half_h_mm = map.depth_m * 1000.0 / 2.0;
    if (aabb.min_x_mm < -half_w_mm || aabb.max_x_mm > half_w_mm || aabb.min_y_mm < -half_h_mm ||
        aabb.max_y_mm > half_h_mm) {
        fail("bake: play_bounds lies outside the map extent");
    }
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        RegionPoint const anchor =
            planShapeAnchorMm(map.spawn_zones[i].footprint, map.region_points);
        if (!boundsContain(b, anchor.x_mm, anchor.y_mm)) {
            fail("bake: spawn_zone " + std::to_string(i) +
                 " has its anchor outside the play bounds");
        }
    }
    for (std::size_t i = 0; i < map.zones.size(); ++i) {
        RegionPoint const anchor = planShapeAnchorMm(map.zones[i].footprint, map.region_points);
        if (!boundsContain(b, anchor.x_mm, anchor.y_mm)) {
            fail("bake: zone " + std::to_string(i) + " has its anchor outside the play bounds");
        }
    }
    for (std::size_t i = 0; i < map.objectives.size(); ++i) {
        MapObjective const& o = map.objectives[i];
        if (!boundsContain(b, o.x_mm, o.y_mm)) {
            fail("bake: objective " + std::to_string(i) + " stands outside the play bounds");
        }
    }
}

/// \brief Fails the bake when a declared flag mode lacks the flag stands it needs.
/// \detail one_flag needs a team-0 k_flag_stand that links no zone; two_flag a team-1 and a team-2
///   one. Stands without a declared mode pass.
void validateFlagModes(GameMap const& map) {
    std::array<bool, 3> has_team{};
    for (MapObjective const& o : map.objectives) {
        if (o.kind != ObjectiveKind::k_flag_stand || o.team_id >= 3) continue;
        if (o.team_id == 0 && o.zone_index != k_objective_unlinked) continue;
        has_team[o.team_id] = true;
    }
    if (map.flag_modes.one_flag && !has_team[0]) {
        fail("bake: modes one_flag needs a team-0 flag stand");
    }
    if (map.flag_modes.two_flag && (!has_team[1] || !has_team[2])) {
        fail("bake: modes two_flag needs a team-1 and a team-2 flag stand");
    }
}

/// \brief Fails the bake when a `k_flag` zone or a link to one is incomplete or contradictory.
/// \detail First failure in this order: every linked objective, in order (its zone is a flag zone,
///   its team is 0); every spawn zone linked to a flag zone, in order (its team is 0); every flag
///   zone, in order (owner 0, two_flag offered, exactly one linked flag stand, at least one linked
///   spawn zone); every authored spawn zone with `mirror` set, in manifest order (it links no flag
///   zone); then, on a map with a flag zone, team 1 and team 2 (some spawn zone serves the team
///   under the authored zone owners).
/// \pre Every link is an index into `map.zones` (validateSpawnZones); `map.flag_modes` is set;
///   `spec.zone_placements` is parallel to `spec.spawn_zones`, from which `map.spawn_zones` was
///   placed.
void validateFlagZones(GameMap const& map, ManifestSpec const& spec) {
    for (std::size_t i = 0; i < map.objectives.size(); ++i) {
        MapObjective const& o = map.objectives[i];
        if (o.zone_index == k_objective_unlinked) continue;
        std::string const where = "objective " + std::to_string(i);
        if (map.zones[static_cast<std::size_t>(o.zone_index)].kind != MapZoneKind::k_flag) {
            fail("bake: " + where + " links zone " + std::to_string(o.zone_index) +
                 ", which is not of kind flag");
        }
        if (o.team_id != 0) fail("bake: " + where + " links a zone, so its team must be 0");
    }
    for (std::size_t i = 0; i < map.spawn_zones.size(); ++i) {
        SpawnZone const& z = map.spawn_zones[i];
        if (z.zone_index == k_spawn_zone_unlinked || z.team_id == 0) continue;
        if (map.zones[static_cast<std::size_t>(z.zone_index)].kind != MapZoneKind::k_flag) continue;
        fail("bake: spawn_zone " + std::to_string(i) + " links the flag zone " +
             std::to_string(z.zone_index) + ", so its team must be 0");
    }
    for (std::size_t i = 0; i < map.zones.size(); ++i) {
        MapZone const& zone = map.zones[i];
        if (zone.kind != MapZoneKind::k_flag) continue;
        std::string const where = "bake: zone " + std::to_string(i) + " of kind flag";
        auto const links_zone = [i](auto const& record) {
            return record.zone_index == static_cast<std::int32_t>(i);
        };
        if (zone.owner_team != 0) fail(where + " must have owner 0");
        if (!map.flag_modes.two_flag) fail(where + " needs modes two_flag");
        auto const stands = std::ranges::count_if(map.objectives, links_zone);
        if (stands != 1) {
            fail(where + " needs exactly one linked flag stand, has " + std::to_string(stands));
        }
        if (std::ranges::none_of(map.spawn_zones, links_zone)) {
            fail(where + " has no linked spawn zone");
        }
    }
    for (std::size_t i = 0; i < spec.spawn_zones.size(); ++i) {
        SpawnZone const& z = spec.spawn_zones[i];
        if (!spec.zone_placements[i].mirror || z.zone_index == k_spawn_zone_unlinked) continue;
        if (map.zones[static_cast<std::size_t>(z.zone_index)].kind != MapZoneKind::k_flag) continue;
        fail("bake: spawn_zone " + std::to_string(i) + " links the flag zone " +
             std::to_string(z.zone_index) + ", so it must not be mirrored");
    }
    if (std::ranges::none_of(map.zones,
                             [](MapZone const& z) { return z.kind == MapZoneKind::k_flag; })) {
        return;
    }
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        bool served = false;
        for (std::size_t i = 0; i < map.spawn_zones.size() && !served; ++i) {
            served = zoneTeamServes(effectiveSpawnZoneTeam(map, {}, i), team);
        }
        if (!served) {
            fail("bake: a map with a flag zone needs a spawn zone for team " +
                 std::to_string(static_cast<int>(team)) + " outside it");
        }
    }
}

// PNG (16-bit grayscale) encode + manifest serialize helpers (export path) ---

std::array<std::uint32_t, 256> const& crcTable() {
    static std::array<std::uint32_t, 256> const k_table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            t[n] = c;
        }
        return t;
    }();
    return k_table;
}

std::uint32_t crc32Png(unsigned char const* data, std::size_t len) {
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) c = crcTable()[(c ^ data[i]) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

std::uint32_t adler32(std::vector<unsigned char> const& data) {
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (unsigned char byte : data) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

void putBE32(std::vector<unsigned char>& out, std::uint32_t value) {
    out.push_back(static_cast<unsigned char>(value >> 24));
    out.push_back(static_cast<unsigned char>(value >> 16));
    out.push_back(static_cast<unsigned char>(value >> 8));
    out.push_back(static_cast<unsigned char>(value));
}

void writeChunk(std::vector<unsigned char>& out, char const* type,
                std::vector<unsigned char> const& data) {
    putBE32(out, static_cast<std::uint32_t>(data.size()));
    std::size_t const crc_begin = out.size();
    out.insert(out.end(), type, type + 4);
    out.insert(out.end(), data.begin(), data.end());
    putBE32(out, crc32Png(out.data() + crc_begin, 4 + data.size()));
}

// zlib stream using only uncompressed (stored) deflate blocks -- no compression
// dependency; a heightmap PNG is a local dev asset, so size is not a concern.
std::vector<unsigned char> zlibStore(std::vector<unsigned char> const& raw) {
    std::vector<unsigned char> z;
    z.push_back(0x78);  // CMF
    z.push_back(0x01);  // FLG (0x7801 % 31 == 0, no preset dictionary)
    std::size_t pos = 0;
    do {
        std::size_t const block = std::min<std::size_t>(0xFFFF, raw.size() - pos);
        bool const final_block = pos + block >= raw.size();
        z.push_back(final_block ? 1 : 0);
        z.push_back(static_cast<unsigned char>(block & 0xFF));
        z.push_back(static_cast<unsigned char>((block >> 8) & 0xFF));
        std::uint16_t const nlen = static_cast<std::uint16_t>(~block);
        z.push_back(static_cast<unsigned char>(nlen & 0xFF));
        z.push_back(static_cast<unsigned char>((nlen >> 8) & 0xFF));
        z.insert(z.end(), raw.begin() + pos, raw.begin() + pos + block);
        pos += block;
    } while (pos < raw.size());
    putBE32(z, adler32(raw));
    return z;
}

char const* mirrorName(MirrorMode mode) {
    switch (mode) {
        case MirrorMode::k_none:
            return "none";
        case MirrorMode::k_n:
            return "n";
        case MirrorMode::k_e:
            return "e";
        case MirrorMode::k_s:
            return "s";
        case MirrorMode::k_w:
            return "w";
        case MirrorMode::k_ne:
            return "ne";
        case MirrorMode::k_nw:
            return "nw";
        case MirrorMode::k_se:
            return "se";
        case MirrorMode::k_sw:
            return "sw";
    }
    return "none";
}

json layerRgbaToJson(LayerRgba const& c) { return json::array({c.r, c.g, c.b, c.a}); }

// One terrain paint as a "terrain_paints" entry: layers ascending, points_mm, arc_deg only when
// some sweep is nonzero, then the two colours.
json terrainPaintToJson(TerrainPaint const& paint) {
    json layers = json::array();
    for (std::uint32_t k = 0; k <= k_max_terrain_paint_layer; ++k) {
        if ((paint.layer_mask & (std::uint32_t{1} << k)) != 0) layers.push_back(k);
    }
    json points = json::array();
    json arcs = json::array();
    bool any_arc = false;
    for (PaintVertex const& v : paint.outline) {
        points.push_back(json::array({v.x_mm, v.y_mm}));
        arcs.push_back(v.sweep_deg);
        any_arc = any_arc || v.sweep_deg != 0.0;
    }
    json j;
    j["layers"] = layers;
    j["points_mm"] = points;
    if (any_arc) j["arc_deg"] = arcs;
    j["fill_color"] = layerRgbaToJson(paint.fill_color);
    j["grid_color"] = layerRgbaToJson(paint.grid_color);
    return j;
}

// One callout as a "callouts" entry: name, then points_mm.
json calloutToJson(MapCallout const& callout) {
    json points = json::array();
    for (CalloutVertex const& v : callout.outline) points.push_back(json::array({v.x_mm, v.y_mm}));
    json j;
    j["name"] = callout.name;
    j["points_mm"] = points;
    return j;
}

json structureToJson(StructurePrimitive const& s, StructurePlacement const& placement) {
    json j;
    j["center_mm"] = {s.center_x_mm, s.center_y_mm, s.center_z_mm};
    if (s.yaw_rad != 0.0 && s.kind != StructureKind::k_capsule) {
        j["yaw_deg"] = s.yaw_rad / k_deg_to_rad;
    }
    switch (s.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
            j["kind"] = s.kind == StructureKind::k_box ? "box" : "wedge";
            j["half_mm"] = {s.half_x_mm, s.half_y_mm, s.half_z_mm};
            if (s.pitch_rad != 0.0) j["pitch_deg"] = s.pitch_rad / k_deg_to_rad;
            if (s.roll_rad != 0.0) j["roll_deg"] = s.roll_rad / k_deg_to_rad;
            if (s.kind == StructureKind::k_box && boxIsTapered(s)) {
                j["top_inset_mm"] = {s.top_inset_neg_x_mm, s.top_inset_pos_x_mm,
                                     s.top_inset_neg_y_mm, s.top_inset_pos_y_mm};
            }
            break;
        case StructureKind::k_arc:
            j["kind"] = "arc";
            j["radius_mm"] = s.radius_mm;
            j["sweep_deg"] = s.sweep_rad / k_deg_to_rad;
            j["length_mm"] = s.length_mm;
            if (s.sweep_start_rad != 0.0) j["sweep_start_deg"] = s.sweep_start_rad / k_deg_to_rad;
            if (!s.arc_concave) j["concave"] = false;
            if (s.thickness_mm != 300.0) j["thickness_mm"] = s.thickness_mm;
            if (s.arc_edge != ArcEdge::k_straight) j["edge"] = "rounded";
            if (s.slope != 0.0) j["slope"] = s.slope;
            if (placement.bowl_start || placement.bowl_end) {
                j["bowl_ends"] = placement.bowl_start && placement.bowl_end ? "both"
                                 : placement.bowl_start                     ? "start"
                                                                            : "end";
            }
            break;
        case StructureKind::k_frustum:
            j["kind"] = "frustum";
            j["bottom_radius_mm"] = s.radius_mm;
            j["top_radius_mm"] = s.top_radius_mm;
            j["half_height_mm"] = s.half_z_mm;
            break;
        case StructureKind::k_sphere:
            j["kind"] = "sphere";
            j["radius_mm"] = s.radius_mm;
            break;
        case StructureKind::k_capsule:
            j["kind"] = "capsule";
            j["radius_mm"] = s.radius_mm;
            j["half_length_mm"] = s.half_z_mm;
            if (s.pitch_rad != 0.0) j["tilt_deg"] = s.pitch_rad / k_deg_to_rad;
            if (s.yaw_rad != 0.0) j["tilt_toward_deg"] = s.yaw_rad / k_deg_to_rad;
            break;
        case StructureKind::k_bend:
            j["kind"] = "bend";
            j["radius_mm"] = s.radius_mm;
            j["sweep_deg"] = s.sweep_rad / k_deg_to_rad;
            if (s.sweep_start_rad != 0.0) j["sweep_start_deg"] = s.sweep_start_rad / k_deg_to_rad;
            if (!s.arc_concave) j["concave"] = false;
            if (s.thickness_mm != 300.0) j["thickness_mm"] = s.thickness_mm;
            if (s.arc_edge != ArcEdge::k_straight) j["edge"] = "rounded";
            j["bend_radius_mm"] = s.bend_radius_mm;
            j["bend_deg"] = s.bend_rad / k_deg_to_rad;
            break;
    }
    if (s.grid_offset_x_mm != 0.0 || s.grid_offset_y_mm != 0.0 || s.grid_offset_z_mm != 0.0) {
        j["grid_offset_mm"] = {s.grid_offset_x_mm, s.grid_offset_y_mm, s.grid_offset_z_mm};
    }
    if (placement.ground_relative) j["ground_relative"] = true;
    if (!placement.mirror) j["mirror"] = false;
    if (placement.carve_terrain) j["carve_terrain"] = true;
    if (placement.carve_bottom_mm != 0.0) j["carve_bottom_mm"] = placement.carve_bottom_mm;
    if (placement.carve_inset_mm != 0.0) j["carve_inset_mm"] = placement.carve_inset_mm;
    if (placement.fill_color) j["fill_color"] = layerRgbaToJson(*placement.fill_color);
    if (placement.grid_color) j["grid_color"] = layerRgbaToJson(*placement.grid_color);
    if (placement.outline_team) {
        j["outline_color"] = "team";
    } else if (placement.outline_color) {
        j["outline_color"] = layerRgbaToJson(*placement.outline_color);
    }
    if (!placement.cuts.empty()) {
        json cuts = json::array();
        for (BoxCut const& c : placement.cuts) {
            cuts.push_back({{"center_mm", {c.center_mm[0], c.center_mm[1], c.center_mm[2]}},
                            {"half_mm", {c.half_mm[0], c.half_mm[1], c.half_mm[2]}}});
        }
        j["cuts"] = cuts;
    }
    return j;
}

// A feature look's manifest name, the inverse of parseFeatureLook.
char const* featureLookName(FeatureLook look) {
    switch (look) {
        case FeatureLook::k_rock:
            return "rock";
        case FeatureLook::k_cliff:
            return "cliff";
        case FeatureLook::k_crystal:
            return "crystal";
    }
    return "rock";
}

// One "features" entry in the blocks form: look, seed, mirror only when false, and the blocks.
json featureToJson(FeatureSource const& feature) {
    json j;
    j["look"] = featureLookName(feature.look);
    j["seed"] = feature.seed;
    if (!feature.mirror) j["mirror"] = false;
    json blocks = json::array();
    for (std::size_t b = 0; b < feature.blocks.size(); ++b) {
        blocks.push_back(structureToJson(feature.blocks[b], feature.block_placements[b]));
    }
    j["blocks"] = blocks;
    return j;
}

// The colour placement exportMap writes for a baked structure: each component set where it
// differs from the map's default structure style, except that a style naming a spawn zone sets
// outline_team and no outline_color.
StructurePlacement exportedPlacement(StructureStyle const& s, StructureStyle const& map_style) {
    StructurePlacement placement;
    if (!(s.fill_color == map_style.fill_color)) placement.fill_color = s.fill_color;
    if (!(s.grid_color == map_style.grid_color)) placement.grid_color = s.grid_color;
    placement.outline_team = s.outline_spawn_zone != k_no_outline_spawn_zone;
    if (!placement.outline_team && !(s.outline_color == map_style.outline_color)) {
        placement.outline_color = s.outline_color;
    }
    return placement;
}

// The footprint half of a region/zone record -- the inverse of parsePlanShape.
void planShapeToJson(PlanShape const& s, std::vector<RegionPoint> const& points, json* j) {
    switch (s.shape) {
        case RegionShape::k_circle:
            (*j)["shape"] = "circle";
            (*j)["center_mm"] = {s.center_x_mm, s.center_y_mm};
            (*j)["radius_mm"] = s.radius_mm;
            break;
        case RegionShape::k_wall:
            (*j)["shape"] = "wall";
            (*j)["from_mm"] = {s.ax_mm, s.ay_mm};
            (*j)["to_mm"] = {s.bx_mm, s.by_mm};
            (*j)["half_width_mm"] = s.half_width_mm;
            break;
        case RegionShape::k_polygon: {
            (*j)["shape"] = "polygon";
            json pts = json::array();
            for (std::uint32_t i = 0; i < s.point_count; ++i) {
                RegionPoint const& p = points.at(s.first_point + i);
                pts.push_back({p.x_mm, p.y_mm});
            }
            (*j)["points_mm"] = pts;
            break;
        }
    }
}

json spawnZoneToJson(SpawnZone const& z, std::vector<RegionPoint> const& points,
                     ZonePlacement const& placement) {
    json j;
    planShapeToJson(z.footprint, points, &j);
    j["team"] = static_cast<std::int64_t>(z.team_id);
    if (z.zone_index != k_spawn_zone_unlinked) {
        j["zone"] = static_cast<std::int64_t>(z.zone_index);
    }
    if (z.z_span.has_value()) j["z_span_mm"] = {z.z_span->min_mm, z.z_span->max_mm};
    if (placement.mirror) j["mirror"] = true;
    return j;
}

json zoneToJson(MapZone const& z, std::vector<RegionPoint> const& points) {
    json j;
    planShapeToJson(z.footprint, points, &j);
    switch (z.kind) {
        case MapZoneKind::k_capture:
            j["kind"] = "capture";
            break;
        case MapZoneKind::k_course:
            j["kind"] = "course";
            break;
        case MapZoneKind::k_flag:
            j["kind"] = "flag";
            break;
    }
    if (z.owner_team != 0) j["owner"] = static_cast<std::int64_t>(z.owner_team);
    j["name"] = z.name;
    if (z.z_span.has_value()) j["z_span_mm"] = {z.z_span->min_mm, z.z_span->max_mm};
    return j;
}

json signToJson(MapSign const& sign) {
    json j;
    switch (sign.content.source) {
        case SignSource::k_text:
            j["text"] = sign.content.text;
            break;
        case SignSource::k_weapon_name:
        case SignSource::k_weapon_stats:
            j["weapon"] = std::string(k_weapon_names[toUnderlying(sign.content.weapon)]);
            j["show"] = sign.content.source == SignSource::k_weapon_stats ? "stats" : "name";
            break;
        case SignSource::k_suit_name:
        case SignSource::k_suit_stats:
            j["suit"] = std::string(k_suit_names[toUnderlying(sign.content.suit)]);
            j["show"] = sign.content.source == SignSource::k_suit_stats ? "stats" : "name";
            break;
    }
    bool const name_sign = sign.content.source == SignSource::k_weapon_name ||
                           sign.content.source == SignSource::k_suit_name;
    if (name_sign && !sign.content.text.empty()) j["prefix"] = sign.content.text;
    j["position_mm"] = {sign.x_mm, sign.y_mm, sign.z_mm};
    j["height_mm"] = sign.height_mm;
    if (sign.yaw_rad.has_value()) j["yaw_deg"] = *sign.yaw_rad / k_deg_to_rad;
    j["color"] = layerRgbaToJson(sign.color);
    j["max_distance_mm"] = sign.max_distance_mm;
    return j;
}

json objectiveToJson(MapObjective const& o) {
    json j;
    switch (o.kind) {
        case ObjectiveKind::k_flag_stand:
            j["kind"] = "flag_stand";
            break;
    }
    j["team"] = static_cast<std::int64_t>(o.team_id);
    j["position_mm"] = {o.x_mm, o.y_mm, o.z_mm};
    if (o.zone_index != k_objective_unlinked) {
        j["zone"] = static_cast<std::int64_t>(o.zone_index);
    }
    return j;
}

// Emits a layer's colour keys only where they differ from LayerStyle's own default.
void layerStyleToJson(LayerStyle const& style, json* j) {
    LayerStyle const default_style;
    if (!(style.fill_color == default_style.fill_color)) {
        (*j)["fill_color"] = layerRgbaToJson(style.fill_color);
    }
    if (!(style.grid_color == default_style.grid_color)) {
        (*j)["grid_color"] = layerRgbaToJson(style.grid_color);
    }
    if (!(style.height_line_color == default_style.height_line_color)) {
        (*j)["height_line_color"] = layerRgbaToJson(style.height_line_color);
    }
    if (!(style.fade_color == default_style.fade_color)) {
        (*j)["fade_color"] = layerRgbaToJson(style.fade_color);
        (*j)["fade_heights_mm"] = {style.fade_start_mm, style.fade_full_mm};
    }
}

// Emits the map-level structure colour keys only where they differ from StructureStyle's own
// default -- the top-level counterpart of layerStyleToJson.
void structureStyleToJson(StructureStyle const& style, json* j) {
    StructureStyle const default_style;
    if (!(style.fill_color == default_style.fill_color)) {
        (*j)["structure_fill_color"] = layerRgbaToJson(style.fill_color);
    }
    if (!(style.grid_color == default_style.grid_color)) {
        (*j)["structure_grid_color"] = layerRgbaToJson(style.grid_color);
    }
    if (!(style.outline_color == default_style.outline_color)) {
        (*j)["structure_outline_color"] = layerRgbaToJson(style.outline_color);
    }
}

// The "play_bounds" object -- the inverse of parsePlayBounds/parseLayerRgba for BoundsStyle.
// Absent entirely unless either the area or the style differs from the defaults; within it,
// only the keys that differ from BoundsStyle{} (x_mm/y_mm are always emitted together when a
// rectangle is set, since parsePlayBounds requires both or neither; a circle always emits
// "shape", center_mm and radius_mm; a rectangle never emits "shape").
std::optional<json> playBoundsToJson(std::optional<PlayBoundsMm> const& bounds,
                                     BoundsStyle const& style) {
    BoundsStyle const default_style;
    if (!bounds.has_value() && style == default_style) return std::nullopt;
    json j;
    if (bounds.has_value() && bounds->shape == PlayBoundsShape::k_circle) {
        j["shape"] = "circle";
        j["center_mm"] = {bounds->center_x_mm, bounds->center_y_mm};
        j["radius_mm"] = bounds->radius_mm;
    } else if (bounds.has_value()) {
        j["x_mm"] = {bounds->min_x_mm, bounds->max_x_mm};
        j["y_mm"] = {bounds->min_y_mm, bounds->max_y_mm};
    }
    if (!(style.color == default_style.color)) j["color"] = layerRgbaToJson(style.color);
    if (style.grid_spacing_mm != default_style.grid_spacing_mm) {
        j["grid_spacing_mm"] = style.grid_spacing_mm;
    }
    return j;
}

json regionToJson(Region const& r, std::vector<RegionPoint> const& points,
                  RegionPlacement const& placement) {
    json j;
    planShapeToJson(planShapeOf(r), points, &j);
    j["sign"] = r.sign == RegionSign::k_void ? "void" : "solid";
    switch (r.extent) {
        case RegionExtent::k_layer_gap:
            j["extent"] = "layer_gap";
            break;
        case RegionExtent::k_layer_offset:
            j["extent"] = "layer_offset";
            break;
        case RegionExtent::k_z_span:
            j["extent"] = "z_span";
            break;
    }
    j["base_layer"] = static_cast<std::int64_t>(r.base_layer);
    if (r.extent != RegionExtent::k_layer_gap) {
        j["z_min_mm"] = r.z_min_mm;
        j["z_max_mm"] = r.z_max_mm;
    }
    if (!placement.mirror) j["mirror"] = false;
    if (r.style.has_value()) {
        StructureStyle const default_style;
        bool const fill_differs = !(r.style->fill_color == default_style.fill_color);
        bool const grid_differs = !(r.style->grid_color == default_style.grid_color);
        bool const outline_differs = !(r.style->outline_color == default_style.outline_color);
        if (fill_differs || !(grid_differs || outline_differs)) {
            j["fill_color"] = layerRgbaToJson(r.style->fill_color);
        }
        if (grid_differs) j["grid_color"] = layerRgbaToJson(r.style->grid_color);
        if (outline_differs) j["outline_color"] = layerRgbaToJson(r.style->outline_color);
    }
    return j;
}

}  // namespace

ManifestSpec parseManifest(std::string const& json_text) {
    json doc;
    try {
        doc = json::parse(json_text);
    } catch (json::parse_error const& e) {
        fail(std::string("JSON parse error: ") + e.what());
    }
    if (!doc.is_object()) fail("manifest root must be a JSON object");

    ManifestSpec spec;
    spec.name = optString(doc, "name", "", "manifest.name");
    spec.cell_size_mm = static_cast<double>(
        readInteger(requireMember(doc, "cell_size_mm", "manifest"), "manifest.cell_size_mm"));
    if (spec.cell_size_mm <= 0.0) fail("manifest.cell_size_mm must be > 0");
    spec.mirror = parseMirror(optString(doc, "mirror", "none", "manifest.mirror"));

    json const& layers = requireMember(doc, "layers", "manifest");
    if (!layers.is_array() || layers.empty()) {
        fail("manifest.layers must be a non-empty array");
    }
    for (json const& l : layers) {
        LayerSource src;
        src.heightmap_path = readString(requireMember(l, "heightmap", "layer"), "layer.heightmap");
        if (l.contains("kind_mask")) {
            fail(
                "layer.kind_mask: not supported; a slab ends at a bounded pair's footprint or a "
                "void region");
        }
        src.z_zero_mm = readNumber(requireMember(l, "z_zero_mm", "layer"), "layer.z_zero_mm");
        src.z_step_mm = readNumber(requireMember(l, "z_step_mm", "layer"), "layer.z_step_mm");
        if (src.z_step_mm <= 0.0) fail("layer.z_step_mm must be > 0");
        src.style = parseLayerStyle(l);
        src.bounded = optBool(l, "bounded", false, "layer.bounded");
        if (src.bounded && spec.layers.size() % 2 == 0) {
            fail("layer.bounded: only a ceiling layer (odd index) can be bounded");
        }
        spec.layers.push_back(std::move(src));
    }

    if (doc.contains("structures")) {
        json const& structures = doc.at("structures");
        if (!structures.is_array()) fail("manifest.structures must be an array");
        for (json const& s : structures) {
            StructurePlacement placement;
            spec.structures.push_back(parseStructure(s, &placement));
            spec.placements.push_back(placement);
        }
    }

    if (doc.contains("regions")) {
        json const& regions = doc.at("regions");
        if (!regions.is_array()) fail("manifest.regions must be an array");
        for (json const& r : regions) {
            spec.regions.push_back(parseRegion(r, &spec.region_points));
            RegionPlacement placement;
            placement.mirror = optBool(r, "mirror", true, "region.mirror");
            spec.region_placements.push_back(placement);
        }
    }

    if (doc.contains("zones")) {
        json const& zones = doc.at("zones");
        if (!zones.is_array()) fail("manifest.zones must be an array");
        for (json const& z : zones) {
            spec.zones.push_back(parseZone(z, &spec.region_points));
        }
    }

    if (doc.contains("spawn_zones")) {
        json const& zones = doc.at("spawn_zones");
        if (!zones.is_array()) fail("manifest.spawn_zones must be an array");
        for (json const& z : zones) {
            spec.spawn_zones.push_back(parseSpawnZone(z, &spec.region_points));
            ZonePlacement placement;
            placement.mirror = optBool(z, "mirror", false, "spawn_zone.mirror");
            spec.zone_placements.push_back(placement);
        }
    }

    if (doc.contains("objectives")) {
        json const& objectives = doc.at("objectives");
        if (!objectives.is_array()) fail("manifest.objectives must be an array");
        for (json const& o : objectives) {
            ObjectivePlacement placement;
            spec.objectives.push_back(parseObjective(o, &placement));
            spec.objective_placements.push_back(placement);
        }
    }

    if (doc.contains("modes")) {
        json const& modes = doc.at("modes");
        if (!modes.is_array()) fail("manifest.modes must be an array");
        for (json const& m : modes) {
            std::string const text = m.is_string() ? m.get<std::string>() : m.dump();
            bool* flag = nullptr;
            if (m.is_string() && text == "one_flag") flag = &spec.flag_modes.one_flag;
            if (m.is_string() && text == "two_flag") flag = &spec.flag_modes.two_flag;
            if (flag == nullptr) fail("manifest.modes: unknown mode \"" + text + "\"");
            if (*flag) fail("manifest.modes: duplicate \"" + text + "\"");
            *flag = true;
        }
    }

    for (char const* key : {"spawn_layer", "overview_layer"}) {
        if (!doc.contains(key)) continue;
        json const& v = doc.at(key);
        bool const ok = v.is_number_unsigned() &&
                        v.get<std::uint64_t>() <= std::numeric_limits<std::uint32_t>::max();
        if (!ok) fail(std::string("manifest.") + key + " must be an integer in [0, 4294967295]");
        auto const layer = static_cast<std::uint32_t>(v.get<std::uint64_t>());
        if (std::string_view(key) == "spawn_layer") {
            spec.spawn_layer = layer;
        } else {
            spec.overview_layer = layer;
        }
    }

    if (doc.contains("signs")) {
        json const& signs = doc.at("signs");
        if (!signs.is_array()) fail("manifest.signs must be an array");
        for (std::size_t i = 0; i < signs.size(); ++i) spec.signs.push_back(parseSign(signs[i], i));
    }

    if (doc.contains("terrain_paints")) {
        json const& paints = doc.at("terrain_paints");
        if (!paints.is_array()) fail("manifest.terrain_paints must be an array");
        for (std::size_t i = 0; i < paints.size(); ++i) {
            spec.terrain_paints.push_back(parseTerrainPaint(paints[i], i));
        }
    }

    if (doc.contains("callouts")) {
        json const& callouts = doc.at("callouts");
        if (!callouts.is_array()) fail("manifest.callouts must be an array");
        for (std::size_t i = 0; i < callouts.size(); ++i) {
            spec.callouts.push_back(parseCallout(callouts[i], i));
        }
    }

    if (doc.contains("features")) {
        json const& features = doc.at("features");
        if (!features.is_array()) fail("manifest.features must be an array");
        for (std::size_t i = 0; i < features.size(); ++i) {
            spec.features.push_back(parseFeature(features[i], i));
        }
    }

    spec.skybox = parseSkybox(doc);
    spec.flip_x = optBool(doc, "flip_x", false, "manifest.flip_x");
    spec.rotate_quarter_turns = parseRotateQuarterTurns(doc);
    if (doc.contains("refine")) {
        json const& value = doc.at("refine");
        if (!value.is_number_integer()) fail("manifest.refine must be an integer in [1, 16]");
        std::int64_t const refine = value.get<std::int64_t>();
        if (refine < 1 || refine > k_max_refine)
            fail("manifest.refine must be an integer in [1, 16]");
        spec.refine = static_cast<int>(refine);
    }
    parsePlayBounds(doc, &spec);
    if (doc.contains("structure_fill_color")) {
        spec.structure_style.fill_color =
            parseLayerRgba(doc.at("structure_fill_color"), "manifest.structure_fill_color");
    }
    if (doc.contains("structure_grid_color")) {
        spec.structure_style.grid_color =
            parseLayerRgba(doc.at("structure_grid_color"), "manifest.structure_grid_color");
    }
    if (doc.contains("structure_outline_color")) {
        spec.structure_style.outline_color =
            parseLayerRgba(doc.at("structure_outline_color"), "manifest.structure_outline_color");
    }

    return spec;
}

LayerImage loadHeightmapPng(std::string const& path) {
    if (!std::filesystem::exists(path)) {
        fail("heightmap \"" + path + "\" does not exist");
    }
    if (stbi_is_16_bit(path.c_str()) == 0) {
        fail("heightmap \"" + path + "\" must be a 16-bit grayscale PNG (8-bit input is rejected)");
    }
    int width = 0;
    int height = 0;
    int channels = 0;
    // PNG row 0 is the image top; flip so buffer row 0 is the map's south
    // (-y). Set-and-restore around this one call so this function's
    // behaviour does not depend on what a sibling loader set beforehand.
    stbi_set_flip_vertically_on_load(1);
    stbi_us* data = stbi_load_16(path.c_str(), &width, &height, &channels, 1);
    stbi_set_flip_vertically_on_load(0);
    if (data == nullptr) {
        fail("failed to load heightmap \"" + path + "\": " + stbi_failure_reason());
    }

    LayerImage image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.samples.assign(data, data + static_cast<std::size_t>(width) * height);
    stbi_image_free(data);
    return image;
}

SkyboxImage loadSkyboxImage(std::string const& path) {
    if (!std::filesystem::exists(path)) fail("skybox image \"" + path + "\" does not exist");
    int width = 0;
    int height = 0;
    int channels = 0;
    // Native row order (row 0 = image top = zenith, SkyboxImage's own
    // convention) -- unlike loadHeightmapPng, no vertical flip here. Set-and-
    // restore around this one call so this function's behaviour does not
    // depend on what a sibling loader set beforehand.
    stbi_set_flip_vertically_on_load(0);
    stbi_uc* data = stbi_load(path.c_str(), &width, &height, &channels, 4);
    stbi_set_flip_vertically_on_load(0);
    if (data == nullptr) {
        fail("failed to load skybox image \"" + path + "\": " + stbi_failure_reason());
    }

    SkyboxImage image;
    image.width = static_cast<std::uint32_t>(width);
    image.height = static_cast<std::uint32_t>(height);
    image.rgba.assign(data, data + static_cast<std::size_t>(width) * height * 4);
    stbi_image_free(data);
    return image;
}

namespace {

// One face's outward-facing local basis (unit normal, right, up); see
// bakeSkybox's \detail for the exact table and why the four side faces
// share +Z as "up" while the two pole faces use +Y.
struct SkyboxFaceBasis {
    double normal[3];
    double right[3];
    double up[3];
};

constexpr std::array<SkyboxFaceBasis, 6> const k_skybox_face_basis = {{
    {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},
    {{-1, 0, 0}, {0, -1, 0}, {0, 0, 1}},
    {{0, 1, 0}, {-1, 0, 0}, {0, 0, 1}},
    {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
    {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},
    {{0, 0, -1}, {1, 0, 0}, {0, -1, 0}},
}};

// Bilinear sample of the equirect image at (u, v) in [0, 1]^2 -- u wraps
// around the seam, v clamps at the poles (no data beyond the top/bottom row).
void sampleEquirectBilinear(SkyboxImage const& image, double u, double v, std::uint8_t out[4]) {
    double const fx = u * static_cast<double>(image.width) - 0.5;
    double const fy = std::clamp(v, 0.0, 1.0) * static_cast<double>(image.height) - 0.5;

    auto const wrap_x = [&](std::int64_t x) {
        std::int64_t const w = static_cast<std::int64_t>(image.width);
        return static_cast<std::uint32_t>(((x % w) + w) % w);
    };
    auto const clamp_y = [&](std::int64_t y) {
        return static_cast<std::uint32_t>(
            std::clamp<std::int64_t>(y, 0, static_cast<std::int64_t>(image.height) - 1));
    };

    std::int64_t const x0 = static_cast<std::int64_t>(std::floor(fx));
    std::int64_t const y0 = static_cast<std::int64_t>(std::floor(fy));
    double const tx = fx - static_cast<double>(x0);
    double const ty = fy - static_cast<double>(y0);

    std::uint32_t const ix0 = wrap_x(x0);
    std::uint32_t const ix1 = wrap_x(x0 + 1);
    std::uint32_t const iy0 = clamp_y(y0);
    std::uint32_t const iy1 = clamp_y(y0 + 1);

    auto const at = [&](std::uint32_t x, std::uint32_t y, int c) {
        std::size_t const idx = (static_cast<std::size_t>(y) * image.width + x) * 4 + c;
        return static_cast<double>(image.rgba[idx]);
    };
    for (int c = 0; c < 4; ++c) {
        double const top = at(ix0, iy0, c) + (at(ix1, iy0, c) - at(ix0, iy0, c)) * tx;
        double const bottom = at(ix0, iy1, c) + (at(ix1, iy1, c) - at(ix0, iy1, c)) * tx;
        double const value = top + (bottom - top) * ty;
        out[c] = static_cast<std::uint8_t>(std::clamp(std::lround(value), 0L, 255L));
    }
}

}  // namespace

Skybox bakeSkybox(SkyboxImage const& image, std::uint32_t face_size, double yaw_deg) {
    Skybox out;
    out.face_size = face_size;
    out.rgba.resize(6 * static_cast<std::size_t>(face_size) * face_size * 4);
    double const yaw_rad = yaw_deg * k_deg_to_rad;

    for (std::size_t face = 0; face < 6; ++face) {
        SkyboxFaceBasis const& basis = k_skybox_face_basis[face];
        for (std::uint32_t row = 0; row < face_size; ++row) {
            double const tc = 1.0 - 2.0 * (static_cast<double>(row) + 0.5) / face_size;
            for (std::uint32_t col = 0; col < face_size; ++col) {
                double const sc = 2.0 * (static_cast<double>(col) + 0.5) / face_size - 1.0;

                double dir[3];
                for (int c = 0; c < 3; ++c) {
                    dir[c] = basis.normal[c] + sc * basis.right[c] + tc * basis.up[c];
                }
                double const len = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                for (int c = 0; c < 3; ++c) dir[c] /= len;

                double const lon = std::atan2(dir[1], dir[0]) - yaw_rad;
                double const lat = std::asin(std::clamp(dir[2], -1.0, 1.0));
                double u = 0.5 - lon / (2.0 * k_pi);
                u -= std::floor(u);
                double const v = std::clamp(0.5 - lat / k_pi, 0.0, 1.0);

                std::size_t const idx = ((face * face_size + row) * face_size + col) * 4;
                sampleEquirectBilinear(image, u, v, &out.rgba[idx]);
            }
        }
    }
    return out;
}

RegionPoint rotatePointQuarterTurns(RegionPoint p, int quarter_turns) {
    if (quarter_turns < 0 || quarter_turns > 3) {
        throw std::invalid_argument("rotatePointQuarterTurns: quarter_turns must be in [0, 3]");
    }
    for (int i = 0; i < quarter_turns; ++i) {
        double const x = p.x_mm;
        double const y = p.y_mm;
        p.x_mm = -y;
        p.y_mm = x;
    }
    return p;
}

namespace {

// One layer reflected east<->west: columns reversed, nx negated.
MapLayer flipLayerX(MapLayer const& layer) {
    MapLayer out = layer;
    std::uint32_t const w = layer.grid_width;
    std::uint32_t const h = layer.grid_height;
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            std::size_t const src = static_cast<std::size_t>(iy) * w + (w - 1 - ix);
            std::size_t const dst = static_cast<std::size_t>(iy) * w + ix;
            out.heights_m[dst] = layer.heights_m[src];
            out.normals_xyz_m[dst * 3 + 0] = -layer.normals_xyz_m[src * 3 + 0];
            out.normals_xyz_m[dst * 3 + 1] = layer.normals_xyz_m[src * 3 + 1];
            out.normals_xyz_m[dst * 3 + 2] = layer.normals_xyz_m[src * 3 + 2];
        }
    }
    return out;
}

// One layer turned a single CCW quarter turn: w x h becomes h x w, following
// transformMapOrientation's own \detail (new[iy'][ix'] = old[h-1-ix'][iy'],
// normal (nx, ny) -> (-ny, nx)).
MapLayer turnLayerOnce(MapLayer const& layer) {
    std::uint32_t const w = layer.grid_width;
    std::uint32_t const h = layer.grid_height;
    MapLayer out;
    out.grid_width = h;
    out.grid_height = w;
    out.style = layer.style;
    out.pair_bounded = layer.pair_bounded;
    out.heights_m.resize(layer.heights_m.size());
    out.normals_xyz_m.resize(layer.normals_xyz_m.size());
    for (std::uint32_t new_iy = 0; new_iy < out.grid_height; ++new_iy) {
        for (std::uint32_t new_ix = 0; new_ix < out.grid_width; ++new_ix) {
            std::uint32_t const old_iy = h - 1 - new_ix;
            std::uint32_t const old_ix = new_iy;
            std::size_t const src = static_cast<std::size_t>(old_iy) * w + old_ix;
            std::size_t const dst = static_cast<std::size_t>(new_iy) * out.grid_width + new_ix;
            out.heights_m[dst] = layer.heights_m[src];
            float const nx = layer.normals_xyz_m[src * 3 + 0];
            float const ny = layer.normals_xyz_m[src * 3 + 1];
            out.normals_xyz_m[dst * 3 + 0] = -ny;
            out.normals_xyz_m[dst * 3 + 1] = nx;
            out.normals_xyz_m[dst * 3 + 2] = layer.normals_xyz_m[src * 3 + 2];
        }
    }
    return out;
}

// Structure centre + yaw, one CCW quarter turn (matches rotatePointQuarterTurns on the centre).
StructurePrimitive rotateStructureOnce(StructurePrimitive s) {
    double const x = s.center_x_mm;
    double const y = s.center_y_mm;
    s.center_x_mm = -y;
    s.center_y_mm = x;
    s.yaw_rad += k_pi / 2.0;
    return s;
}

// A footprint's own points transformed IN PLACE (no appends): flip negates x and reverses the
// shape's own vertex order (polygon only -- winding stays consistent), then quarter_turns
// rotates every point. Radius/half_width/z fields are rigid-motion invariants, untouched.
void transformPlanShapeInPlace(PlanShape* shape, std::vector<RegionPoint>* points, bool flip_x,
                               int quarter_turns) {
    switch (shape->shape) {
        case RegionShape::k_circle: {
            RegionPoint p{shape->center_x_mm, shape->center_y_mm};
            if (flip_x) p.x_mm = -p.x_mm;
            p = rotatePointQuarterTurns(p, quarter_turns);
            shape->center_x_mm = p.x_mm;
            shape->center_y_mm = p.y_mm;
            break;
        }
        case RegionShape::k_wall: {
            RegionPoint a{shape->ax_mm, shape->ay_mm};
            RegionPoint b{shape->bx_mm, shape->by_mm};
            if (flip_x) {
                a.x_mm = -a.x_mm;
                b.x_mm = -b.x_mm;
            }
            a = rotatePointQuarterTurns(a, quarter_turns);
            b = rotatePointQuarterTurns(b, quarter_turns);
            shape->ax_mm = a.x_mm;
            shape->ay_mm = a.y_mm;
            shape->bx_mm = b.x_mm;
            shape->by_mm = b.y_mm;
            break;
        }
        case RegionShape::k_polygon: {
            for (std::uint32_t i = 0; i < shape->point_count; ++i) {
                RegionPoint& p = points->at(shape->first_point + i);
                if (flip_x) p.x_mm = -p.x_mm;
                p = rotatePointQuarterTurns(p, quarter_turns);
            }
            if (flip_x) {
                std::reverse(points->begin() + shape->first_point,
                             points->begin() + shape->first_point + shape->point_count);
            }
            break;
        }
    }
}

}  // namespace

double orientedAzimuthRad(double azimuth_rad, bool flip_x, int quarter_turns) {
    double yaw = flip_x ? k_pi - azimuth_rad : azimuth_rad;
    yaw += k_pi / 2.0 * quarter_turns;
    return std::remainder(yaw, 2.0 * k_pi);
}

GameMap transformMapOrientation(GameMap map, bool flip_x, int quarter_turns) {
    if (quarter_turns < 0 || quarter_turns > 3) {
        throw std::invalid_argument("transformMapOrientation: quarter_turns must be in [0, 3]");
    }
    if (map.layers.empty()) {
        throw std::invalid_argument("transformMapOrientation: map has no layers");
    }
    std::uint32_t const w0 = map.layers[0].grid_width;
    std::uint32_t const h0 = map.layers[0].grid_height;
    for (MapLayer const& layer : map.layers) {
        if (layer.grid_width != w0 || layer.grid_height != h0) {
            throw std::invalid_argument(
                "transformMapOrientation: every layer's grid must match layer 0's dimensions");
        }
    }

    for (MapLayer& layer : map.layers) {
        if (flip_x) layer = flipLayerX(layer);
        for (int i = 0; i < quarter_turns; ++i) layer = turnLayerOnce(layer);
    }
    if (quarter_turns % 2 == 1) std::swap(map.width_m, map.depth_m);

    for (StructurePrimitive& s : map.structures) {
        if (flip_x) s = reflectStructureX(s);
        for (int i = 0; i < quarter_turns; ++i) s = rotateStructureOnce(s);
        if (flip_x || quarter_turns != 0) s.yaw_rad = std::remainder(s.yaw_rad, 2.0 * k_pi);
    }

    for (Region& r : map.regions) {
        PlanShape shape = planShapeOf(r);
        transformPlanShapeInPlace(&shape, &map.region_points, flip_x, quarter_turns);
        setPlanShape(&r, shape);
    }
    for (SpawnZone& z : map.spawn_zones) {
        transformPlanShapeInPlace(&z.footprint, &map.region_points, flip_x, quarter_turns);
    }
    for (MapZone& z : map.zones) {
        transformPlanShapeInPlace(&z.footprint, &map.region_points, flip_x, quarter_turns);
    }
    for (MapObjective& o : map.objectives) {
        RegionPoint p{o.x_mm, o.y_mm};
        if (flip_x) p.x_mm = -p.x_mm;
        p = rotatePointQuarterTurns(p, quarter_turns);
        o.x_mm = p.x_mm;
        o.y_mm = p.y_mm;
    }
    for (MapSign& sign : map.signs) {
        RegionPoint p{sign.x_mm, sign.y_mm};
        if (flip_x) p.x_mm = -p.x_mm;
        p = rotatePointQuarterTurns(p, quarter_turns);
        sign.x_mm = p.x_mm;
        sign.y_mm = p.y_mm;
        if (sign.yaw_rad.has_value()) {
            sign.yaw_rad = orientedAzimuthRad(*sign.yaw_rad, flip_x, quarter_turns);
        }
    }
    for (TerrainPaint& paint : map.terrain_paints) {
        for (PaintVertex& v : paint.outline) {
            RegionPoint p{v.x_mm, v.y_mm};
            if (flip_x) {
                p.x_mm = -p.x_mm;
                v.sweep_deg = -v.sweep_deg;
            }
            p = rotatePointQuarterTurns(p, quarter_turns);
            v.x_mm = p.x_mm;
            v.y_mm = p.y_mm;
        }
    }
    for (MapCallout& callout : map.callouts) {
        for (CalloutVertex& v : callout.outline) {
            RegionPoint p{v.x_mm, v.y_mm};
            if (flip_x) p.x_mm = -p.x_mm;
            p = rotatePointQuarterTurns(p, quarter_turns);
            v.x_mm = p.x_mm;
            v.y_mm = p.y_mm;
        }
    }

    if (map.play_bounds.has_value() && map.play_bounds->shape == PlayBoundsShape::k_circle) {
        PlayBoundsMm const& b = *map.play_bounds;
        RegionPoint center{b.center_x_mm, b.center_y_mm};
        if (flip_x) center.x_mm = -center.x_mm;
        center = rotatePointQuarterTurns(center, quarter_turns);
        map.play_bounds = circleBounds(center.x_mm, center.y_mm, b.radius_mm);
    } else if (map.play_bounds.has_value()) {
        PlayBoundsMm const& b = *map.play_bounds;
        RegionPoint lo{b.min_x_mm, b.min_y_mm};
        RegionPoint hi{b.max_x_mm, b.max_y_mm};
        if (flip_x) {
            lo.x_mm = -lo.x_mm;
            hi.x_mm = -hi.x_mm;
        }
        lo = rotatePointQuarterTurns(lo, quarter_turns);
        hi = rotatePointQuarterTurns(hi, quarter_turns);
        auto const [min_x, max_x] = std::minmax(lo.x_mm, hi.x_mm);
        auto const [min_y, max_y] = std::minmax(lo.y_mm, hi.y_mm);
        map.play_bounds = PlayBoundsMm{min_x, max_x, min_y, max_y};
    }

    buildRegionIndex(&map);
    return map;
}

namespace {

/// \brief On a map with at least one bounded pair or void k_z_span region, recomputes every
/// layer's surface normals so that no slope is taken across a footprint border, no layer of a
/// bounded pair reads a sample its pair does not use, and no slope is taken through terrain a
/// void k_z_span region removes; any other map is left untouched.
/// \pre `heights_mm[i]` holds layer i's final-grid heights in millimetres (row-major, the
///   layer's grid size), the region index is built, and `cell_mm` is the grid cell size.
/// \detail The rules are the ones stated in bakeMap's Normals paragraph: a pair layer treats
///   neighbours its pair does not use as absent, and its own unused samples see every on-grid
///   neighbour and only the span-cut rule; along each axis the two plan points half a cell from the
///   sample are tested against the footprints (a pair layer: its own pair's; any other layer: every
///   bounded pair's), and when exactly one is inside the neighbour on the outside half (pair
///   layer) or the inside half (other layer) is dropped; a neighbour whose half-cell point at
///   the mean of the two heights lies inside a void k_z_span region (above its bottom by more
///   than k_span_cut_slack_mm and below its top) is dropped too, before `slopeAxis`.
void rebakeNormalsAroundCuts(GameMap* map, std::vector<std::vector<double>> const& heights_mm,
                             double cell_mm) {
    std::size_t const n = map->layers.size();
    bool any = false;
    for (std::size_t li = 1; li + 1 < n; li += 2) any = any || map->layers[li].pair_bounded;
    bool const any_pair = any;
    for (Region const& r : map->regions) {
        any = any || (r.sign == RegionSign::k_void && r.extent == RegionExtent::k_z_span);
    }
    if (!any) return;
    for (std::size_t li = 0; li < n; ++li) {
        MapLayer& layer = map->layers[li];
        std::int64_t const fw = layer.grid_width;
        std::int64_t const fh = layer.grid_height;
        std::vector<double> const& h = heights_mm[li];
        std::optional<std::size_t> own;
        if (li % 2 == 1 && li + 1 < n && layer.pair_bounded) own = li;
        if (li % 2 == 0 && li >= 2 && map->layers[li - 1].pair_bounded) own = li - 1;
        auto const in_footprints = [&](double x, double y) {
            for (Region const& r : map->regions) {
                if (r.sign != RegionSign::k_solid || r.extent != RegionExtent::k_layer_gap)
                    continue;
                std::size_t const c = r.base_layer;
                if (c % 2 != 1 || c + 1 >= n || !map->layers[c].pair_bounded) continue;
                if (own.has_value() && c != *own) continue;
                if (pointInOrOnPlanShape(*map, planShapeOf(r), x, y)) return true;
            }
            return false;
        };
        auto const cut = [&](double x, double y, double z) {
            for (Region const& r : map->regions) {
                if (r.sign != RegionSign::k_void || r.extent != RegionExtent::k_z_span) continue;
                if (!(r.z_min_mm + k_span_cut_slack_mm < z && z < r.z_max_mm)) continue;
                if (pointInOrOnPlanShape(*map, planShapeOf(r), x, y)) return true;
            }
            return false;
        };
        auto const in_use = [&](std::int64_t ix, std::int64_t iy) {
            return !own.has_value() || pairSampleInUse(*map, *own, static_cast<std::uint32_t>(ix),
                                                       static_cast<std::uint32_t>(iy));
        };
        auto const at = [&](std::int64_t ix, std::int64_t iy,
                            bool pair_rules) -> std::optional<double> {
            if (ix < 0 || iy < 0 || ix >= fw || iy >= fh) return std::nullopt;
            std::size_t const j = static_cast<std::size_t>(iy) * static_cast<std::size_t>(fw) +
                                  static_cast<std::size_t>(ix);
            if (pair_rules && own.has_value() &&
                !pairSampleInUse(*map, *own, static_cast<std::uint32_t>(ix),
                                 static_cast<std::uint32_t>(iy))) {
                return std::nullopt;
            }
            return h[j];
        };
        for (std::int64_t iy = 0; iy < fh; ++iy) {
            for (std::int64_t ix = 0; ix < fw; ++ix) {
                std::size_t const idx =
                    static_cast<std::size_t>(iy) * static_cast<std::size_t>(fw) +
                    static_cast<std::size_t>(ix);
                bool const used = in_use(ix, iy);
                double const x = -static_cast<double>(fw - 1) * cell_mm / 2.0 +
                                 static_cast<double>(ix) * cell_mm;
                double const y = -static_cast<double>(fh - 1) * cell_mm / 2.0 +
                                 static_cast<double>(iy) * cell_mm;
                auto const slope = [&](std::int64_t dx, std::int64_t dy) {
                    std::optional<double> lo = at(ix - dx, iy - dy, used);
                    std::optional<double> hi = at(ix + dx, iy + dy, used);
                    double const lx = x - static_cast<double>(dx) * cell_mm / 2.0;
                    double const ly = y - static_cast<double>(dy) * cell_mm / 2.0;
                    double const hx = x + static_cast<double>(dx) * cell_mm / 2.0;
                    double const hy = y + static_cast<double>(dy) * cell_mm / 2.0;
                    bool const in_lo = used && any_pair && in_footprints(lx, ly);
                    bool const in_hi = used && any_pair && in_footprints(hx, hy);
                    if (in_lo != in_hi) {
                        bool const drop_inside = !own.has_value();
                        if (in_lo == drop_inside) {
                            lo.reset();
                        } else {
                            hi.reset();
                        }
                    }
                    if (lo.has_value() && cut(lx, ly, (h[idx] + *lo) / 2.0)) lo.reset();
                    if (hi.has_value() && cut(hx, hy, (h[idx] + *hi) / 2.0)) hi.reset();
                    return slopeAxis(lo, hi, h[idx], cell_mm);
                };
                double const nx = -slope(1, 0);
                double const ny = -slope(0, 1);
                double const len = std::sqrt(nx * nx + ny * ny + 1.0);
                layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(nx / len);
                layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(ny / len);
                layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / len);
            }
        }
    }
}

}  // namespace

GameMap bakeMap(ManifestSpec const& spec, std::vector<LayerImage> const& images,
                std::optional<SkyboxImage> const& skybox_image, std::ostream& warnings) {
    if (images.size() != spec.layers.size()) fail("bake: image count does not match layer count");
    if (images.empty()) fail("bake: no layers");
    bool const has_equirect = spec.skybox.has_value() && !spec.skybox->equirect_path.empty();
    if (has_equirect != skybox_image.has_value()) {
        fail("bake: manifest skybox image and skybox equirect must both be present or both absent");
    }

    // One placement per structure/region, in lockstep -- the parse and export
    // paths both fill these together; a mismatch means a hand-built spec
    // forgot the pairing, and that fails loudly here rather than indexing
    // past the end (structures) or silently defaulting (regions).
    if (spec.placements.size() != spec.structures.size()) {
        fail("bake: " + std::to_string(spec.placements.size()) + " structure placements for " +
             std::to_string(spec.structures.size()) + " structures");
    }
    if (spec.region_placements.size() != spec.regions.size()) {
        fail("bake: " + std::to_string(spec.region_placements.size()) + " region placements for " +
             std::to_string(spec.regions.size()) + " regions");
    }
    if (spec.zone_placements.size() != spec.spawn_zones.size()) {
        fail("bake: " + std::to_string(spec.zone_placements.size()) + " zone placements for " +
             std::to_string(spec.spawn_zones.size()) + " spawn zones");
    }
    if (spec.objective_placements.size() != spec.objectives.size()) {
        fail("bake: " + std::to_string(spec.objective_placements.size()) +
             " objective placements for " + std::to_string(spec.objectives.size()) + " objectives");
    }

    std::uint32_t const width = images[0].width;
    std::uint32_t const height = images[0].height;
    if (width < 2 || height < 2) fail("bake: layer 0 must be at least 2x2 pixels");
    std::size_t const cells = static_cast<std::size_t>(width) * height;
    for (std::size_t i = 0; i < images.size(); ++i) {
        if (images[i].width != width || images[i].height != height) {
            fail("bake: layer " + std::to_string(i) + " dimensions differ from layer 0");
        }
        if (images[i].samples.size() != cells) {
            fail("bake: layer " + std::to_string(i) + " sample count mismatch");
        }
    }
    // Layers past 0 alternate ceiling, ground, ... and bound slabs in pairs, so
    // their count is even (total layer count odd).
    if ((images.size() - 1) % 2 != 0) {
        fail("bake: layers past 0 must come in ceiling/ground pairs (odd total layer count)");
    }
    auto const layer_count = static_cast<std::uint32_t>(images.size());
    std::uint32_t const spawn_layer = spec.spawn_layer.value_or(layer_count - 1);
    std::uint32_t const named_overview_layer = spec.overview_layer.value_or(spawn_layer);
    for (auto const& [name, g] : {std::pair{"spawn_layer", spawn_layer},
                                  std::pair{"overview_layer", named_overview_layer}}) {
        if (g % 2 != 0 || g >= layer_count) {
            fail(std::string("bake: ") + name + " " + std::to_string(g) +
                 " is not a ground layer (an even index below " + std::to_string(layer_count) +
                 ")");
        }
        if (std::string_view(name) == "spawn_layer" && g > 0 && spec.layers[g - 1].bounded) {
            fail("bake: spawn_layer " + std::to_string(g) + " tops a bounded pair");
        }
        if (std::string_view(name) == "overview_layer" && spec.overview_layer &&
            g + 1 < layer_count && spec.layers[g + 1].bounded) {
            fail("bake: overview_layer " + std::to_string(g) + " lies under a bounded pair");
        }
    }

    int const refine = spec.refine;
    if (refine > 1) {
        if (std::fmod(spec.cell_size_mm, static_cast<double>(refine)) != 0.0) {
            fail("bake: cell_size_mm must be a multiple of refine");
        }
    }
    double const cell_mm = spec.cell_size_mm / static_cast<double>(refine);
    MirrorAxes const axes = mirrorAxes(spec.mirror);
    std::uint32_t const mw = axes.x ? 2 * width - 1 : width;
    std::uint32_t const mh = axes.y ? 2 * height - 1 : height;
    std::uint32_t const fw = refinedGridSize(mw, refine);
    std::uint32_t const fh = refinedGridSize(mh, refine);

    GameMap map;
    map.spawn_layer = spawn_layer;
    map.cell_size_m = cell_mm / 1000.0;
    map.width_m = static_cast<double>(fw - 1) * cell_mm / 1000.0;
    map.depth_m = static_cast<double>(fh - 1) * cell_mm / 1000.0;

    std::vector<std::vector<double>> mirrored_mm;
    for (std::size_t li = 0; li < images.size(); ++li) {
        LayerImage const& image = images[li];
        LayerSource const& src = spec.layers[li];

        // Decode the authored layer to millimetres.
        std::vector<double> authored(cells);
        for (std::size_t i = 0; i < cells; ++i) {
            authored[i] = src.z_zero_mm + static_cast<double>(image.samples[i]) * src.z_step_mm;
        }

        // Reflect heights into the final grid (shared seam, so a
        // W-wide image mirrors to 2W-1 samples) before baking normals.
        std::vector<double> heights_mm(static_cast<std::size_t>(mw) * mh);
        for (std::uint32_t fy = 0; fy < mh; ++fy) {
            std::uint32_t const ay = authoredIndex(fy, height, axes.y, axes.y_seam_high);
            for (std::uint32_t fx = 0; fx < mw; ++fx) {
                std::uint32_t const ax = authoredIndex(fx, width, axes.x, axes.x_seam_high);
                std::size_t const a = static_cast<std::size_t>(ay) * width + ax;
                std::size_t const f = static_cast<std::size_t>(fy) * mw + fx;
                heights_mm[f] = authored[a];
            }
        }
        mirrored_mm.push_back(std::move(heights_mm));
    }

    std::vector<std::vector<double>> all_heights_mm;
    for (std::vector<double> const& m : mirrored_mm) {
        all_heights_mm.push_back(refineHeights(m, mw, mh, refine));
    }
    for (std::size_t li = 1; li < all_heights_mm.size(); ++li) {
        restoreLayerOrder(mirrored_mm[li - 1], mirrored_mm[li], mw, mh, refine,
                          all_heights_mm[li - 1], &all_heights_mm[li]);
    }

    for (std::size_t li = 0; li < images.size(); ++li) {
        LayerSource const& src = spec.layers[li];
        std::vector<double> const& heights_mm = all_heights_mm[li];

        auto surface_at = [&](std::int64_t ix, std::int64_t iy) -> std::optional<double> {
            if (ix < 0 || iy < 0 || ix >= fw || iy >= fh) return std::nullopt;
            std::size_t const j = static_cast<std::size_t>(iy) * fw + ix;
            return heights_mm[j];
        };

        MapLayer layer;
        layer.grid_width = fw;
        layer.grid_height = fh;
        layer.heights_m.resize(heights_mm.size());
        layer.normals_xyz_m.resize(heights_mm.size() * 3);
        layer.style = src.style;
        layer.pair_bounded = src.bounded;
        if (src.bounded && (li % 2 == 0 || li + 1 >= images.size())) {
            fail("bake: layer " + std::to_string(li) +
                 " is bounded but is not a ceiling layer with a ground layer above it");
        }
        for (std::uint32_t fy = 0; fy < fh; ++fy) {
            for (std::uint32_t fx = 0; fx < fw; ++fx) {
                std::size_t const idx = static_cast<std::size_t>(fy) * fw + fx;
                std::int64_t const sx = fx;
                std::int64_t const sy = fy;

                // Surface: up-facing central-difference normal.
                layer.heights_m[idx] = static_cast<float>(heights_mm[idx] / 1000.0);
                double const hc = heights_mm[idx];
                double const dhdx =
                    slopeAxis(surface_at(sx - 1, sy), surface_at(sx + 1, sy), hc, cell_mm);
                double const dhdy =
                    slopeAxis(surface_at(sx, sy - 1), surface_at(sx, sy + 1), hc, cell_mm);
                double const nx = -dhdx;
                double const ny = -dhdy;
                double const len = std::sqrt(nx * nx + ny * ny + 1.0);
                layer.normals_xyz_m[idx * 3 + 0] = static_cast<float>(nx / len);
                layer.normals_xyz_m[idx * 3 + 1] = static_cast<float>(ny / len);
                layer.normals_xyz_m[idx * 3 + 2] = static_cast<float>(1.0 / len);
            }
        }
        map.layers.push_back(std::move(layer));
    }
    if (spec.overview_layer) {
        map.overview_layer = *spec.overview_layer;
    } else {
        std::uint32_t const g = foldedGroundLayer(map, spawn_layer);
        if (g + 1 < layer_count && spec.layers[g + 1].bounded) {
            fail("bake: overview_layer " + std::to_string(g) +
                 " (the spawn layer) lies under a bounded pair; name an overview_layer");
        }
        map.overview_layer = g;
    }

    map.region_points = spec.region_points;
    map.regions = placeRegions(spec, axes, &map.region_points, warnings);
    validateRegions(map, warnings);
    for (std::size_t li = 1; li < map.layers.size(); li += 2) {
        if (!map.layers[li].pair_bounded) continue;
        bool has_footprint = false;
        for (Region const& r : map.regions) {
            has_footprint =
                has_footprint || (r.sign == RegionSign::k_solid &&
                                  r.extent == RegionExtent::k_layer_gap && r.base_layer == li);
        }
        if (!has_footprint) {
            fail("bake: layer " + std::to_string(li) +
                 " is bounded but no solid layer_gap region has base_layer " + std::to_string(li));
        }
    }
    buildRegionIndex(&map);
    std::vector<CarveHost> carve_hosts;
    map.structures = placeStructures(map, spec, axes, warnings, &carve_hosts);
    placeFeatures(map, spec, axes, &map.structures, &map.features);
    markJoinedPipeEnds(&map.structures);
    if (!carve_hosts.empty()) {
        appendCarveRegions(&map, spec, axes, carve_hosts);
        validateRegions(map, warnings);
        buildRegionIndex(&map);
    }
    validateLayerOrder(map);
    rebakeNormalsAroundCuts(&map, all_heights_mm, cell_mm);
    map.zones = spec.zones;
    map.spawn_zones = placeSpawnZones(spec, axes, &map.region_points);
    map.objectives = spec.objectives;
    for (std::size_t i = 0; i < map.objectives.size(); ++i) {
        if (!spec.objective_placements[i].ground_relative) continue;
        MapObjective& o = map.objectives[i];
        o.z_mm += topSurfaceHeight(map, o.x_mm * mm, o.y_mm * mm).numerical_value_in(mm);
    }
    validateZones(map);
    validateSpawnZones(map);
    resolveOutlineSpawnZones(&map, spec.placements);
    map.signs = spec.signs;
    validateSigns(map);
    map.terrain_paints = spec.terrain_paints;
    validateTerrainPaints(map);
    map.callouts = spec.callouts;
    validateCallouts(map);
    map.play_bounds = spec.play_bounds;
    map.bounds_style = spec.bounds_style;
    map.structure_style = spec.structure_style;
    validatePlayBounds(map);
    map.flag_modes = spec.flag_modes;
    validateFlagModes(map);
    validateFlagZones(map, spec);
    map = transformMapOrientation(std::move(map), spec.flip_x, spec.rotate_quarter_turns);

    if (spec.skybox.has_value()) {
        double const yaw_deg = spec.skybox->yaw_deg + 90.0 * spec.rotate_quarter_turns;
        if (skybox_image.has_value()) {
            map.skybox = bakeSkybox(*skybox_image, spec.skybox->face_size, yaw_deg);
        }
        map.skybox.stars = static_cast<float>(spec.skybox->stars);
        if (spec.skybox->sun.has_value()) {
            SkySunSource const& sun = *spec.skybox->sun;
            map.skybox.sun =
                SkySun{orientedAzimuthRad(sun.azimuth_deg * k_deg_to_rad, spec.flip_x,
                                          spec.rotate_quarter_turns),
                       sun.elevation_deg * k_deg_to_rad,
                       sun.diameter_deg * k_deg_to_rad,
                       {static_cast<float>(sun.color[0]), static_cast<float>(sun.color[1]),
                        static_cast<float>(sun.color[2])},
                       static_cast<float>(sun.intensity),
                       static_cast<float>(sun.ambient)};
        }
    }

    return map;
}

GameMap compileMap(std::string const& manifest_path, std::optional<int> refine_override) {
    std::ifstream in(manifest_path, std::ios::binary);
    if (!in) fail("cannot open manifest \"" + manifest_path + "\"");
    std::stringstream buffer;
    buffer << in.rdbuf();

    ManifestSpec spec = parseManifest(buffer.str());
    if (refine_override.has_value()) {
        if (*refine_override < 1 || *refine_override > k_max_refine)
            fail("refine override must be an integer in [1, 16]");
        spec.refine = *refine_override;
    }

    std::filesystem::path const base = std::filesystem::path(manifest_path).parent_path();
    std::vector<LayerImage> images;
    images.reserve(spec.layers.size());
    for (std::size_t li = 0; li < spec.layers.size(); ++li) {
        LayerSource const& src = spec.layers[li];
        std::filesystem::path hpath = src.heightmap_path;
        if (hpath.is_relative()) hpath = base / hpath;
        images.push_back(loadHeightmapPng(hpath.string()));
    }

    std::optional<SkyboxImage> skybox_image;
    if (spec.skybox.has_value() && !spec.skybox->equirect_path.empty()) {
        std::filesystem::path spath = spec.skybox->equirect_path;
        if (spath.is_relative()) spath = base / spath;
        skybox_image = loadSkyboxImage(spath.string());
    }

    return bakeMap(spec, images, skybox_image);
}

void writeHeightmapPng(std::string const& path, LayerImage const& image) {
    if (image.samples.size() != static_cast<std::size_t>(image.width) * image.height) {
        fail("writeHeightmapPng: sample count does not match dimensions");
    }
    // Filtered scanlines, rows written north-to-south (image top row last) so
    // loadHeightmapPng's flip-on-load reproduces the sample order exactly.
    std::vector<unsigned char> raw;
    raw.reserve(static_cast<std::size_t>(image.height) *
                (1 + static_cast<std::size_t>(image.width) * 2));
    for (std::uint32_t row = 0; row < image.height; ++row) {
        std::uint32_t const src = image.height - 1 - row;
        raw.push_back(0);  // filter type: none
        for (std::uint32_t x = 0; x < image.width; ++x) {
            std::uint16_t const s = image.samples[static_cast<std::size_t>(src) * image.width + x];
            raw.push_back(static_cast<unsigned char>((s >> 8) & 0xFF));  // PNG is big-endian
            raw.push_back(static_cast<unsigned char>(s & 0xFF));
        }
    }

    std::vector<unsigned char> out = {137, 80, 78, 71, 13, 10, 26, 10};
    std::vector<unsigned char> ihdr;
    putBE32(ihdr, image.width);
    putBE32(ihdr, image.height);
    ihdr.push_back(16);  // bit depth
    ihdr.push_back(0);   // color type: grayscale
    ihdr.push_back(0);   // compression
    ihdr.push_back(0);   // filter
    ihdr.push_back(0);   // interlace
    writeChunk(out, "IHDR", ihdr);
    writeChunk(out, "IDAT", zlibStore(raw));
    writeChunk(out, "IEND", {});

    std::ofstream file(path, std::ios::binary);
    if (!file) fail("cannot write PNG \"" + path + "\"");
    file.write(reinterpret_cast<char const*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (!file) fail("write error for PNG \"" + path + "\"");
}

QuantizedLayer quantizeLayer(MapLayer const& layer) {
    double min_mm = std::numeric_limits<double>::infinity();
    double max_mm = -std::numeric_limits<double>::infinity();
    for (float h : layer.heights_m) {
        double const mm = static_cast<double>(h) * 1000.0;
        min_mm = std::min(min_mm, mm);
        max_mm = std::max(max_mm, mm);
    }
    if (layer.heights_m.empty()) {
        min_mm = 0.0;
        max_mm = 0.0;
    }

    double const base = std::floor(min_mm);
    double const levels = 65535.0;
    double const z_step = std::max(1.0, std::ceil((max_mm - base) / levels));

    QuantizedLayer q;
    q.z_step_mm = z_step;
    q.z_zero_mm = base;
    q.image.width = layer.grid_width;
    q.image.height = layer.grid_height;
    q.image.samples.resize(layer.heights_m.size());
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
        float const h = layer.heights_m[i];
        long long const level = std::llround((static_cast<double>(h) * 1000.0 - base) / z_step);
        q.image.samples[i] = static_cast<std::uint16_t>(std::clamp<long long>(level, 0, 65535));
    }
    return q;
}

namespace {

/// \brief A length in millimetres as JSON: an integer when the value is a whole number that an
///   int64 holds exactly, else the double itself, so the text re-parses to the same value.
json millimetresJson(double mm) {
    constexpr double k_exact_int64_limit = 9007199254740992.0;
    if (std::trunc(mm) == mm && std::abs(mm) <= k_exact_int64_limit) {
        return static_cast<std::int64_t>(mm);
    }
    return mm;
}

}  // namespace

std::string serializeManifest(ManifestSpec const& spec) {
    json doc;
    if (!spec.name.empty()) doc["name"] = spec.name;
    doc["cell_size_mm"] = static_cast<std::int64_t>(std::llround(spec.cell_size_mm));
    if (spec.refine != 1) doc["refine"] = spec.refine;
    if (spec.mirror != MirrorMode::k_none) doc["mirror"] = mirrorName(spec.mirror);

    json layers = json::array();
    for (LayerSource const& l : spec.layers) {
        json lj;
        lj["heightmap"] = l.heightmap_path;
        lj["z_zero_mm"] = millimetresJson(l.z_zero_mm);
        lj["z_step_mm"] = millimetresJson(l.z_step_mm);
        if (l.bounded) lj["bounded"] = true;
        layerStyleToJson(l.style, &lj);
        layers.push_back(lj);
    }
    doc["layers"] = layers;

    if (!spec.structures.empty()) {
        json structures = json::array();
        for (std::size_t i = 0; i < spec.structures.size(); ++i) {
            structures.push_back(structureToJson(spec.structures[i], spec.placements[i]));
        }
        doc["structures"] = structures;
    }

    if (!spec.regions.empty()) {
        json regions = json::array();
        for (std::size_t i = 0; i < spec.regions.size(); ++i) {
            RegionPlacement const placement =
                i < spec.region_placements.size() ? spec.region_placements[i] : RegionPlacement{};
            regions.push_back(regionToJson(spec.regions[i], spec.region_points, placement));
        }
        doc["regions"] = regions;
    }

    if (!spec.zones.empty()) {
        json zones = json::array();
        for (MapZone const& z : spec.zones) zones.push_back(zoneToJson(z, spec.region_points));
        doc["zones"] = zones;
    }

    if (!spec.spawn_zones.empty()) {
        json zones = json::array();
        for (std::size_t i = 0; i < spec.spawn_zones.size(); ++i) {
            ZonePlacement const placement =
                i < spec.zone_placements.size() ? spec.zone_placements[i] : ZonePlacement{};
            zones.push_back(spawnZoneToJson(spec.spawn_zones[i], spec.region_points, placement));
        }
        doc["spawn_zones"] = zones;
    }

    if (!spec.objectives.empty()) {
        json objectives = json::array();
        for (MapObjective const& o : spec.objectives) objectives.push_back(objectiveToJson(o));
        doc["objectives"] = objectives;
    }

    if (spec.flag_modes.one_flag || spec.flag_modes.two_flag) {
        json modes = json::array();
        if (spec.flag_modes.one_flag) modes.push_back("one_flag");
        if (spec.flag_modes.two_flag) modes.push_back("two_flag");
        doc["modes"] = modes;
    }
    if (spec.spawn_layer) doc["spawn_layer"] = *spec.spawn_layer;
    if (spec.overview_layer) doc["overview_layer"] = *spec.overview_layer;

    if (!spec.signs.empty()) {
        json signs = json::array();
        for (MapSign const& sign : spec.signs) signs.push_back(signToJson(sign));
        doc["signs"] = signs;
    }

    if (!spec.terrain_paints.empty()) {
        json paints = json::array();
        for (TerrainPaint const& paint : spec.terrain_paints)
            paints.push_back(terrainPaintToJson(paint));
        doc["terrain_paints"] = paints;
    }

    if (!spec.callouts.empty()) {
        json callouts = json::array();
        for (MapCallout const& callout : spec.callouts) callouts.push_back(calloutToJson(callout));
        doc["callouts"] = callouts;
    }

    if (!spec.features.empty()) {
        json features = json::array();
        for (FeatureSource const& feature : spec.features)
            features.push_back(featureToJson(feature));
        doc["features"] = features;
    }

    if (spec.skybox.has_value()) {
        json sb = json::object();
        if (!spec.skybox->equirect_path.empty()) {
            sb["equirect"] = spec.skybox->equirect_path;
            sb["face_size"] = static_cast<std::int64_t>(spec.skybox->face_size);
            if (spec.skybox->yaw_deg != 0.0) sb["yaw_deg"] = spec.skybox->yaw_deg;
        }
        if (spec.skybox->stars == 0.0) {
            sb["stars"] = false;
        } else if (spec.skybox->stars != 1.0) {
            sb["stars"] = spec.skybox->stars;
        }
        if (spec.skybox->sun.has_value()) {
            json sun = json::object();
            sun["azimuth_deg"] = spec.skybox->sun->azimuth_deg;
            sun["elevation_deg"] = spec.skybox->sun->elevation_deg;
            if (spec.skybox->sun->diameter_deg != k_default_sun_diameter_deg) {
                sun["diameter_deg"] = spec.skybox->sun->diameter_deg;
            }
            if (spec.skybox->sun->color != SkySunSource{}.color) {
                sun["color"] = spec.skybox->sun->color;
            }
            if (spec.skybox->sun->intensity != 1.0) sun["intensity"] = spec.skybox->sun->intensity;
            if (spec.skybox->sun->ambient != 1.0) sun["ambient"] = spec.skybox->sun->ambient;
            sb["sun"] = sun;
        }
        doc["skybox"] = sb;
    }
    if (spec.flip_x) doc["flip_x"] = true;
    if (spec.rotate_quarter_turns != 0) doc["rotate_quarter_turns"] = spec.rotate_quarter_turns;
    if (std::optional<json> const pb = playBoundsToJson(spec.play_bounds, spec.bounds_style);
        pb.has_value()) {
        doc["play_bounds"] = *pb;
    }
    structureStyleToJson(spec.structure_style, &doc);
    return doc.dump(2);
}

void exportMap(GameMap const& map, std::string const& out_dir, std::string const& name) {
    std::filesystem::create_directories(out_dir);
    ManifestSpec spec;
    spec.name = name;
    spec.cell_size_mm = map.cell_size_m * 1000.0;
    spec.mirror = MirrorMode::k_none;
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        QuantizedLayer const q = quantizeLayer(layer);
        std::string const png = name + "_layer" + std::to_string(li) + ".png";
        writeHeightmapPng((std::filesystem::path(out_dir) / png).string(), q.image);
        LayerSource src;
        src.heightmap_path = png;
        src.z_zero_mm = q.z_zero_mm;
        src.z_step_mm = q.z_step_mm;
        src.style = layer.style;
        src.bounded = layer.pair_bounded;

        spec.layers.push_back(src);
    }
    spec.structure_style = map.structure_style;
    std::vector<bool> in_run(map.structures.size(), false);
    for (MapFeature const& f : map.features) {
        FeatureSource feature;
        feature.look = f.look;
        feature.seed = f.seed;
        feature.mirror = false;
        for (std::uint32_t k = 0; k < f.structure_count; ++k) {
            std::size_t const i = f.first_structure + k;
            in_run[i] = true;
            StructurePrimitive block = map.structures[i];
            block.surface = StructureSurface::k_structured;
            feature.blocks.push_back(block);
            feature.block_placements.push_back(exportedPlacement(block.style, map.structure_style));
        }
        spec.features.push_back(feature);
    }
    for (std::size_t i = 0; i < map.structures.size(); ++i) {
        if (in_run[i]) continue;
        spec.structures.push_back(map.structures[i]);
        spec.placements.push_back(exportedPlacement(map.structures[i].style, map.structure_style));
    }
    spec.regions = map.regions;
    spec.region_placements.assign(map.regions.size(), RegionPlacement{});
    spec.zones = map.zones;
    spec.spawn_zones = map.spawn_zones;
    spec.zone_placements.assign(map.spawn_zones.size(), ZonePlacement{});
    spec.objectives = map.objectives;
    spec.flag_modes = map.flag_modes;
    spec.spawn_layer = map.spawn_layer;
    spec.overview_layer = map.overview_layer;
    spec.signs = map.signs;
    spec.terrain_paints = map.terrain_paints;
    spec.callouts = map.callouts;
    spec.region_points = map.region_points;
    spec.play_bounds = map.play_bounds;
    spec.bounds_style = map.bounds_style;

    std::ofstream file((std::filesystem::path(out_dir) / (name + ".json")).string(),
                       std::ios::binary);
    if (!file) fail("cannot write manifest for \"" + name + "\"");
    file << serializeManifest(spec) << "\n";
    if (!file) fail("write error for manifest \"" + name + "\"");
}

}  // namespace unbound
