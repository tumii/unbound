#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Trivial passthrough vertex shader for the shader-toolchain proof.
// Hardcoded triangle, no vertex attributes.

layout(location = 0) out vec3 v_color;

const vec2 k_positions[3] = vec2[](
    vec2(0.0, -0.5),
    vec2(0.5, 0.5),
    vec2(-0.5, 0.5)
);

const vec3 k_colors[3] = vec3[](
    vec3(1.0, 0.0, 0.0),
    vec3(0.0, 1.0, 0.0),
    vec3(0.0, 0.0, 1.0)
);

void main() {
    gl_Position = vec4(k_positions[gl_VertexIndex], 0.0, 1.0);
    v_color = k_colors[gl_VertexIndex];
}
