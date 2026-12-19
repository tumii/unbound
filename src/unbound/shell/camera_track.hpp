/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "unbound/common/types.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {
struct GameMap;
}

// The authored camera track of a replay: the .track.ubd grammar, its parser and the pure evaluator
// that turns recording time and the replay's agents into a camera pose and FOV.
namespace unbound::shell {

/// \brief A camera key's rig: where its eye and target come from.
enum class TrackRig : std::uint8_t { k_pose, k_follow, k_orbit, k_look_at, k_pov, k_chase };
/// \brief How a key is reached from the previous key's rig.
enum class TrackBlend : std::uint8_t { k_cut, k_linear, k_smooth };

/// \brief One line of a .track.ubd file.
struct CameraKey {
    std::int64_t at_ns = 0;  ///< @<ms> in recording ns
    TrackRig rig = TrackRig::k_pose;
    TrackBlend blend = TrackBlend::k_cut;
    std::int64_t blend_ns = 0;   ///< 0 for k_cut
    std::uint64_t agent_id = 0;  ///< follow, orbit, look_at, chase
    Vec3d eye_mm{};           ///< pose, look_at: world mm; follow, chase: (right, forward, up) mm
    Vec3d at_mm{};            ///< pose: world mm; follow, chase: (right, forward, up) mm
    double radius_mm = 0.0;   ///< orbit
    double height_mm = 0.0;   ///< orbit
    double rate_deg_s = 0.0;  ///< orbit
    double phase_deg = 0.0;   ///< orbit (default 0)
    std::optional<double> fov_deg;              ///< nullopt: the caller's default FOV
    std::optional<std::uint64_t> pov_agent_id;  ///< pov only: the agent whose first-person view
                                                ///< the replay camera takes; nullopt: bare pov
    int line = 0;                               ///< 1-based source line
};

/// \brief Below this speed a chased round's frame comes from its last tick's move (mm/s).
inline constexpr double k_chase_min_speed_mm_s = 1000.0;

/// \brief The longest speed ramp a track may ask for: 10 minutes. replay::TimeRemap tabulates a
///   ramp in 1 ms steps, so this bounds that table (600'000 points); a longer ramp is a parse
///   error.
inline constexpr std::int64_t k_max_speed_ramp_ns = 600'000'000'000;

/// \brief One `scoreboard @<ms> on|off` line.
struct ScoreboardKey {
    std::int64_t at_ns = 0;  ///< recording time
    bool on = false;         ///< whether the scoreboard is held open from at_ns on
    bool operator==(ScoreboardKey const&) const = default;
};

/// \brief A parsed .track.ubd file: camera keys, speed keys, summary-close keys and scoreboard
///   keys, each in their own time order.
struct CameraTrack {
    std::vector<CameraKey> keys;                 ///< camera keys, strictly increasing at_ns, >= 1
    std::vector<replay::SpeedKey> speed_keys;    ///< speed keys, strictly increasing at_ns, each
                                                 ///< at_ns + ramp_ns <= the next one's at_ns
    std::vector<std::int64_t> close_summary_ns;  ///< close_summary times in recording ns,
                                                 ///< strictly increasing; may be empty
    std::vector<ScoreboardKey> scoreboard_keys;  ///< strictly increasing at_ns; may be empty
};

/// \brief parseCameraTrack's result: a track exactly when error is empty.
struct CameraTrackParse {
    std::optional<CameraTrack> track;
    int line = 0;       ///< the 1-based line of the error; 0 for an error of the whole file
    std::string error;  ///< the message without a line prefix
};

/// \brief Parses a .track.ubd file.
/// \detail Lines: everything from '#' to the end of a line is a comment; a trailing '\r' is
///   dropped; tokens are separated by spaces and tabs; empty lines are skipped. Line numbers count
///   every line, skipped ones included. Key lines:
///     pose    @<ms> [<blend>] eye <x,y,z> at <x,y,z> [fov <deg>]
///     follow  @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov <deg>]
///     orbit   @<ms> [<blend>] <id> radius <mm> height <mm> rate <deg/s> [phase <deg>] [fov <deg>]
///     look_at @<ms> [<blend>] <id> eye <x,y,z> [fov <deg>]
///     pov     @<ms> [<id>]
///     chase   @<ms> [<blend>] <id> eye <r,f,u> at <r,f,u> [fov <deg>]
///     speed   @<ms> <percent> [ramp <ms>]
///     close_summary @<ms>
///     scoreboard @<ms> on|off
///     <blend> := cut | linear <ms> | smooth <ms>   (absent: cut)
///   Value rules: <ms> after '@' and a blend duration are decimal integers (std::from_chars over
///   the whole token, no sign) that are multiples of 10, the time >= 0 and the duration > 0; a
///   point is three comma-separated finite doubles (from_chars over each whole part); <id> a
///   decimal std::uint64_t; radius finite and > 0; height, rate, phase finite; fov finite in
///   [render::k_fov_hard_min_deg, render::k_fov_hard_max_deg]. Times convert to ns by * 1'000'000;
///   a time whose ns exceed INT64_MAX is an invalid time, and a duration whose key time plus
///   duration in ns exceeds INT64_MAX is an invalid duration. A speed line's <percent> is a
///   decimal integer (from_chars over the whole token, no sign) in
///   [k_playback_speed_step_percent, k_playback_speed_max_percent] and a multiple of
///   k_playback_speed_step_percent; its ramp is a duration under the blend duration's rules and
///   at most k_max_speed_ramp_ns (a longer one is an invalid ramp duration). Speed
///   lines fill `speed_keys` in file order and may stand between camera keys; the speed before
///   the first speed key is the caller's. A close_summary line takes only its time (the same time
///   rules) and fills `close_summary_ns` in file order; like a speed line it may stand between
///   camera keys and is no camera key; the shell closes the open match or map summary screen at
///   that recording time (see CameraTrackState::closed_summary_keys). A scoreboard line takes its
///   time (the same time rules) and the case-sensitive word on or off and fills `scoreboard_keys`
///   in file order; like a speed line it may stand between camera keys and is no camera key.
///   The first failure, reading lines top to bottom and tokens left to right, is the error, with
///   `line` its line:
///   - "unknown key '<word>'" for a first token that is no key name;
///   - "<key> needs @<ms>" (the literal text "@<ms>") when the second token is missing or does
///     not start with '@'; "invalid time '<token>'" for a bad time, <token> the whole token
///     including its leading '@' (e.g. "invalid time '@5'");
///   - "<blend> needs a duration"; "invalid <blend> duration '<token>'";
///   - "<key> needs an agent id"; "invalid agent id '<token>'";
///   - "<key> needs '<word>'" for a missing required keyword (eye, at, radius, height, rate:
///     the line ends or another token stands where it belongs) or its missing value; "invalid point
///     '<token>'"; "invalid <word> '<token>'" for radius, height, rate, phase, fov; an optional
///     `phase` or `fov` keyword at the end of the line with no value after it gives
///     "<key> needs 'phase'" / "<key> needs 'fov'";
///   - pov's optional token after its time is an agent id ("invalid agent id '<token>'", so a
///     blend word after pov gives that message); chase follows follow's rules and messages with
///     "chase" as <key>;
///   - "unexpected '<token>'" for a token left over after the line's form is complete (a token
///     after pov's agent id included);
///   - on a speed line, after its time: "speed needs a percent"; "invalid percent '<token>'";
///     "ramp needs a duration"; "invalid ramp duration '<token>'"; then "unexpected '<token>'";
///   - on a close_summary line, after its time: "unexpected '<token>'"; "close_summary time <ms>
///     is not after the previous close_summary key's <ms>" for a time not after the previous
///     close_summary time (each <ms> a bare decimal count);
///   - on a scoreboard line, after its time: "scoreboard needs 'on' or 'off'" when the line ends;
///     "invalid scoreboard state '<token>'" for any other word; then "unexpected '<token>'";
///     "scoreboard time <ms> is not after the previous scoreboard key's <ms>" for a time not after
///     the previous scoreboard key's (scoreboard keys compared among themselves only);
///   - "time <ms> is not after the previous key's <ms>", here and below each <ms> a bare decimal
///     millisecond count (no '@'); this and the next two compare a camera key with the previous
///     camera key only, speed keys taking no part;
///   - "key at <ms> starts before the blend of line <n> ends at <ms>" (the previous key's
///     at + blend > this key's at; equal is allowed);
///   - "a blend cannot start from pov" for a linear or smooth key right after a pov key;
///   - "speed time <ms> is not after the previous speed key's <ms>" and "speed key at <ms> starts
///     before the ramp of line <n> ends at <ms>" (the previous speed key's at + ramp > this key's
///     at; equal is allowed), comparing a speed key with the previous speed key only.
///   A file without a camera key line (speed, close_summary and scoreboard lines alone included)
///   gives line 0, "the track has no camera key". On error `track` is nullopt.
[[nodiscard]] CameraTrackParse parseCameraTrack(std::string_view text);

/// \brief What a track draws on one frame.
struct CameraTrackShot {
    CameraPose pose;
    double fov_deg = 90.0;
};

/// \brief The shot `track` draws at recording time `recording_ns`.
/// \detail For an agent of `agents` (found by spawn.agent_id): anchor = lerpPoint(
///   live.body.prev_position, live.body.position, agent_frac) in mm, yaw =
///   yawFromQuantum(live.look.view_yaw), centre = anchor + (0, 0, suitCapsule(spawn.suit_type)
///   .heightMm() / 2 in mm). A key's rig at t yields (eye, target, fov = key.fov_deg or
///   default_fov_deg), or nothing when its agent is absent or the rig is k_pov:
///   - k_pose: (eye_mm, at_mm);
///   - k_follow: (bodyFramePoint(anchor, yaw, eye_mm), bodyFramePoint(anchor, yaw, at_mm));
///   - k_orbit: theta = (phase_deg + rate_deg_s * (t - at_ns) / 1e9) in degrees;
///     eye = centre + (radius cos theta, radius sin theta, height_mm), target = centre;
///   - k_look_at: (eye_mm, centre);
///   - k_chase: key tick = world_tick - floor((recording_ns - at_ns) / k_physics_tick_ns) ticks;
///     the round is the projectile of `projectiles` with the largest spawn.id among those with
///     spawn.owner == agent_id and spawn.spawn_timestamp <= key tick (none: nothing). anchor =
///     lerpPoint(live.prev_position, live.position, agent_frac) in mm; forward = unit velocity
///     when |velocity| >= k_chase_min_speed_mm_s, else unit (position - prev_position) when that
///     is >= 1 mm long, else nothing; right = unit(forward x (0,0,1)), or (1,0,0) when that cross
///     product is shorter than 1e-6; up = right x forward; eye = anchor + eye_mm.x right +
///     eye_mm.y forward + eye_mm.z up, target likewise from at_mm.
///   The shot: k = the last key with at_ns <= recording_ns (none: nullopt). Key k of rig k_pov:
///   nullopt. cur = key k's rig; when key k's blend is linear or smooth, k > 0 and recording_ns <
///   at_ns + blend_ns: prev = key k-1's rig, u = (recording_ns - at_ns) / blend_ns, w = u
///   (linear) or u*u*(3 - 2u) (smooth), and eye, target and fov are prev + (cur - prev) * w; when
///   only one of prev and cur exists it is used alone; when neither, nullopt. Then pose =
///   lookAtCameraPose(eye, target) (nullopt from it: nullopt). With a map, a `follow`, `orbit`
///   or `chase` key's eye is ui::clippedTrackEye(*map, eye, target) before the blend, so a blend
///   interpolates clipped eyes; `pose`, `look_at` and `pov` keys are never clipped. Without a
///   map no eye is clipped. A nullopt shot leaves the replay's own first-person view, so a key
///   whose agent has left the world (dead or respawning) falls back to the first person until the
///   agent is back; a `pose` key holds a shot instead. Pure.
/// \pre track came from parseCameraTrack; a non-null `map` passes validateLayerOrder;
///   0 <= agent_frac <= 1; default_fov_deg is finite;
///   recording_ns >= the active key's at_ns implies world_tick is the tick shown at recording_ns.
[[nodiscard]] std::optional<CameraTrackShot> cameraTrackShot(
    CameraTrack const& track, std::int64_t recording_ns, std::vector<PlayerState> const& agents,
    std::vector<ProjectileState> const& projectiles, TickPoint world_tick, double agent_frac,
    double default_fov_deg, GameMap const* map = nullptr);

/// \brief The agent whose first-person view the track asks for at `recording_ns`: the
///   pov_agent_id of the last key with at_ns <= recording_ns when that key is a pov key with an
///   agent; nullopt otherwise (no key yet, a bare pov, any other rig). Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] std::optional<std::uint64_t> trackPovAgent(CameraTrack const& track,
                                                         std::int64_t recording_ns);

