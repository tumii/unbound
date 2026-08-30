"""Bazel macro compiling a GLSL shader to an embedded SPIR-V C++ header.

Shaders are embedded in the binary rather than loaded from disk at runtime
(self-contained packaging doctrine), so the pipeline is:

    <src>.vert/.frag --[system glslc]--> <name>.spv --[//tools/shaders:embed]--> <name>.spv.h

`glslc` needs to be on PATH (system shaderc install -- no hermetic toolchain
or pinned version is wired up yet, so that step alone still needs a shell to
resolve PATH). The embed step is our own cc_binary, invoked directly with no
shell in between -- this is the step that used to need `python3`.
"""

load("@rules_cc//cc:defs.bzl", "cc_library")

def _glsl_shader_impl(ctx):
    src = ctx.file.src
    spv = ctx.actions.declare_file(ctx.attr.stem + ".spv")
    hdr = ctx.actions.declare_file(ctx.attr.stem + ".spv.h")

    # GLSL -> SPIR-V via system glslc. Temporary PATH lookup (pinning glslc
    # is a separate step); that's the only reason this action still needs a
    # shell to resolve PATH, unlike the embed step below.
    ctx.actions.run_shell(
        inputs = [src],
        outputs = [spv],
        command = "glslc -o {out} {src}".format(out = spv.path, src = src.path),
        mnemonic = "GlslcCompile",
        progress_message = "Compiling GLSL shader %s to SPIR-V" % src.short_path,
        use_default_shell_env = True,
    )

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
        "src": attr.label(allow_single_file = [".vert", ".frag"]),
        "stem": attr.string(mandatory = True),
        "_embed": attr.label(
            default = "//tools/shaders:embed",
            executable = True,
            cfg = "exec",
        ),
    },
)

def glsl_shader(name, src, visibility = None):
    """Compiles `src` to SPIR-V and wraps it in a cc_library exposing it.

    Args:
        name: target name for the generated cc_library, and the C++ symbol
            stem for the embedded array -- e.g. `name = "basic_vert"`
            produces `constexpr unsigned char k_basic_vert_spv[]` and
            `constexpr size_t k_basic_vert_spv_len` in the generated header
            `<name>.spv.h`, which callers `#include` by its full repo path
            (e.g. "src/unbound/render3d/basic_vert.spv.h").
        src: label of the GLSL source file (e.g. "shaders/basic.vert").
        visibility: visibility for the generated cc_library.
    """
    rule_name = name + "_gen"
    _glsl_shader_rule(
        name = rule_name,
        src = src,
        stem = name,
    )
    cc_library(
        name = name,
        hdrs = [":" + rule_name],
        visibility = visibility,
    )
