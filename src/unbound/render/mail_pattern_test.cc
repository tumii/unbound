/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/mail_pattern.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <numbers>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"

// mail_pattern.hpp against its Doxygen: the draw selector's values, the faction skin's draw pattern
// and mailPatternAt's documented consequences: ranges, the fade, the two periods, the rounded edge,
// the seam and tilt relations, the mirror. Points are placed by row fraction and cell
// position away from cell edges and the branch cut; no constant's value is assumed.
namespace unbound::render3d {
namespace {

using F3 = std::array<float, 3>;

constexpr std::array<MeshAxis, 6> k_axes = {MeshAxis::k_pos_x, MeshAxis::k_neg_x,
                                            MeshAxis::k_pos_y, MeshAxis::k_neg_y,
                                            MeshAxis::k_pos_z, MeshAxis::k_neg_z};
constexpr float k_radius = 200.0f;  // mm, a part-sized radius

TEST(RoughSkinCapFadeTest, TheFadeOpensAndClosesInsideTheRangeOfACosine) {
    EXPECT_GE(k_skin_cap_fade_start, 0.0f);
    EXPECT_LT(k_skin_cap_fade_start, k_skin_cap_fade_end);
    EXPECT_LE(k_skin_cap_fade_end, 1.0f);
}

// The documented cross pair (e1, e2) of `axis` as unit model vectors.
std::array<F3, 2> crossPair(MeshAxis axis) {
    F3 const x{1, 0, 0};
    F3 const y{0, 1, 0};
    F3 const z{0, 0, 1};
    switch (axis) {
        case MeshAxis::k_pos_y:
        case MeshAxis::k_neg_y:
            return {x, z};
        case MeshAxis::k_pos_z:
        case MeshAxis::k_neg_z:
            return {x, y};
        default:
            return {z, y};
    }
}

// The point `t` mm along `axis` at radius `r` and angle `theta` (atan2(e1, e2)) around it.
F3 pointAt(MeshAxis axis, float t, float r, float theta) {
    F3 const a = meshAxisVector(axis);
    auto const [e1, e2] = crossPair(axis);
    float const s1 = r * std::sin(theta);
    float const s2 = r * std::cos(theta);
    F3 p{};
    for (int k = 0; k < 3; ++k) p[k] = (t * a[k]) + (s1 * e1[k]) + (s2 * e2[k]);
    return p;
}

// The plate mail at model point `p` of a round part about `axis`: its arc the radius times the
// angle `atan2(e1, e2)`, its t the height along the axis.
MailSample mailAt(F3 const& p, MeshAxis axis, float footprint) {
    F3 const a = meshAxisVector(axis);
    auto const [e1, e2] = crossPair(axis);
    float t = 0.0f;
    float s1 = 0.0f;
    float s2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        t += p[k] * a[k];
        s1 += p[k] * e1[k];
        s2 += p[k] * e2[k];
    }
    return mailPatternAt(std::hypot(s1, s2) * std::atan2(s1, s2), t, footprint);
}

// The angle at `k_radius` whose arc is `cells` plate widths.
float thetaOfCells(float cells) { return cells * k_mail_scale_width_mm / k_radius; }

// The point on even row 2k at row fraction v on a cell's centre line (c == 0, so its lower edge is
// at the row's end).
F3 centreLinePoint(MeshAxis axis, int k, float v) {
    return pointAt(axis, (static_cast<float>(2 * k) + v) * k_mail_row_pitch_mm, k_radius,
                   thetaOfCells(0.5f));
}

// Points well inside plates: row fraction mid-plate, a quarter cell off the centre line.
std::vector<F3> interiorPoints(MeshAxis axis) {
    std::vector<F3> ps;
    for (int row = -2; row <= 2; ++row) {
        for (float const v : {0.2f, 0.4f, 0.6f}) {
            for (float const cell : {-0.75f, 0.25f, 0.75f, 1.25f}) {
                ps.push_back(pointAt(axis, (static_cast<float>(row) + v) * k_mail_row_pitch_mm,
                                     k_radius, thetaOfCells(cell)));
            }
        }
    }
    return ps;
}

void expectSameSample(MailSample const& a, MailSample const& b) {
    EXPECT_NEAR(a.shade, b.shade, 1e-4f);
    EXPECT_NEAR(a.tilt, b.tilt, 1e-4f);
}

// The point at row fraction `v` of row `row`, `c` cells off that row's plate centre line.
F3 rowPoint(MeshAxis axis, int row, float v, float c) {
    float const stagger = row % 2 == 0 ? 0.0f : 0.5f;
    return pointAt(axis, (static_cast<float>(row) + v) * k_mail_row_pitch_mm, k_radius,
                   thetaOfCells(0.5f + stagger + c));
}

// How finely `darkestRowFraction` scans the band the documented edge lies in.
constexpr int k_edge_scan_steps = 4000;

// Where along row 0 the shade is darkest at `c`, within that band.
float darkestRowFraction(MeshAxis axis, float c) {
    float const low = 1.0f - k_mail_round_depth;
    float best_v = low;
    float best_shade = 2.0f;
    for (int i = 0; i < k_edge_scan_steps; ++i) {
        float const v = low + (k_mail_round_depth * static_cast<float>(i) / k_edge_scan_steps);
        float const shade = mailAt(rowPoint(axis, 0, v, c), axis, 0.0f).shade;
        if (shade < best_shade) {
            best_shade = shade;
            best_v = v;
        }
    }
    return best_v;
}

// The tolerance of a sample computed through a float point on a part.
constexpr float k_eps = 1e-3f;

constexpr std::array<render::SkinStyle, 3> k_skins = {render::SkinStyle::k_plate_mail,
                                                      render::SkinStyle::k_hex_lattice,
                                                      render::SkinStyle::k_rough_skin};

// The planar point (arc, t) of the patterns' parametrisation, in mm.
struct Q {
    float arc = 0.0f;
    float t = 0.0f;
};

// A girth so wide that no column of these tests reaches the rough skin's wrap.
constexpr float k_wide_girth_mm = 1.0e5f;

// The patterns at `q`.
MailSample hexAt(Q const& q, float footprint) {
    return hexLatticeAt(q.arc, q.t, footprint, footprint);
}
MailSample roughAt(Q const& q, float footprint) {
    return roughSkinAt(q.arc, q.t, footprint, k_wide_girth_mm);
}

// Cell centres of the documented lattice of across-flats `h`.
std::vector<Q> latticeCentres(float h) {
    float const rise = h * std::numbers::sqrt3_v<float> / 2.0f;
    return {{0.0f, 0.0f},
            {h, 0.0f},
            {-h, 0.0f},
            {h / 2.0f, rise},
            {-h / 2.0f, rise},
            {h / 2.0f, -rise},
            {2.0f * h, 2.0f * rise},
            {-2.0f * h, -2.0f * rise}};
}

// Offsets from a cell's centre, inside the cell of across-flats `h`: in the rim's bevel and near
// the middle.
std::vector<Q> cellOffsets(float h) {
    return {{0.42f * h, 0.06f * h},
            {-0.4f * h, 0.08f * h},
            {0.06f * h, 0.46f * h},
            {0.1f * h, 0.05f * h}};
}

// A grid over several cells of across-flats `h`, at no multiple of the lattice.
std::vector<Q> scanPoints(float h) {
    std::vector<Q> qs;
    for (int i = -12; i <= 12; ++i) {
        for (int j = -12; j <= 12; ++j) {
            qs.push_back({(static_cast<float>(i) + 0.13f) * h * 0.23f,
                          (static_cast<float>(j) + 0.29f) * h * 0.19f});
        }
    }
    return qs;
}

void expectFullSample(MailSample const& a, MailSample const& b, float tolerance) {
    EXPECT_NEAR(a.shade, b.shade, tolerance);
    EXPECT_NEAR(a.tilt, b.tilt, tolerance);
    EXPECT_NEAR(a.tilt_around, b.tilt_around, tolerance);
    EXPECT_NEAR(a.seam, b.seam, tolerance);
}

// The documented height share of pebble `(col, row)` on the wide girth.
float pebbleHeight(int col, int row) {
    int const period = 2 * static_cast<int>(skinRingCells(k_wide_girth_mm, k_skin_cell_mm));
    return k_skin_bump_min +
           ((1.0f - k_skin_bump_min) * skinHashUnit(skinCellHash((col + period) % period, row)));
}

TEST(SkinPatternSwitchTest, EachPatternMapsToItsEnumeratorValue) {
    static_assert(skinPatternSwitch(SkinPattern::k_none) == 0.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_none), 0.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_plate_mail), 1.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_hex_lattice), 2.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_rough_skin), 3.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_milk_shell), 4.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_glass_orb), 5.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_view_ramp), 6.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_tube_stripe), 7.0f);
}

