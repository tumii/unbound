#include "src/unbound/render/mail_pattern.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <set>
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
        float const shade = mailPatternAt(rowPoint(axis, 0, v, c), axis, 0.0f).shade;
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

// The model point whose parametrisation along `axis` is `q`, at `k_radius`.
Q atQ(MeshAxis /*axis*/, Q const& q) { return q; }

// The patterns at `q`; they read the plane point alone, so every axis samples the same.
MailSample hexLatticeAt(Q const& q, MeshAxis /*axis*/, float footprint) {
    return ::unbound::render3d::hexLatticeAt(q.arc, q.t, footprint);
}
MailSample roughSkinAt(Q const& q, MeshAxis /*axis*/, float footprint) {
    return ::unbound::render3d::roughSkinAt(q.arc, q.t, footprint);
}

// Cell centres of the documented lattice of across-flats `h`, none at the branch cut.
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

// The documented height share of pebble `(col, row)`.
float pebbleHeight(int col, int row) {
    return k_skin_bump_min + ((1.0f - k_skin_bump_min) * skinHashUnit(skinCellHash(col, row)));
}

TEST(SkinPatternSwitchTest, EachPatternMapsToItsEnumeratorValue) {
    static_assert(skinPatternSwitch(SkinPattern::k_none) == 0.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_none), 0.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_plate_mail), 1.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_hex_lattice), 2.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_rough_skin), 3.0f);
}

TEST(SkinPatternSwitchTest, ThePatternsHaveDifferentSwitches) {
    std::set<float> const switches{skinPatternSwitch(SkinPattern::k_none),
                                   skinPatternSwitch(SkinPattern::k_plate_mail),
                                   skinPatternSwitch(SkinPattern::k_hex_lattice),
                                   skinPatternSwitch(SkinPattern::k_rough_skin)};
    EXPECT_EQ(switches.size(), 4u);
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
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_hex_cell_mm)) {
            MailSample const s = hexLatticeAt(atQ(axis, q), axis, 0.0f);
            EXPECT_GE(s.seam, 0.0f);
            EXPECT_LE(s.seam, 1.0f);
            EXPECT_GE(s.shade, k_hex_bevel_shade);
            EXPECT_LE(s.shade, 1.0f);
            EXPECT_LE(std::abs(s.tilt), k_hex_tilt + k_eps);
            EXPECT_LE(std::abs(s.tilt_around), k_hex_tilt + k_eps);
        }
    }
}

TEST(HexLatticeAtTest, ACellCentreIsPlainAtFullDetail) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& c : latticeCentres(k_hex_cell_mm)) {
            expectFullSample(hexLatticeAt(atQ(axis, c), axis, 0.0f), MailSample{}, k_eps);
        }
    }
}

TEST(HexLatticeAtTest, ACellBorderIsAllSeamAtTheBevelsShade) {
    float const half = k_hex_cell_mm / 2.0f;
    for (MeshAxis const axis : k_axes) {
        for (Q const& c : latticeCentres(k_hex_cell_mm)) {
            for (float const side : {-1.0f, 1.0f}) {
                MailSample const s = hexLatticeAt(atQ(axis, {c.arc + (side * half), c.t}), axis, 0);
                EXPECT_NEAR(s.seam, 1.0f, k_eps);
                EXPECT_NEAR(s.shade, k_hex_bevel_shade, k_eps);
            }
        }
    }
}

TEST(HexLatticeAtTest, ARimLeansOutwardOfItsCell) {
    float const half = k_hex_cell_mm / 2.0f;
    for (MeshAxis const axis : k_axes) {
        // On the flat toward +arc, then near the corner toward +t.
        MailSample const right = hexLatticeAt(atQ(axis, {half - 1.0f, 0.0f}), axis, 0.0f);
        EXPECT_GT(right.tilt_around, 0.0f);
        EXPECT_NEAR(right.tilt, 0.0f, k_eps);
        MailSample const up = hexLatticeAt(atQ(axis, {0.0f, half}), axis, 0.0f);
        EXPECT_GT(up.tilt, 0.0f);
        EXPECT_NEAR(up.tilt_around, 0.0f, k_eps);
    }
}

