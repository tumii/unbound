# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Muxes a replay capture directory (frame PNGs and audio.wav) into an mp4 with ffmpeg.

Usage: python3 tools/capture/mux.py DIR OUT.mp4 [--fps N]

DIR is what `./play --replay FILE --capture DIR` wrote: frame_000000.png, frame_000001.png, ...
and audio.wav. The tool runs one ffmpeg command without a shell: H.264 (crf 16, yuv420p) video at
N frames per second (default 60) and 192 kb/s AAC audio, with the index at the file's front.
A directory without audio.wav (a crashed or aborted capture) gets a stderr warning and a video-only
mp4; only a missing frame_000000.png is refused.
"""

import argparse
import os
import shutil
import subprocess
import sys

DEFAULT_FPS = 60
MAX_FPS = 240


def build_command(capture_dir: str, out_path: str, fps: int, audio: bool = True) -> list[str]:
    """The ffmpeg argv that muxes a capture directory into an mp4. With audio=True (the default):
    ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
     "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png",
     "-i", f"{capture_dir}/audio.wav",
     "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
     "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart", out_path]
    With audio=False the same argv without the audio.wav input and without the AAC options:
    ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
     "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png",
     "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p", "-movflags", "+faststart", out_path]"""
    if not audio:
        return [
            "ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
            "-framerate", str(fps), "-i", f"{capture_dir}/frame_%06d.png",
            "-c:v", "libx264", "-crf", "16", "-pix_fmt", "yuv420p",
            "-movflags", "+faststart", out_path,
        ]  # fmt: skip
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
    2 "mux: <DIR> holds no capture (frame_000000.png)" when frame_000000.png is missing;
    3 "mux: ffmpeg not found" when shutil.which("ffmpeg") is None;
    else ffmpeg's own exit code. When audio.wav is missing (and the checks above passed), prints
    "mux: warning: <DIR> has no audio.wav; writing video only" to stderr and muxes video only;
    the warning is printed after the ffmpeg check, so a run that cannot mux prints none."""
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
    if not os.path.isfile(frame):
        print(f"mux: {args.dir} holds no capture (frame_000000.png)", file=sys.stderr)
        return 2
    if shutil.which("ffmpeg") is None:
        print("mux: ffmpeg not found", file=sys.stderr)
        return 3
    has_audio = os.path.isfile(os.path.join(args.dir, "audio.wav"))
    if not has_audio:
        print(f"mux: warning: {args.dir} has no audio.wav; writing video only", file=sys.stderr)
    command = build_command(args.dir, args.out, fps, audio=has_audio)
    return subprocess.run(command, check=False).returncode


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
