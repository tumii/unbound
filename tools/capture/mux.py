# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Muxes a replay capture directory (frame PNGs and audio.wav) into an mp4 with ffmpeg.

Usage: python3 tools/capture/mux.py DIR OUT.mp4 [--fps N]

DIR is what `./play --replay FILE --capture DIR` wrote: frame_000000.png, frame_000001.png, ...
and audio.wav. The tool runs one ffmpeg command without a shell: H.264 (crf 16, yuv420p) video at
N frames per second (default 60) and 192 kb/s AAC audio, with the index at the file's front.
"""

import argparse
import os
import shutil
import subprocess
import sys

DEFAULT_FPS = 60
MAX_FPS = 240


def build_command(capture_dir: str, out_path: str, fps: int) -> list[str]:
    """The ffmpeg argv that muxes a capture directory into an mp4:
    ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
     "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png",
     "-i", f"{capture_dir}/audio.wav",
     "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
     "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", out_path]"""
    return [
        "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
        "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png",
        "-i", f"{capture_dir}/audio.wav",
        "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
        "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", out_path,
    ]  # fmt: skip


def main(argv: list[str]) -> int:
    """mux.py DIR OUT.mp4 [--fps N] (default 60). Exit codes and stderr lines:
    2 "mux: --fps must be a whole number in 1..240" for a bad --fps (argparse usage errors also exit 2);
    2 "mux: <DIR> holds no capture (frame_000000.png and audio.wav)" when either file is missing;
    3 "mux: ffmpeg not found" when shutil.which("ffmpeg") is None;
    else ffmpeg's own exit code."""
    parser = argparse.ArgumentParser(prog="mux.py")
    parser.add_argument("dir")
    parser.add_argument("out")
    parser.add_argument("--fps", default=str(DEFAULT_FPS))
    try:
        args = parser.parse_args(argv)
    except SystemExit as stop:
        return 2 if stop.code else 0
    fps = int(args.fps) if args.fps.isascii() and args.fps.isdigit() else 0
    if not 1 <= fps <= MAX_FPS:
        print(f"mux: --fps must be a whole number in 1..{MAX_FPS}", file=sys.stderr)
        return 2
    frame = os.path.join(args.dir, "frame_000000.png")
    audio = os.path.join(args.dir, "audio.wav")
    if not os.path.isfile(frame) or not os.path.isfile(audio):
        print(
            f"mux: {args.dir} holds no capture (frame_000000.png and audio.wav)",
            file=sys.stderr,
        )
        return 2
    if shutil.which("ffmpeg") is None:
        print("mux: ffmpeg not found", file=sys.stderr)
        return 3
    return subprocess.run(build_command(args.dir, args.out, fps), check=False).returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
