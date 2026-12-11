# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""scene_trace_test: a scene script with `# expect` lines as a test."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")

def scene_trace_test(name, scene, size = "small", **kwargs):
    """A test that runs the scene script `scene` with SCENE_TRACE set; it passes when the script exits 0.

    The script must hold at least one `# expect` line and call scene_trace with `--expect` on itself
    (run_scene_test.sh refuses it otherwise); scene_trace exits 6 on a failed expectation.

    Args:
      name: the test target's name.
      scene: the scene script's label.
      size: the test size.
      **kwargs: passed on to sh_test.
    """
    sh_test(
        name = name,
        srcs = ["//tools/scene_viewer:run_scene_test.sh"],
        data = [scene, "//tools/scene_viewer:scene_trace"],
        env = {
            "SCENE_SCRIPT": "$(rootpath %s)" % scene,
            "SCENE_TRACE": "$(rootpath //tools/scene_viewer:scene_trace)",
        },
        size = size,
        target_compatible_with = ["@platforms//os:linux"],
        **kwargs
    )
