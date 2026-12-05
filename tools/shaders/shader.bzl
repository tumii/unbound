# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Bazel macro wrapping a checked-in SPIR-V shader as an embedded C++ header.

Shaders are embedded in the binary rather than loaded from disk at runtime
(self-contained packaging doctrine). SPIR-V is source: GLSL is compiled to
`.spv` by hand, out of band, via `tools/shaders/recompile.sh` (needs the
system `glslc`), and the `.spv` is committed beside its `.vert`/`.frag`. The
build itself only runs one action:

    <name>.spv --[//tools/shaders:embed]--> <name>.spv.h

No shell, no compiler: `//tools/shaders:embed` is our own cc_binary, invoked
directly with no shell in between, so this works on Windows without MSYS2 and
needs nothing on PATH.
"""

load("@rules_cc//cc:defs.bzl", "cc_library")

def _glsl_shader_impl(ctx):
    spv = ctx.file.spv
    hdr = ctx.actions.declare_file(ctx.attr.stem + ".spv.h")

    # SPIR-V -> C++ header via our own embed tool: no shell, so this leg
    # works on Windows without MSYS2.
    ctx.actions.run(
        inputs = [spv],
        outputs = [hdr],
        executable = ctx.executable._embed,
        arguments = [spv.path, hdr.path, ctx.attr.stem],
        mnemonic = "EmbedSpirv",
        progress_message = "Embedding SPIR-V shader %s as C++ header" % ctx.attr.stem,
    )

    return [DefaultInfo(files = depset([hdr]))]

_glsl_shader_rule = rule(
    implementation = _glsl_shader_impl,
    attrs = {
        "spv": attr.label(allow_single_file = [".spv"]),
        "stem": attr.string(mandatory = True),
        "_embed": attr.label(
            default = "//tools/shaders:embed",
            executable = True,
            cfg = "exec",
        ),
    },
)

def glsl_shader(name, spv, visibility = None):
    """Wraps a checked-in SPIR-V blob as a cc_library exposing `<name>.spv.h`.

    Args:
        name: target name for the generated cc_library, and the C++ symbol
            stem for the embedded array -- e.g. `name = "basic_vert"`
            produces `constexpr unsigned char k_basic_vert_spv[]` and
            `constexpr size_t k_basic_vert_spv_len` in the generated header
            `<name>.spv.h`, which callers `#include` by its full repo path
            (e.g. "src/unbound/render/basic_vert.spv.h").
        spv: label of the `.spv` file beside its GLSL source (regenerate
            with tools/shaders/recompile.sh after editing the GLSL).
        visibility: visibility for the generated cc_library.
    """
    rule_name = name + "_gen"
    _glsl_shader_rule(
        name = rule_name,
        spv = spv,
        stem = name,
    )
    cc_library(
        name = name,
        hdrs = [":" + rule_name],
        visibility = visibility,
    )
