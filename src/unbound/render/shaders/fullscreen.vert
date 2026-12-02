#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Fullscreen triangle: no vertex buffer, three vertices derived from gl_VertexIndex at NDC (-1,-1),
// (3,-1), (-1,3), which cover the whole viewport. NDC is y-up on every SDL_GPU backend
// (camera3d.hpp) and texture row 0 is the top of the image, so v_uv maps NDC y = +1 to v = 0.
// Nothing else is flipped.

layout(location = 0) out vec2 v_uv;

void main() {
    vec2 ndc = vec2(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0);
    v_uv = vec2(0.5 * ndc.x + 0.5, 0.5 - 0.5 * ndc.y);
    gl_Position = vec4(ndc, 0.0, 1.0);
}
