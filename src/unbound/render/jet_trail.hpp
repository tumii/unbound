/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

#include "unbound/common/vec3.hpp"

// Contrail-like trails behind firing thruster pods: renderer-only history laid in the world at
// each firing pod's drawn centre, growing to full width over half its lifetime while it fades.
// Pure data and functions; world positions in millimetres, times in nanoseconds of
// FrameScene::pose_ns.

namespace unbound::render {

/// \brief A jet trail's lifetime: a point is fully faded at this age.
inline constexpr std::int64_t k_jet_trail_lifetime_ns = 10'000'000'000;
/// \brief The age at which a jet trail reaches its full radius; half the lifetime.
inline constexpr std::int64_t k_jet_trail_growth_ns = k_jet_trail_lifetime_ns / 2;
/// \brief A jet trail's full radius in mm.
inline constexpr double k_jet_trail_max_radius_mm = 750.0;
/// \brief A jet trail point's alpha at age 0.
inline constexpr float k_jet_trail_start_alpha = 0.3f;
/// \brief How far a jet trail's colour is lerped from the effect colour toward white.
inline constexpr float k_jet_trail_whiten = 0.7f;
/// \brief The least time between two stored points of one trail.
inline constexpr std::int64_t k_jet_trail_sample_interval_ns = 100'000'000;
/// \brief A pod observed farther than this from its trail's head starts a new trail.
inline constexpr double k_jet_trail_break_mm = 25'000.0;

/// \brief The radius in mm of a jet trail point `age_ns` old: 0 for `age_ns <= 0`,
///   `k_jet_trail_max_radius_mm * age_ns / k_jet_trail_growth_ns` for `0 < age_ns <
///   k_jet_trail_growth_ns`, `k_jet_trail_max_radius_mm` from `k_jet_trail_growth_ns` on (also past
///   the lifetime). Pure, constexpr.
/// \detail No screen-space floor: the radius depends on age alone, so a young trail far away
///   covers less than a pixel.
[[nodiscard]] constexpr double jetTrailRadiusMm(std::int64_t age_ns) {
    if (age_ns <= 0) return 0.0;
    if (age_ns >= k_jet_trail_growth_ns) return k_jet_trail_max_radius_mm;
    return k_jet_trail_max_radius_mm * static_cast<double>(age_ns) /
           static_cast<double>(k_jet_trail_growth_ns);
}

/// \brief The alpha of a jet trail point `age_ns` old: `k_jet_trail_start_alpha` for `age_ns <= 0`,
///   `k_jet_trail_start_alpha * (1 - age_ns / k_jet_trail_lifetime_ns)` for `0 < age_ns <
///   k_jet_trail_lifetime_ns`, 0 from `k_jet_trail_lifetime_ns` on. Pure, constexpr.
/// \detail In real arithmetic `jetTrailRadiusMm(t) * jetTrailAlpha(t)` is 0 at `t = 0`, strictly
///   increasing on `[0, k_jet_trail_growth_ns]`, strictly decreasing on `[k_jet_trail_growth_ns,
///   k_jet_trail_lifetime_ns]` and 0 from `k_jet_trail_lifetime_ns` on: the trail is most visible
///   at `k_jet_trail_growth_ns`. The float result keeps this at ages
///   `k_jet_trail_sample_interval_ns` apart, not at single-ns steps (`jetTrailAlpha(1)` rounds to
///   `k_jet_trail_start_alpha`).
[[nodiscard]] constexpr float jetTrailAlpha(std::int64_t age_ns) {
    if (age_ns <= 0) return k_jet_trail_start_alpha;
    if (age_ns >= k_jet_trail_lifetime_ns) return 0.0f;
    return static_cast<float>(
        static_cast<double>(k_jet_trail_start_alpha) *
        (1.0 - static_cast<double>(age_ns) / static_cast<double>(k_jet_trail_lifetime_ns)));
}

/// \brief A jet trail's colour for an agent of effect colour `effect`: each of r, g, b is
///   `c + (1 - c) * k_jet_trail_whiten`, alpha 1. Pure.
/// \pre r, g, b of `effect` in [0, 1].
[[nodiscard]] SDL_FColor jetTrailColor(SDL_FColor effect);

/// \brief One stored or live point of a jet trail: world position (mm) and the frame time it was
///   observed at (ns, `FrameScene::pose_ns`).
struct JetTrailPoint {
    Vec3<double> position_mm;
    std::int64_t stamp_ns = 0;
};

/// \brief One pod's trail. `points` are in ascending `stamp_ns`, consecutive stamps at least
///   `k_jet_trail_sample_interval_ns` apart except the last point of a closed trail (the head
///   appended on closing, which may be as little as one frame after the point before it), never
///   empty while the trail is in a field. `head` is
///   the pod's newest observation while the trail is open (its pod fired in the latest frame that
///   observed it) and `nullopt` once it is closed; an open trail's `head->stamp_ns >=
///   points.back().stamp_ns`. `color` is `jetTrailColor` of the effect colour it started with.
struct JetTrail {
    std::uint64_t agent_id = 0;
    std::size_t pod = 0;
    SDL_FColor color{};
    std::deque<JetTrailPoint> points;
    std::optional<JetTrailPoint> head;
    std::uint64_t seen_frame = 0;
};

/// \brief Every jet trail the renderer keeps, and the frame being observed.
struct JetTrailField {
    std::vector<JetTrail> trails;
    std::int64_t frame_ns = 0;
    std::uint64_t frame = 0;
};

/// \brief One firing pod this frame: its index in `suitThrusters(suit)` and its drawn centre (mm,
///   world).
struct JetPodSample {
    std::size_t pod = 0;
    Vec3<double> position_mm;
};

/// \brief One drawable piece of a trail: a frustum from `start_mm` (the older end) to `end_mm`,
///   each end's radius, and the trail's colour with alpha the mean of the two ends' alphas.
struct JetTrailSegment {
    Vec3<double> start_mm;
    Vec3<double> end_mm;
    double start_radius_mm = 0.0;
    double end_radius_mm = 0.0;
    SDL_FColor color{};
};

/// \brief Empties `field`: no trails, `frame_ns` and `frame` 0.
void clearJetTrails(JetTrailField& field);

/// \brief Starts observing the frame at `now_ns`: clears `field` first when `now_ns <
///   field.frame_ns` (time went backwards: a replay seek), then sets `frame_ns = now_ns` and
///   increments `frame`. Equal times (a paused game drawn again) keep every trail.
void beginJetTrailFrame(JetTrailField& field, std::int64_t now_ns);

/// \brief Removes every trail, open or closed, of the agents in `agent_ids`; the rest keep their
///   order. `frame_ns` and `frame` are unchanged; an id with no trail is ignored.
void dropAgentJetTrails(JetTrailField& field, std::span<std::uint64_t const> agent_ids);

/// \brief Records that the pods in `firing` of agent `agent_id` fire this frame, at
///   `field.frame_ns`. Pods of the agent not listed are not touched (they close in
///   `finishJetTrailFrame`).
/// \pre `beginJetTrailFrame` was called for this frame; each `pod` appears at most once in
///   `firing`.
/// \detail For each sample `s`, with `T` the open trail of `(agent_id, s.pod)` if any and `P =
///   {s.position_mm, field.frame_ns}`:
///   - no open `T`: a new trail `{agent_id, s.pod, jetTrailColor(effect), points {P}, head P}`
///     is appended to `field.trails`;
///   - `|s.position_mm - T.head->position_mm| > k_jet_trail_break_mm`: `T` is closed (as in
///     `finishJetTrailFrame`) and a new trail is started as above;
///   - otherwise `T.head = P`, and `P` is appended to `T.points` when `field.frame_ns -
///     T.points.back().stamp_ns >= k_jet_trail_sample_interval_ns`.
///   Every trail touched gets `seen_frame = field.frame`. A trail's colour never changes after it
///   starts.
void observeJetPods(JetTrailField& field, std::uint64_t agent_id, SDL_FColor effect,
                    std::span<JetPodSample const> firing);

/// \brief Ends the frame: closes every open trail not observed this frame and drops what has
///   faded.
/// \detail Closing a trail appends its `head` to `points` when `head->stamp_ns >
///   points.back().stamp_ns`, then sets `head = nullopt`; a closed trail never reopens (the next
///   firing of its pod starts a new trail). Then, per trail, the front point is dropped while
///   `points.size() >= 2` and `field.frame_ns - points[1].stamp_ns >= k_jet_trail_lifetime_ns`
///   (so the oldest kept segment always fades to alpha 0 at its old end); a closed trail left with
///   fewer than 2 points is removed. So a closed trail is gone once its newest point is
///   `k_jet_trail_lifetime_ns` old.
void finishJetTrailFrame(JetTrailField& field);

/// \brief The drawable segments of `field` at `field.frame_ns`, trail by trail in `field.trails`
///   order, oldest segment first.
/// \detail Per trail: one segment per consecutive pair of `points` `(a, b)`, then, for an open
///   trail with `head->stamp_ns > points.back().stamp_ns`, one from `points.back()` to `*head`.
///   A segment from `a` to `b` has `start_mm = a.position_mm`, `end_mm = b.position_mm`,
///   radii `jetTrailRadiusMm(frame_ns - a.stamp_ns)` and `jetTrailRadiusMm(frame_ns -
///   b.stamp_ns)`, and `color` the trail's rgb with alpha `(jetTrailAlpha(frame_ns - a.stamp_ns) +
///   jetTrailAlpha(frame_ns - b.stamp_ns)) / 2`. A segment whose ends coincide, whose radii are
///   both 0 or whose alpha is 0 is left out, so every returned segment has `start_mm != end_mm`,
///   `max(start_radius_mm, end_radius_mm) > 0` and alpha > 0. A trail yields at most
///   `k_jet_trail_lifetime_ns / k_jet_trail_sample_interval_ns + 2` segments. Pure.
/// \todo ISSUE 26-11-18-12 Jet trails: blunt open ends read as hoops and bands
[[nodiscard]] std::vector<JetTrailSegment> jetTrailSegments(JetTrailField const& field);

}  // namespace unbound::render
