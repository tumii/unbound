/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/common/playback_speed.hpp"

// The map between a capture's video time and a replay's recording time when the replay speed
// changes over recording time: speed keys, the speed function and its exact integer remap.
namespace unbound::replay {

/// \brief One speed change over recording time: from at_ns on the replay runs at `percent`,
///   reached over ramp_ns from the speed before it (0: at once).
struct SpeedKey {
    std::int64_t at_ns = 0;
    int percent = 100;
    std::int64_t ramp_ns = 0;
    bool operator==(SpeedKey const&) const = default;
};

/// \brief The speed s(recording_ns) in percent over `keys` with `base_percent` before the first
///   key, the rule TimeRemap's \detail states (fractional inside a ramp). Builds no table; pure.
/// \pre keys and base_percent satisfy TimeRemap's constructor precondition.
[[nodiscard]] double speedPercentAt(std::vector<SpeedKey> const& keys, int base_percent,
                                    std::int64_t recording_ns);

/// \brief The map between a capture's video time (ns from the capture's first frame) and the
///   replay's recording time when the replay speed changes over recording time.
/// \detail Speed s(t) (percent) at recording time t: with k the last key whose at_ns <= t,
///   base_percent when there is none; while t < k.at_ns + k.ramp_ns,
///   p + (k.percent - p) * S((t - k.at_ns) / k.ramp_ns) with S(u) = u*u*(3 - 2u) and p the
///   previous key's percent (base_percent for the first key); else k.percent. A key at or before
///   from_ns therefore sets the speed from from_ns on.
///   Video time V(t) is the integral of 100 / s over [from_ns, t] in ns, split at from_ns and at
///   every key's at_ns and at_ns + ramp_ns after from_ns into stretches:
///   - a stretch where s is constant: V(t) = V(b) + floor((t - b) * 100 / s), b its start;
///   - a ramp stretch: the midpoint rule on 1 ms steps from b (the last step shorter when the
///     stretch is not a whole number of ms), linear between steps, plus V(b), floored;
///   - t < from_ns: floor((t - from_ns) * 100 / s(from_ns)), rounded toward negative infinity;
///     exact integer floor division when no ramp runs at from_ns; when from_ns lies inside a
///     ramp, s(from_ns) is fractional and the division and floor are done in double.
///   V(b) of each stretch is the previous stretch's V at b, an integer (V(from_ns) = 0).
///   Recording time R(v) for v >= 0 inverts V stretch by stretch (in the last stretch whose
///   V(b) <= v): in a constant stretch b + floor((v - V(b)) * s / 100); in a ramp stretch the
///   linear inverse within the table step holding v, floored. Consequences the callers rely on:
///   - with no keys, V(t) = floor((t - from_ns) * 100 / base_percent) (toward negative infinity)
///     and R(v) = from_ns + floor(v * base_percent / 100);
///   - V and R are non-decreasing and V(R(v)) <= v; R(V(t)) is within s(t) / 100 ns below t on a
///     constant stretch.
///   Immutable after construction; copyable.
class TimeRemap {
   public:
    /// \brief The remap of `keys` from recording time `from_ns`, at `base_percent` before the
    ///   first key.
    /// \pre base_percent and every key's percent are in [k_playback_speed_step_percent,
    ///   k_playback_speed_max_percent] and multiples of the step; keys are in strictly increasing
    ///   at_ns; every ramp_ns >= 0; every key's at_ns + ramp_ns <= the next key's at_ns.
    ///   Violations are undefined.
    TimeRemap(std::vector<SpeedKey> keys, std::int64_t from_ns, int base_percent);

    /// \brief from_ns as constructed.
    [[nodiscard]] std::int64_t fromNs() const;

    /// \brief speedPercentAt(keys, base_percent, recording_ns), for any recording_ns.
    [[nodiscard]] double percentAt(std::int64_t recording_ns) const;

    /// \brief V(recording_ns): the video ns at which the capture shows `recording_ns` (negative
    ///   before from_ns).
    /// \pre recording_ns - from_ns does not overflow V's products (|span| below 2^62 / 2000 ns).
    [[nodiscard]] std::int64_t videoNsAt(std::int64_t recording_ns) const;

    /// \brief R(video_ns): the recording time the capture shows at `video_ns`.
    /// \pre video_ns >= 0, within the same overflow bound.
    [[nodiscard]] std::int64_t recordingNsAt(std::int64_t video_ns) const;

   private:
    /// \brief One stretch of constant speed or of one ramp, from begin_ns to the next stretch.
    struct Stretch {
        std::int64_t begin_ns = 0;
        std::int64_t video_begin_ns = 0;  ///< V(begin_ns)
        int percent = 0;                  ///< the constant speed; 0 for a ramp stretch
        std::vector<std::int64_t> steps;  ///< ramp: recording ns of each table point, b first
        std::vector<double> video;        ///< ramp: video ns since b at each table point
    };

    /// \brief The index of the last stretch whose begin_ns <= recording_ns.
    /// \pre recording_ns >= from_ns.
    [[nodiscard]] std::size_t stretchAtRecording(std::int64_t recording_ns) const;

    std::vector<SpeedKey> m_keys;
    std::int64_t m_from_ns = 0;
    int m_base_percent = 100;
    std::vector<Stretch> m_stretches;
};

}  // namespace unbound::replay
