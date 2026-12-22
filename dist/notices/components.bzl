# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""The third-party works whose notices the packages carry."""

# (key, title, licence files), in the order of THIRD-PARTY-NOTICES.txt. `key` is the name of the
# external repository or of the directory below third_party/ (@sdl3_src and @sdl3_windows count as
# `sdl3`); `assets` stands for the works that are no library. The only place a component is named:
# the notices file and :components_test both read this list.
COMPONENTS = [
    ("fmt", "{fmt}", ["@fmt//:LICENSE"]),
    ("imgui", "Dear ImGui", [
        "@imgui//:LICENSE.txt",
        "//third_party/imgui:FONTS-LICENSE.txt",
    ]),
    ("json", "JSON for Modern C++", ["//third_party/json:LICENSE.MIT"]),
    ("miniupnpc", "MiniUPnPc", ["@miniupnpc//:LICENSE"]),
    ("mp-units", "mp-units", ["@mp-units//:LICENSE.md"]),
    ("sdl3", "SDL", ["//third_party/sdl3:NOTICES.txt"]),
    ("stb", "stb_image and stb_image_write", ["//third_party/stb:LICENSE"]),
    ("assets", "Voices and sky pictures", [":ASSETS.txt"]),
]
