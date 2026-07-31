#include "src/fpsz/world/map_compile_lib.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "json.hpp"
#include "stb_image.h"

namespace fpsz {
namespace {

using nlohmann::json;

constexpr double k_pi = 3.14159265358979323846;
constexpr double k_deg_to_rad = k_pi / 180.0;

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

ArcEdge parseEdge(std::string const& text) {
    if (text == "straight") return ArcEdge::k_straight;
    if (text == "rounded") return ArcEdge::k_rounded;
    fail("structure.edge: unknown value \"" + text + "\" (expected straight|rounded)");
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

    if (kind == "box" || kind == "wedge") {
        out.kind = kind == "box" ? StructureKind::k_box : StructureKind::k_wedge;
        double half[3];
        readVec3Mm(requireMember(s, "half_mm", "structure"), "structure.half_mm", half);
        out.half_x_mm = half[0];
        out.half_y_mm = half[1];
        out.half_z_mm = half[2];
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
    } else {
        fail("structure.kind: unknown value \"" + kind + "\" (expected box|wedge|arc)");
    }
    return out;
}

// Which ends of a vertical face an authored cell carries; the mask's 2/3/4
// alphabet decoded, before it becomes WallCell records.
struct WallEnds {
    bool bottom = false;  // mask 2 (WALL_UP): the face rises from this layer
    bool top = false;     // mask 3 (WALL_DOWN): the face arrives at this layer
};

// Central difference along one axis, degrading to a one-sided difference at a
// grid edge or a NO-SURFACE hole neighbour (either side absent). Height inputs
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

// The three primitives are symmetric across their local x-z plane, so a world
// reflection closes over the set as a position + yaw transform (seam at 0).
StructurePrimitive reflectX(StructurePrimitive s) {
    s.center_x_mm = -s.center_x_mm;
    s.yaw_rad = k_pi - s.yaw_rad;
    return s;
}

StructurePrimitive reflectY(StructurePrimitive s) {
    s.center_y_mm = -s.center_y_mm;
    s.yaw_rad = -s.yaw_rad;
    return s;
}

// Resolve ground_relative z against the (already mirror-expanded) terrain, then
// emit each structure plus its reflected copies across the active seams.
std::vector<StructurePrimitive> placeStructures(GameMap const& map, ManifestSpec const& spec,
                                                MirrorAxes const& axes) {
    constexpr double k_seam_eps_mm = 1.0;
    std::vector<StructurePrimitive> out;
    for (std::size_t i = 0; i < spec.structures.size(); ++i) {
        StructurePrimitive s = spec.structures[i];
        StructurePlacement const& placement = spec.placements[i];
        if (placement.ground_relative) {
            s.center_z_mm += sampleGround(map, s.center_x_mm * mm, s.center_y_mm * mm)
                                 .height_mm.numerical_value_in(mm);
        }
        out.push_back(s);
        if (!placement.mirror) continue;

        bool const on_x_seam = std::abs(s.center_x_mm) < k_seam_eps_mm;
        bool const on_y_seam = std::abs(s.center_y_mm) < k_seam_eps_mm;
        if ((axes.x && on_x_seam) || (axes.y && on_y_seam)) {
            std::cerr << "map_compile: warning: structure " << i
                      << " lies on a mirror seam; its reflected copy coincides with it "
                         "(set \"mirror\": false to suppress)\n";
        }
        if (axes.x) out.push_back(reflectX(s));
        if (axes.y) out.push_back(reflectY(s));
        if (axes.x && axes.y) out.push_back(reflectY(reflectX(s)));
    }
    return out;
}

// Wall records ---------------------------------------------------------------

// A baked wall normal must be horizontal: the sim's plane solve and its
// cell-boundary offset (physics/layer_contact.cpp) both treat a face as
// vertical. WallCell stores a full 3-component normal so a tilted face costs no
// format change, but baking one before that solve is generalized would silently
// flatten it, so it is rejected here instead.
constexpr double k_wall_normal_max_nz = 1e-6;

// Turns each mirror-expanded wall END pair into a self-contained WallCell on the
// layer holding its lower end: the record spans that layer's height up to the
// paired layer's, and faces the opening it lines. Records land sorted by cell,
// which is what findWallCell's binary search needs.
void bakeWallRecords(std::vector<std::vector<WallEnds>> const& ends, std::uint32_t fw,
                     std::uint32_t fh, GameMap* map) {
    auto const at = [&](std::size_t i) {
        return "(" + std::to_string(i % fw) + ", " + std::to_string(i / fw) + ")";
    };

    for (std::size_t li = 0; li + 1 < map->layers.size(); ++li) {
        MapLayer& layer = map->layers[li];
        MapLayer const& above = map->layers[li + 1];
        for (std::size_t idx = 0; idx < ends[li].size(); ++idx) {
            if (!ends[li][idx].bottom) continue;

            // Outward normal into the opening: the summed direction to
            // neighbouring hole cells, z-invariant along the wall.
            std::int64_t const sx = static_cast<std::int64_t>(idx % fw);
            std::int64_t const sy = static_cast<std::int64_t>(idx / fw);
            double wx = 0.0;
            double wy = 0.0;
            for (std::int64_t dy = -1; dy <= 1; ++dy) {
                for (std::int64_t dx = -1; dx <= 1; ++dx) {
                    std::int64_t const nx_i = sx + dx;
                    std::int64_t const ny_i = sy + dy;
                    if ((dx == 0 && dy == 0) || nx_i < 0 || ny_i < 0 || nx_i >= fw || ny_i >= fh) {
                        continue;
                    }
                    if (layer.kinds[static_cast<std::size_t>(ny_i) * fw + nx_i] !=
                        CellKind::k_hole) {
                        continue;
                    }
                    double const inv = 1.0 / std::sqrt(static_cast<double>(dx * dx + dy * dy));
                    wx += static_cast<double>(dx) * inv;
                    wy += static_cast<double>(dy) * inv;
                }
            }
            double const wlen = std::sqrt(wx * wx + wy * wy);
            if (wlen <= 1e-9) {
                fail("bake: wall face on layer " + std::to_string(li) +
                     " has no adjacent opening to face at pixel " + at(idx));
            }

            WallCell wall;
            wall.cell = static_cast<std::uint32_t>(idx);
            wall.bottom_m = layer.heights_m[idx];
            wall.top_m = above.heights_m[idx];
            wall.normal_x = static_cast<float>(wx / wlen);
            wall.normal_y = static_cast<float>(wy / wlen);
            wall.normal_z = 0.0f;
            if (!std::isfinite(wall.bottom_m) || !std::isfinite(wall.top_m) ||
                wall.top_m <= wall.bottom_m) {
                fail("bake: wall face on layer " + std::to_string(li) + " does not rise to layer " +
                     std::to_string(li + 1) + " at pixel " + at(idx));
            }
            layer.walls.push_back(wall);
        }
    }
}

// The invariants every consumer of a WallCell is allowed to assume: sorted by
// cell, a unit normal, and that normal horizontal.
void validateWallRecords(GameMap const& map) {
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        std::vector<WallCell> const& walls = map.layers[li].walls;
        for (std::size_t i = 0; i < walls.size(); ++i) {
            WallCell const& w = walls[i];
            std::string const where = "layer " + std::to_string(li) + " wall " + std::to_string(i);
            if (i > 0 && walls[i - 1].cell >= w.cell) fail("bake: " + where + " is out of order");
            double const nx = w.normal_x;
            double const ny = w.normal_y;
            double const nz = w.normal_z;
            if (std::abs(std::sqrt(nx * nx + ny * ny + nz * nz) - 1.0) > 1e-5) {
                fail("bake: " + where + " has a non-unit normal");
            }
            if (std::abs(nz) > k_wall_normal_max_nz) {
                fail("bake: " + where + " is not vertical");
            }
        }
    }
}

// Layers stack bottom-up, and the sim reads that off heights alone: a column's
// support is the highest face at or below the body and its ceiling the lowest at
// or above. Two layers may TOUCH -- that is how a cavern closes, and how
// cave.fpsmap's ceiling meets its floor -- but a layer authored BELOW the one
// beneath it inverts the pair, handing the sim a "ground" under the floor with
// an up normal that resolves a body downward into it. Nothing downstream can
// detect that from a face, so it fails here, the way validateWallRecords makes
// the verticality assumption fail at the seam rather than rot.
//
// Slack absorbs the float round-trip of two layers decoded from different
// integer-mm affines onto the same height; a real crossing is orders of
// magnitude deeper.
constexpr double k_layer_cross_slack_m = 1e-4;

void validateLayerOrder(GameMap const& map) {
    for (std::size_t li = 1; li < map.layers.size(); ++li) {
        MapLayer const& below = map.layers[li - 1];
        MapLayer const& layer = map.layers[li];
        if (layer.grid_width != below.grid_width) continue;  // dimensions fail earlier
        for (std::size_t i = 0; i < layer.heights_m.size() && i < below.heights_m.size(); ++i) {
            float const lower = below.heights_m[i];
            float const upper = layer.heights_m[i];
            if (!std::isfinite(lower) || !std::isfinite(upper)) continue;  // a hole is no face
            if (upper >= lower - k_layer_cross_slack_m) continue;
            fail("bake: layer " + std::to_string(li) + " dips below layer " +
                 std::to_string(li - 1) + " at pixel (" + std::to_string(i % layer.grid_width) +
                 ", " + std::to_string(i / layer.grid_width) + "): " + std::to_string(upper) +
                 " m under " + std::to_string(lower) + " m");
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

// The 2/3/4 kind-mask alphabet reconstructed for one layer, or empty when that
// layer carries no wall end at all.
std::vector<std::uint8_t> wallEndMask(GameMap const& map, std::size_t li) {
    MapLayer const& layer = map.layers[li];
    std::size_t const cells = static_cast<std::size_t>(layer.grid_width) * layer.grid_height;
    std::vector<std::uint8_t> mask(cells, 0);
    bool any = false;
    for (WallCell const& w : layer.walls) {
        if (w.cell >= cells) continue;
        mask[w.cell] = 2;
        any = true;
    }
    if (li > 0) {
        for (WallCell const& w : map.layers[li - 1].walls) {
            if (w.cell >= cells) continue;
            mask[w.cell] = mask[w.cell] == 2 ? 4 : 3;
            any = true;
        }
    }
    if (!any) return {};
    return mask;
}

// 8-bit grayscale PNG -- the inverse of loadKindMaskPng, row order matching
// writeHeightmapPng's.
void writeKindMaskPng(std::string const& path, std::uint32_t width, std::uint32_t height,
                      std::vector<std::uint8_t> const& mask) {
    std::vector<unsigned char> raw;
    raw.reserve(static_cast<std::size_t>(height) * (1 + width));
    for (std::uint32_t row = 0; row < height; ++row) {
        std::uint32_t const src = height - 1 - row;
        raw.push_back(0);  // filter type: none
        for (std::uint32_t x = 0; x < width; ++x) {
            raw.push_back(mask[static_cast<std::size_t>(src) * width + x]);
        }
    }

    std::vector<unsigned char> out = {137, 80, 78, 71, 13, 10, 26, 10};
    std::vector<unsigned char> ihdr;
    putBE32(ihdr, width);
    putBE32(ihdr, height);
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(0);  // color type: grayscale
    ihdr.push_back(0);  // compression
    ihdr.push_back(0);  // filter
    ihdr.push_back(0);  // interlace
    writeChunk(out, "IHDR", ihdr);
    writeChunk(out, "IDAT", zlibStore(raw));
    writeChunk(out, "IEND", {});

    std::ofstream file(path, std::ios::binary);
    if (!file) fail("cannot write PNG \"" + path + "\"");
    file.write(reinterpret_cast<char const*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (!file) fail("write error for PNG \"" + path + "\"");
}

json structureToJson(StructurePrimitive const& s, StructurePlacement const& placement) {
    json j;
    j["center_mm"] = {s.center_x_mm, s.center_y_mm, s.center_z_mm};
    if (s.yaw_rad != 0.0) j["yaw_deg"] = s.yaw_rad / k_deg_to_rad;
    switch (s.kind) {
        case StructureKind::k_box:
        case StructureKind::k_wedge:
            j["kind"] = s.kind == StructureKind::k_box ? "box" : "wedge";
            j["half_mm"] = {s.half_x_mm, s.half_y_mm, s.half_z_mm};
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
            break;
    }
    if (placement.ground_relative) j["ground_relative"] = true;
    if (!placement.mirror) j["mirror"] = false;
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
        src.kind_mask_path = optString(l, "kind_mask", "", "layer.kind_mask");
        src.z_zero_mm = static_cast<double>(
            readInteger(requireMember(l, "z_zero_mm", "layer"), "layer.z_zero_mm"));
        src.z_step_mm = static_cast<double>(
            readInteger(requireMember(l, "z_step_mm", "layer"), "layer.z_step_mm"));
        if (src.z_step_mm <= 0.0) fail("layer.z_step_mm must be > 0");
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
    // PNG row 0 is the image top; flip so buffer row 0 is the map's south (-y).
    stbi_set_flip_vertically_on_load(1);
    stbi_us* data = stbi_load_16(path.c_str(), &width, &height, &channels, 1);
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

std::vector<std::uint8_t> loadKindMaskPng(std::string const& path, std::uint32_t width,
                                          std::uint32_t height) {
    if (!std::filesystem::exists(path)) fail("kind mask \"" + path + "\" does not exist");
    if (stbi_is_16_bit(path.c_str()) != 0) {
        fail("kind mask \"" + path + "\" must be an 8-bit grayscale PNG");
    }
    int w = 0;
    int h = 0;
    int channels = 0;
    stbi_set_flip_vertically_on_load(1);
    stbi_uc* data = stbi_load(path.c_str(), &w, &h, &channels, 1);
    if (data == nullptr) {
        fail("failed to load kind mask \"" + path + "\": " + stbi_failure_reason());
    }
    if (static_cast<std::uint32_t>(w) != width || static_cast<std::uint32_t>(h) != height) {
        stbi_image_free(data);
        fail("kind mask \"" + path + "\" dimensions differ from its height layer");
    }
    std::vector<std::uint8_t> kinds(static_cast<std::size_t>(w) * h);
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        if (data[i] > 4) {
            stbi_image_free(data);
            fail("kind mask \"" + path + "\" has invalid value " + std::to_string(data[i]) +
                 " (expected 0 surface, 1 hole, 2 wall-up, 3 wall-down, 4 wall-both)");
        }
        kinds[i] = data[i];
    }
    stbi_image_free(data);
    return kinds;
}

GameMap bakeMap(ManifestSpec const& spec, std::vector<LayerImage> const& images,
                std::vector<std::vector<std::uint8_t>> const& kind_masks) {
    if (images.size() != spec.layers.size()) fail("bake: image count does not match layer count");
    if (images.empty()) fail("bake: no layers");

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

    auto const pixel = [&](std::size_t i) {
        return "(" + std::to_string(i % width) + ", " + std::to_string(i / width) + ")";
    };

    // Per-cell kind (surface or hole) and wall ENDS on the AUTHORED grid. A hole
    // comes from the height sentinel (pixel 0 on layers past 0) or mask value 1;
    // mask values 2/3/4 place the lower end, upper end, or both ends of a
    // vertical face at an otherwise ordinary surface cell.
    std::vector<std::vector<CellKind>> kinds(images.size());
    std::vector<std::vector<WallEnds>> ends(images.size());
    for (std::size_t li = 0; li < images.size(); ++li) {
        bool const holes_allowed = li > 0;
        bool const has_mask = li < kind_masks.size() && !kind_masks[li].empty();
        if (has_mask && kind_masks[li].size() != cells) {
            fail("bake: kind mask " + std::to_string(li) + " sample count mismatch");
        }
        kinds[li].resize(cells);
        ends[li].assign(cells, WallEnds{});
        for (std::size_t i = 0; i < cells; ++i) {
            std::uint8_t const m = has_mask ? kind_masks[li][i] : 0;
            bool const px_hole = holes_allowed && images[li].samples[i] == 0;
            ends[li][i] = WallEnds{m == 2 || m == 4, m == 3 || m == 4};
            if (ends[li][i].bottom || ends[li][i].top) {
                // A wall rides on a solid rim cell, so it needs that cell's own
                // height; a NO-SURFACE sentinel there is an authoring error.
                if (px_hole) {
                    fail("bake: wall face on layer " + std::to_string(li) +
                         " has the NO-SURFACE height sentinel at pixel " + pixel(i));
                }
                kinds[li][i] = CellKind::k_surface;
            } else {
                kinds[li][i] = (m == 1 || px_hole) ? CellKind::k_hole : CellKind::k_surface;
            }
        }
    }

    // Layer 0 is the terrain: fully defined, never a hole.
    for (std::size_t i = 0; i < cells; ++i) {
        if (kinds[0][i] == CellKind::k_hole) {
            fail("bake: layer 0 must be fully defined (hole at pixel " + pixel(i) + ")");
        }
    }
    // A hole in a slab is a gap in both faces: the ceiling/ground pair carries
    // identical hole masks.
    for (std::size_t c = 1; c + 1 < images.size(); c += 2) {
        for (std::size_t i = 0; i < cells; ++i) {
            if ((kinds[c][i] == CellKind::k_hole) != (kinds[c + 1][i] == CellKind::k_hole)) {
                fail("bake: hole mask mismatch between layers " + std::to_string(c) + " and " +
                     std::to_string(c + 1) + " at pixel " + pixel(i));
            }
        }
    }
    // A wall face connects a column between adjacent layers: WALL_UP on layer n
    // (its lower end) must be paired by WALL_DOWN on layer n+1 (its upper end);
    // mask 4 carries both, so a shaft can stack through a middle layer.
    for (std::size_t i = 0; i < cells; ++i) {
        if (ends.front()[i].top) {
            fail("bake: layer 0 has a WALL_DOWN with no layer below at pixel " + pixel(i));
        }
        if (ends.back()[i].bottom) {
            fail("bake: top layer has a WALL_UP with no layer above at pixel " + pixel(i));
        }
    }
    for (std::size_t c = 0; c + 1 < images.size(); ++c) {
        for (std::size_t i = 0; i < cells; ++i) {
            if (ends[c][i].bottom != ends[c + 1][i].top) {
                fail("bake: wall face not paired between layers " + std::to_string(c) + " and " +
                     std::to_string(c + 1) + " at pixel " + pixel(i));
            }
        }
    }

    double const cell_mm = spec.cell_size_mm;
    MirrorAxes const axes = mirrorAxes(spec.mirror);
    std::uint32_t const fw = axes.x ? 2 * width - 1 : width;
    std::uint32_t const fh = axes.y ? 2 * height - 1 : height;

    GameMap map;
    map.cell_size_m = cell_mm / 1000.0;
    map.width_m = static_cast<double>(fw - 1) * cell_mm / 1000.0;
    map.depth_m = static_cast<double>(fh - 1) * cell_mm / 1000.0;

    std::vector<std::vector<WallEnds>> final_ends(images.size());
    for (std::size_t li = 0; li < images.size(); ++li) {
        LayerImage const& image = images[li];
        LayerSource const& src = spec.layers[li];

        // Decode the authored layer to millimetres (hole -> NaN).
        std::vector<double> authored(cells);
        for (std::size_t i = 0; i < cells; ++i) {
            authored[i] =
                kinds[li][i] == CellKind::k_hole
                    ? std::numeric_limits<double>::quiet_NaN()
                    : src.z_zero_mm + static_cast<double>(image.samples[i]) * src.z_step_mm;
        }

        // Reflect heights, kinds and wall ends into the final grid (shared seam,
        // so a W-wide image mirrors to 2W-1 samples) before baking normals; a
        // wall normal is derived from the FINAL grid, so it mirrors with it.
        std::vector<double> heights_mm(static_cast<std::size_t>(fw) * fh);
        std::vector<CellKind> final_kinds(static_cast<std::size_t>(fw) * fh);
        final_ends[li].assign(static_cast<std::size_t>(fw) * fh, WallEnds{});
        for (std::uint32_t fy = 0; fy < fh; ++fy) {
            std::uint32_t const ay = authoredIndex(fy, height, axes.y, axes.y_seam_high);
            for (std::uint32_t fx = 0; fx < fw; ++fx) {
                std::uint32_t const ax = authoredIndex(fx, width, axes.x, axes.x_seam_high);
                std::size_t const a = static_cast<std::size_t>(ay) * width + ax;
                std::size_t const f = static_cast<std::size_t>(fy) * fw + fx;
                heights_mm[f] = authored[a];
                final_kinds[f] = kinds[li][a];
                final_ends[li][f] = ends[li][a];
            }
        }

        // A surface's height gradient ignores hole neighbours -- they are not
        // part of the horizontal surface. A rim cell is: it has a real top.
        auto surface_at = [&](std::int64_t ix, std::int64_t iy) -> std::optional<double> {
            if (ix < 0 || iy < 0 || ix >= fw || iy >= fh) return std::nullopt;
            std::size_t const j = static_cast<std::size_t>(iy) * fw + ix;
            if (final_kinds[j] != CellKind::k_surface) return std::nullopt;
            return heights_mm[j];
        };

        MapLayer layer;
        layer.grid_width = fw;
        layer.grid_height = fh;
        layer.heights_m.resize(heights_mm.size());
        layer.normals_xyz_m.resize(heights_mm.size() * 3);
        layer.kinds = final_kinds;
        for (std::uint32_t fy = 0; fy < fh; ++fy) {
            for (std::uint32_t fx = 0; fx < fw; ++fx) {
                std::size_t const idx = static_cast<std::size_t>(fy) * fw + fx;
                std::int64_t const sx = fx;
                std::int64_t const sy = fy;

                if (final_kinds[idx] == CellKind::k_hole) {
                    layer.heights_m[idx] = std::numeric_limits<float>::quiet_NaN();
                    layer.normals_xyz_m[idx * 3 + 0] = 0.0f;
                    layer.normals_xyz_m[idx * 3 + 1] = 0.0f;
                    layer.normals_xyz_m[idx * 3 + 2] = 1.0f;
                    continue;
                }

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

    validateLayerOrder(map);
    bakeWallRecords(final_ends, fw, fh, &map);
    validateWallRecords(map);
    map.structures = placeStructures(map, spec, axes);
    return map;
}

GameMap compileMap(std::string const& manifest_path) {
    std::ifstream in(manifest_path, std::ios::binary);
    if (!in) fail("cannot open manifest \"" + manifest_path + "\"");
    std::stringstream buffer;
    buffer << in.rdbuf();

    ManifestSpec const spec = parseManifest(buffer.str());

    std::filesystem::path const base = std::filesystem::path(manifest_path).parent_path();
    std::vector<LayerImage> images;
    std::vector<std::vector<std::uint8_t>> kind_masks(spec.layers.size());
    images.reserve(spec.layers.size());
    for (std::size_t li = 0; li < spec.layers.size(); ++li) {
        LayerSource const& src = spec.layers[li];
        std::filesystem::path hpath = src.heightmap_path;
        if (hpath.is_relative()) hpath = base / hpath;
        images.push_back(loadHeightmapPng(hpath.string()));
        if (!src.kind_mask_path.empty()) {
            std::filesystem::path mpath = src.kind_mask_path;
            if (mpath.is_relative()) mpath = base / mpath;
            kind_masks[li] = loadKindMaskPng(mpath.string(), images[li].width, images[li].height);
        }
    }
    return bakeMap(spec, images, kind_masks);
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

QuantizedLayer quantizeLayer(MapLayer const& layer, bool reserve_hole_sentinel) {
    double min_mm = std::numeric_limits<double>::infinity();
    double max_mm = -std::numeric_limits<double>::infinity();
    for (float h : layer.heights_m) {
        if (std::isfinite(h)) {
            double const mm = static_cast<double>(h) * 1000.0;
            min_mm = std::min(min_mm, mm);
            max_mm = std::max(max_mm, mm);
        }
    }
    if (!std::isfinite(min_mm)) {  // degenerate: every cell a hole
        min_mm = 0.0;
        max_mm = 0.0;
    }

    std::uint16_t const reserved = reserve_hole_sentinel ? 1 : 0;
    double const base = std::floor(min_mm);
    double const levels = 65535.0 - reserved;
    double const z_step = std::max(1.0, std::ceil((max_mm - base) / levels));

    QuantizedLayer q;
    q.z_step_mm = z_step;
    q.z_zero_mm = base - static_cast<double>(reserved) * z_step;
    q.image.width = layer.grid_width;
    q.image.height = layer.grid_height;
    q.image.samples.resize(layer.heights_m.size());
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) {
        float const h = layer.heights_m[i];
        if (!std::isfinite(h)) {
            q.image.samples[i] = 0;  // NO-SURFACE
            continue;
        }
        double const level = std::llround((static_cast<double>(h) * 1000.0 - base) / z_step);
        long long px = static_cast<long long>(reserved) + static_cast<long long>(level);
        px = std::clamp<long long>(px, reserved, 65535);
        q.image.samples[i] = static_cast<std::uint16_t>(px);
    }
    return q;
}

std::string serializeManifest(ManifestSpec const& spec) {
    json doc;
    if (!spec.name.empty()) doc["name"] = spec.name;
    doc["cell_size_mm"] = static_cast<std::int64_t>(std::llround(spec.cell_size_mm));
    if (spec.mirror != MirrorMode::k_none) doc["mirror"] = mirrorName(spec.mirror);

    json layers = json::array();
    for (LayerSource const& l : spec.layers) {
        json lj;
        lj["heightmap"] = l.heightmap_path;
        if (!l.kind_mask_path.empty()) lj["kind_mask"] = l.kind_mask_path;
        lj["z_zero_mm"] = static_cast<std::int64_t>(std::llround(l.z_zero_mm));
        lj["z_step_mm"] = static_cast<std::int64_t>(std::llround(l.z_step_mm));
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
    return doc.dump(2);
}

void exportMap(GameMap const& map, std::string const& out_dir, std::string const& name) {
    std::filesystem::create_directories(out_dir);
    ManifestSpec spec;
    spec.name = name;
    spec.cell_size_mm = map.cell_size_m * 1000.0;
    spec.mirror = MirrorMode::k_none;
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        QuantizedLayer const q = quantizeLayer(map.layers[li], li > 0);
        std::string const png = name + "_layer" + std::to_string(li) + ".png";
        writeHeightmapPng((std::filesystem::path(out_dir) / png).string(), q.image);
        LayerSource src;
        src.heightmap_path = png;
        src.z_zero_mm = q.z_zero_mm;
        src.z_step_mm = q.z_step_mm;

        // A wall's two ends belong to the two layers it spans, so this layer's
        // mask carries the lower end of its own records and the upper end of the
        // layer below's. Holes need no mask -- the height sentinel carries them.
        std::vector<std::uint8_t> mask = wallEndMask(map, li);
        if (!mask.empty()) {
            src.kind_mask_path = name + "_layer" + std::to_string(li) + "_kind.png";
            writeKindMaskPng((std::filesystem::path(out_dir) / src.kind_mask_path).string(),
                             map.layers[li].grid_width, map.layers[li].grid_height, mask);
        }
        spec.layers.push_back(src);
    }
    spec.structures = map.structures;
    spec.placements.assign(map.structures.size(), StructurePlacement{});

    std::ofstream file((std::filesystem::path(out_dir) / (name + ".json")).string(),
                       std::ios::binary);
    if (!file) fail("cannot write manifest for \"" + name + "\"");
    file << serializeManifest(spec) << "\n";
    if (!file) fail("write error for manifest \"" + name + "\"");
}

}  // namespace fpsz