TEST(SkinPatternSwitchTest, ThePatternsHaveDifferentSwitches) {
    std::set<float> const switches{skinPatternSwitch(SkinPattern::k_none),
                                   skinPatternSwitch(SkinPattern::k_plate_mail),
                                   skinPatternSwitch(SkinPattern::k_hex_lattice),
                                   skinPatternSwitch(SkinPattern::k_rough_skin),
                                   skinPatternSwitch(SkinPattern::k_milk_shell),
                                   skinPatternSwitch(SkinPattern::k_glass_orb),
                                   skinPatternSwitch(SkinPattern::k_view_ramp),
                                   skinPatternSwitch(SkinPattern::k_tube_stripe)};
    EXPECT_EQ(switches.size(), 8u);
}

// The shader's mirror of the enum, read from its source.
TEST(SkinPatternSwitchTest, TheShaderDeclaresTheSameValues) {
    char const* const root = std::getenv("TEST_SRCDIR");
    ASSERT_NE(root, nullptr);
    std::ifstream file(std::string(root) + "/_main/src/unbound/render/shaders/entity.frag");
    ASSERT_TRUE(file.good());
    std::stringstream source;
    source << file.rdbuf();
    std::string const text = source.str();
    for (auto const& [name, pattern] :
         {std::pair{"k_skin_none", SkinPattern::k_none},
          std::pair{"k_skin_plate_mail", SkinPattern::k_plate_mail},
          std::pair{"k_skin_hex_lattice", SkinPattern::k_hex_lattice},
          std::pair{"k_skin_rough_skin", SkinPattern::k_rough_skin},
          std::pair{"k_skin_milk_shell", SkinPattern::k_milk_shell},
          std::pair{"k_skin_glass_orb", SkinPattern::k_glass_orb},
          std::pair{"k_skin_view_ramp", SkinPattern::k_view_ramp},
          std::pair{"k_skin_tube_stripe", SkinPattern::k_tube_stripe}}) {
        SCOPED_TRACE(name);
        std::string const declaration = std::string("const int ") + name + " = ";
        std::size_t const at = text.find(declaration);
        ASSERT_NE(at, std::string::npos);
        EXPECT_EQ(std::strtof(text.c_str() + at + declaration.size(), nullptr),
                  skinPatternSwitch(pattern));
    }
}

TEST(DrawPatternOfTest, PlateMailSkinDrawsPlateMail) {
    static_assert(drawPatternOf(render::SkinStyle::k_plate_mail) == SkinPattern::k_plate_mail);
    EXPECT_EQ(drawPatternOf(render::SkinStyle::k_plate_mail), SkinPattern::k_plate_mail);
}

TEST(DrawPatternOfTest, HexLatticeSkinDrawsTheHexLattice) {
    EXPECT_EQ(drawPatternOf(render::SkinStyle::k_hex_lattice), SkinPattern::k_hex_lattice);
}

TEST(DrawPatternOfTest, RoughSkinDrawsTheRoughSkin) {
    EXPECT_EQ(drawPatternOf(render::SkinStyle::k_rough_skin), SkinPattern::k_rough_skin);
}

TEST(DrawPatternOfTest, NoSkinStyleDrawsNoPattern) {
    for (render::SkinStyle const skin : k_skins) {
        EXPECT_NE(drawPatternOf(skin), SkinPattern::k_none);
    }
}

TEST(SkinOnSuitTest, PlateMailFollowsTheLayout) {
    EXPECT_TRUE(skinOnSuit(render::SkinStyle::k_plate_mail, true));
    EXPECT_FALSE(skinOnSuit(render::SkinStyle::k_plate_mail, false));
}

