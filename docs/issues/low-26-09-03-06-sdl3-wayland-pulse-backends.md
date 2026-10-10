# Bazel-built SDL3 lacks Wayland, PulseAudio, PipeWire

Area: build/hygiene
Where: third_party/sdl3/BUILD.bazel

The sandboxed `rules_foreign_cc` CMake configure reports Wayland, PulseAudio and PipeWire as "wanted: ON, off" because its bootstrapped pkg-config does not see the system `PKG_CONFIG_PATH`; only X11 + ALSA are built. A Wayland-only or PulseAudio-only machine gets no window / sound. Fix in `third_party/sdl3/BUILD.bazel` (`cmake()` env or `cache_entries`). Check `bazel-bin/third_party/sdl3/sdl3_linux_foreign_cc/CMake.log`.
