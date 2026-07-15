"""Bazel macro compiling a GLSL shader to an embedded SPIR-V C++ header.

Part of the shader toolchain for the 3D renderer (docs/PLAN-3d-render.md,
item 0a). Shaders are embedded in the binary rather than loaded from disk at
runtime (self-contained packaging doctrine), so the pipeline is:

    <src>.vert/.frag --[system glslc]--> <name>.spv --[embed.py]--> <name>.spv.h

`embed.py` needs a working `python3` on PATH; `glslc` needs to be on PATH
too (present at /usr/bin/glslc via the system shaderc install -- no
hermetic toolchain is wired up yet).
"""

load("@rules_cc//cc:defs.bzl", "cc_library")

def glsl_shader(name, src, visibility = None):
    """Compiles `src` to SPIR-V and wraps it in a cc_library exposing it.

    Args:
        name: target name for the generated cc_library, and the C++ symbol
            stem for the embedded array -- e.g. `name = "basic_vert"`
            produces `constexpr unsigned char basic_vert_spv[]` and
            `constexpr size_t basic_vert_spv_len` in the generated header
            `<name>.spv.h`, which callers `#include` by its full repo path
            (e.g. "src/fpsz/render3d/basic_vert.spv.h").
        src: label of the GLSL source file (e.g. "shaders/basic.vert").
        visibility: visibility for the generated cc_library.
    """
    spv_out = name + ".spv"
    hdr_out = name + ".spv.h"

    native.genrule(
        name = name + "_spv",
        srcs = [src],
        outs = [spv_out],
        cmd = "glslc -o $@ $<",
        message = "Compiling GLSL shader to SPIR-V",
    )

    native.genrule(
        name = name + "_spv_h",
        srcs = [spv_out],
        outs = [hdr_out],
        tools = ["//tools/shaders:embed.py"],
        cmd = "python3 $(location //tools/shaders:embed.py) $< $@ " + name,
        message = "Embedding SPIR-V shader as C++ header",
    )

    cc_library(
        name = name,
        hdrs = [hdr_out],
        visibility = visibility,
    )
