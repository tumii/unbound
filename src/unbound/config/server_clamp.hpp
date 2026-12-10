/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>

// What the `server_clamp` config value means for the views a served session allows: a
// header-only, dependency-free leaf both binaries read.
namespace unbound {

/// \brief Whether a `server_clamp` config value lets joiners use the 2D slice view: false
///   exactly for `"no_slice"`, true for every other string (including `"none"` and `"y0"`).
///   Pure.
[[nodiscard]] inline bool sliceViewAllowedByClamp(std::string_view server_clamp) {
    return server_clamp != "no_slice";
}

/// \brief Whether a listen host may serve a session with this `server_clamp`: false exactly
///   when the clamp forbids the slice view and the host has no 3D backend to play it in
///   (`has_3d_backend` false), true otherwise. Pure.
/// \detail A no-slice session forces every player, the host included, into a mouselook view,
///   which only the 3D backend draws; the host refuses to start instead of demoting its joiners
///   to a clamped slice.
[[nodiscard]] inline bool listenHostAllowed(std::string_view server_clamp, bool has_3d_backend) {
    return sliceViewAllowedByClamp(server_clamp) || has_3d_backend;
}

}  // namespace unbound
