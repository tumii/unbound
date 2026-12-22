# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Maps the labels of linked libraries to the keys of components.bzl's COMPONENTS."""

SKIPPED_REPOSITORIES = ("rules_cc",)
SKIPPED_PACKAGES = ("src", "unbound")
KEY_OF_REPOSITORY = {"sdl3_src": "sdl3", "sdl3_windows": "sdl3"}


def component_key(label):
    """Returns the COMPONENTS key of the library `label`, or None when it needs no notice.

    - `//third_party/<x>:t` and `//third_party/<x>/<y>:t` give `<x>`.
    - An external label, with one `@` or two, gives its repository's name without Bazel's module and
      extension parts: `@fmt//:fmt`, `@@fmt+//:fmt` and `@@fmt+12.0//:fmt` give `fmt`;
      `@@+http_archive+imgui//:imgui` gives `imgui`. `sdl3_src` and `sdl3_windows` give `sdl3`.
    - Labels of `rules_cc` and labels below `//src` and `//unbound` give None.
    - Any other label of this repository gives its first package segment.
    """
    repository, _, target = label.partition("//")
    repository = repository.lstrip("@")
    if repository:
        parts = repository.split("+")
        name = parts[0] if len(parts) == 2 else parts[-1]
        return None if name in SKIPPED_REPOSITORIES else KEY_OF_REPOSITORY.get(name, name)
    segments = target.partition(":")[0].split("/")
    if segments[0] in SKIPPED_PACKAGES:
        return None
    return segments[1] if segments[0] == "third_party" and len(segments) > 1 else segments[0]


def labels_without_notice(labels, keys):
    """Returns, in order, those of `labels` whose component_key() is neither None nor in `keys`."""
    return [label for label in labels if component_key(label) not in (None, *keys)]