TEST(SkinOnSuitTest, TheHexLatticeAndRoughSkinAreOnEverySuit) {
    for (bool const layout_scale_mail : {false, true}) {
        EXPECT_TRUE(skinOnSuit(render::SkinStyle::k_hex_lattice, layout_scale_mail));
        EXPECT_TRUE(skinOnSuit(render::SkinStyle::k_rough_skin, layout_scale_mail));
    }
}

TEST(SkinCellHashTest, IsDeterministic) {
    EXPECT_EQ(skinCellHash(3, -7), skinCellHash(3, -7));
    EXPECT_EQ(skinCellHash(-3, 7), skinCellHash(-3, 7));
}

TEST(SkinCellHashTest, NeighbouringCellsDoNotCollide) {
    std::set<std::uint32_t> const hashes{skinCellHash(0, 0), skinCellHash(1, 0), skinCellHash(0, 1),
                                         skinCellHash(-1, 0)};
    EXPECT_EQ(hashes.size(), 4u);
}

TEST(SkinCellHashTest, AcceptsNegativeInputsAcrossTheWholeRange) {
    constexpr std::int32_t k_lowest = std::numeric_limits<std::int32_t>::min();
    static_assert(skinCellHash(k_lowest, -1) == skinCellHash(k_lowest, -1));
    EXPECT_NE(skinCellHash(-1, -1), skinCellHash(1, 1));
    EXPECT_NE(skinCellHash(-1, 0), skinCellHash(1, 0));
}

TEST(SkinHashUnitTest, TheEndsOfTheHashRangeAreTheEndsOfTheShare) {
    EXPECT_EQ(skinHashUnit(0u), 0.0f);
    EXPECT_EQ(skinHashUnit(0xffffffffu), 1.0f);
}

TEST(SkinHashUnitTest, OnlyTheTop24BitsCount) {
    EXPECT_EQ(skinHashUnit(0xffu), 0.0f);
    EXPECT_GT(skinHashUnit(0x100u), 0.0f);
}

TEST(SkinHashUnitTest, StaysWithinTheUnitRangeOnCellHashes) {
    for (std::int32_t col = -40; col <= 40; ++col) {
        for (std::int32_t row = -40; row <= 40; ++row) {
            float const share = skinHashUnit(skinCellHash(col, row));
            EXPECT_GE(share, 0.0f);
            EXPECT_LE(share, 1.0f);
        }
    }
}

TEST(HexLatticeAtTest, EverySampleStaysInItsDocumentedRange) {
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        MailSample const s = hexAt(q, 0.0f);
        EXPECT_GE(s.seam, 0.0f);
        EXPECT_LE(s.seam, 1.0f);
        EXPECT_GE(s.shade, k_hex_bevel_shade);
        EXPECT_LE(s.shade, 1.0f);
        EXPECT_LE(std::abs(s.tilt), k_hex_tilt + k_eps);
        EXPECT_LE(std::abs(s.tilt_around), k_hex_tilt + k_eps);
    }
}

TEST(HexLatticeAtTest, ACellCentreIsPlainAtFullDetail) {
    for (Q const& c : latticeCentres(k_hex_cell_mm)) {
        expectFullSample(hexAt(c, 0.0f), MailSample{}, k_eps);
    }
}

TEST(HexLatticeAtTest, ACellBorderIsAllSeamAtTheBevelsShade) {
    float const half = k_hex_cell_mm / 2.0f;
    for (Q const& c : latticeCentres(k_hex_cell_mm)) {
        for (float const side : {-1.0f, 1.0f}) {
            MailSample const s = hexAt(Q{c.arc + (side * half), c.t}, 0);
            EXPECT_NEAR(s.seam, 1.0f, k_eps);
            EXPECT_NEAR(s.shade, k_hex_bevel_shade, k_eps);
        }
    }
}

TEST(HexLatticeAtTest, ARimLeansOutwardOfItsCell) {
    float const half = k_hex_cell_mm / 2.0f;
    // On the flat toward +arc, then near the corner toward +t.
    MailSample const right = hexAt(Q{half - 1.0f, 0.0f}, 0.0f);
    EXPECT_GT(right.tilt_around, 0.0f);
    EXPECT_NEAR(right.tilt, 0.0f, k_eps);
    MailSample const up = hexAt(Q{0.0f, half}, 0.0f);
    EXPECT_GT(up.tilt, 0.0f);
    EXPECT_NEAR(up.tilt_around, 0.0f, k_eps);
}

TEST(HexLatticeAtTest, AFootprintFromTheFadeEndIsTheFarSample) {
    MailSample const far{1.0f, 0.0f, 0.0f, k_hex_far_seam_share};
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        expectFullSample(hexAt(q, k_hex_fade_end), far, 0.0f);
        expectFullSample(hexAt(q, 2.0f * k_hex_fade_end), far, 0.0f);
    }
}

TEST(HexLatticeAtTest, AFootprintUpToTheFadeStartDrawsTheFullPattern) {
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        Q const p = q;
        expectFullSample(hexAt(p, k_hex_fade_start), hexAt(p, 0.0f), 0.0f);
    }
}

TEST(HexLatticeAtTest, TheFadeBlendsFromTheFullSampleToTheFarOne) {
    float const mid_fade = 0.5f * (k_hex_fade_start + k_hex_fade_end);
    Q const p = {k_hex_cell_mm / 2.0f, 0.0f};
    MailSample const near = hexAt(p, 0.0f);
    MailSample const mid = hexAt(p, mid_fade);
    EXPECT_NEAR(mid.shade, 0.5f * (near.shade + 1.0f), k_eps);
    EXPECT_NEAR(mid.tilt_around, 0.5f * near.tilt_around, k_eps);
    EXPECT_LT(mid.seam, near.seam);
    EXPECT_GT(mid.seam, k_hex_far_seam_share);
    EXPECT_GT(near.seam, k_hex_far_seam_share);
}

