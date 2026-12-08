/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Scratch-directory generator for manually verifying the skybox bake/render
// path without any real Tribes 2 or
// Poly Haven asset: writes a tiny flat 16-bit heightmap PNG, the labelled
// equirect from equirect_fixture.hpp, and a manifest referencing both, all
// to the directory named by argv[1]. Never writes under maps/<name>_source/
// and is never invoked by the Bazel graph -- run it, then map_compile, then
// scene_viewer, as printed below.
//
// Usage: gen_skybox_probe <out_dir>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "src/unbound/testing/equirect_fixture.hpp"
#include "src/unbound/world/map_catalog.hpp"

namespace {

std::uint32_t crc32Of(unsigned char const* data, std::size_t len) {
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        c ^= data[i];
        for (int k = 0; k < 8; ++k) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
    }
    return c ^ 0xFFFFFFFFu;
}

std::uint32_t adler32Of(std::vector<unsigned char> const& data) {
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (unsigned char byte : data) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    return (b << 16) | a;
}

void putBe32(std::vector<unsigned char>* out, std::uint32_t value) {
    out->push_back(static_cast<unsigned char>(value >> 24));
    out->push_back(static_cast<unsigned char>(value >> 16));
    out->push_back(static_cast<unsigned char>(value >> 8));
    out->push_back(static_cast<unsigned char>(value));
}

void writeChunk(std::vector<unsigned char>* out, char const* type,
                std::vector<unsigned char> const& data) {
    putBe32(out, static_cast<std::uint32_t>(data.size()));
    std::size_t const crc_begin = out->size();
    out->insert(out->end(), type, type + 4);
    out->insert(out->end(), data.begin(), data.end());
    putBe32(out, crc32Of(out->data() + crc_begin, 4 + data.size()));
}

// Uncompressed ("stored") deflate blocks -- no zlib dependency, matching
// map_compile_lib.cpp's/gen_cave.py's own PNG writers.
std::vector<unsigned char> zlibStore(std::vector<unsigned char> const& raw) {
    std::vector<unsigned char> z;
    z.push_back(0x78);
    z.push_back(0x01);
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
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(pos),
                 raw.begin() + static_cast<std::ptrdiff_t>(pos + block));
        pos += block;
    } while (pos < raw.size());
    putBe32(&z, adler32Of(raw));
    return z;
}

bool writePng(std::string const& path, std::uint32_t width, std::uint32_t height, int bit_depth,
              int color_type, std::vector<unsigned char> const& raw_rows) {
    std::vector<unsigned char> out = {137, 80, 78, 71, 13, 10, 26, 10};
    std::vector<unsigned char> ihdr;
    putBe32(&ihdr, width);
    putBe32(&ihdr, height);
    ihdr.push_back(static_cast<unsigned char>(bit_depth));
    ihdr.push_back(static_cast<unsigned char>(color_type));
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    writeChunk(&out, "IHDR", ihdr);
    writeChunk(&out, "IDAT", zlibStore(raw_rows));
    writeChunk(&out, "IEND", {});

    std::ofstream file(path, std::ios::binary);
    if (!file) return false;
    file.write(reinterpret_cast<char const*>(out.data()), static_cast<std::streamsize>(out.size()));
    return static_cast<bool>(file);
}

// 16-bit grayscale, `height_mm_value` at every pixel, rows written north-to-
// south (row 0 written LAST) so map_compile_lib's flip-on-load reproduces a
// flat grid regardless of orientation.
bool writeFlatHeightmap16(std::string const& path, std::uint32_t n, std::uint16_t height_value) {
    std::vector<unsigned char> raw;
    raw.reserve(static_cast<std::size_t>(n) * (1 + static_cast<std::size_t>(n) * 2));
    for (std::uint32_t row = 0; row < n; ++row) {
        raw.push_back(0);
        for (std::uint32_t col = 0; col < n; ++col) {
            raw.push_back(static_cast<unsigned char>((height_value >> 8) & 0xFF));
            raw.push_back(static_cast<unsigned char>(height_value & 0xFF));
        }
    }
    return writePng(path, n, n, 16, 0, raw);
}

