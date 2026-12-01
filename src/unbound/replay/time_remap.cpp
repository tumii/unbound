/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/time_remap.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace unbound::replay {

namespace {

constexpr std::int64_t k_table_step_ns = 1'000'000;

/// \brief a / b rounded toward negative infinity.
/// \pre b > 0.
std::int64_t floorDiv(std::int64_t a, std::int64_t b) {
    std::int64_t const q = a / b;
    return (a % b != 0 && a < 0) ? q - 1 : q;
}

/// \brief The index of the last key whose at_ns <= t; keys.size() when there is none.
std::size_t lastKeyAt(std::vector<SpeedKey> const& keys, double t) {
    auto const it = std::upper_bound(keys.begin(), keys.end(), t, [](double v, SpeedKey const& k) {
        return v < static_cast<double>(k.at_ns);
    });
    return it == keys.begin() ? keys.size() : static_cast<std::size_t>(it - keys.begin() - 1);
}

/// \brief speedPercentAt over a fractional recording time.
double speedAt(std::vector<SpeedKey> const& keys, int base_percent, double t) {
    std::size_t const k = lastKeyAt(keys, t);
    if (k == keys.size()) {
        return base_percent;
    }
    SpeedKey const& key = keys[k];
    double const ramp_end = static_cast<double>(key.at_ns) + static_cast<double>(key.ramp_ns);
    if (key.ramp_ns > 0 && t < ramp_end) {
        double const p = k == 0 ? base_percent : keys[k - 1].percent;
        double const u = (t - static_cast<double>(key.at_ns)) / static_cast<double>(key.ramp_ns);
        return p + (key.percent - p) * (u * u * (3.0 - 2.0 * u));
    }
    return key.percent;
}

/// \brief The constant speed from `t` on when no ramp runs at `t`; 0 when one does.
int constantPercentAt(std::vector<SpeedKey> const& keys, int base_percent, std::int64_t t) {
    std::size_t const k = lastKeyAt(keys, static_cast<double>(t));
    if (k == keys.size()) {
        return base_percent;
    }
    SpeedKey const& key = keys[k];
    return t < key.at_ns + key.ramp_ns ? 0 : key.percent;
}

}  // namespace

double speedPercentAt(std::vector<SpeedKey> const& keys, int base_percent,
                      std::int64_t recording_ns) {
    return speedAt(keys, base_percent, static_cast<double>(recording_ns));
}

TimeRemap::TimeRemap(std::vector<SpeedKey> keys, std::int64_t from_ns, int base_percent)
    : m_keys(std::move(keys)), m_from_ns(from_ns), m_base_percent(base_percent) {
    std::vector<std::int64_t> bounds{m_from_ns};
    for (SpeedKey const& key : m_keys) {
        for (std::int64_t const b : {key.at_ns, key.at_ns + key.ramp_ns}) {
            if (b > m_from_ns) {
                bounds.push_back(b);
            }
        }
    }
    std::sort(bounds.begin(), bounds.end());
    bounds.erase(std::unique(bounds.begin(), bounds.end()), bounds.end());
    std::int64_t video_ns = 0;
    for (std::size_t i = 0; i < bounds.size(); ++i) {
        Stretch stretch;
        stretch.begin_ns = bounds[i];
        stretch.video_begin_ns = video_ns;
        stretch.percent = constantPercentAt(m_keys, m_base_percent, bounds[i]);
        if (i + 1 < bounds.size()) {
            std::int64_t const end = bounds[i + 1];
            if (stretch.percent != 0) {
                video_ns += (end - stretch.begin_ns) * 100 / stretch.percent;
            } else {
                stretch.steps.push_back(stretch.begin_ns);
                stretch.video.push_back(0.0);
                for (std::int64_t t = stretch.begin_ns; t < end;) {
                    std::int64_t const next = std::min(end, t + k_table_step_ns);
                    double const mid = (static_cast<double>(t) + static_cast<double>(next)) / 2.0;
                    double const s = speedAt(m_keys, m_base_percent, mid);
                    stretch.steps.push_back(next);
                    stretch.video.push_back(stretch.video.back() +
                                            static_cast<double>(next - t) * 100.0 / s);
                    t = next;
                }
                video_ns += static_cast<std::int64_t>(std::floor(stretch.video.back()));
            }
        }
        m_stretches.push_back(std::move(stretch));
    }
}

std::int64_t TimeRemap::fromNs() const { return m_from_ns; }

double TimeRemap::percentAt(std::int64_t recording_ns) const {
    return speedPercentAt(m_keys, m_base_percent, recording_ns);
}

std::size_t TimeRemap::stretchAtRecording(std::int64_t recording_ns) const {
    auto const it = std::upper_bound(
        m_stretches.begin(), m_stretches.end(), recording_ns,
        [](std::int64_t t, Stretch const& stretch) { return t < stretch.begin_ns; });
    return static_cast<std::size_t>(it - m_stretches.begin() - 1);
}

std::int64_t TimeRemap::videoNsAt(std::int64_t recording_ns) const {
    std::int64_t const span = recording_ns - m_from_ns;
    if (span < 0) {
        Stretch const& first = m_stretches.front();
        if (first.percent != 0) {
            return floorDiv(span * 100, first.percent);
        }
        double const s = percentAt(m_from_ns);
        return static_cast<std::int64_t>(std::floor(static_cast<double>(span) * 100.0 / s));
    }
    Stretch const& stretch = m_stretches[stretchAtRecording(recording_ns)];
    if (stretch.percent != 0) {
        return stretch.video_begin_ns + (recording_ns - stretch.begin_ns) * 100 / stretch.percent;
    }
    auto const it = std::upper_bound(stretch.steps.begin(), stretch.steps.end(), recording_ns);
    std::size_t const j = static_cast<std::size_t>(it - stretch.steps.begin() - 1);
    double const fraction = static_cast<double>(recording_ns - stretch.steps[j]) /
                            static_cast<double>(stretch.steps[j + 1] - stretch.steps[j]);
    double const video = stretch.video[j] + (stretch.video[j + 1] - stretch.video[j]) * fraction;
    return stretch.video_begin_ns + static_cast<std::int64_t>(std::floor(video));
}

std::int64_t TimeRemap::recordingNsAt(std::int64_t video_ns) const {
    auto const found = std::upper_bound(
        m_stretches.begin(), m_stretches.end(), video_ns,
        [](std::int64_t v, Stretch const& stretch) { return v < stretch.video_begin_ns; });
    Stretch const& stretch = *(found - 1);
    std::int64_t const rel = video_ns - stretch.video_begin_ns;
    if (stretch.percent != 0) {
        return stretch.begin_ns + rel * stretch.percent / 100;
    }
    double const target = static_cast<double>(rel);
    auto const it = std::upper_bound(stretch.video.begin(), stretch.video.end(), target);
    std::size_t const j = std::min(static_cast<std::size_t>(it - stretch.video.begin() - 1),
                                   stretch.video.size() - 2);
    double const fraction = (target - stretch.video[j]) / (stretch.video[j + 1] - stretch.video[j]);
    double const t = static_cast<double>(stretch.steps[j]) +
                     fraction * static_cast<double>(stretch.steps[j + 1] - stretch.steps[j]);
    return std::clamp(static_cast<std::int64_t>(std::floor(t)), stretch.steps[j],
                      stretch.steps[j + 1] - 1);
}

}  // namespace unbound::replay
