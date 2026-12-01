/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/tube_path.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <span>
#include <vector>

#include "unbound/common/vec3.hpp"

namespace unbound::render {

namespace {

constexpr double k_knot_merge_mm = 1e-6;
constexpr double k_chord_min_mm = 1e-9;
constexpr double k_frame_min = 1e-6;
constexpr double k_mitre_min_cosine = 0.5;

/// \brief `seed` without its component along the unit `axis`.
Vec3<double> orthogonalPart(Vec3<double> const& seed, Vec3<double> const& axis) {
    return seed - axis * dot(seed, axis);
}

/// \brief The unit vector of `seed` orthogonal to the unit `axis`, of `fallback` when `seed` is
///   within `k_frame_min` of parallel to it.
Vec3<double> frameNormal(Vec3<double> const& seed, Vec3<double> const& fallback,
                         Vec3<double> const& axis) {
    Vec3<double> const candidate = orthogonalPart(seed, axis);
    if (magnitude(candidate) >= k_frame_min) return normalized(candidate);
    return normalized(orthogonalPart(fallback, axis));
}

}  // namespace

Vec3<double> cubicSpanPoint(CubicSpan const& span, double t) {
    double const s = 1.0 - t;
    return span.control_mm[0] * (s * s * s) + span.control_mm[1] * (3.0 * s * s * t) +
           span.control_mm[2] * (3.0 * s * t * t) + span.control_mm[3] * (t * t * t);
}

std::vector<CubicSpan> knotSpline(std::span<Vec3<double> const> knots) {
    std::vector<Vec3<double>> kept;
    kept.reserve(knots.size());
    for (Vec3<double> const& knot : knots) {
        if (kept.empty() || magnitude(knot - kept.back()) >= k_knot_merge_mm) kept.push_back(knot);
    }
    if (kept.size() < 2) return {};
    std::size_t const last = kept.size() - 1;
    std::vector<Vec3<double>> tangents(kept.size());
    tangents.front() = normalized(kept[1] - kept[0]);
    tangents.back() = normalized(kept[last] - kept[last - 1]);
    for (std::size_t i = 1; i < last; ++i) {
        Vec3<double> const before = kept[i] - kept[i - 1];
        Vec3<double> const after = kept[i + 1] - kept[i];
        double const before_mm = magnitude(before);
        double const after_mm = magnitude(after);
        Vec3<double> const weighted =
            (before * (1.0 / before_mm)) * after_mm + (after * (1.0 / after_mm)) * before_mm;
        tangents[i] =
            magnitude(weighted) < k_chord_min_mm ? normalized(before) : normalized(weighted);
    }
    std::vector<CubicSpan> spans;
    spans.reserve(last);
    for (std::size_t i = 0; i < last; ++i) {
        double const third = magnitude(kept[i + 1] - kept[i]) / 3.0;
        spans.push_back(
            CubicSpan{.control_mm = {kept[i], kept[i] + tangents[i] * third,
                                     kept[i + 1] - tangents[i + 1] * third, kept[i + 1]}});
    }
    return spans;
}

std::vector<TubeSample> sampleTube(std::span<CubicSpan const> spans, std::size_t samples_per_span,
                                   double root_radius_mm, double tip_radius_mm) {
    if (spans.empty()) return {};
    std::vector<TubeSample> path;
    path.reserve((samples_per_span * spans.size()) + 1);
    for (CubicSpan const& span : spans) {
        for (std::size_t j = 0; j < samples_per_span; ++j) {
            double const t = static_cast<double>(j) / static_cast<double>(samples_per_span);
            path.push_back(TubeSample{.center_mm = cubicSpanPoint(span, t)});
        }
    }
    path.push_back(TubeSample{.center_mm = spans.back().control_mm[3]});

    for (std::size_t i = 1; i < path.size(); ++i) {
        path[i].arc_mm = path[i - 1].arc_mm + magnitude(path[i].center_mm - path[i - 1].center_mm);
    }
    double const total_mm = path.back().arc_mm;
    for (std::size_t i = 0; i < path.size(); ++i) {
        TubeSample& sample = path[i];
        double const share = total_mm > 0.0 ? sample.arc_mm / total_mm : 0.0;
        sample.radius_mm = root_radius_mm + ((tip_radius_mm - root_radius_mm) * share);

        Vec3<double> const chord = i + 1 < path.size() ? path[i + 1].center_mm - sample.center_mm
                                                       : sample.center_mm - path[i - 1].center_mm;
        if (magnitude(chord) >= k_chord_min_mm) {
            sample.tangent = normalized(chord);
        } else {
            sample.tangent = i == 0 ? Vec3<double>{1.0, 0.0, 0.0} : path[i - 1].tangent;
        }
        sample.normal = i == 0
                            ? frameNormal({0.0, 0.0, 1.0}, {1.0, 0.0, 0.0}, sample.tangent)
                            : frameNormal(path[i - 1].normal, path[i - 1].across, sample.tangent);
        sample.across = cross(sample.tangent, sample.normal);
    }
    return path;
}

TubeSample tubeSampleAt(std::span<TubeSample const> path, double arc_mm) {
    double const clamped = std::clamp(arc_mm, 0.0, path.back().arc_mm);
    auto const upper =
        std::upper_bound(path.begin(), path.end(), clamped,
                         [](double arc, TubeSample const& sample) { return arc < sample.arc_mm; });
    if (upper == path.end()) {
        TubeSample end = path.back();
        end.arc_mm = clamped;
        return end;
    }
    TubeSample const& below = *std::prev(upper);
    TubeSample const& above = *upper;
    double const share = (clamped - below.arc_mm) / (above.arc_mm - below.arc_mm);
    TubeSample result = below;
    result.center_mm = below.center_mm + (above.center_mm - below.center_mm) * share;
    result.radius_mm = below.radius_mm + ((above.radius_mm - below.radius_mm) * share);
    result.arc_mm = clamped;
    return result;
}

Vec3<double> tubeMitredPoint(std::span<TubeSample const> path, std::size_t index, double angle,
                             double offset_mm) {
    TubeSample const& sample = path[index];
    Vec3<double> const direction =
        sample.across * std::cos(angle) + sample.normal * std::sin(angle);
    Vec3<double> const plain = sample.center_mm + direction * offset_mm;
    if (index == 0 || index + 1 == path.size()) return plain;
    Vec3<double> const sum = sample.tangent + path[index - 1].tangent;
    if (magnitude(sum) < k_frame_min) return plain;
    Vec3<double> const bisector = normalized(sum);
    double const along = dot(sample.tangent, bisector);
    if (along < k_mitre_min_cosine) return plain;
    return plain - sample.tangent * (offset_mm * dot(direction, bisector) / along);
}

std::vector<TubeSample> thinnedTubePath(std::span<TubeSample const> path, std::size_t stride) {
    if (stride == 1 || path.size() < 3) return {path.begin(), path.end()};
    std::vector<TubeSample> thinned;
    thinned.reserve((path.size() - 2) / stride + 2);
    for (std::size_t i = 0; i < path.size(); i += stride) thinned.push_back(path[i]);
    if ((path.size() - 1) % stride != 0) thinned.push_back(path.back());
    return thinned;
}

TelescopeTube telescopeTube(std::span<TubeSample const> path, std::size_t sleeve_count) {
    TelescopeTube tube;
    if (path.size() < 2 || path.back().arc_mm == 0.0) return tube;
    double const sleeve_mm = path.back().arc_mm / static_cast<double>(sleeve_count);
    double const floor_mm = std::min(k_telescope_ring_min_half_width_mm, sleeve_mm * 0.5);
    tube.sleeves.reserve(sleeve_count);
    tube.rings.reserve(sleeve_count - 1);
    TubeSample start = path.front();
    for (std::size_t k = 0; k < sleeve_count; ++k) {
        bool const last = k + 1 == sleeve_count;
        TubeSample const end =
            last ? path.back() : tubeSampleAt(path, static_cast<double>(k + 1) * sleeve_mm);
        tube.sleeves.push_back(
            TelescopeSleeve{.start_mm = start.center_mm,
                            .end_mm = end.center_mm,
                            .start_radius_mm = start.radius_mm,
                            .end_radius_mm = k_telescope_cone_share * start.radius_mm});
        if (!last) {
            tube.rings.push_back(TelescopeRing{
                .center_mm = end.center_mm,
                .axis = end.tangent,
                .radius_mm = k_telescope_ring_radius_share * end.radius_mm,
                .half_width_mm =
                    std::max(k_telescope_ring_half_width_share * end.radius_mm, floor_mm)});
        }
        start = end;
    }
    return tube;
}

}  // namespace unbound::render
