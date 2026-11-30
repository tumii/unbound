# PLAN-replay-speed-remap: speed keys in the .track grammar and the video-to-recording time remap

Status: ready
Pair: normal
Backlog source: docs/backlog/ZZZ-housekeeping.md (scratchpad line "hype trailers from generated recordings => video, all by ai"). Runway part 4b-1. It comes after the camera track (merged); PLAN-replay-speed-capture (4b-2) wires it into the capture.
Concept sources: guidance/unbound - spectating.csv row "watched how?: external demo player ... (including fast forward, rewind etc.)". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer.

## Goal

A trailer shot slows down into the clutch moment and speeds back up, eased, not in steps. This plan adds two things:
- `speed` lines to the `.track` grammar;
- a pure, exact map between video time and recording time over those keys.

PLAN-replay-speed-capture then makes the capture use the map. The split keeps each plan within two modules.

## Scope

- In:
  - **`//src/unbound/replay:time_remap`**, a new pure leaf: `SpeedKey`, the free function `speedPercentAt` (used per frame by the interactive preview, PLAN-replay-track-preview), and `TimeRemap`, with the speed at a recording time, the video time of a recording time, and the recording time of a video time.
  - **`shell/camera_track`:** `speed @<ms> <percent> [ramp <ms>]` lines parsed into `CameraTrack::speed_keys`.
- Out:
  - **The capture using the remap:** feed stamps and pitch, `CaptureRun` frame times and frame count. That is PLAN-replay-speed-capture.
  - **The interactive player** (plan 4c).
  - **Reverse or zero speed in a track.**
  - **Orbit rate in video time.** `orbit` keeps turning per recording second, so it slows with the replay; see the follow-ups.

Until PLAN-replay-speed-capture lands, the capture parses speed lines but does not apply them.

## Current state

- **`shell/camera_track.hpp`** (`//src/unbound/shell:camera_track`, 17 dependents):
  - `CameraTrack{std::vector<CameraKey> keys}`;
  - `parseCameraTrack(std::string_view)` returns `CameraTrackParse{track, line, error}`.

  The grammar and every error message are in its Doxygen (~45-90): comments, CRLF, `@<ms>` as a decimal multiple of 10 converted by `* 1'000'000` with an INT64 overflow check, and the first failure top to bottom. A file with no key line gives line 0, "the track has no camera key". Today a `speed` line gives "unknown key 'speed'".
- **`unbound/common/playback_speed.hpp`** (`//unbound/common:playback_speed`): `k_playback_speed_step_percent` (5), `k_playback_speed_max_percent` (400), and `snappedPlaybackPercent`. `--capture-speed` accepts the multiples of the step in step..max (`app/replay_capture.cpp` ~77-84). `replay::PlaybackClock::setSpeed` snaps to those (`replay/playback_clock.hpp` ~36-39).
- **Capture times today** (`app/replay_capture.cpp` ~144-156):
  - `captureVideoNs(f, fps) = f * 1e9 / fps`;
  - `captureRecordingNs(options, f) = from_ns + captureVideoNs(f) * speed_percent / 100`;
  - `ReplayCaptureFeed::stampNs(t) = epoch_base + floorDiv((t - from_ns) * 100, speed_percent)` (`session/replay_capture_feed.cpp` ~29-31).

  The remap must reproduce these exactly when it has no keys (PLAN-replay-speed-capture relies on it).
- **Replay module.** `src/unbound/replay/` holds `//src/unbound/replay:playback` (clock, reader, interpolate). `shell -> replay` and `session -> replay` are allowed edges (`scripts/dependency_rules.txt`).

## Design

### Speed function (engineering choices)

- **Speed s(t).** At recording time t, with k the last key whose `at_ns` ≤ t:
  - no such key: `base_percent`;
  - while `t < at + ramp`: `p + (percent − p) · S((t − at) / ramp)`, with S(u) = u²(3 − 2u) (smoothstep: zero slope at both ends, so the slow motion eases in and out) and p the speed before key k, which is the previous key's percent, or `base_percent` for the first key;
  - otherwise the key's `percent`.
- **Video time.** V(t) = ∫ from `from_ns` to t of 100 / s, in ns.
  - **Constant stretches** (no ramp running) are computed exactly in integers: V(t) = V(b) + floor((t − b) · 100 / s), with b the stretch's start. So a remap without keys gives V(t) = floor((t − from) · 100 / base), today's stamp formula.
  - **Ramp stretches** use the midpoint rule on 1 ms steps from the stretch's start (the last step may be shorter), as a cumulative table built in the constructor. Between steps V is linear, then floored.
