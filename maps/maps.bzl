# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Glob-driven macros over the map sources below maps/: registration and raw source groups."""

_SOURCE_SUFFIX = "_source"

def maps_sources():
    """Declares the genrule `<stem>` for every undeclared `maps/<stem>_source/<stem>.json`.

    Globs the package's `*_source` directories; a stem whose target `<stem>` already exists
    (declared above the call) or whose directory has no `<stem>.json` manifest is skipped. Each
    new genrule runs `//src/unbound/world:map_compile` on the manifest and outputs
    `<stem>.map.ubd`, public, exactly as the hand-written ones. Call it after every hand-written map
    genrule.

    Returns:
      The labels (`:<stem>.map.ubd`) of the maps it registered, sorted by stem.
    """
    registered = []
    for source_dir in sorted(native.glob(["*" + _SOURCE_SUFFIX], exclude_directories = 0)):
        stem = source_dir[:-len(_SOURCE_SUFFIX)]
        manifest = source_dir + "/" + stem + ".json"
        if native.existing_rule(stem) != None:
            continue
        if not native.glob([manifest], allow_empty = True):
            continue
        native.genrule(
            name = stem,
            srcs = native.glob([source_dir + "/**"]),
            outs = [stem + ".map.ubd"],
            cmd = "$(location //src/unbound/world:map_compile) $(location " + manifest + ") $@",
            tools = ["//src/unbound/world:map_compile"],
            visibility = ["//visibility:public"],
        )
        registered.append(":" + stem + ".map.ubd")
    return registered

def raw_map_sources(name, group, visibility):
    """Declares the filegroup `name`: the editable sources of the maps in the filegroup `group`.

    For every `<stem>.map.ubd` in `group`'s srcs whose stem does not start with "ubdev_", it holds
    every file below `<stem>_source/` except Python files and `__pycache__`. Fails the build when
    `group` does not exist yet or a stem has no `<stem>_source/<stem>.json`. Call it after `group`.

    Args:
      name: Name of the declared filegroup.
      group: Name of a filegroup of this package, declared above the call, whose srcs are
        `<stem>.map.ubd` labels.
      visibility: Visibility of the declared filegroup.
    """
    rule = native.existing_rule(group)
    if rule == None:
        fail("raw_map_sources(%s): no target %s declared above the call" % (name, group))
    patterns = []
    for label in rule["srcs"]:
        stem = label.split(":")[-1].removesuffix(".map.ubd")
        if stem.startswith("ubdev_"):
            continue
        source_dir = stem + _SOURCE_SUFFIX
        manifest = source_dir + "/" + stem + ".json"
        if not native.glob([manifest], allow_empty = True):
            fail("raw_map_sources(%s): %s has no %s" % (name, stem, manifest))
        patterns.append(source_dir + "/**")
    native.filegroup(
        name = name,
        srcs = native.glob(patterns, exclude = ["**/*.py", "**/*.pyc", "**/__pycache__/**"]),
        visibility = visibility,
    )