TEST(HexLatticeAtTest, AFootprintFromTheFadeEndIsTheFarSample) {
    MailSample const far{1.0f, 0.0f, 0.0f, k_hex_far_seam_share};
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_hex_cell_mm)) {
            expectFullSample(hexLatticeAt(atQ(axis, q), axis, k_hex_fade_end), far, 0.0f);
            expectFullSample(hexLatticeAt(atQ(axis, q), axis, 2.0f * k_hex_fade_end), far, 0.0f);
        }
    }
}

TEST(HexLatticeAtTest, AFootprintUpToTheFadeStartDrawsTheFullPattern) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_hex_cell_mm)) {
            Q const p = atQ(axis, q);
            expectFullSample(hexLatticeAt(p, axis, k_hex_fade_start), hexLatticeAt(p, axis, 0.0f),
                             0.0f);
        }
    }
}

TEST(HexLatticeAtTest, TheFadeBlendsFromTheFullSampleToTheFarOne) {
    float const mid_fade = 0.5f * (k_hex_fade_start + k_hex_fade_end);
    Q const p = atQ(MeshAxis::k_neg_y, {k_hex_cell_mm / 2.0f, 0.0f});
    MailSample const near = hexLatticeAt(p, MeshAxis::k_neg_y, 0.0f);
    MailSample const mid = hexLatticeAt(p, MeshAxis::k_neg_y, mid_fade);
    EXPECT_NEAR(mid.shade, 0.5f * (near.shade + 1.0f), k_eps);
    EXPECT_NEAR(mid.tilt_around, 0.5f * near.tilt_around, k_eps);
    EXPECT_LT(mid.seam, near.seam);
    EXPECT_GT(mid.seam, k_hex_far_seam_share);
}

TEST(HexLatticeAtTest, ALatticeVectorTranslationGivesTheSameSample) {
    float const h = k_hex_cell_mm;
    float const rise = h * std::numbers::sqrt3_v<float> / 2.0f;
    for (MeshAxis const axis : k_axes) {
        for (Q const& g : cellOffsets(h)) {
            MailSample const base = hexLatticeAt(atQ(axis, g), axis, 0.0f);
            for (Q const& v : {Q{h, 0.0f}, Q{-h, 0.0f}, Q{h / 2.0f, rise}, Q{-h / 2.0f, -rise}}) {
                expectFullSample(hexLatticeAt(atQ(axis, {g.arc + v.arc, g.t + v.t}), axis, 0.0f),
                                 base, k_eps);
            }
        }
    }
}

TEST(HexLatticeAtTest, IsPointSymmetricAboutACellCentre) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& c : latticeCentres(k_hex_cell_mm)) {
            for (Q const& g : cellOffsets(k_hex_cell_mm)) {
                MailSample const a = hexLatticeAt(atQ(axis, {c.arc + g.arc, c.t + g.t}), axis, 0);
                MailSample const b = hexLatticeAt(atQ(axis, {c.arc - g.arc, c.t - g.t}), axis, 0);
                EXPECT_NEAR(a.shade, b.shade, k_eps);
                EXPECT_NEAR(a.seam, b.seam, k_eps);
                EXPECT_NEAR(a.tilt, -b.tilt, k_eps);
                EXPECT_NEAR(a.tilt_around, -b.tilt_around, k_eps);
            }
        }
    }
}

TEST(HexLatticeAtTest, TheSeamFallsFromTheBorderInwardOverItsHalfLine) {
    constexpr int k_steps = 32;
    float const half = k_hex_cell_mm / 2.0f;
    for (MeshAxis const axis : k_axes) {
        float previous = hexLatticeAt(atQ(axis, {half, 0.0f}), axis, 0.0f).seam;
        EXPECT_NEAR(previous, 1.0f, k_eps);
        for (int i = 1; i <= k_steps; ++i) {
            float const d = k_hex_half_line_mm * static_cast<float>(i) / k_steps;
            float const seam = hexLatticeAt(atQ(axis, {half - d, 0.0f}), axis, 0.0f).seam;
            EXPECT_LE(seam, previous + k_eps);
            previous = seam;
        }
        EXPECT_NEAR(previous, 0.0f, k_eps);
    }
}

TEST(HexLatticeAtTest, IsDeterministic) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_hex_cell_mm)) {
            Q const p = atQ(axis, q);
            expectFullSample(hexLatticeAt(p, axis, 0.0f), hexLatticeAt(p, axis, 0.0f), 0.0f);
        }
    }
}