TEST(HexLatticeAtTest, ALatticeVectorTranslationGivesTheSameSample) {
    float const h = k_hex_cell_mm;
    float const rise = h * std::numbers::sqrt3_v<float> / 2.0f;
    for (Q const& g : cellOffsets(h)) {
        MailSample const base = hexAt(g, 0.0f);
        for (Q const& v : {Q{h, 0.0f}, Q{-h, 0.0f}, Q{h / 2.0f, rise}, Q{-h / 2.0f, -rise}}) {
            expectFullSample(hexAt(Q{g.arc + v.arc, g.t + v.t}, 0.0f), base, k_eps);
        }
    }
}

TEST(HexLatticeAtTest, IsPointSymmetricAboutACellCentre) {
    for (Q const& c : latticeCentres(k_hex_cell_mm)) {
        for (Q const& g : cellOffsets(k_hex_cell_mm)) {
            MailSample const a = hexAt(Q{c.arc + g.arc, c.t + g.t}, 0);
            MailSample const b = hexAt(Q{c.arc - g.arc, c.t - g.t}, 0);
            EXPECT_NEAR(a.shade, b.shade, k_eps);
            EXPECT_NEAR(a.seam, b.seam, k_eps);
            EXPECT_NEAR(a.tilt, -b.tilt, k_eps);
            EXPECT_NEAR(a.tilt_around, -b.tilt_around, k_eps);
        }
    }
}

TEST(HexLatticeAtTest, TheSeamFallsFromTheBorderInwardOverItsHalfLine) {
    constexpr int k_steps = 32;
    float const half = k_hex_cell_mm / 2.0f;
    float previous = hexAt(Q{half, 0.0f}, 0.0f).seam;
    EXPECT_NEAR(previous, 1.0f, k_eps);
    for (int i = 1; i <= k_steps; ++i) {
        float const d = k_hex_half_line_mm * static_cast<float>(i) / k_steps;
        float const seam = hexAt(Q{half - d, 0.0f}, 0.0f).seam;
        EXPECT_LE(seam, previous + k_eps);
        previous = seam;
    }
    EXPECT_NEAR(previous, 0.0f, k_eps);
}

TEST(HexLatticeAtTest, IsDeterministic) {
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        Q const p = q;
        expectFullSample(hexAt(p, 0.0f), hexAt(p, 0.0f), 0.0f);
    }
}

TEST(RoughSkinAtTest, EverySampleStaysInItsDocumentedRange) {
    for (Q const& q : scanPoints(k_skin_cell_mm)) {
        MailSample const s = roughAt(q, 0.0f);
        EXPECT_GE(s.shade, 1.0f - k_skin_crevice_shade - k_eps);
        EXPECT_LE(s.shade, 1.0f);
        EXPECT_LE(std::abs(s.tilt), k_skin_tilt + k_eps);
        EXPECT_LE(std::abs(s.tilt_around), k_skin_tilt + k_eps);
    }
}

TEST(RoughSkinAtTest, TheSeamIsZeroAtEveryPointAndFootprint) {
    float const mid_fade = 0.5f * (k_skin_fade_start + k_skin_fade_end);
    for (Q const& q : scanPoints(k_skin_cell_mm)) {
        for (float const footprint : {0.0f, mid_fade, k_skin_fade_end}) {
            EXPECT_EQ(roughAt(q, footprint).seam, 0.0f);
        }
    }
}

TEST(RoughSkinAtTest, APebblesCentreGivesNoLean) {
    for (Q const& c : latticeCentres(k_skin_cell_mm)) {
        MailSample const s = roughAt(c, 0.0f);
        EXPECT_NEAR(s.tilt, 0.0f, k_eps);
        EXPECT_NEAR(s.tilt_around, 0.0f, k_eps);
    }
}

TEST(RoughSkinAtTest, ACreviceIsDarkerThanAPebblesCentre) {
    float const half = k_skin_cell_mm / 2.0f;
    EXPECT_NEAR(roughAt(Q{0.0f, 0.0f}, 0.0f).shade, 1.0f, k_eps);
    EXPECT_NEAR(roughAt(Q{half, 0.0f}, 0.0f).shade, 1.0f - k_skin_crevice_shade, k_eps);
}

// Every pebble of a block around the origin, negative indices included, against a pebble of
// another hash: the same offset leans in the ratio of the heights the public hash gives.
TEST(RoughSkinAtTest, TheLeanRatioBetweenTwoPebblesIsTheirHeightRatio) {
    Q const g{1.5f, 1.0f};
    float const rise = k_skin_cell_mm * std::numbers::sqrt3_v<float> / 2.0f;
    auto const lean = [&](int col, int row) {
        Q const c{static_cast<float>(col) * k_skin_cell_mm / 2.0f, static_cast<float>(row) * rise};
        MailSample const s = roughAt(Q{c.arc + g.arc, c.t + g.t}, 0.0f);
        return std::hypot(s.tilt, s.tilt_around);
    };
    int compared = 0;
    float const reference = lean(0, 0);
    ASSERT_GT(reference, 0.0f);
    for (int row = -5; row <= 5; ++row) {
        for (int col = -6 + (std::abs(row) % 2); col <= 6; col += 2) {
            if (skinCellHash(col, row) == skinCellHash(0, 0)) continue;
            EXPECT_NEAR(lean(col, row) / reference, pebbleHeight(col, row) / pebbleHeight(0, 0),
                        1e-3f)
                << col << ' ' << row;
            ++compared;
        }
    }
    EXPECT_GT(compared, 0);
}

TEST(RoughSkinAtTest, AFootprintFromTheFadeEndIsFlat) {
    for (Q const& q : scanPoints(k_skin_cell_mm)) {
        expectFullSample(roughAt(q, k_skin_fade_end), MailSample{}, 0.0f);
        expectFullSample(roughAt(q, 2.0f * k_skin_fade_end), MailSample{}, 0.0f);
    }
}

TEST(RoughSkinAtTest, AFootprintUpToTheFadeStartDrawsTheFullPattern) {
    for (Q const& q : scanPoints(k_skin_cell_mm)) {
        Q const p = q;
        expectFullSample(roughAt(p, k_skin_fade_start), roughAt(p, 0.0f), 0.0f);
    }
}

