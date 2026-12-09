/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/render/camera_pose.hpp"

// The plain data of the spectator's camera controller (ui/spectator_camera.hpp): its tuning, one
// frame's free-fly input, the follow views and modes, and what the renderer shows this frame.
namespace unbound::ui {

/// \brief The live-tunable camera numbers (graphics config `spectator_*`).
struct CameraTuning {
    double fly_speed_mps = 15.0;
    double fly_boost = 4.0;
    // Fly-to glide: about 500 km/h top speed, reached after about 2.3 s (engineering).
    double flyto_max_speed_mps = 139.0;
    double flyto_accel_mps2 = 60.0;
    double flyto_turn_dps = 120.0;
};

/// \brief One frame's free-fly input: axes in {-1, 0, 1} (forward, right, up), boost, look deltas
///   in radians (already scaled by sensitivity; 0 when the mouse is not captured), wheel notches
///   (positive = up = faster).
struct FlyInput {
    int forward = 0;
    int right = 0;
    int up = 0;
    bool boost = false;
    double look_yaw_rad = 0.0;
    double look_pitch_rad = 0.0;
    double wheel_notches = 0.0;
};

/// \brief How the follow camera frames the followed agent.
enum class FollowView : std::uint8_t { k_first, k_third, k_freelook };
/// \brief The spectator camera's mode.
enum class SpectatorMode : std::uint8_t { k_free_fly, k_top, k_follow, k_flying_to };

/// \brief A follow camera's look: yaw and pitch in radians.
struct FollowLook {
    double yaw_rad = 0.0;
    double pitch_rad = 0.0;
};

/// \brief What the renderer should show this frame.
struct SpectatorFrame {
    /// Set in k_free_fly, k_top and k_flying_to (the camera pose); nullopt in k_follow.
    std::optional<CameraPose> camera_override;
    /// Set exactly in k_follow: the followed agent.
    std::optional<std::uint64_t> follow_id;
    FollowView view = FollowView::k_first;
    /// k_follow: the follow camera's look (see SpectatorCamera::followLook); otherwise the
    /// override pose's yaw and pitch.
    double look_yaw_rad = 0.0;
    double look_pitch_rad = 0.0;
};

}  // namespace unbound::ui
