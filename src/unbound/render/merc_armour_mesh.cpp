/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/merc_armour_mesh.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "src/unbound/render/plate_mesh.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/armor.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

Point plus(Point const& a, Point const& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point scaled(Point const& a, double k) { return {a[0] * k, a[1] * k, a[2] * k}; }
double dotOf(Point const& a, Point const& b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}
Point crossOf(Point const& a, Point const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}
Point fromFloat(std::array<float, 3> const& a) { return {a[0], a[1], a[2]}; }
std::array<float, 3> toFloat(Point const& a) {
    return {static_cast<float>(a[0]), static_cast<float>(a[1]), static_cast<float>(a[2])};
}

/// \brief One sample of a tube's section: its angle from the edge and how far out of the round
///   radius it stands (1 on the circle, `1 + e` at the apex).
struct SectionSample {
    double angle = 0.0;
    double reach = 1.0;
};

/// \brief A tube's axis frame and radii.
struct TubeFrame {
    Point start;
    Point along;
    Point edge;
    Point side;
    double length = 0.0;
    double radius = 0.0;
    double end_radius = 0.0;
    double thickness = 0.0;
};

/// \brief The unit direction at `angle` about `frame`'s axis, from `edge` toward `side`.
Point radialOf(TubeFrame const& frame, double angle) {
    return plus(scaled(frame.edge, std::cos(angle)), scaled(frame.side, std::sin(angle)));
}

/// \brief `sample`'s point at the tube's start (`far` false) or end, on the outer (`outer`) or
///   inner profile.
Point tubePoint(TubeFrame const& frame, SectionSample const& sample, bool far, bool outer) {
    double const round = (far ? frame.end_radius : frame.radius) - (outer ? 0.0 : frame.thickness);
    return plus(plus(frame.start, scaled(frame.along, far ? frame.length : 0.0)),
                scaled(radialOf(frame, sample.angle), round * sample.reach));
}

/// \brief The quad of `corners` as a flat face of `tone`.
FacetedFace flatFace(std::array<Point, 4> const& corners, MeshTone tone) {
    return FacetedFace{.corners = {toFloat(corners[0]), toFloat(corners[1]), toFloat(corners[2]),
                                   toFloat(corners[3])},
                       .tone = tone};
}

/// \brief Adds to `mesh` the smooth strip between the rings of `round` at the tube's start and end:
///   on the outer profile facing out, else on the inner profile facing the axis.
void addRoundStrip(EntityMeshData& mesh, TubeFrame const& frame,
                   std::span<SectionSample const> round, bool outer, MeshTone tone) {
    auto const first = static_cast<std::uint32_t>(mesh.vertices.size());
    for (SectionSample const& sample : round) {
        Point const normal = scaled(radialOf(frame, sample.angle), outer ? 1.0 : -1.0);
        for (bool const far : {false, true}) {
            mesh.vertices.push_back(
                EntityVertex{.position = toFloat(tubePoint(frame, sample, far, outer)),
                             .normal = toFloat(normal),
                             .tone = static_cast<std::uint32_t>(tone)});
        }
    }
    for (std::uint32_t k = 0; k + 1 < round.size(); ++k) {
        std::uint32_t const near_a = first + (2 * k);
        std::uint32_t const far_a = near_a + 1;
        std::uint32_t const near_b = near_a + 2;
        std::uint32_t const far_b = near_a + 3;
        if (outer) {
            mesh.indices.insert(mesh.indices.end(), {near_a, near_b, far_b, near_a, far_b, far_a});
        } else {
            mesh.indices.insert(mesh.indices.end(), {near_a, far_b, near_b, near_a, far_a, far_b});
        }
    }
}

/// \brief The samples of a round part from `from` to `to`.
std::vector<SectionSample> roundSamples(double from, double to, int segments) {
    double const sweep = std::fabs(to - from);
    int const steps =
        std::max(1, static_cast<int>(std::lround(segments * sweep / (2.0 * std::numbers::pi))));
    std::vector<SectionSample> samples;
    for (int k = 0; k <= steps; ++k) {
        samples.push_back(SectionSample{.angle = from + ((to - from) * k / steps), .reach = 1.0});
    }
    return samples;
}

}  // namespace