- **Recording time.** R(v) inverts V piecewise:
  - constant stretch: b + floor((v − V(b)) · s / 100), so a remap without keys gives `from + floor(v · base / 100)`, today's `captureRecordingNs`;
  - ramp: the linear inverse of the table step that holds v, floored.
- **Before `from_ns`:** V(t) = floor((t − from) · 100 / s(from)), rounded toward −∞. The feed stamps one pre-roll point before `from`.

### Grammar addition (`shell/camera_track.hpp`)

```
speed @<ms> <percent> [ramp <ms>]
```

- **Values:**
  - `<percent>` is a decimal integer (from_chars over the whole token, no sign) in [k_playback_speed_step_percent, k_playback_speed_max_percent] and a multiple of the step, which is `--capture-speed`'s rule;
  - `ramp` is a decimal integer > 0 and a multiple of 10, converted with the time's overflow rule.
- **Ordering.** Speed keys form their own sequence, in strictly increasing time; they may sit between camera keys in the file.
- **Ramps.** A speed key may not start before the previous speed key's ramp ends (equality allowed).
- **Speed before the first key** is the capture's `--capture-speed`, applied by PLAN-replay-speed-capture.
- **A track still needs one camera key.** A speed-only shot writes `pov @0`, and "the track has no camera key" is unchanged.
- **Messages:**
  - `speed needs @<ms>` and `invalid time '<token>'` reuse the camera keys' rule;
  - `speed needs a percent`, `invalid percent '<token>'`;
  - `ramp needs a duration`, `invalid ramp duration '<token>'`;
  - `unexpected '<token>'`;
  - `speed time <ms> is not after the previous speed key's <ms>`;
  - `speed key at <ms> starts before the ramp of line <n> ends at <ms>`.

  The camera ordering messages now say "the previous camera key". Their text is unchanged ("time <ms> is not after the previous key's <ms>"); only the Doxygen says that speed keys do not take part.

### Public API sketch

`src/unbound/replay/time_remap.hpp`, target `//src/unbound/replay:time_remap` (srcs `time_remap.cpp`, deps `//unbound/common:playback_speed`, public visibility):

```cpp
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
///   previous key's percent (base_percent for the first key); else k.percent.
///   Video time V(t) is the integral of 100 / s over [from_ns, t] in ns, split at from_ns and at
///   every key's at_ns and at_ns + ramp_ns after from_ns into stretches:
///   - a stretch where s is constant: V(t) = V(b) + floor((t - b) * 100 / s), b its start;
///   - a ramp stretch: the midpoint rule on 1 ms steps from b (the last step shorter when the
///     stretch is not a whole number of ms), linear between steps, plus V(b), floored;
///   - t < from_ns: floor((t - from_ns) * 100 / s(from_ns)), rounded toward negative infinity.
///   Recording time R(v) for v >= 0 inverts V stretch by stretch: in a constant stretch
///   b + floor((v - V(b)) * s / 100); in a ramp stretch the linear inverse within the table step
///   holding v, floored. Consequences the callers rely on:
///   - with no keys, V(t) = floor((t - from_ns) * 100 / base_percent) (toward negative infinity)
///     and R(v) = from_ns + floor(v * base_percent / 100);
///   - V and R are non-decreasing; R(V(t)) is within s(t) / 100 ns below t on a constant
///     stretch.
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
};

}  // namespace unbound::replay
```

`shell/camera_track.hpp`: `#include "src/unbound/replay/time_remap.hpp"`, and `:camera_track` gains the dep `//src/unbound/replay:time_remap`.

```cpp
struct CameraTrack {
    std::vector<CameraKey> keys;               ///< camera keys, strictly increasing at_ns, >= 1
    std::vector<replay::SpeedKey> speed_keys;  ///< speed keys, strictly increasing at_ns, each
                                               ///< at_ns + ramp_ns <= the next one's at_ns
};
```

The `parseCameraTrack` Doxygen gains these items:
- the line form `speed @<ms> <percent> [ramp <ms>]`;
- the value rules of "Grammar addition" above;
- the six speed messages, in the token order given there;
- that camera ordering compares camera keys only, and speed ordering speed keys only;
- that a key line of either kind counts as a line, but "the track has no camera key" needs a camera key.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `shell/camera_track.hpp` (one field, one include) | `//src/unbound/shell:camera_track` | 17 |
| `replay/time_remap.hpp` (new) | `//src/unbound/replay:time_remap` | 0 |

- **Files:** 6: `replay/time_remap.hpp`, `time_remap.cpp`, `src/unbound/replay/BUILD.bazel`, `shell/camera_track.hpp`, `camera_track.cpp`, `src/unbound/shell/BUILD.bazel`.
- **Modules:** replay and shell.
- **Coder turns:** about 50-70.