TEST(RoughSkinAtTest, IsDeterministic) {
    for (Q const& q : scanPoints(k_skin_cell_mm)) {
        Q const p = q;
        expectFullSample(roughAt(p, 0.0f), roughAt(p, 0.0f), 0.0f);
    }
}

TEST(SkinRingCellsTest, IsTheNearestWholeNumber) {
    float const h = k_hex_cell_mm;
    EXPECT_EQ(skinRingCells(7.0f * h, h), 7.0f);
    EXPECT_EQ(skinRingCells(7.3f * h, h), 7.0f);
    EXPECT_EQ(skinRingCells(7.7f * h, h), 8.0f);
}

TEST(SkinRingCellsTest, IsAtLeastOne) {
    EXPECT_EQ(skinRingCells(0.0f, k_hex_cell_mm), 1.0f);
    EXPECT_EQ(skinRingCells(0.1f * k_hex_cell_mm, k_hex_cell_mm), 1.0f);
}

// The documented seam of a border-distance `d` with `across` the footprint across the nearest
// edge and `f` the larger footprint (steps 3 and 6).
float documentedSeam(float d, float across, float f) {
    auto const smoothstep = [](float edge, float x) {
        float const s = std::clamp(x / edge, 0.0f, 1.0f);
        return s * s * (3.0f - (2.0f * s));
    };
    auto const mix = [](float a, float b, float m) { return a + ((b - a) * m); };
    float const half = std::max(k_hex_half_line_mm, across * k_hex_cell_mm);
    float const c = k_hex_half_line_mm / half;
    float const seam = c * mix(k_hex_thin_seam_keep, 1.0f, c) * (1.0f - smoothstep(half, d));
    float const w =
        std::clamp((k_hex_fade_end - f) / (k_hex_fade_end - k_hex_fade_start), 0.0f, 1.0f);
    return mix(k_hex_far_seam_share, seam, w);
}

float documentedSeam(float d, float footprint) { return documentedSeam(d, footprint, footprint); }

TEST(HexLatticeAtTest, ASubPixelLineWidensWithTheFootprintAndThins) {
    constexpr int k_steps = 8;
    float const edge = k_hex_cell_mm / 2.0f;
    for (int i = 0; i <= k_steps; ++i) {
        float const footprint = k_hex_fade_start + ((k_hex_fade_end - k_hex_fade_start) *
                                                    static_cast<float>(i) / k_steps);
        float const half = footprint * k_hex_cell_mm;
        for (float const share : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f}) {
            float const d = share * half;
            EXPECT_NEAR(hexAt(Q{edge - d, 0.0f}, footprint).seam, documentedSeam(d, footprint),
                        k_eps);
        }
    }
}

TEST(HexLatticeAtTest, TheSeamReachesPastItsHalfLineOnceThePixelDoes) {
    float const footprint = 0.5f * (k_hex_fade_start + k_hex_fade_end);
    float const d = 1.5f * k_hex_half_line_mm;
    float const edge = k_hex_cell_mm / 2.0f;
    ASSERT_LT(d, footprint * k_hex_cell_mm);
    EXPECT_EQ(hexAt(Q{edge - d, 0.0f}, 0.0f).seam, 0.0f);
    EXPECT_GT(hexAt(Q{edge - d, 0.0f}, footprint).seam, documentedSeam(edge, footprint));
}

TEST(HexLatticeAtTest, TheBorderSeamFallsAsTheFootprintGrows) {
    constexpr int k_steps = 16;
    float const edge = k_hex_cell_mm / 2.0f;
    float previous = hexAt(Q{edge, 0.0f}, k_hex_fade_start).seam;
    for (int i = 1; i <= k_steps; ++i) {
        float const footprint = k_hex_fade_start + ((k_hex_fade_end - k_hex_fade_start) *
                                                    static_cast<float>(i) / k_steps);
        float const seam = hexAt(Q{edge, 0.0f}, footprint).seam;
        EXPECT_LE(seam, previous + k_eps);
        previous = seam;
    }
}

// The two edge directions at a border distance `d`: an upright edge's normal is `(1, 0)`, a slanted
// edge's `(1/2, sqrt(3)/2)`.
Q uprightEdgePoint(float d) { return {(k_hex_cell_mm / 2.0f) - d, 0.0f}; }
Q slantedEdgePoint(float d) {
    float const r = (k_hex_cell_mm / 2.0f) - d;
    return {r / 2.0f, r * std::numbers::sqrt3_v<float> / 2.0f};
}

constexpr std::array<float, 3> k_edge_shares = {0.0f, 0.4f, 0.8f};

TEST(HexLatticeAtTest, AnUprightEdgeReadsOnlyTheArcFootprint) {
    float const large = 0.5f * (k_hex_fade_start + k_hex_fade_end);
    float const small = 0.5f * large;
    for (float const share : k_edge_shares) {
        float const d = share * large * k_hex_cell_mm;
        Q const q = uprightEdgePoint(d);
        EXPECT_NEAR(hexLatticeAt(q.arc, q.t, large, small).seam, documentedSeam(d, large, large),
                    k_eps);
        EXPECT_NEAR(hexLatticeAt(q.arc, q.t, small, large).seam, documentedSeam(d, small, large),
                    k_eps);
    }
}

TEST(HexLatticeAtTest, ASlantedEdgeReadsBothFootprintsByItsNormal) {
    float const large = 0.5f * (k_hex_fade_start + k_hex_fade_end);
    float const sqrt3_half = std::numbers::sqrt3_v<float> / 2.0f;
    for (auto const& [arc, t] : {std::array{large, 0.0f}, std::array{0.0f, large},
                                 std::array{large, large}, std::array{large, 0.5f * large}}) {
        float const across = std::hypot(0.5f * arc, sqrt3_half * t);
        for (float const share : k_edge_shares) {
            float const d = share * large * k_hex_cell_mm;
            Q const q = slantedEdgePoint(d);
            EXPECT_NEAR(hexLatticeAt(q.arc, q.t, arc, t).seam, documentedSeam(d, across, large),
                        k_eps);
        }
    }
}

