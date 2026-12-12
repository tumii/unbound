# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""js_test: a test that runs a JS file under QuickJS's qjs interpreter."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")

_PRELUDE = "//tools/js_check:js_test_prelude.js"
_LIB = "//tools/js_check:js_test_lib.js"
_QJS = "@quickjs-ng//:qjs"

def js_test(name, main, includes = [], data = [], args = [], **kwargs):
    """A test that runs `main` under QuickJS's qjs interpreter and passes when it exits 0.

    qjs gets `--std` (globals `std`, `os`), then as classic scripts in this order:
    //tools/js_check:js_test_prelude.js, each of `includes`, //tools/js_check:js_test_lib.js,
    then `main` (`-C`). `args` follow `main` and reach the script as `scriptArgs[1..]` (after
    Bourne tokenization, so `$(rootpaths ...)` gives one argument per file). The working
    directory is the runfiles root, so `$(rootpath)` paths open as they are.

    Args:
      name: the test target's name.
      main: the test file (label or package-relative path).
      includes: scripts evaluated before the test library, in order; at most 30 (qjs takes 32
        includes); more fails the build.
      data: extra runfiles (files the test reads).
      args: extra arguments after `main`.
      **kwargs: passed on to sh_test (size defaults to "small").
    """
    if len(includes) > 30:
        fail("js_test %s: %d includes, at most 30" % (name, len(includes)))
    kwargs.setdefault("size", "small")
    include_args = []
    for include in includes:
        include_args += ["-I", "$(rootpath %s)" % include]
    sh_test(
        name = name,
        srcs = ["//tools/js_check:run_js_check.sh"],
        data = [main, _PRELUDE, _LIB, _QJS] + includes + data,
        args = ["$(rootpath %s)" % _QJS, "--std", "-I", "$(rootpath %s)" % _PRELUDE] +
               include_args +
               ["-I", "$(rootpath %s)" % _LIB, "-C", "$(rootpath %s)" % main] + args,
        target_compatible_with = ["@platforms//os:linux"],
        **kwargs
    )