### Derived data

None. There is no wire, snapshot, map or config change. The capture's output is unchanged until PLAN-replay-speed-capture.

## Acceptance criteria

1. The build, `tools/run_tests.sh` and the three merge-gate scripts are green.
2. A `TimeRemap` without keys gives `videoNsAt(t) == floorDiv((t − from) · 100, base)` and `recordingNsAt(v) == from + v · base / 100`, for each base in {5, 25, 100, 400} and t before, at and after `from`.
3. A key without a ramp at T > from:
   - before T, V is the base formula;
   - at and after T, V(t) = V(T) + floor((t − T) · 100 / percent);
   - R is likewise piecewise.
4. A ramp from p to q over [T, T + L]:
   - `percentAt` is p at T, q from T + L on, (p + q) / 2 at T + L/2, and monotone in between;
   - V(T + L) − V(T) lies between L · 100 / max(p, q) and L · 100 / min(p, q) (± 1 ns);
   - a 100→25 ramp and a 25→100 ramp of the same L take the same video time (± 1 ns);
   - for a 300 ms 100→25 ramp, V(T + L) − V(T) is within 1 µs of a 1 µs-step midpoint reference sum.
5. For random times over remaps with ramps: V and R are non-decreasing, and V(R(v)) ≤ v.
6. `parseCameraTrack`:
   - accepts speed lines with and without `ramp`, interleaved with camera keys, filling `speed_keys` in file order;
   - rejects each speed failure with its message and line;
   - a speed-only file gives "the track has no camera key";
   - every existing camera-track test stays green.

## Test contract

- **`TimeRemap`.** Name relations, not catalogue literals, except the formulas above, which are the documented contract.
  - Classes: no keys; one step key; a key before `from` (its speed applies from `from`); a ramp; a ramp that `from` falls inside; two consecutive ramps meeting exactly (`at + ramp == next at`).
  - Boundaries: t = from − 1, from, from + 1; the key's T − 1, T, T + 1; the ramp's end ± 1 ns.
  - The `percentAt` midpoint value is (p + q) / 2 because S(0.5) = 0.5.
  - `speedPercentAt(keys, base, t) == TimeRemap(keys, from, base).percentAt(t)` for every class above, for any `from`.
  - Precondition violations are undefined; do not test them.
- **`parseCameraTrack`.**
  - percent 5 and 400 are accepted; 0, 3, 405 and -5 are rejected;
  - ramp 10 is accepted; 0 and 15 are rejected;
  - a ramp ending exactly at the next speed key is accepted, and 10 ms later is rejected;
  - equal speed times are rejected;
  - a speed key at the same time as a camera key is accepted;
  - each message once.
- **Must not be tested:** the 1 ms table's internals beyond criterion 4, and float summation order.
- **No smoke scenario here.** The end-to-end smoke is PLAN-replay-speed-capture's P-REP-24.

## Playtest steps

None. Nothing is visible until PLAN-replay-speed-capture.

## Sequencing

1. `replay/time_remap.hpp`, `time_remap.cpp` and the `:time_remap` target.
2. `shell/camera_track.hpp` (include, field, Doxygen), `camera_track.cpp` (the speed line and its checks), and the `:camera_track` dep.

Each step builds on its own. Step 2 shares no file with PLAN-replay-speed-capture except `camera_track.hpp`, which that plan only reads.

## Open questions

None.

## Out of scope / follow-ups

- **PLAN-replay-speed-capture (4b-2, next):** the feed and `CaptureRun` take the remap; `main` passes the track's speed keys.
- **Orbit in video time.** For a bullet-time look, the camera keeps orbiting at full speed while the replay crawls. That would be an `orbit ... clock video` option and needs the shell to see video time (`FrameInputs::now_ns` is video time in a capture).
- **Plan 4c, live preview.**

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source:
  - 5, 400 and the step from `playback_speed.hpp`;
  - the 10 ms grid from the track grammar;
  - the 1 ms integration step: a midpoint error estimate of about 10 ns for the 300 ms 100→25 ramp of criterion 4, so 1 µs has margin.
- [x] Every "Current state" claim is cited from code read at `c572026`.
- [x] No geometric premise; derived data: none.
- [x] No playtest ID needed; no issue named; no "with tests" in coder steps.
- [x] New edges `shell -> replay` (allowed) and `replay:time_remap -> common` (allowed); no cycle.
- [x] Blast radius filled in; 6 files in 2 modules.
- [x] Simulation untouched.
- [x] Acceptance criteria and test contract cover both "In" lines.
- [x] Open questions empty.
