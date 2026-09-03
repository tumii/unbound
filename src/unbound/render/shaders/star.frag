#version 450

// Star field fragment shader: flat white points. No lighting/fog -- stars
// are a fixed background cue, not gameplay-lit geometry, and their distance
// is constant so there is nothing for fog to vary by.

layout(location = 0) out vec4 out_color;

void main() {
    out_color = vec4(1.0, 1.0, 1.0, 1.0);
}
