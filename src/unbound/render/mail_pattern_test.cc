#include "src/unbound/render/mail_pattern.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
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

TEST(SkinPatternSwitchTest, EachPatternMapsToItsEnumeratorValue) {
    static_assert(skinPatternSwitch(SkinPattern::k_none) == 0.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_none), 0.0f);
    EXPECT_EQ(skinPatternSwitch(SkinPattern::k_plate_mail), 1.0f);
}

TEST(SkinPatternSwitchTest, ThePatternsHaveDifferentSwitches) {
    EXPECT_NE(skinPatternSwitch(SkinPattern::k_none), skinPatternSwitch(SkinPattern::k_plate_mail));
}

TEST(DrawPatternOfTest, PlateMailSkinDrawsPlateMail) {
    static_assert(drawPatternOf(render::SkinStyle::k_plate_mail) == SkinPattern::k_plate_mail);
    EXPECT_EQ(drawPatternOf(render::SkinStyle::k_plate_mail), SkinPattern::k_plate_mail);
}

TEST(DrawPatternOfTest, NoSkinStyleDrawsNoPattern) {
    for (render::SkinStyle const skin : {render::SkinStyle::k_plate_mail}) {
        EXPECT_NE(drawPatternOf(skin), SkinPattern::k_none);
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