/// \brief The interactive preview's per-session track state.
struct CameraTrackState {
    bool released = false;               ///< a spectator, speed or fly key handed control back
    std::optional<int> last_speed_sent;  ///< the track's last k_set_speed not yet seen applied
    /// \todo ISSUE 26-12-17-08 close_summary track key: unstated limits and no shell test
    std::size_t closed_summary_keys = 0;  ///< how many of the track's close_summary keys have
                                          ///< already closed the summary screen
};

/// \brief The playback speed the track asks for at `recording_ns`, snapped to a playback step:
///   snappedPlaybackPercent(lround(replay::speedPercentAt(track.speed_keys, 100, recording_ns))).
///   nullopt when the track has no speed keys; 100 before the first speed key, the key's percent
///   in a constant stretch, a step between a ramp's two ends inside it. Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] std::optional<int> trackSpeedPercent(CameraTrack const& track,
                                                   std::int64_t recording_ns);

/// \brief How many close_summary keys of `track` have a time <= `recording_ns`: the count of
///   leading entries of track.close_summary_ns that are <= recording_ns. 0 for a track without
///   such keys. Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] std::size_t trackSummaryCloses(CameraTrack const& track, std::int64_t recording_ns);

/// \brief Whether the track holds the scoreboard open at `recording_ns`: the `on` of the last
///   entry of track.scoreboard_keys with at_ns <= recording_ns; false before the first entry and
///   for a track without entries. Pure.
/// \pre track came from parseCameraTrack.
[[nodiscard]] bool trackScoreboardShown(CameraTrack const& track, std::int64_t recording_ns);

/// \brief The recording time a replay frame shows: playback.position_ns - k_physics_tick_ns +
///   llround(sub_tick_frac * k_physics_tick_ns). Exact for a capture frame (its views come from
///   ReplayCaptureFeed::showAt); an approximation for interactive playback.
/// \pre 0 <= sub_tick_frac <= 1.
[[nodiscard]] std::int64_t displayedRecordingNs(PlaybackView const& playback, double sub_tick_frac);

}  // namespace unbound::shell