TEST(RoughSkinAtTest, EverySampleStaysInItsDocumentedRange) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_skin_cell_mm)) {
            MailSample const s = roughSkinAt(atQ(axis, q), axis, 0.0f);
            EXPECT_GE(s.shade, 1.0f - k_skin_crevice_shade - k_eps);
            EXPECT_LE(s.shade, 1.0f);
            EXPECT_LE(std::abs(s.tilt), k_skin_tilt + k_eps);
            EXPECT_LE(std::abs(s.tilt_around), k_skin_tilt + k_eps);
        }
    }
}

TEST(RoughSkinAtTest, TheSeamIsZeroAtEveryPointAndFootprint) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_skin_cell_mm)) {
            for (float const footprint : {0.0f, mid_fade, k_mail_fade_end}) {
                EXPECT_EQ(roughSkinAt(atQ(axis, q), axis, footprint).seam, 0.0f);
            }
        }
    }
}

TEST(RoughSkinAtTest, APebblesCentreGivesNoLean) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& c : latticeCentres(k_skin_cell_mm)) {
            MailSample const s = roughSkinAt(atQ(axis, c), axis, 0.0f);
            EXPECT_NEAR(s.tilt, 0.0f, k_eps);
            EXPECT_NEAR(s.tilt_around, 0.0f, k_eps);
        }
    }
}

TEST(RoughSkinAtTest, ACreviceIsDarkerThanAPebblesCentre) {
    float const half = k_skin_cell_mm / 2.0f;
    MeshAxis const axis = MeshAxis::k_neg_y;
    EXPECT_NEAR(roughSkinAt(atQ(axis, {0.0f, 0.0f}), axis, 0.0f).shade, 1.0f, k_eps);
    EXPECT_NEAR(roughSkinAt(atQ(axis, {half, 0.0f}), axis, 0.0f).shade, 1.0f - k_skin_crevice_shade,
                k_eps);
}

// Every pebble of a block around the origin, negative indices included, against a pebble of
// another hash: the same offset leans in the ratio of the heights the public hash gives.
TEST(RoughSkinAtTest, TheLeanRatioBetweenTwoPebblesIsTheirHeightRatio) {
    Q const g{1.5f, 1.0f};
    float const rise = k_skin_cell_mm * std::numbers::sqrt3_v<float> / 2.0f;
    auto const lean = [&](MeshAxis axis, int col, int row) {
        Q const c{static_cast<float>(col) * k_skin_cell_mm / 2.0f, static_cast<float>(row) * rise};
        MailSample const s = roughSkinAt(atQ(axis, {c.arc + g.arc, c.t + g.t}), axis, 0.0f);
        return std::hypot(s.tilt, s.tilt_around);
    };
    int compared = 0;
    for (MeshAxis const axis : k_axes) {
        float const reference = lean(axis, 0, 0);
        ASSERT_GT(reference, 0.0f);
        for (int row = -5; row <= 5; ++row) {
            for (int col = -6 + (std::abs(row) % 2); col <= 6; col += 2) {
                if (skinCellHash(col, row) == skinCellHash(0, 0)) continue;
                EXPECT_NEAR(lean(axis, col, row) / reference,
                            pebbleHeight(col, row) / pebbleHeight(0, 0), 1e-3f)
                    << col << ' ' << row;
                ++compared;
            }
        }
    }
    EXPECT_GT(compared, 0);
}

TEST(RoughSkinAtTest, AFootprintFromTheFadeEndIsFlat) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_skin_cell_mm)) {
            expectFullSample(roughSkinAt(atQ(axis, q), axis, k_mail_fade_end), MailSample{}, 0.0f);
            expectFullSample(roughSkinAt(atQ(axis, q), axis, 2.0f * k_mail_fade_end), MailSample{},
                             0.0f);
        }
    }
}

TEST(RoughSkinAtTest, AFootprintUpToTheFadeStartDrawsTheFullPattern) {
    for (Q const& q : scanPoints(k_skin_cell_mm)) {
        Q const p = atQ(MeshAxis::k_pos_z, q);
        expectFullSample(roughSkinAt(p, MeshAxis::k_pos_z, k_mail_fade_start),
                         roughSkinAt(p, MeshAxis::k_pos_z, 0.0f), 0.0f);
    }
}