EntityMeshData buildEdgedTube(EdgedTubeShape const& shape) {
    double const pi = std::numbers::pi;
    Point const start = fromFloat(shape.start);
    Point const segment = plus(fromFloat(shape.end), scaled(start, -1.0));
    double const length = std::sqrt(dotOf(segment, segment));
    double const radius = shape.radius;
    double const end_radius = shape.end_radius > 0.0f ? shape.end_radius : shape.radius;
    double const thickness = shape.thickness;
    bool const bad_shape = length <= 0.0 || thickness <= 0.0 || radius <= thickness ||
                           end_radius <= thickness || shape.edge_share <= 0.0f ||
                           shape.arc <= 0.0f || shape.arc > 1.0f || shape.segments < 8;
    if (bad_shape) return {};
    double const apex = 1.0 + shape.edge_share;
    double const tangent_angle = std::acos(1.0 / apex);
    double const kept = pi * shape.arc;
    if (kept <= tangent_angle) return {};
    Point const along = scaled(segment, 1.0 / length);
    Point const edge = fromFloat(shape.edge);
    TubeFrame const frame{.start = start,
                          .along = along,
                          .edge = edge,
                          .side = crossOf(along, edge),
                          .length = length,
                          .radius = radius,
                          .end_radius = end_radius,
                          .thickness = thickness};
    bool const closed = shape.arc >= 1.0f;
    std::vector<SectionSample> const upper =
        closed ? roundSamples(tangent_angle, (2.0 * pi) - tangent_angle, shape.segments)
               : roundSamples(tangent_angle, kept, shape.segments);
    std::vector<SectionSample> const lower =
        closed ? std::vector<SectionSample>{} : roundSamples(-kept, -tangent_angle, shape.segments);
    SectionSample const apex_sample{.angle = 0.0, .reach = apex};
    std::vector<SectionSample> section = lower;
    section.push_back(apex_sample);
    section.insert(section.end(), upper.begin(), upper.end());
    if (closed) section.push_back(SectionSample{.angle = 2.0 * pi, .reach = apex});

    MeshTone const tone = shape.tone;
    auto const at = [&frame](SectionSample const& sample, bool far, bool outer) {
        return tubePoint(frame, sample, far, outer);
    };
    std::vector<FacetedFace> faces;
    auto const add_walls = [&](SectionSample const& a, SectionSample const& b) {
        faces.push_back(flatFace(
            {at(a, false, true), at(b, false, true), at(b, true, true), at(a, true, true)}, tone));
        faces.push_back(flatFace(
            {at(b, false, false), at(a, false, false), at(a, true, false), at(b, true, false)},
            tone));
    };
    add_walls(apex_sample, upper.front());
    if (closed) {
        add_walls(upper.back(), section.back());
    } else {
        add_walls(lower.back(), apex_sample);
        SectionSample const& high = upper.back();
        SectionSample const& low = lower.front();
        faces.push_back(flatFace({at(high, false, true), at(high, false, false),
                                  at(high, true, false), at(high, true, true)},
                                 tone));
        faces.push_back(flatFace({at(low, false, true), at(low, true, true), at(low, true, false),
                                  at(low, false, false)},
                                 tone));
    }
    for (std::size_t k = 0; k + 1 < section.size(); ++k) {
        SectionSample const& a = section[k];
        SectionSample const& b = section[k + 1];
        faces.push_back(flatFace(
            {at(a, true, true), at(b, true, true), at(b, true, false), at(a, true, false)}, tone));
        faces.push_back(flatFace(
            {at(b, false, true), at(a, false, true), at(a, false, false), at(b, false, false)},
            tone));
    }
    std::size_t const wall_faces = faces.size() - (2 * (section.size() - 1));
    EntityMeshData mesh = buildFacetedSolid(faces);
    for (std::size_t k = 0; k + 1 < section.size(); ++k) {
        Point const wall = radialOf(frame, (section[k].angle + section[k + 1].angle) / 2.0);
        for (std::size_t corner = 0; corner < 8; ++corner) {
            mesh.vertices[(wall_faces * 4) + (k * 8) + corner].normal = toFloat(wall);
        }
    }
    addRoundStrip(mesh, frame, upper, true, tone);
    addRoundStrip(mesh, frame, upper, false, tone);
    if (!closed) {
        addRoundStrip(mesh, frame, lower, true, tone);
        addRoundStrip(mesh, frame, lower, false, tone);
    }
    if (shape.self_glow) {
        for (EntityVertex& vertex : mesh.vertices) vertex.tone |= k_tone_self_glow_bit;
    }
    return mesh;
}

float mercArmourReachMm(suit::SuitType suit, BodyPartKind kind) {
    auto const mm_of = [](MilliMeterI32 v) {
        return static_cast<double>(v.numerical_value_in(mm));
    };
    MercArmour const armour = mercArmour(suit);
    double const t = mm_of(armorLayout(suit).plate_thickness);
    double const seat = mm_of(k_plate_seat_gap);
    double const gaps = mm_of(k_shell_gap) + mm_of(k_shell_layer_gap);
    double const e = k_merc_edge_share;
    double near_radius = 0.0;
    for (BodyPart const& part : suitCoreBody(suit)) {
        if (part.kind == kind && part.side != BodySide::k_left) near_radius = mm_of(part.radius);
    }
    auto const worn = [](bool set, double reach) { return set ? reach : 0.0; };
    double const limb_reach = seat + t + (e * (near_radius + seat + t));
    double const torso_reach = seat + (3.0 * t) + k_merc_lower_torso_stand_off_mm;
    switch (kind) {
        case BodyPartKind::k_forearm:
            return static_cast<float>(t + (e * (near_radius + t)));
        case BodyPartKind::k_shin:
            return static_cast<float>(t + (e * (near_radius + t)) +
                                      worn(armour.shin_shell, gaps + (3.0 * t)));
        case BodyPartKind::k_upper_arm:
            return static_cast<float>(worn(armour.upper_arms, limb_reach));
        case BodyPartKind::k_thigh:
            return static_cast<float>(worn(armour.thighs, limb_reach));
        case BodyPartKind::k_chest:
            return static_cast<float>(
                seat + (3.0 * t) + k_merc_chest_stand_off_mm +
                worn(armour.chest_shell,
                     mm_of(k_shell_gap) + t + (2.0 * mm_of(k_chest_shell_layer))));
        case BodyPartKind::k_abdomen:
            return static_cast<float>(worn(armour.abdomen_plate, torso_reach));
        case BodyPartKind::k_pelvis:
            return static_cast<float>(worn(armour.pelvis_plate, torso_reach));
        case BodyPartKind::k_shoulder_joint:
            return static_cast<float>(
                worn(armour.shoulder_plates, seat + (2.0 * t) + k_merc_shoulder_stand_off_mm) +
                worn(armour.shoulder_shell, mm_of(k_shell_gap) + (2.0 * t)));
        default:
            return 0.0f;
    }
}

}  // namespace unbound::render3d
