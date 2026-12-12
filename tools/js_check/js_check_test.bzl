# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""js_check_test: the scripts of .js and .html files must compile under QuickJS."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")

def js_check_test(name, srcs, **kwargs):
    """A test that passes when //tools/js_check compiles every script of `srcs` (.js or .html files).

    Args:
      name: the test target's name.
      srcs: the files to check (labels or package-relative paths).
      **kwargs: passed on to sh_test.
    """
    sh_test(
        name = name,
        srcs = ["//tools/js_check:run_js_check.sh"],
        data = srcs + ["//tools/js_check"],
        args = ["$(rootpath //tools/js_check)"] + ["$(rootpath %s)" % s for s in srcs],
        size = "small",
        target_compatible_with = ["@platforms//os:linux"],
        **kwargs
    )