TEST(RoughSkinAtTest, IsDeterministic) {
    for (MeshAxis const axis : k_axes) {
        for (Q const& q : scanPoints(k_skin_cell_mm)) {
            Q const p = atQ(axis, q);
            expectFullSample(roughSkinAt(p, axis, 0.0f), roughSkinAt(p, axis, 0.0f), 0.0f);
        }
    }
}

TEST(MailPatternAtTest, LeavesTiltAroundAndSeamZero) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            for (float const footprint : {0.0f, mid_fade, k_mail_fade_end}) {
                MailSample const s = mailPatternAt(p, axis, footprint);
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
                    MailSample const s = mailPatternAt(p, axis, footprint);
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
                MailSample const s = mailPatternAt(p, axis, footprint);
                EXPECT_EQ(s.shade, 1.0f);
                EXPECT_EQ(s.tilt, 0.0f);
            }
        }
    }
}

TEST(MailPatternAtTest, AFootprintUpToTheFadeStartDrawsTheFullPattern) {
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            expectSameSample(mailPatternAt(p, axis, k_mail_fade_start),
                             mailPatternAt(p, axis, 0.0f));
        }
    }
}

TEST(MailPatternAtTest, InTheFadeShadeRisesAndTiltShrinksWithTheFootprint) {
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            MailSample prev = mailPatternAt(p, axis, k_mail_fade_start);
            for (int k = 1; k <= 8; ++k) {
                float const f = k_mail_fade_start + ((k_mail_fade_end - k_mail_fade_start) *
                                                     static_cast<float>(k) / 8.0f);
                MailSample const s = mailPatternAt(p, axis, f);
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
            expectSameSample(mailPatternAt(p, axis, 0.0f), mailPatternAt(q, axis, 0.0f));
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
                        mailPatternAt(pointAt(axis, t, k_radius, thetaOfCells(cell)), axis, 0.0f),
                        mailPatternAt(pointAt(axis, t, k_radius, thetaOfCells(cell + 2.0f)), axis,
                                      0.0f));
                }
            }
        }
    }
}

TEST(MailPatternAtTest, APointJustPastALowerEdgeIsDarkerThanMidPlate) {
    float const just_past = 0.1f * k_mail_seam_mm / k_mail_row_pitch_mm;
    for (MeshAxis const axis : k_axes) {
        for (int k = -1; k <= 1; ++k) {
            MailSample const seam = mailPatternAt(centreLinePoint(axis, k, just_past), axis, 0.0f);
            MailSample const mid = mailPatternAt(centreLinePoint(axis, k, 0.5f), axis, 0.0f);
            EXPECT_LT(seam.shade, mid.shade);
        }
    }
}

TEST(MailPatternAtTest, TiltRisesFromMinusOnePastAnEdgeToOneBeforeTheNext) {
    for (MeshAxis const axis : k_axes) {
        for (int k = -1; k <= 1; ++k) {
            float last = mailPatternAt(centreLinePoint(axis, k, 0.01f), axis, 0.0f).tilt;
            EXPECT_NEAR(last, -1.0f, 0.05f);
            for (float const v : {0.25f, 0.5f, 0.75f, 0.99f}) {
                float const tilt = mailPatternAt(centreLinePoint(axis, k, v), axis, 0.0f).tilt;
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
            float const centre = mailPatternAt(rowPoint(axis, row, v, 0.0f), axis, 0.0f).tilt;
            EXPECT_GT(centre, 0.0f);
            for (float const side : {-0.49f, 0.49f}) {
                EXPECT_LT(mailPatternAt(rowPoint(axis, row, v, side), axis, 0.0f).tilt, 0.0f);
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
            expectSameSample(mailPatternAt(p, axis, 0.0f), mailPatternAt(q, axis, 0.0f));
        }
    }
}

TEST(MailPatternAtTest, IsDeterministic) {
    float const mid_fade = 0.5f * (k_mail_fade_start + k_mail_fade_end);
    for (MeshAxis const axis : k_axes) {
        for (F3 const& p : interiorPoints(axis)) {
            MailSample const a = mailPatternAt(p, axis, mid_fade);
            MailSample const b = mailPatternAt(p, axis, mid_fade);
            EXPECT_EQ(a.shade, b.shade);
            EXPECT_EQ(a.tilt, b.tilt);
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
