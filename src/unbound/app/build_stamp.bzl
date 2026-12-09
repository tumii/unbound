# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The rules that generate build_stamp.cpp from Bazel's stable status and the build note, and the
test header holding the note alone."""

load("@bazel_skylib//rules:common_settings.bzl", "BuildSettingInfo")

def _build_stamp_cc_impl(ctx):
    """Runs make_build_stamp on the stable status file and the note flag's value."""
    out = ctx.actions.declare_file(ctx.attr.out)
    args = ctx.actions.args()
    args.add("--status", ctx.info_file)
    args.add("--note", ctx.attr.note[BuildSettingInfo].value)
    args.add("--out", out)
    ctx.actions.run(
        executable = ctx.executable._tool,
        arguments = [args],
        inputs = [ctx.info_file],
        outputs = [out],
        mnemonic = "BuildStamp",
    )
    return [DefaultInfo(files = depset([out]))]

build_stamp_cc = rule(
    implementation = _build_stamp_cc_impl,
    attrs = {
        "out": attr.string(mandatory = True),
        "note": attr.label(mandatory = True, providers = [BuildSettingInfo]),
        "_tool": attr.label(
            default = "//src/unbound/app:make_build_stamp",
            executable = True,
            cfg = "exec",
        ),
    },
)

def _build_note_expected_hdr_impl(ctx):
    """Runs make_build_stamp in header mode on the note flag's value."""
    out = ctx.actions.declare_file(ctx.attr.out)
    args = ctx.actions.args()
    args.add("--note", ctx.attr.note[BuildSettingInfo].value)
    args.add("--expected-header", out)
    ctx.actions.run(
        executable = ctx.executable._tool,
        arguments = [args],
        outputs = [out],
        mnemonic = "BuildNoteExpected",
    )
    return [DefaultInfo(files = depset([out]))]

# A header declaring `k_expected_build_note`, the note flag's value, for build_stamp_test.
build_note_expected_hdr = rule(
    implementation = _build_note_expected_hdr_impl,
    attrs = {
        "out": attr.string(mandatory = True),
        "note": attr.label(mandatory = True, providers = [BuildSettingInfo]),
        "_tool": attr.label(
            default = "//src/unbound/app:make_build_stamp",
            executable = True,
            cfg = "exec",
        ),
    },
)
