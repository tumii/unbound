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

/// \brief The UI viewport of a `pixel_width` x `pixel_height` drawable.
/// \detail `scale = k_ui_scale_step * max(1, min(pixel_width / 320, pixel_height / 180))` in
///   integer division: the largest multiple of the step not above
///   `min(pixel_width / k_ui_reference_width, pixel_height / k_ui_reference_height)`, at least one
///   step. `width` is the smallest float with `static_cast<int>(width * scale) == pixel_width`
///   and `width >= pixel_width / scale`, likewise `height`. So for every drawable of at least
///   320x180, `width >= k_ui_reference_width` and `height >= k_ui_reference_height`. Below that the
///   scale stays one step and the logical size may be smaller. `scale` never decreases when
///   either argument grows. Pure.
/// \pre pixel_width > 0 && pixel_height > 0 (otherwise undefined).
[[nodiscard]] UiViewport uiViewport(int pixel_width, int pixel_height);

}  // namespace unbound::render
