/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>

// The server's rule on which views a client may use: a header-only,
// dependency-free leaf so main.cpp and any test can evaluate it without a render backend.
namespace unbound::app {

/// \brief Whether a `server_clamp` config value lets joiners use the 2D slice view: false
///   exactly for `"no_slice"`, true for every other string (including `"none"` and `"y0"`).
///   Pure.
[[nodiscard]] inline bool sliceViewAllowedByClamp(std::string_view server_clamp) {
    return server_clamp != "no_slice";
}

/// \brief What the view-mode rules need to know about the current session.
struct ViewPolicyInputs {
    bool networked = false;          ///< host or client (not local play, not the tutorial)
    bool session_clamped = false;    ///< the announced constraint has a plane (`y0`)
    bool slice_view_allowed = true;  ///< the announced SessionInfoData flag
};

/// \brief Whether the client must stay in a mouselook view: true exactly when `networked`,
///   not `session_clamped` and not `slice_view_allowed` (a networked, unclamped session whose
///   server forbids the slice view); false for every other combination. Pure.
[[nodiscard]] inline bool forcesMouselook(ViewPolicyInputs const& inputs) {
    return inputs.networked && !inputs.session_clamped && !inputs.slice_view_allowed;
}

/// \brief Whether `bind_toggle_slice_view` may switch to the slice view or the 2D backend:
///   `!forcesMouselook(inputs)` for every input. Pure.
[[nodiscard]] inline bool sliceToggleAllowed(ViewPolicyInputs const& inputs) {
    return !forcesMouselook(inputs);
}

}  // namespace unbound::app
