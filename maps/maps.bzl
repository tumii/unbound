# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Glob-driven registration of map sources that maps/BUILD.bazel does not declare by hand."""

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
