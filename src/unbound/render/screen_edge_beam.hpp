/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/camera3d.hpp"

namespace unbound::render {

/// \brief The point where the line of a beam from `start_mm` to `end_mm`, continued backwards past
///   `start_mm`, enters the picture: the beam drawn from it reads as coming from off screen.
/// \pre `camera` is perspective (not orthographic); `viewport_w > 0`, `viewport_h > 0`.
/// \detail With s = worldToScreen(start), e = worldToScreen(end):
///   - start equal to end (closer than 1 mm), start behind the camera or at/behind its plane, or
///     s outside the rectangle [0, viewport_w] x [0, viewport_h] -> `start_mm` unchanged (the
///     beam already starts off screen, or there is no line).
///   - e behind the camera: `start_mm` unchanged (the caller's beam runs out of view anyway).
///   - otherwise: B = the first point of the screen ray from s in direction (s - e) on the
///     rectangle's border; the result is the point P of the 3D line through start and end with
///     P = start + t * (start - end) / |start - end|, t >= 0, whose projection is B (within half
///     a pixel), in front of the camera. When s == e on screen (the line points straight at the
///     camera) -> `start_mm` unchanged.
///   The result lies on the beam's line, never between start and end, and the projected result
///   is on the border. Pure.
[[nodiscard]] render3d::Vec3 screenEdgeBeamStart(render3d::Vec3 const& start_mm,
                                                 render3d::Vec3 const& end_mm,
                                                 render3d::Camera3D const& camera,
                                                 double viewport_w, double viewport_h);

}  // namespace unbound::render
