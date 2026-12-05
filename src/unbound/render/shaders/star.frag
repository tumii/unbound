#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Star field fragment shader: white points whose alpha is the star level, blended over the
// sky by the pipeline (level 1 is opaque white). No lighting/fog -- stars
// are a fixed background cue, not gameplay-lit geometry, and their distance
// is constant so there is nothing for fog to vary by.

layout(location = 0) flat in float v_level;
layout(location = 0) out vec4 out_color;

void main() {
    out_color = vec4(1.0, 1.0, 1.0, v_level);
}
