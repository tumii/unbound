/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/replay_capture.hpp"

#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/hot_reload.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "unbound/common/playback_speed.hpp"

namespace unbound::app {

namespace {

constexpr std::int64_t k_ns_per_ms = 1'000'000;
constexpr std::int64_t k_ns_per_s = 1'000'000'000;
constexpr std::int64_t k_capture_ms_max = std::numeric_limits<std::int64_t>::max() / k_ns_per_ms;
constexpr int k_capture_fps_max = 240;
constexpr int k_capture_size_min = 64;
constexpr int k_capture_width_max = 7680;
constexpr int k_capture_height_max = 4320;

/// \brief `text` as a whole-string decimal integer read by std::from_chars, nullopt otherwise.
template <typename Int>
std::optional<Int> parseDecimal(std::string_view text) {
    Int value = 0;
    auto const [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

/// \brief Whether `value` is a valid --capture-size "<W>x<H>"; stores W and H into `*options`
///   when it is.
bool parseCaptureSize(std::string_view value, CaptureOptions* options) {
    std::size_t const x = value.find('x');
    if (x == std::string_view::npos) return false;
    std::optional<int> const width = parseDecimal<int>(value.substr(0, x));
    std::optional<int> const height = parseDecimal<int>(value.substr(x + 1));
    if (!width || !height) return false;
    if (*width % 2 != 0 || *height % 2 != 0) return false;
    if (*width < k_capture_size_min || *width > k_capture_width_max) return false;
    if (*height < k_capture_size_min || *height > k_capture_height_max) return false;
    options->width = *width;
    options->height = *height;
    return true;
}

/// \brief Applies one capture flag and its value to `*options` and the span fields; false when
///   the value is invalid for the flag.
/// \pre `flag` is one of the known capture flags.
bool applyCaptureFlag(std::string const& flag, std::string const& value, CaptureOptions* options,
                      std::optional<std::int64_t>* from_ms, std::optional<std::int64_t>* to_ms) {
    if (flag == "--capture") {
        if (value.empty()) return false;
        options->dir = value;
        return true;
    }
    if (flag == "--capture-fps") {
        std::optional<int> const fps = parseDecimal<int>(value);
        if (!fps || *fps < 1 || *fps > k_capture_fps_max || k_capture_sample_rate % *fps != 0) {
            return false;
        }
        options->fps = *fps;
        return true;
    }
    if (flag == "--capture-size") return parseCaptureSize(value, options);
    if (flag == "--capture-from" || flag == "--capture-to") {
        std::optional<std::int64_t> const ms = parseDecimal<std::int64_t>(value);
        if (!ms || *ms > k_capture_ms_max || *ms < -k_capture_ms_max) return false;
        *(flag == "--capture-from" ? from_ms : to_ms) = *ms;
        return true;
    }
    if (flag == "--capture-speed") {
        std::optional<int> const speed = parseDecimal<int>(value);
        if (!speed || *speed < k_playback_speed_step_percent ||
            *speed > k_playback_speed_max_percent || *speed % k_playback_speed_step_percent != 0) {
            return false;
        }
        options->speed_percent = *speed;
        return true;
    }
    if (flag == "--capture-hud") {
        if (!isValidConfigName(value)) return false;
        options->hud_set = value;
        return true;
    }
    if (flag == "--capture-track") {
        if (value.empty()) return false;
        options->track_path = value;
        return true;
    }
    if (value != "first" && value != "third") return false;
    options->third_person = value == "third";
    return true;
}

/// \brief Whether `flag` is one of the nine capture flags parseCaptureOptions knows.
bool isCaptureFlag(std::string const& flag) {
    return flag == "--capture" || flag == "--capture-fps" || flag == "--capture-size" ||
           flag == "--capture-from" || flag == "--capture-to" || flag == "--capture-speed" ||
           flag == "--capture-hud" || flag == "--capture-view" || flag == "--capture-track";
}

}  // namespace

CaptureParse parseCaptureOptions(std::vector<std::string> const& args, std::int64_t start_ns,
                                 std::int64_t end_ns) {
    CaptureOptions options;
    std::optional<std::int64_t> from_ms;
    std::optional<std::int64_t> to_ms;
    bool has_dir = false;
    for (std::size_t i = 0; i < args.size(); i += 2) {
        std::string const& flag = args[i];
        if (!isCaptureFlag(flag)) return {std::nullopt, "unknown capture flag '" + flag + "'"};
        if (i + 1 >= args.size()) return {std::nullopt, flag + " needs a value"};
        std::string const& value = args[i + 1];
        if (!applyCaptureFlag(flag, value, &options, &from_ms, &to_ms)) {
            return {std::nullopt, "invalid " + flag + " '" + value + "'"};
        }
        has_dir = has_dir || flag == "--capture";
    }
    if (!has_dir) return {std::nullopt, "capture flags need --capture DIR"};
    std::int64_t const from = from_ms ? *from_ms * k_ns_per_ms : start_ns;
    std::int64_t const to = to_ms ? *to_ms * k_ns_per_ms : end_ns;
    if (!(start_ns <= from && from < to && to <= end_ns)) {
        return {std::nullopt, "capture span " + std::to_string(from / k_ns_per_ms) + ".." +
                                  std::to_string(to / k_ns_per_ms) +
                                  " ms is empty or outside the replay's " +
                                  std::to_string(start_ns / k_ns_per_ms) + ".." +
                                  std::to_string(end_ns / k_ns_per_ms) + " ms"};
    }
    options.from_ns = from;
    options.to_ns = to;
    return {options, ""};
}

std::int64_t captureVideoNs(std::int64_t frame, int fps) { return frame * k_ns_per_s / fps; }

std::int64_t captureRecordingNs(CaptureOptions const& options, std::int64_t frame) {
    return options.from_ns + captureVideoNs(frame, options.fps) * options.speed_percent / 100;
}

std::int64_t captureFrameCount(CaptureOptions const& options) {
    std::int64_t const span = options.to_ns - options.from_ns;
    std::int64_t last = span * 100 / options.speed_percent * options.fps / k_ns_per_s;
    while (last > 0 && captureRecordingNs(options, last) > options.to_ns) --last;
    while (captureRecordingNs(options, last + 1) <= options.to_ns) ++last;
    return last + 1;
}

std::int64_t captureSampleIndex(std::int64_t frame, int fps) {
    return frame * k_capture_sample_rate / fps;
}

std::string captureFramePath(std::string const& dir, std::int64_t frame) {
    char digits[32];
    std::snprintf(digits, sizeof(digits), "%06lld", static_cast<long long>(frame));
    return dir + "/frame_" + digits + ".png";
}

std::optional<std::string> captureDirError(std::string const& dir) {
    std::error_code error;
    std::filesystem::path const path(dir);
    bool const exists = std::filesystem::exists(path, error);
    if (error) return "--capture: cannot inspect '" + dir + "': " + error.message();
    if (!exists) return std::nullopt;
    if (std::filesystem::is_directory(path, error) && std::filesystem::is_empty(path, error) &&
        !error) {
        return std::nullopt;
    }
    return "--capture: '" + dir + "' is not an empty directory";
}

std::optional<std::string> applyCaptureHud(std::string const& config_dir, std::string const& set,
                                           GameConfig* config) {
    std::string const path = config_dir + "/" + domainFileName(set, ConfigSection::k_hud);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return "--capture-hud: cannot read " + path;
    std::ifstream file(path, std::ios::binary);
    if (!file) return "--capture-hud: cannot read " + path;
    std::ostringstream text;
    text << file.rdbuf();
    if (file.bad() || text.bad()) return "--capture-hud: cannot read " + path;
    DomainParseResult const parsed =
        parseGameConfigDomain(ConfigSection::k_hud, text.str(), GameConfig{});
    if (!parsed.errors.empty()) return "--capture-hud: " + path + ": " + parsed.errors.front();
    if (!parsed.warnings.empty()) return "--capture-hud: " + path + ": " + parsed.warnings.front();
    shell::copyHudDomainFields(parsed.config, config);
    return std::nullopt;
}

void applyCaptureColors(GameConfig* config) {
    config->color_scheme = std::string(colorSchemeName(ColorScheme::k_canonical));
}

CaptureTrackLoad loadTrackFile(std::string const& path, std::string const& flag) {
    std::string const unreadable = flag + ": cannot read " + path;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec)) return {nullptr, unreadable};
    std::ifstream file(path, std::ios::binary);
    if (!file) return {nullptr, unreadable};
    std::ostringstream text;
    text << file.rdbuf();
    if (file.bad()) return {nullptr, unreadable};
    shell::CameraTrackParse parsed = shell::parseCameraTrack(text.str());
    if (!parsed.error.empty()) {
        std::string const where =
            parsed.line == 0 ? path : path + ":" + std::to_string(parsed.line);
        return {nullptr, flag + ": " + where + ": " + parsed.error};
    }
    return {std::make_shared<shell::CameraTrack const>(std::move(*parsed.track)), ""};
}

CaptureTrackLoad loadCaptureTrack(std::string const& path) {
    return loadTrackFile(path, "--capture-track");
}

}  // namespace unbound::app
