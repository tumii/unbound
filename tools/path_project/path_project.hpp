/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "unbound/common/types.hpp"

// Projects a scene trace's feet positions through a path shot's fixed camera into capture pixels.
namespace unbound::path_project {

/// \brief One agent's feet at one recording time, read from a scene trace.
struct FeetSample {
    std::int64_t recording_ms = 0;
    std::uint64_t agent_id = 0;
    Vec3d feet_mm{};
    /// \brief True when time, id and every feet coordinate are equal.
    friend bool operator==(FeetSample const& a, FeetSample const& b) {
        return a.recording_ms == b.recording_ms && a.agent_id == b.agent_id &&
               a.feet_mm.x == b.feet_mm.x && a.feet_mm.y == b.feet_mm.y &&
               a.feet_mm.z == b.feet_mm.z;
    }
};

/// \brief The feet samples of a `scene_replay --trace` / `scene_trace` trace, in file order.
/// \detail Lines are split on '\n'. A line beginning "tick " opens block k (0-based, counting
///   tick lines in file order), whose recording time is k * 10 ms (block k is scene tick k;
///   recording time 0 is the world after scene tick 0); the tick value itself is not read. A line
///   beginning "agent " gives one sample: fields separated by single spaces, field 1 the agent id
///   (decimal uint64), fields 3, 4, 5 the feet x, y, z in mm (decimal int64, optional leading
///   '-'), at least 6 fields. Every other line (projectile, event, flag, empty) is ignored.
///   Errors (returned string, n the 1-based line number), first one wins:
///   "trace line <n>: agent before the first tick", "trace line <n>: bad agent line" (fewer
///   than 6 fields, or field 1, 3, 4 or 5 not a whole decimal integer of its type); then, after
///   the whole text, "trace has no tick" when no tick line was seen. Pure.
[[nodiscard]] std::variant<std::vector<FeetSample>, std::string> parseTraceFeet(
    std::string_view text);

/// \brief The renderer's camera for a path shot's track on a `width` x `height` capture.
/// \pre width > 0 and height > 0.
/// \detail parseCameraTrack(track_text); a parse error gives "track line <line>: <message>".
///   The track must then hold exactly one camera key, of rig k_pose, at_ns 0, with fov_deg set,
///   and no speed key; otherwise "the track must be one pose key at @0 with fov and no speed
///   keys". The camera: lookAtCameraPose(eye_mm, at_mm) (nullopt gives "the track's eye and at
///   are less than 1 mm apart"), its position, yaw and pitch; roll 0; vertical_fov =
///   render::verticalFovRad(*fov_deg, double(width) / height); every other Camera3D field
///   default (perspective). This is the camera the renderer uses for that track at that
///   capture size (the shell's camera override, the renderer's FOV rule). Pure.
[[nodiscard]] std::variant<render3d::Camera3D, std::string> pathShotCamera(
    std::string_view track_text, int width, int height);

/// \brief The point-format text for `samples` seen by `camera` on a `width` x `height` capture.
/// \pre width > 0 and height > 0.
/// \detail "size <width> <height>\n", then per sample in order "p <recording_ms> <agent_id>
///   <x> <y> <front>\n" with (x, y) = worldToScreen(camera, width, height, feet_mm) printed
///   "%.2f", front 1 when not behind, else 0. Pure.
[[nodiscard]] std::string formatPoints(std::vector<FeetSample> const& samples,
                                       render3d::Camera3D const& camera, int width, int height);

}  // namespace unbound::path_project
