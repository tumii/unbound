/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/segment_font.hpp"

#include <array>
#include <cstddef>
#include <string_view>

namespace unbound::render {
namespace {

/// \brief Each segment's stroke in the unit cell, indexed by GlyphSegment.
constexpr std::array<GlyphStroke, static_cast<std::size_t>(GlyphSegment::k_count)> k_segments{{
    {.x0 = 0.0, .y0 = 1.0, .x1 = 0.5, .y1 = 1.0}, {.x0 = 0.5, .y0 = 1.0, .x1 = 1.0, .y1 = 1.0},
    {.x0 = 1.0, .y0 = 1.0, .x1 = 1.0, .y1 = 0.5}, {.x0 = 1.0, .y0 = 0.5, .x1 = 1.0, .y1 = 0.0},
    {.x0 = 0.0, .y0 = 0.0, .x1 = 0.5, .y1 = 0.0}, {.x0 = 0.5, .y0 = 0.0, .x1 = 1.0, .y1 = 0.0},
    {.x0 = 0.0, .y0 = 0.5, .x1 = 0.0, .y1 = 0.0}, {.x0 = 0.0, .y0 = 1.0, .x1 = 0.0, .y1 = 0.5},
    {.x0 = 0.0, .y0 = 0.5, .x1 = 0.5, .y1 = 0.5}, {.x0 = 0.5, .y0 = 0.5, .x1 = 1.0, .y1 = 0.5},
    {.x0 = 0.0, .y0 = 1.0, .x1 = 0.5, .y1 = 0.5}, {.x0 = 0.5, .y0 = 1.0, .x1 = 0.5, .y1 = 0.5},
    {.x0 = 1.0, .y0 = 1.0, .x1 = 0.5, .y1 = 0.5}, {.x0 = 0.0, .y0 = 0.0, .x1 = 0.5, .y1 = 0.5},
    {.x0 = 0.5, .y0 = 0.5, .x1 = 0.5, .y1 = 0.0}, {.x0 = 1.0, .y0 = 0.0, .x1 = 0.5, .y1 = 0.5},
    {.x0 = 1.0, .y0 = 0.0, .x1 = 1.0, .y1 = 0.0}, {.x0 = 0.5, .y0 = 1.0, .x1 = 1.0, .y1 = 0.6},
    {.x0 = 1.0, .y0 = 0.6, .x1 = 1.0, .y1 = 0.4}, {.x0 = 1.0, .y0 = 0.4, .x1 = 0.5, .y1 = 0.0},
}};

/// \brief The segment a glyph-code character names: a/A = a1/a2, b, c, d/D = d1/d2, e, f,
///   g/G = g1/g2, h, i, j, k, l, m, '.' = dp, n = bevel_upper, o = right_mid,
///   p = bevel_lower.
constexpr std::uint32_t segmentBit(char code) {
    constexpr std::string_view k_codes = "aAbcdDefgGhijklm.nop";
    std::size_t const at = k_codes.find(code);
    return at == std::string_view::npos ? 0U : (1U << at);
}

/// \brief The mask a glyph-code string spells.
constexpr std::uint32_t maskOf(std::string_view codes) {
    std::uint32_t mask = 0;
    for (char const c : codes) mask |= segmentBit(c);
    return mask;
}

/// \brief The glyph codes of 0x20..0x60 then 0x7B..0x7E, in order; lowercase letters have no
///   entry of their own and read the uppercase ones.
constexpr std::array<std::string_view, 69> k_glyph_codes{{
    "",            // space
    "bc.",         // !
    "fi",          // "
    "bcdDgGil",    // #
    "aAfgGcdDil",  // $
    "afjkcD",      // %
    "ahjgedDm",    // &
    "i",           // '
    "jm",          // (
    "hk",          // )
    "ghijklmG",    // *
    "gGil",        // +
    "k",           // ,
    "gG",          // -
    ".",           // .
    "jk",          // /
    "aAbcdDefjk",  // 0
    "bcj",         // 1
    "aAbgGedD",    // 2
    "aAbcdDG",     // 3
    "fgGbc",       // 4
    "aAfgGcdD",    // 5
    "aAfgGcdDe",   // 6
    "aAbc",        // 7
    "aAbcdDefgG",  // 8
    "aAbcdDfgG",   // 9
    "i.",          // :
    "ik",          // ;
    "gjm",         // <
    "gGdD",        // =
    "Ghk",         // >
    "aAbGl",       // ?
    "aAbGidDef",   // @
    "aAbcefgG",    // A
    "adefgGnop",   // B
    "aAdDef",      // C
    "adefnop",     // D
    "aAdDefg",     // E
    "aAefg",       // F
    "aAcdDefG",    // G
    "bcefgG",      // H
    "aAdDil",      // I
    "bcdDe",       // J
    "efgjm",       // K
    "dDef",        // L
    "bcefhj",      // M
    "bcefhm",      // N
    "aAbcdDef",    // O
    "aAbefgG",     // P
    "aAbcdDefm",   // Q
    "aAbefgGm",    // R
    "aAhGcdD",     // S
    "aAil",        // T
    "bcdDef",      // U
    "efkj",        // V
    "bcefkm",      // W
    "hjkm",        // X
    "hjl",         // Y
    "aAjkdD",      // Z
    "aild",        // [
    "hm",          // backslash
    "AilD",        // ]
    "km",          // ^
    "dD",          // _
    "h",           // `
    "Agild",       // {
    "il",          // |
    "aGilD",       // }
    "kGj",         // ~
}};

}  // namespace

std::uint32_t glyphMask(char c) {
    auto byte = static_cast<unsigned char>(c);
    if (byte < 0x20U || byte > 0x7EU) return 0;
    if (byte >= 'a' && byte <= 'z') byte = static_cast<unsigned char>(byte - 'a' + 'A');
    if (byte >= '{') return maskOf(k_glyph_codes[byte - 0x20U - 26U]);
    return maskOf(k_glyph_codes[byte - 0x20U]);
}

std::vector<GlyphStroke> glyphStrokes(char c) {
    std::uint32_t const mask = glyphMask(c);
    std::vector<GlyphStroke> out;
    for (std::size_t s = 0; s < k_segments.size(); ++s) {
        if ((mask & (1U << s)) != 0U) out.push_back(k_segments[s]);
    }
    return out;
}

}  // namespace unbound::render
