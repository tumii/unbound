/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/config/game_config.hpp"

namespace unbound::shell {
struct CameraTrack;  // shell/camera_track.hpp
}  // namespace unbound::shell

namespace unbound::app {

/// \brief The capture's audio sample rate in Hz; every accepted --capture-fps divides it.
inline constexpr int k_capture_sample_rate = 48000;
/// \brief The steady-epoch instant of a capture's video time 0 (any positive base works; fixed so
///   two captures of one replay publish identical views).
inline constexpr std::int64_t k_capture_epoch_base_ns = 1'000'000'000'000;

/// \brief One offline capture of a replay.
struct CaptureOptions {
    std::string dir;                ///< --capture DIR: the output directory
    int fps = 60;                   ///< --capture-fps
    int width = 1920;               ///< --capture-size W
    int height = 1080;              ///< --capture-size H
    std::int64_t from_ns = 0;       ///< --capture-from (ms) in recording ns; default the start
    std::int64_t to_ns = 0;         ///< --capture-to (ms) in recording ns; default the end
    int speed_percent = 100;        ///< --capture-speed
    std::string hud_set = "video";  ///< --capture-hud: the config dir's <set>.hud.cfg
    bool third_person = false;      ///< --capture-view third (default first)
    std::string track_path;         ///< --capture-track FILE; empty: no track
};

/// \brief parseCaptureOptions' result: options exactly when error is empty.
struct CaptureParse {
    std::optional<CaptureOptions> options;
    std::string error;
};

/// \brief Parses the capture flags against a replay whose recording times run over
///   [start_ns, end_ns].
/// \detail `args` is NetConfig::capture_args: each flag followed by its value, a trailing flag
///   alone. Read left to right; every occurrence of a flag is validated, in argv order: a later
///   repeat does not excuse an earlier bad value, and the last valid one is used. The first
///   failure, in this order, becomes `error`:
///   1. Per flag in argv order: a flag other than --capture, --capture-fps, --capture-size,
///      --capture-from, --capture-to, --capture-speed, --capture-hud, --capture-view,
///      --capture-track gives
///      "unknown capture flag '<flag>'"; a flag with no value gives "<flag> needs a value"; a bad
///      value gives "invalid <flag> '<value>'", with these rules:
///      - --capture: non-empty;
///      - --capture-fps: a decimal integer in 1..240 that divides k_capture_sample_rate;
///      - --capture-size: "<W>x<H>", both decimal integers, both even, 64 <= W <= 7680 and
///        64 <= H <= 4320;
///      - --capture-from, --capture-to: a decimal integer (ms; an optional leading '-') with
///        |ms| <= INT64_MAX / 1'000'000, so its ns value fits int64;
///      - --capture-speed: a decimal integer in k_playback_speed_step_percent ..
///        k_playback_speed_max_percent that is a multiple of k_playback_speed_step_percent;
///      - --capture-hud: isValidConfigName;
///      - --capture-view: "first" or "third";
///      - --capture-track: non-empty.
///      A decimal integer is the whole string read by std::from_chars (no '+', no spaces).
///   2. No --capture at all: "capture flags need --capture DIR".
///   3. With from = the --capture-from value * 1'000'000 (else start_ns) and to likewise (else
///      end_ns): unless start_ns <= from < to <= end_ns, "capture span <from/1e6>..<to/1e6> ms is
///      empty or outside the replay's <start_ns/1e6>..<end_ns/1e6> ms" (integer division).
/// \pre start_ns <= end_ns.
[[nodiscard]] CaptureParse parseCaptureOptions(std::vector<std::string> const& args,
                                               std::int64_t start_ns, std::int64_t end_ns);

/// \brief Video time of frame `frame` in ns: floor(frame * 1'000'000'000 / fps).
/// \pre frame >= 0; fps > 0.
[[nodiscard]] std::int64_t captureVideoNs(std::int64_t frame, int fps);

/// \brief The recording time frame `frame` shows:
///   options.from_ns + floor(captureVideoNs(frame, options.fps) * options.speed_percent / 100).
/// \pre frame >= 0; options as parseCaptureOptions returns them.
[[nodiscard]] std::int64_t captureRecordingNs(CaptureOptions const& options, std::int64_t frame);

/// \brief The number of frames: how many frames f >= 0 have captureRecordingNs(options, f) <=
///   options.to_ns (at least 1, since from_ns < to_ns).
/// \pre options as parseCaptureOptions returns them.
[[nodiscard]] std::int64_t captureFrameCount(CaptureOptions const& options);

/// \brief The first audio sample of frame `frame`: frame * k_capture_sample_rate / fps.
/// \pre frame >= 0; fps divides k_capture_sample_rate.
[[nodiscard]] std::int64_t captureSampleIndex(std::int64_t frame, int fps);

/// \brief "<dir>/frame_<frame>.png" with the frame zero-padded to 6 digits (more digits from
///   1'000'000 on), e.g. "out/frame_000042.png".
/// \pre frame >= 0.
[[nodiscard]] std::string captureFramePath(std::string const& dir, std::int64_t frame);

/// \brief Why `dir` cannot take a capture: "--capture: '<dir>' is not an empty directory" when it
///   exists and is not an empty directory (a plain file counts); "--capture: cannot inspect
///   '<dir>': <message>" when the filesystem cannot say whether it exists (e.g. a permission
///   error), <message> the system's error text; nullopt when it does not exist or is an empty
///   directory. Creates nothing.
[[nodiscard]] std::optional<std::string> captureDirError(std::string const& dir);

/// \brief Replaces every hud-domain field of `*config` with `<config_dir>/<set>.hud.cfg`'s: the
///   file parsed with parseGameConfigDomain(ConfigSection::k_hud, text, GameConfig{}), then
///   copyHudDomainFields onto `*config`. A field the file omits therefore becomes the schema
///   default (the default HUD), never `*config`'s previous value; non-hud fields are untouched.
/// \detail Returns "--capture-hud: cannot read <path>" when <path> is not a regular file
///   (missing, a directory, a filesystem error) or cannot be read, and
///   "--capture-hud: <path>: <message>" with the first parse error, else the first warning, when
///   there is one; `*config` is then unchanged. nullopt on success. <path> is
///   "<config_dir>/<set>.hud.cfg".
/// \pre config is non-null; isValidConfigName(set).
[[nodiscard]] std::optional<std::string> applyCaptureHud(std::string const& config_dir,
                                                         std::string const& set,
                                                         GameConfig* config);

/// \brief Sets `*config`'s colour scheme to "canonical" (colorSchemeName(k_canonical)): a capture
///   shows every team in its canonical colours, whatever scheme and colours the player config
///   holds. Every other field is untouched.
/// \pre config is non-null.
void applyCaptureColors(GameConfig* config);

/// \brief loadTrackFile's and loadCaptureTrack's result: a track exactly when error is empty.
struct CaptureTrackLoad {
    std::shared_ptr<shell::CameraTrack const> track;
    std::string error;
};

/// \brief Reads and parses the .track.ubd file at `path`; every message is prefixed "<flag>: ".
/// \detail "<flag>: cannot read <path>" when `path` is not a regular file
///   (std::filesystem::is_regular_file false: missing, a directory, ...) or reading fails;
///   "<flag>: <path>:<line>: <message>" for a parse error of a line and
///   "<flag>: <path>: <message>" for one of line 0 (parseCameraTrack's message). On error `track`
///   is null.
/// \pre path and flag are non-empty.
[[nodiscard]] CaptureTrackLoad loadTrackFile(std::string const& path, std::string const& flag);

/// \brief loadTrackFile(path, "--capture-track").
/// \pre path is non-empty.
[[nodiscard]] CaptureTrackLoad loadCaptureTrack(std::string const& path);

}  // namespace unbound::app
