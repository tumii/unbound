/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/jet_trail.hpp"

#include <algorithm>
#include <utility>

namespace unbound::render {

namespace {

/// \brief Closes `trail`: appends its head to `points` when it is newer than the last stored
///   point, then drops the head. No-op on a closed trail.
void closeTrail(JetTrail& trail) {
    if (!trail.head) return;
    if (trail.head->stamp_ns > trail.points.back().stamp_ns) trail.points.push_back(*trail.head);
    trail.head.reset();
}

/// \brief Whether `a` and `b` are the same point.
bool samePosition(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

/// \brief Appends the segment from `a` to `b` of a trail of colour `color` at `now_ns` to `out`,
///   unless its ends coincide, both radii are 0 or its alpha is 0.
void appendSegment(std::vector<JetTrailSegment>& out, JetTrailPoint const& a,
                   JetTrailPoint const& b, SDL_FColor color, std::int64_t now_ns) {
    if (samePosition(a.position_mm, b.position_mm)) return;
    double const start_radius = jetTrailRadiusMm(now_ns - a.stamp_ns);
    double const end_radius = jetTrailRadiusMm(now_ns - b.stamp_ns);
    if (start_radius <= 0.0 && end_radius <= 0.0) return;
    float const alpha =
        (jetTrailAlpha(now_ns - a.stamp_ns) + jetTrailAlpha(now_ns - b.stamp_ns)) * 0.5f;
    if (alpha <= 0.0f) return;
    out.push_back(JetTrailSegment{a.position_mm, b.position_mm, start_radius, end_radius,
                                  SDL_FColor{color.r, color.g, color.b, alpha}});
}

}  // namespace

SDL_FColor jetTrailColor(SDL_FColor effect) {
    auto const whiten = [](float c) { return c + (1.0f - c) * k_jet_trail_whiten; };
    return SDL_FColor{whiten(effect.r), whiten(effect.g), whiten(effect.b), 1.0f};
}

void clearJetTrails(JetTrailField& field) {
    field.trails.clear();
    field.frame_ns = 0;
    field.frame = 0;
}

void beginJetTrailFrame(JetTrailField& field, std::int64_t now_ns) {
    if (now_ns < field.frame_ns) clearJetTrails(field);
    field.frame_ns = now_ns;
    ++field.frame;
}

void dropAgentJetTrails(JetTrailField& field, std::span<std::uint64_t const> agent_ids) {
    std::erase_if(field.trails, [agent_ids](JetTrail const& trail) {
        return std::ranges::find(agent_ids, trail.agent_id) != agent_ids.end();
    });
}

void observeJetPods(JetTrailField& field, std::uint64_t agent_id, SDL_FColor effect,
                    std::span<JetPodSample const> firing) {
    for (JetPodSample const& sample : firing) {
        JetTrailPoint const point{sample.position_mm, field.frame_ns};
        auto const open = std::ranges::find_if(field.trails, [&](JetTrail const& t) {
            return t.head && t.agent_id == agent_id && t.pod == sample.pod;
        });
        if (open != field.trails.end() &&
            magnitude(sample.position_mm - open->head->position_mm) <= k_jet_trail_break_mm) {
            open->head = point;
            if (field.frame_ns - open->points.back().stamp_ns >= k_jet_trail_sample_interval_ns) {
                open->points.push_back(point);
            }
            open->seen_frame = field.frame;
            continue;
        }
        if (open != field.trails.end()) {
            closeTrail(*open);
            open->seen_frame = field.frame;
        }
        JetTrail trail{agent_id, sample.pod, jetTrailColor(effect), {point}, point, field.frame};
        field.trails.push_back(std::move(trail));
    }
}

void finishJetTrailFrame(JetTrailField& field) {
    for (JetTrail& trail : field.trails) {
        if (trail.seen_frame != field.frame) closeTrail(trail);
        while (trail.points.size() >= 2 &&
               field.frame_ns - trail.points[1].stamp_ns >= k_jet_trail_lifetime_ns) {
            trail.points.pop_front();
        }
    }
    std::erase_if(field.trails, [](JetTrail const& t) { return !t.head && t.points.size() < 2; });
}

std::vector<JetTrailSegment> jetTrailSegments(JetTrailField const& field) {
    std::vector<JetTrailSegment> out;
    for (JetTrail const& trail : field.trails) {
        for (std::size_t i = 1; i < trail.points.size(); ++i) {
            appendSegment(out, trail.points[i - 1], trail.points[i], trail.color, field.frame_ns);
        }
        if (trail.head && trail.head->stamp_ns > trail.points.back().stamp_ns) {
            appendSegment(out, trail.points.back(), *trail.head, trail.color, field.frame_ns);
        }
    }
    return out;
}

}  // namespace unbound::render