TEST(HexLatticeAtTest, TheLargerFootprintDecidesTheFade) {
    float const large = 0.5f * (k_hex_fade_start + k_hex_fade_end);
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        MailSample const both = hexLatticeAt(q.arc, q.t, large, large);
        for (MailSample const& s :
             {hexLatticeAt(q.arc, q.t, large, 0.0f), hexLatticeAt(q.arc, q.t, 0.0f, large)}) {
            EXPECT_NEAR(s.shade, both.shade, k_eps);
            EXPECT_NEAR(s.tilt, both.tilt, k_eps);
            EXPECT_NEAR(s.tilt_around, both.tilt_around, k_eps);
        }
    }
}

TEST(HexLatticeAtTest, EitherFootprintAtTheFadeEndGivesTheFarSample) {
    MailSample const far{1.0f, 0.0f, 0.0f, k_hex_far_seam_share};
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        expectFullSample(hexLatticeAt(q.arc, q.t, k_hex_fade_end, 0.0f), far, 0.0f);
        expectFullSample(hexLatticeAt(q.arc, q.t, 0.0f, k_hex_fade_end), far, 0.0f);
    }
}

TEST(HexLatticeAtTest, BothFootprintsUpToTheFadeStartDrawTheFullPattern) {
    for (Q const& q : scanPoints(k_hex_cell_mm)) {
        expectFullSample(hexLatticeAt(q.arc, q.t, k_hex_fade_start, 0.0f),
                         hexLatticeAt(q.arc, q.t, 0.0f, 0.0f), k_eps);
        expectFullSample(hexLatticeAt(q.arc, q.t, 0.0f, k_hex_fade_start),
                         hexLatticeAt(q.arc, q.t, 0.0f, 0.0f), k_eps);
    }
}

// The ring of `cells` pebbles around a girth: a column index past either end of the wrap.
class RoughSkinWrapTest : public ::testing::Test {
   protected:
    static constexpr float k_h = k_skin_cell_mm;
    float const m_girth = 7.2f * k_h;
    int const m_cells = static_cast<int>(skinRingCells(m_girth, k_h));
    float const m_rise = k_h * std::numbers::sqrt3_v<float> / 2.0f;

    MailSample at(int col, int row, Q const& g) const {
        return roughSkinAt((static_cast<float>(col) * k_h / 2.0f) + g.arc,
                           (static_cast<float>(row) * m_rise) + g.t, 0.0f, m_girth);
    }
};

TEST_F(RoughSkinWrapTest, APebbleAcrossTheWrapIsOnePebble) {
    Q const g{1.5f, 1.0f};
    int differs_unwrapped = 0;
    for (int row = -3; row <= 3; ++row) {
        int const col = std::abs(row) % 2;
        expectFullSample(at(col - 2, row, g), at(col - 2 + (2 * m_cells), row, g), k_eps);
        expectFullSample(at(col, row, g), at(col + (2 * m_cells), row, g), k_eps);
        if (skinCellHash(col, row) != skinCellHash(col + (2 * m_cells), row)) ++differs_unwrapped;
    }
    EXPECT_GT(differs_unwrapped, 0);
}

TEST_F(RoughSkinWrapTest, AWrappedColumnTakesItsHashInsideThePeriod) {
    Q const g{1.5f, 1.0f};
    auto const lean = [](MailSample const& s) { return std::hypot(s.tilt, s.tilt_around); };
    for (int row : {0, 2, -2}) {
        EXPECT_NEAR(lean(at(-2, row, g)) / lean(at(0, row, g)),
                    pebbleHeight((2 * m_cells) - 2, row) / pebbleHeight(0, row), k_eps);
    }
}

TEST(MailPatternAtTest, LeavesTiltAroundAndSeamZero) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            for (float const footprint : {0.0f, mid_fade, k_mail_fade_end}) {
                MailSample const s = mailAt(p, axis, footprint);
                EXPECT_EQ(s.tilt_around, 0.0f);
                EXPECT_EQ(s.seam, 0.0f);
            }
        }
    }
}

TEST(MailPatternAtTest, ShadeAndTiltStayInTheirDocumentedRanges) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (MeshAxis const axis : k_axes) {
        for (int i = -40; i <= 40; ++i) {
            for (int j = -12; j <= 12; ++j) {
                F3 const p = pointAt(axis, 3.7f * static_cast<float>(i), 150.0f,
                                     0.25f * static_cast<float>(j));
                for (float const footprint : {0.0f, k_mail_fade_start, mid_fade}) {
                    MailSample const s = mailAt(p, axis, footprint);
                    EXPECT_GE(s.shade, (k_mail_seam_shade * k_mail_side_seam_shade) - 1e-6f);
                    EXPECT_LE(s.shade, 1.0f + 1e-6f);
                    EXPECT_GE(s.tilt, -1.0f - 1e-6f);
                    EXPECT_LE(s.tilt, 1.0f + 1e-6f);
                }
            }
        }
    }
}

TEST(MailPatternAtTest, AFootprintFromTheFadeEndIsFlat) {
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            for (float const footprint : {k_mail_fade_end, 2.0f * k_mail_fade_end, 100.0f}) {
                MailSample const s = mailAt(p, axis, footprint);
                EXPECT_EQ(s.shade, 1.0f);
                EXPECT_EQ(s.tilt, 0.0f);
            }
        }
    }
}

TEST(MailPatternAtTest, AFootprintUpToTheFadeStartDrawsTheFullPattern) {
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            expectSameSample(mailAt(p, axis, k_mail_fade_start), mailAt(p, axis, 0.0f));
        }
    }
}

TEST(MailPatternAtTest, InTheFadeShadeRisesAndTiltShrinksWithTheFootprint) {
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            MailSample prev = mailAt(p, axis, k_mail_fade_start);
            for (int k = 1; k <= 8; ++k) {
                float const f = k_mail_fade_start + ((k_mail_fade_end - k_mail_fade_start) *
                                                     static_cast<float>(k) / 8.0f);
                MailSample const s = mailAt(p, axis, f);
                EXPECT_GE(s.shade, prev.shade - 1e-6f);
                EXPECT_LE(std::abs(s.tilt), std::abs(prev.tilt) + 1e-6f);
                prev = s;
            }
        }
    }
}

