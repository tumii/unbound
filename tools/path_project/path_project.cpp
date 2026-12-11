/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/path_project/path_project.hpp"

#include <array>
#include <charconv>
#include <cstdio>
#include <optional>
#include <system_error>

#include "src/unbound/render/fov.hpp"
#include "src/unbound/render/look_at.hpp"
#include "src/unbound/shell/camera_track.hpp"

namespace unbound::path_project {

namespace {

/// \brief The recording time between two trace blocks: one scene tick.
constexpr std::int64_t k_block_ms = 10;

/// \brief `text` split on `sep`, empty pieces kept.
std::vector<std::string_view> split(std::string_view text, char sep) {
    std::vector<std::string_view> out;
    std::size_t start = 0;
    while (true) {
        std::size_t const end = text.find(sep, start);
        if (end == std::string_view::npos) {
            out.push_back(text.substr(start));
            return out;
        }
        out.push_back(text.substr(start, end - start));
        start = end + 1;
    }
}

/// \brief `field` as a whole decimal integer of type T; nullopt when any character is left over,
///   the field is empty or the value is out of range.
template <typename T>
std::optional<T> parseWhole(std::string_view field) {
    T value{};
    auto const [ptr, ec] = std::from_chars(field.data(), field.data() + field.size(), value);
    if (ec != std::errc{} || ptr != field.data() + field.size() || field.empty()) {
        return std::nullopt;
    }
    return value;
}

}  // namespace

std::variant<std::vector<FeetSample>, std::string> parseTraceFeet(std::string_view text) {
    std::vector<FeetSample> samples;
    std::int64_t block = -1;
    std::vector<std::string_view> const lines = split(text, '\n');
    for (std::size_t i = 0; i < lines.size(); ++i) {
        std::string_view const line = lines[i];
        std::string const where = "trace line " + std::to_string(i + 1) + ": ";
        if (line.starts_with("tick ")) {
            ++block;
            continue;
        }
        if (!line.starts_with("agent ")) {
            continue;
        }
        if (block < 0) {
            return where + "agent before the first tick";
        }
        std::vector<std::string_view> const fields = split(line, ' ');
        if (fields.size() < 6) {
            return where + "bad agent line";
        }
        std::optional<std::uint64_t> const id = parseWhole<std::uint64_t>(fields[1]);
        std::optional<std::int64_t> const x = parseWhole<std::int64_t>(fields[3]);
        std::optional<std::int64_t> const y = parseWhole<std::int64_t>(fields[4]);
        std::optional<std::int64_t> const z = parseWhole<std::int64_t>(fields[5]);
        if (!id || !x || !y || !z) {
            return where + "bad agent line";
        }
        samples.push_back(FeetSample{
            .recording_ms = block * k_block_ms,
            .agent_id = *id,
            .feet_mm =
                Vec3d{static_cast<double>(*x), static_cast<double>(*y), static_cast<double>(*z)},
        });
    }
    if (block < 0) {
        return std::string{"trace has no tick"};
    }
    return samples;
}

std::variant<render3d::Camera3D, std::string> pathShotCamera(std::string_view track_text, int width,
                                                             int height) {
    shell::CameraTrackParse const parse = shell::parseCameraTrack(track_text);
    if (!parse.track) {
        return "track line " + std::to_string(parse.line) + ": " + parse.error;
    }
    shell::CameraTrack const& track = *parse.track;
    if (track.keys.size() != 1 || track.keys[0].rig != shell::TrackRig::k_pose ||
        track.keys[0].at_ns != 0 || !track.keys[0].fov_deg || !track.speed_keys.empty()) {
        return std::string{"the track must be one pose key at @0 with fov and no speed keys"};
    }
    shell::CameraKey const& key = track.keys[0];
    std::optional<render::CameraPose> const pose = render::lookAtCameraPose(key.eye_mm, key.at_mm);
    if (!pose) {
        return std::string{"the track's eye and at are less than 1 mm apart"};
    }
    render3d::Camera3D camera;
    camera.position = render3d::Vec3{pose->position_mm.x, pose->position_mm.y, pose->position_mm.z};
    camera.yaw = pose->yaw_rad;
    camera.pitch = pose->pitch_rad;
    camera.roll = 0.0;
    camera.vertical_fov = render::verticalFovRad(*key.fov_deg, static_cast<double>(width) / height);
    return camera;
}

std::string formatPoints(std::vector<FeetSample> const& samples, render3d::Camera3D const& camera,
                         int width, int height) {
    std::string out = "size " + std::to_string(width) + " " + std::to_string(height) + "\n";
    for (FeetSample const& sample : samples) {
        render3d::ScreenPoint const point = render3d::worldToScreen(
            camera, width, height,
            render3d::Vec3{sample.feet_mm.x, sample.feet_mm.y, sample.feet_mm.z});
        std::array<char, 64> xy{};
        std::snprintf(xy.data(), xy.size(), "%.2f %.2f", point.x, point.y);
        out += "p " + std::to_string(sample.recording_ms) + " " + std::to_string(sample.agent_id) +
               " " + xy.data() + " " + (point.behind ? "0" : "1") + "\n";
    }
    return out;
}

}  // namespace unbound::path_project