// 8-bit RGB, row 0 as authored (equirect_fixture.hpp's own top-of-image =
// zenith convention -- no flip, matching loadSkyboxImage's own no-flip read).
bool writeRgb8(std::string const& path, unbound::testing::EquirectFixture const& f) {
    std::vector<unsigned char> raw;
    raw.reserve(static_cast<std::size_t>(f.height) * (1 + static_cast<std::size_t>(f.width) * 3));
    for (std::uint32_t row = 0; row < f.height; ++row) {
        raw.push_back(0);
        std::size_t const row_begin = static_cast<std::size_t>(row) * f.width * 3;
        raw.insert(raw.end(), f.rgb.begin() + static_cast<std::ptrdiff_t>(row_begin),
                   f.rgb.begin() + static_cast<std::ptrdiff_t>(row_begin + f.width * 3));
    }
    return writePng(path, f.width, f.height, 8, 2, raw);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: gen_skybox_probe <out_dir>\n");
        return 2;
    }
    std::string const out_dir = argv[1];

    constexpr std::uint32_t k_heightmap_n = 4;
    constexpr std::uint16_t k_flat_height_value = 1000;  // z_step_mm 1 -> 1000 mm
    constexpr std::uint32_t k_equirect_width = 1024;
    constexpr std::uint32_t k_equirect_height = 512;
    constexpr std::uint32_t k_skybox_face_size = 256;

    std::string const heightmap_path = out_dir + "/probe_layer0.png";
    std::string const sky_path = out_dir + "/probe_sky.png";
    std::string const manifest_path = out_dir + "/probe_manifest.json";
    std::string const ubdmap_path = out_dir + "/probe" + std::string(unbound::k_map_file_extension);

    if (!writeFlatHeightmap16(heightmap_path, k_heightmap_n, k_flat_height_value)) {
        std::fprintf(stderr, "failed to write %s\n", heightmap_path.c_str());
        return 1;
    }
    unbound::testing::EquirectFixture const sky =
        unbound::testing::buildLabelledEquirectFixture(k_equirect_width, k_equirect_height);
    if (!writeRgb8(sky_path, sky)) {
        std::fprintf(stderr, "failed to write %s\n", sky_path.c_str());
        return 1;
    }

    std::ofstream manifest(manifest_path);
    if (!manifest) {
        std::fprintf(stderr, "failed to write %s\n", manifest_path.c_str());
        return 1;
    }
    manifest << "{\n"
             << "  \"name\": \"skybox_probe\",\n"
             << "  \"cell_size_mm\": 8000,\n"
             << "  \"layers\": [\n"
             << "    { \"heightmap\": \"probe_layer0.png\", \"z_zero_mm\": 0, \"z_step_mm\": 1 }\n"
             << "  ],\n"
             << "  \"skybox\": { \"equirect\": \"probe_sky.png\", \"face_size\": "
             << k_skybox_face_size << ", \"yaw_deg\": 0.0 }\n"
             << "}\n";
    manifest.close();

    std::printf("wrote %s, %s, %s\n\n", heightmap_path.c_str(), sky_path.c_str(),
                manifest_path.c_str());
    std::printf("bake it:\n  bazel run //src/unbound/world:map_compile -- %s %s\n\n",
                manifest_path.c_str(), ubdmap_path.c_str());
    std::printf("view it (needs a real or software Vulkan device):\n");
    for (char const* camera : {"front", "side", "back", "top"}) {
        std::printf(
            "  bazel run //tools/scene_viewer:scene_viewer -- --map %s --camera %s "
            "--spawn ground --out %s/shots\n",
            ubdmap_path.c_str(), camera, out_dir.c_str());
    }
    std::printf(
        "\nEach shot's dominant colour identifies which world direction the "
        "camera is looking along -- compare against equirect_fixture.hpp's "
        "colour key (+X red, +Y green, -X blue, -Y yellow, +Z/zenith white, "
        "-Z/nadir black); the four --camera values orbit the same spawn "
        "point from different sides, so which colour lands in which shot "
        "pins down the skybox's actual face orientation.\n");
    return 0;
}