TEST(MailPatternAtTest, RepeatsEveryTwoRowsAlongTheAxis) {
    for (MeshAxis const axis : k_axes) {
        F3 const a = meshAxisVector(axis);
        for (F3 const& p : interiorPoints(axis)) {
            F3 q = p;
            for (int k = 0; k < 3; ++k) q[k] += 2.0f * k_mail_row_pitch_mm * a[k];
            expectSameSample(mailAt(p, axis, 0.0f), mailAt(q, axis, 0.0f));
        }
    }
}

TEST(MailPatternAtTest, RepeatsEveryTwoPlateWidthsOfArcAround) {
    for (MeshAxis const axis : k_axes) {
        for (int row = -2; row <= 2; ++row) {
            for (float const v : {0.2f, 0.4f, 0.6f}) {
                float const t = (static_cast<float>(row) + v) * k_mail_row_pitch_mm;
                for (float const cell : {-1.75f, -0.75f, 0.25f}) {
                    expectSameSample(
                        mailAt(pointAt(axis, t, k_radius, thetaOfCells(cell)), axis, 0.0f),
                        mailAt(pointAt(axis, t, k_radius, thetaOfCells(cell + 2.0f)), axis, 0.0f));
                }
            }
        }
    }
}

TEST(MailPatternAtTest, APointJustPastALowerEdgeIsDarkerThanMidPlate) {
    float const just_past = 0.1f * k_mail_seam_mm / k_mail_row_pitch_mm;
    for (MeshAxis const axis : k_axes) {
        for (int k = -1; k <= 1; ++k) {
            MailSample const seam = mailAt(centreLinePoint(axis, k, just_past), axis, 0.0f);
            MailSample const mid = mailAt(centreLinePoint(axis, k, 0.5f), axis, 0.0f);
            EXPECT_LT(seam.shade, mid.shade);
        }
    }
}

TEST(MailPatternAtTest, TiltRisesFromMinusOnePastAnEdgeToOneBeforeTheNext) {
    for (MeshAxis const axis : k_axes) {
        for (int k = -1; k <= 1; ++k) {
            float last = mailAt(centreLinePoint(axis, k, 0.01f), axis, 0.0f).tilt;
            EXPECT_NEAR(last, -1.0f, 0.05f);
            for (float const v : {0.25f, 0.5f, 0.75f, 0.99f}) {
                float const tilt = mailAt(centreLinePoint(axis, k, v), axis, 0.0f).tilt;
                EXPECT_GT(tilt, last);
                last = tilt;
            }
            EXPECT_NEAR(last, 1.0f, 0.05f);
        }
    }
}

// Inside the rise of the edge the centre line is still on its plate (late in it, tilt above 0) and
// a point near the side is already past the edge (early in the next plate, tilt below 0).
TEST(MailPatternAtTest, MidEdgeBandTheCentreIsStillOnThePlateAndTheSideIsPastIt) {
    float const v = 1.0f - (0.5f * k_mail_round_depth);
    for (MeshAxis const axis : k_axes) {
        for (int row = -2; row <= 2; ++row) {
            SCOPED_TRACE(row);
            float const centre = mailAt(rowPoint(axis, row, v, 0.0f), axis, 0.0f).tilt;
            EXPECT_GT(centre, 0.0f);
            for (float const side : {-0.49f, 0.49f}) {
                EXPECT_LT(mailAt(rowPoint(axis, row, v, side), axis, 0.0f).tilt, 0.0f);
            }
        }
    }
}

// The edge sits at the darkest point of the row. It moves up the row (to smaller `v`) as `|c|`
// grows, staying inside the documented band.
TEST(MailPatternAtTest, TheLowerEdgeRisesFromTheCentreLineToTheSides) {
    float const step = k_mail_round_depth / static_cast<float>(k_edge_scan_steps);
    for (MeshAxis const axis : k_axes) {
        float const nearest_centre = darkestRowFraction(axis, 0.1f);
        float previous = nearest_centre;
        for (float const c : {0.2f, 0.3f, 0.4f, 0.45f}) {
            SCOPED_TRACE(c);
            float const edge = darkestRowFraction(axis, c);
            EXPECT_LE(edge, previous + step);
            EXPECT_GT(edge, 1.0f - k_mail_round_depth);
            previous = edge;
        }
        EXPECT_LT(previous, nearest_centre);
    }
}

TEST(MailPatternAtTest, MirroringAcrossThePlaneHoldingE2GivesTheSameSample) {
    for (MeshAxis const axis : k_axes) {
        F3 const e1 = crossPair(axis)[0];
        for (F3 const& p : interiorPoints(axis)) {
            float d = 0.0f;
            for (int k = 0; k < 3; ++k) d += p[k] * e1[k];
            F3 q = p;
            for (int k = 0; k < 3; ++k) q[k] -= 2.0f * d * e1[k];
            expectSameSample(mailAt(p, axis, 0.0f), mailAt(q, axis, 0.0f));
        }
    }
}

TEST(MailPatternAtTest, IsDeterministic) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            MailSample const a = mailAt(p, axis, mid_fade);
            MailSample const b = mailAt(p, axis, mid_fade);
            EXPECT_EQ(a.shade, b.shade);
            EXPECT_EQ(a.tilt, b.tilt);
        }
    }
}

// --- mailPatternAt in the skin plane's own coordinates ---

// The arc (mm) on row `row` that lies `c` plates off that row's plate centre line (`c` as the
// Doxygen's step 2), shifted by `plates` whole plate widths.
float arcOn(int row, float c, float plates = 0.0f) {
    float const stagger = (row % 2 == 0) ? 0.0f : 0.5f;
    return (0.5f - stagger + c + plates) * k_mail_scale_width_mm;
}
float tOn(int row, float v) { return (static_cast<float>(row) + v) * k_mail_row_pitch_mm; }

// A point `v` into row `row`, `c` plates off its centre line.
struct RowPoint {
    int row;
    float v;
    float c;
};

// Interior points of even and odd rows: early in a plate (below any lower edge) and off the side
// seams.
std::vector<RowPoint> planeInteriorPoints() {
    std::vector<RowPoint> ps;
    for (int row = -3; row <= 3; ++row) {
        for (float const v : {0.1f, 0.25f, 0.4f}) {
            for (float const c : {-0.3f, -0.1f, 0.0f, 0.15f, 0.3f}) ps.push_back({row, v, c});
        }
    }
    return ps;
}

