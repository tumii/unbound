"""Checks the Linux backend contract of //third_party/sdl3:sdl3_linux.

The contract (comment above sdl3_linux in BUILD.bazel): the built libSDL3.so.0 links only
libm.so.6 and libc.so.6, and contains the backend library names of Wayland, X11, PipeWire,
PulseAudio and ALSA as strings. Fails on a build machine without the backends' -dev headers.
Usage: backends_test.py <path to libSDL3.so.0>
"""

import os
import subprocess
import sys
import unittest

LIBRARY = ""

BACKENDS = {
    "wayland": "libwayland-client.so.0",
    "x11": "libX11.so.6",
    "pipewire": "libpipewire-0.3.so.0",
    "pulseaudio": "libpulse.so.0",
    "alsa": "libasound.so.2",
}

# ldd lists transitive libraries; libm and libc bring only these.
ALLOWED_LDD = ("linux-vdso", "libm.so.6", "libc.so.6", "ld-linux-x86-64.so.2")


class BackendNamesTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with open(LIBRARY, "rb") as f:
            cls.data = f.read()

    def _assert_backend(self, backend):
        name = BACKENDS[backend]
        self.assertIn(name.encode(), self.data, f"{backend}: {name} not in {LIBRARY}")

    def test_wayland(self):
        self._assert_backend("wayland")

    def test_x11(self):
        self._assert_backend("x11")

    def test_pipewire(self):
        self._assert_backend("pipewire")

    def test_pulseaudio(self):
        self._assert_backend("pulseaudio")

    def test_alsa(self):
        self._assert_backend("alsa")


class NothingLinkedTest(unittest.TestCase):
    def test_ldd_lists_only_libc_and_libm(self):
        env = dict(os.environ)
        env.pop("LD_LIBRARY_PATH", None)
        out = subprocess.run(
            ["ldd", LIBRARY], env=env, check=True, capture_output=True, text=True
        ).stdout
        lines = [line.strip() for line in out.splitlines() if line.strip()]
        self.assertTrue(lines, "ldd printed nothing")
        for line in lines:
            self.assertNotIn("not found", line)
            self.assertTrue(
                any(a in line for a in ALLOWED_LDD), f"unexpected dependency: {line}"
            )


if __name__ == "__main__":
    LIBRARY = os.path.abspath(sys.argv.pop(1))
    unittest.main()
