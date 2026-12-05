/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The one UI scale: every ImGui surface (HUD, menus, panels, fonts) is laid out in a logical
// viewport at least the reference size, and drawn scaled to the drawable. Pure, SDL- and
// ImGui-free.
namespace unbound::render {

/// \brief Width of the reference screen the UI is authored on: HUD config numbers, menu and panel
///   sizes and font sizes are logical pixels of a viewport at least this wide.
inline constexpr float k_ui_reference_width = 1280.0f;
/// \brief Height of the reference screen (see k_ui_reference_width).
inline constexpr float k_ui_reference_height = 720.0f;
/// \brief The UI scale moves in steps of this size.
inline constexpr float k_ui_scale_step = 0.25f;

/// \brief The logical viewport every ImGui surface is laid out in, and its scale to pixels.
struct UiViewport {
    float width = k_ui_reference_width;    ///< logical px
    float height = k_ui_reference_height;  ///< logical px
    float scale = 1.0f;                    ///< drawable pixels per logical px
};

/// \brief The `scale_percent` that leaves the automatic UI scale as it is (GameConfig's
///   `ui_scale_percent` default).
inline constexpr int k_ui_scale_percent_neutral = 100;

/// \brief The UI viewport of a `pixel_width` x `pixel_height` drawable, at `scale_percent` of the
///   automatic UI scale.
/// \detail With `ratio = min(pixel_width / k_ui_reference_width, pixel_height /
///   k_ui_reference_height)` (real division), `cap = k_ui_scale_step * max(1, min(pixel_width /
///   320, pixel_height / 180))` (integer division: the largest multiple of the step not above
///   `ratio`, at least one step) and `automatic = ratio >= 1 ? sqrt(ratio) : ratio`, `scale` is the
///   multiple of `k_ui_scale_step` nearest to `automatic * scale_percent / 100` (a half step rounds
///   up), clamped to `[k_ui_scale_step, cap]`. At `k_ui_scale_percent_neutral`: 1280x720 -> 1,
///   1920x1080 -> 1.25, 2560x1440 -> 1.5, 3840x2160 -> 1.75; below the reference (`ratio < 1`) the
///   scale is `cap` (640x360 -> 0.5, 1152x864 -> 0.75). Since `scale <= cap`, a percent above the
///   neutral one never raises the scale past `cap` (at 1280x720 it stays 1). `width` is the
///   smallest float with `static_cast<int>(width * scale) == pixel_width` and `width >=
///   pixel_width / scale`, likewise `height`. So for every drawable of at least 320x180 and every
///   percent, `width >= k_ui_reference_width` and `height >= k_ui_reference_height`; below that the
///   scale stays one step and the logical size may be smaller. `scale` never decreases when
///   `pixel_width`, `pixel_height` or `scale_percent` grows. Pure.
/// \pre pixel_width > 0 && pixel_height > 0 && scale_percent > 0 (otherwise undefined).
[[nodiscard]] UiViewport uiViewport(int pixel_width, int pixel_height, int scale_percent);

}  // namespace unbound::render