TEST(MailPatternAtPlaneTest, ClosesOverAnyWholeNumberOfPlatesOnEvenAndOddRows) {
    for (RowPoint const& p : planeInteriorPoints()) {
        SCOPED_TRACE(p.row);
        float const t = tOn(p.row, p.v);
        for (float const start : {-2.0f, 0.0f}) {
            MailSample const base = mailPatternAt(arcOn(p.row, p.c, start), t, 0.0f);
            for (int const n : {1, 2, 3, 7, 12, -1, -5}) {
                expectSameSample(
                    mailPatternAt(arcOn(p.row, p.c, start + static_cast<float>(n)), t, 0.0f), base);
            }
        }
    }
}

TEST(MailPatternAtPlaneTest, RepeatsEveryPlateWidthAlongARow) {
    for (RowPoint const& p : planeInteriorPoints()) {
        float const t = tOn(p.row, p.v);
        float const arc = arcOn(p.row, p.c);
        expectSameSample(mailPatternAt(arc + k_mail_scale_width_mm, t, 0.0f),
                         mailPatternAt(arc, t, 0.0f));
        expectSameSample(mailPatternAt(arc - k_mail_scale_width_mm, t, 0.0f),
                         mailPatternAt(arc, t, 0.0f));
    }
}

TEST(MailPatternAtPlaneTest, RepeatsEveryTwoRowsInT) {
    for (RowPoint const& p : planeInteriorPoints()) {
        float const arc = arcOn(p.row, p.c);
        expectSameSample(mailPatternAt(arc, tOn(p.row + 2, p.v), 0.0f),
                         mailPatternAt(arc, tOn(p.row, p.v), 0.0f));
    }
}

TEST(MailPatternAtPlaneTest, NegatingTheArcGivesTheSameSample) {
    for (RowPoint const& p : planeInteriorPoints()) {
        float const t = tOn(p.row, p.v);
        for (float const plates : {0.0f, 1.0f, 3.0f}) {
            float const arc = arcOn(p.row, p.c, plates);
            expectSameSample(mailPatternAt(-arc, t, 0.0f), mailPatternAt(arc, t, 0.0f));
        }
    }
}

TEST(MailPatternAtPlaneTest, StaysInTheDocumentedRangesForNegativeAndPositiveArcs) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (int i = -60; i <= 60; ++i) {
        for (int j = -30; j <= 30; ++j) {
            float const arc = 7.3f * static_cast<float>(i);
            float const t = 5.1f * static_cast<float>(j);
            for (float const footprint : {0.0f, k_mail_fade_start, mid_fade}) {
                MailSample const s = mailPatternAt(arc, t, footprint);
                EXPECT_GE(s.shade, (k_mail_seam_shade * k_mail_side_seam_shade) - 1e-6f);
                EXPECT_LE(s.shade, 1.0f + 1e-6f);
                EXPECT_GE(s.tilt, -1.0f - 1e-6f);
                EXPECT_LE(s.tilt, 1.0f + 1e-6f);
                EXPECT_EQ(s.tilt_around, 0.0f);
                EXPECT_EQ(s.seam, 0.0f);
            }
        }
    }
}

TEST(MailPatternAtPlaneTest, TheFootprintClassesGiveFullBlendedAndFlat) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (RowPoint const& p : planeInteriorPoints()) {
        for (float const sign : {-1.0f, 1.0f}) {
            float const arc = sign * arcOn(p.row, p.c);
            float const t = tOn(p.row, p.v);
            MailSample const full = mailPatternAt(arc, t, 0.0f);
            expectSameSample(mailPatternAt(arc, t, k_mail_fade_start), full);
            MailSample const mid = mailPatternAt(arc, t, mid_fade);
            EXPECT_NEAR(mid.shade, 0.5f * (1.0f + full.shade), 1e-4f);
            EXPECT_NEAR(mid.tilt, 0.5f * full.tilt, 1e-4f);
            for (float const far : {k_mail_fade_end, 4.0f * k_mail_fade_end}) {
                MailSample const flat = mailPatternAt(arc, t, far);
                EXPECT_EQ(flat.shade, 1.0f);
                EXPECT_EQ(flat.tilt, 0.0f);
            }
        }
    }
}

TEST(MailPatternAtPlaneTest, ASideSeamIsDarkerThanThePlateCentreOnEvenAndOddRows) {
    for (int const row : {-1, 0, 1, 2}) {
        float const t = tOn(row, 0.3f);
        float const centre = mailPatternAt(arcOn(row, 0.0f), t, 0.0f).shade;
        for (float const side : {-0.499f, 0.499f}) {
            EXPECT_LT(mailPatternAt(arcOn(row, side), t, 0.0f).shade, centre) << row;
        }
    }
}

// On the centre line the lower edge is the row's end, so `v` just above 0 lies just past the
// previous plate's lower edge.
TEST(MailPatternAtPlaneTest, JustPastTheLowerEdgeIsDarkerThanMidPlateOnEvenAndOddRows) {
    float const just_past = 0.1f * k_mail_seam_mm / k_mail_row_pitch_mm;
    for (int const row : {-1, 0, 1, 2}) {
        float const arc = arcOn(row, 0.0f);
        EXPECT_LT(mailPatternAt(arc, tOn(row, just_past), 0.0f).shade,
                  mailPatternAt(arc, tOn(row, 0.5f), 0.0f).shade)
            << row;
    }
}

TEST(MailPatternAtPlaneTest, InTheEdgeBandTheCentreLineIsOnItsPlateAndTheSideIsPast) {
    float const v = 1.0f - (0.5f * k_mail_round_depth);
    for (int const row : {-2, -1, 0, 1, 2, 3}) {
        SCOPED_TRACE(row);
        EXPECT_GT(mailPatternAt(arcOn(row, 0.0f), tOn(row, v), 0.0f).tilt, 0.0f);
        for (float const side : {-0.49f, 0.49f}) {
            EXPECT_LT(mailPatternAt(arcOn(row, side), tOn(row, v), 0.0f).tilt, 0.0f);
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
