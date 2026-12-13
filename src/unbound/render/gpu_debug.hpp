/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The two opt-in environment switches of the 3D render path: GPU debug mode (SDL's call checks
// and, when the Khronos validation layer is installed, Vulkan validation) and synchronous frames
// (every frame waits for its own GPU work). Both are off unless the environment asks.

namespace unbound::render3d {

/// \brief The environment variable that turns on GPU debug mode (SDL's call checks and, when the
///   Khronos validation layer is installed, Vulkan validation).
inline constexpr char const* k_gpu_debug_env = "UNBOUND_GPU_DEBUG";

/// \brief Whether the value of `k_gpu_debug_env` asks for GPU debug mode: false for a null
///   pointer (variable unset), for the empty string and for exactly `"0"`; true for every other
///   string (e.g. `"1"`, `"yes"`, `"00"`, `" 0"`). Pure, constexpr.
/// \param value The variable's value as returned by `std::getenv`, or null when unset.
[[nodiscard]] constexpr bool gpuDebugRequested(char const* value) {
    if (value == nullptr || value[0] == '\0') {
        return false;
    }
    return !(value[0] == '0' && value[1] == '\0');
}

/// \brief The environment variable that makes every 3D frame wait for its own GPU work
///   (GpuContext::renderFrame), so the wait shows as the `render.gpu_wait` scope and CPU and GPU
///   time no longer overlap. A measurement switch: it lowers the frame rate.
inline constexpr char const* k_gpu_sync_env = "UNBOUND_GPU_SYNC";

/// \brief Whether the value of `k_gpu_sync_env` asks for synchronous frames: false for a null
///   pointer (variable unset), for the empty string and for exactly `"0"`; true for every other
///   string (e.g. `"1"`, `"yes"`, `"00"`, `" 0"`). The same rule as gpuDebugRequested. Pure,
///   constexpr.
/// \param value The variable's value as returned by `std::getenv`, or null when unset.
[[nodiscard]] constexpr bool gpuSyncRequested(char const* value) {
    return gpuDebugRequested(value);
}

}  // namespace unbound::render3d
