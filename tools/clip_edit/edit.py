# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Renders a JSON edit list to a finished mp4 with ffmpeg.

Usage: python3 tools/clip_edit/edit.py EDIT.json OUT.mp4 [--dry-run]

The edit list names video clips to trim (optionally sped up, silent) and still images to show,
joined by hard cut, crossfade or fade through black, titles drawn over the joined video and an
optional music bed mixed under the game audio. The tool validates the list, builds one ffmpeg
command and runs it without a shell. Exit codes: 0 done, 1 ffmpeg failed (its return code or
the signal that killed it goes to stderr), 2 bad input.
"""

import json
import pathlib
import shlex
import shutil
import subprocess
import sys

USAGE = "usage: edit.py EDIT.json OUT.mp4 [--dry-run]"
FONT_PLACEHOLDER = "<fc-match>"
POSITIONS = ("center", "lower_third", "top")
POSITION_Y = {"center": "(h-text_h)/2", "lower_third": "h*0.72", "top": "h*0.08"}
CLIP_KEYS = (
    "file",
    "image",
    "in_ms",
    "out_ms",
    "duration_ms",
    "xfade_ms",
    "transition",
    "audio",
    "speed_percent",
    "overlays",
)
IMAGE_FORBIDDEN = ("in_ms", "out_ms", "audio", "speed_percent", "overlays")
OVERLAY_KEYS = ("image", "from_ms", "to_ms", "x", "y")
TRANSITIONS = ("fade", "black")
BLACK_EXPR = (
    "if(gt(P,0.5),A*(2*P-1)+if(PLANE,128,16)*(2-2*P),B*(1-2*P)+if(PLANE,128,16)*2*P)"
)
XFADE_TRANSITION = {"fade": "transition=fade", "black": f"transition=custom:expr='{BLACK_EXPR}'"}
SPEED_MIN = 100
SPEED_MAX = 10000


class EditError(Exception):
    """A bad edit list; str() is the message printed after "edit: "."""


def _seconds(ms):
    """Formats a millisecond count as seconds with three decimals."""
    return f"{ms / 1000:.3f}"


def _is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def _check_keys(obj, path, allowed):
    for key in obj:
        if key not in allowed:
            raise EditError(f"{path}: unknown key '{key}'")


def _object(value, path):
    if not isinstance(value, dict):
        raise EditError(f"{path}: must be an object")
    return value


def _int_field(obj, path, key, default, minimum, what):
    if key not in obj:
        if default is None:
            raise EditError(f"{path}: {key} is required")
        return default
    value = obj[key]
    if not _is_int(value) or value < minimum:
        raise EditError(f"{path}: {key} must be {what}")
    return value


def _number_field(obj, path, key, default):
    if key not in obj:
        return default
    value = obj[key]
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise EditError(f"{path}: {key} must be a number")
    return value


def _file_field(obj, path, key, base):
    if key not in obj:
        raise EditError(f"{path}: {key} is required")
    value = obj[key]
    if not isinstance(value, str) or not value:
        raise EditError(f"{path}: {key} must be a string")
    return str(base / value)


def _overlays(clip_raw, where, in_ms, out_ms, base):
    """Validates a video clip's "overlays" list and returns the normalised overlays.

    \\detail Absent gives []. Checks, first violation raised: the list type; then overlay by
    overlay: object, unknown keys, image, from_ms, to_ms, x, y, then
    in_ms <= from_ms < to_ms <= out_ms.
    """
    raw = clip_raw.get("overlays", [])
    if not isinstance(raw, list):
        raise EditError(f"{where}: overlays must be a list")
    overlays = []
    for j, item in enumerate(raw):
        path = f"{where}.overlays[{j}]"
        _object(item, path)
        _check_keys(item, path, OVERLAY_KEYS)
        image = _file_field(item, path, "image", base)
        fields = {
            key: _int_field(item, path, key, None, 0, "a non-negative integer")
            for key in OVERLAY_KEYS[1:]
        }
        if not in_ms <= fields["from_ms"] < fields["to_ms"] <= out_ms:
            raise EditError(f"{path}: needs in_ms <= from_ms < to_ms <= out_ms")
        overlays.append({"image": image, **fields})
    return overlays


def _clip(clip_raw, where, k, previous, base):
    """Validates clips[k] and returns its normalised dict (the clip fields load_edit lists);
    `previous` holds the already normalised clips before it.

    \\detail Checks, first violation raised: unknown keys; the kind (exactly one of file,
    image); the keys the kind forbids; the fields in the order file/image, in_ms, out_ms,
    duration_ms, xfade_ms, transition, audio, speed_percent; then out_ms > in_ms, a sped-up
    length of at least 1 ms, the xfade rules, transition needing an xfade, then the overlays.
    """
    _object(clip_raw, where)
    _check_keys(clip_raw, where, CLIP_KEYS)
    if ("file" in clip_raw) == ("image" in clip_raw):
        raise EditError(f"{where}: needs exactly one of file, image")
    is_image = "image" in clip_raw
    if is_image:
        for key in IMAGE_FORBIDDEN:
            if key in clip_raw:
                raise EditError(f"{where}: {key} is not allowed on an image clip")
    elif "duration_ms" in clip_raw:
        raise EditError(f"{where}: duration_ms is only for an image clip")

    if is_image:
        file = _file_field(clip_raw, where, "image", base)
        duration = _int_field(clip_raw, where, "duration_ms", None, 1, "a positive integer")
        in_ms, out_ms = 0, duration
    else:
        file = _file_field(clip_raw, where, "file", base)
        in_ms = _int_field(clip_raw, where, "in_ms", None, 0, "a non-negative integer")
        out_ms = _int_field(clip_raw, where, "out_ms", None, 0, "a non-negative integer")
    xfade = _int_field(clip_raw, where, "xfade_ms", 0, 0, "a non-negative integer")
    transition = clip_raw.get("transition", "fade")
    if transition not in TRANSITIONS:
        raise EditError(f"{where}: transition must be one of {', '.join(TRANSITIONS)}")
    audio = clip_raw.get("audio", True)
    if not isinstance(audio, bool):
        raise EditError(f"{where}: audio must be a boolean")
    speed = clip_raw.get("speed_percent", 100)
    if not _is_int(speed) or speed < SPEED_MIN or speed > SPEED_MAX:
        raise EditError(
            f"{where}: speed_percent must be an integer from {SPEED_MIN} to {SPEED_MAX}"
        )

    if out_ms <= in_ms:
        raise EditError(f"{where}: out_ms must exceed in_ms")
    length = out_ms - in_ms if speed == 100 else (out_ms - in_ms) * 100 // speed
    if length < 1:
        raise EditError(f"{where}: shorter than 1 ms at speed_percent {speed}")
    if k == 0 and xfade != 0:
        raise EditError(f"{where}: xfade_ms must be 0")
    if k > 0 and (xfade >= previous[k - 1]["length_ms"] or xfade >= length):
        raise EditError(f"{where}: xfade_ms must be below both clip lengths")
    if "transition" in clip_raw and xfade == 0:
        raise EditError(f"{where}: transition needs xfade_ms above 0")
    overlays = [] if is_image else _overlays(clip_raw, where, in_ms, out_ms, base)
    return {
        "kind": "image" if is_image else "video",
        "file": file,
        "in_ms": in_ms,
        "out_ms": out_ms,
        "length_ms": length,
        "xfade_ms": xfade,
        "transition": transition,
        "audio": audio and not is_image and speed == 100,
        "speed_percent": speed,
        "overlays": overlays,
    }


def load_edit(path: pathlib.Path) -> dict:
    """Reads and validates an edit list; returns it with every default filled in and every path
    made absolute against the list's directory.

    \\detail The result has the keys "output" (width, height, fps, crf), "font" (an absolute path
    string, or None when the list sets none), "clips", "titles" (text, start_ms, duration_ms,
    position, size, fade_ms) and "music" (file, gain_db, fade_in_ms, fade_out_ms, game_gain_db;
    None when absent). A title must end at or before the timeline total (total_ms).

    A clip is a video clip (key "file", with in_ms and out_ms required, audio default true and
    speed_percent an integer from 100 to 10000, default 100) or an image clip (key "image" and a
    required duration_ms; no in_ms, out_ms, audio or speed_percent). Either kind takes xfade_ms
    (default 0) and transition ("fade", the default, or "black"; it applies to the join into the
    clip). Each clip in the result has "kind" ("video" or "image"), "file" (the absolute video
    or image path), "in_ms", "out_ms" (0 and duration_ms for an image clip), "length_ms" (its
    timeline length: out_ms - in_ms for a video clip at speed_percent 100, (out_ms - in_ms) *
    100 // speed_percent otherwise, duration_ms for an image clip), "xfade_ms", "transition",
    "audio" (False for an image clip and for speed_percent != 100, whatever the list says) and
    "speed_percent" (100 for an image clip) and "overlays". A crossfade must be below both
    neighbouring clips' length_ms.

    Raises EditError(message) on the first violation, in document order (output, font, clips in
    order, titles in order, music). Within one clip the order is: unknown keys; the kind; the
    keys the kind forbids; the fields in the order file/image, in_ms, out_ms, duration_ms,
    xfade_ms, transition, audio, speed_percent; then out_ms > in_ms, the sped-up length, the
    xfade rules, transition needing an xfade, then the overlays. Does not touch any file but
    `path`. Messages, where <where> is `output`, `clips[<k>]`, `titles[<k>]` or `music`, and
    <path> is the
    edit-list path as given (used for top-level violations):
    - `<path>: cannot read (<reason>)` for a missing or unreadable file;
    - `<path>: invalid JSON (<detail>)` for undecodable or malformed JSON;
    - `<where or path>: must be an object` when a block is not an object;
    - `<where or path>: unknown key '<key>'` for any key not listed;
    - `<where or path>: <key> is required`;
    - `<where or path>: <key> must be <type>` with <type> one of `a positive integer`,
      `a non-negative integer` (in_ms, out_ms, start_ms, xfade_ms, fade_ms, crf, music fades),
      `a number` (gain_db, game_gain_db), `a string` (file, image, font), `a boolean` (audio),
      `a non-empty list` (clips; also `<path>: titles must be a list`) and `a non-empty string`
      (title text); duration_ms (of a title or an image clip), size, width, height and fps are
      positive integers;
    - `<path>: clips must be a non-empty list` for an empty clips list;
    - `clips[<k>]: needs exactly one of file, image` (neither or both);
    - `clips[<k>]: <key> is not allowed on an image clip` (the first present of in_ms, out_ms,
      audio, speed_percent);
    - `clips[<k>]: duration_ms is only for an image clip`;
    - `clips[<k>]: transition must be one of fade, black`;
    - `clips[<k>]: speed_percent must be an integer from 100 to 10000`;
    - `titles[<k>]: position must be one of center, lower_third, top`;
    - `clips[<k>]: out_ms must exceed in_ms`;
    - `clips[<k>]: shorter than 1 ms at speed_percent <p>` when the sped-up length floors to 0;
    - `clips[0]: xfade_ms must be 0`;
    - `clips[<k>]: xfade_ms must be below both clip lengths` (equal to a neighbour's length_ms
      is an error);
    - `clips[<k>]: transition needs xfade_ms above 0` when the clip sets transition (either
      value) with xfade_ms 0; on clips[0] with xfade_ms above 0, `xfade_ms must be 0` comes
      first;
    - `titles[<k>]: ends after the clip (<end> > <total>)` (ending exactly at the total is ok);
    - `titles[<k>]: fade_ms exceeds half the duration` (exactly half is ok).

    A video clip may hold "overlays": a list (may be empty) of objects with exactly the keys
    "image" (a non-empty string, a path relative to the edit list's directory), "from_ms",
    "to_ms", "x" and "y" (each a non-negative integer); from_ms and to_ms are in the clip's
    source clock, like in_ms and out_ms, and must satisfy in_ms <= from_ms < to_ms <= out_ms.
    Each clip in the result has "overlays": a list of {"image": absolute path string,
    "from_ms", "to_ms", "x", "y"} in list order ([] when absent and for every image clip).
    Overlays are checked after the clip's other rules (after "transition needs xfade_ms above
    0"), overlay by overlay, keys in the order image, from_ms, to_ms, x, y, then the window.
    Messages (<where> = clips[<k>], <o> = clips[<k>].overlays[<j>]):
    - `<where>: overlays is not allowed on an image clip` (in the order above, after
      speed_percent);
    - `<where>: overlays must be a list`;
    - `<o>: must be an object`; `<o>: unknown key '<key>'`; `<o>: <key> is required`;
    - `<o>: image must be a string` (also for an empty string); `<o>: <key> must be a
      non-negative integer` (from_ms, to_ms, x, y; a bool or float is not an integer);
    - `<o>: needs in_ms <= from_ms < to_ms <= out_ms`.
    """
    path = pathlib.Path(path)
    base = path.resolve().parent
    try:
        raw = json.loads(path.read_text(encoding="utf-8"))
    except OSError as err:
        raise EditError(f"{path}: cannot read ({err.strerror or err})") from err
    except (json.JSONDecodeError, UnicodeDecodeError) as err:
        raise EditError(f"{path}: invalid JSON ({err})") from err
    root = _object(raw, str(path))
    _check_keys(root, str(path), ("output", "font", "clips", "titles", "music"))

    out_raw = _object(root.get("output", {}), "output")
    _check_keys(out_raw, "output", ("width", "height", "fps", "crf"))
    output = {
        "width": _int_field(out_raw, "output", "width", 1920, 1, "a positive integer"),
        "height": _int_field(out_raw, "output", "height", 1080, 1, "a positive integer"),
        "fps": _int_field(out_raw, "output", "fps", 60, 1, "a positive integer"),
        "crf": _int_field(out_raw, "output", "crf", 18, 0, "a non-negative integer"),
    }

    font = None
    if "font" in root:
        if not isinstance(root["font"], str) or not root["font"]:
            raise EditError(f"{path}: font must be a string")
        font = str(base / root["font"])

    if "clips" not in root:
        raise EditError(f"{path}: clips is required")
    if not isinstance(root["clips"], list) or not root["clips"]:
        raise EditError(f"{path}: clips must be a non-empty list")
    clips = []
    for k, clip_raw in enumerate(root["clips"]):
        clips.append(_clip(clip_raw, f"clips[{k}]", k, clips, base))
    total = total_ms({"clips": clips})

    titles_raw = root.get("titles", [])
    if not isinstance(titles_raw, list):
        raise EditError(f"{path}: titles must be a list")
    titles = []
    for k, title_raw in enumerate(titles_raw):
        where = f"titles[{k}]"
        _object(title_raw, where)
        _check_keys(
            title_raw, where, ("text", "start_ms", "duration_ms", "position", "size", "fade_ms")
        )
        if "text" not in title_raw:
            raise EditError(f"{where}: text is required")
        if not isinstance(title_raw["text"], str) or not title_raw["text"]:
            raise EditError(f"{where}: text must be a non-empty string")
        title = {
            "text": title_raw["text"],
            "start_ms": _int_field(title_raw, where, "start_ms", None, 0, "a non-negative integer"),
            "duration_ms": _int_field(title_raw, where, "duration_ms", None, 1, "a positive integer"),
            "position": title_raw.get("position", "lower_third"),
            "size": _int_field(title_raw, where, "size", 64, 1, "a positive integer"),
            "fade_ms": _int_field(title_raw, where, "fade_ms", 200, 0, "a non-negative integer"),
        }
        if title["position"] not in POSITIONS:
            raise EditError(f"{where}: position must be one of {', '.join(POSITIONS)}")
        end = title["start_ms"] + title["duration_ms"]
        if end > total:
            raise EditError(f"{where}: ends after the clip ({end} > {total})")
        if title["fade_ms"] * 2 > title["duration_ms"]:
            raise EditError(f"{where}: fade_ms exceeds half the duration")
        titles.append(title)

    music = None
    if "music" in root:
        music_raw = _object(root["music"], "music")
        _check_keys(
            music_raw, "music", ("file", "gain_db", "fade_in_ms", "fade_out_ms", "game_gain_db")
        )
        music = {
            "file": _file_field(music_raw, "music", "file", base),
            "gain_db": _number_field(music_raw, "music", "gain_db", -8),
            "fade_in_ms": _int_field(
                music_raw, "music", "fade_in_ms", 500, 0, "a non-negative integer"
            ),
            "fade_out_ms": _int_field(
                music_raw, "music", "fade_out_ms", 1500, 0, "a non-negative integer"
            ),
            "game_gain_db": _number_field(music_raw, "music", "game_gain_db", 0),
        }

    return {"output": output, "font": font, "clips": clips, "titles": titles, "music": music}


def total_ms(edit: dict) -> int:
    """sum(length_ms) - sum(xfade_ms) over the clips of a validated edit."""
    clips = edit["clips"]
    return sum(c["length_ms"] for c in clips) - sum(c["xfade_ms"] for c in clips)


def _ceil_div(numerator, denominator):
    return -(-numerator // denominator)


def _round_div(numerator, denominator):
    """numerator / denominator rounded to the nearest integer, halves up (both non-negative)."""
    return (2 * numerator + denominator) // (2 * denominator)


def clip_frames(clip: dict, fps: int) -> int:
    """The number of frames one clip of a validated edit contributes at `fps` before any join.

    \\detail Assumes a video clip's source frames lie on the output fps grid (frame k at
    k / fps seconds; the game captures at 60 fps). A video clip at speed_percent 100 keeps the
    source frames in [in_ms, out_ms): ceil(out_ms * fps / 1000) - ceil(in_ms * fps / 1000). A
    sped-up clip keeps the first m of those n frames, m = min(n, ceil(length_ms * speed_percent *
    fps / 100000)) (the frames retimed to start before length_ms), and comes out as m * 100 /
    speed_percent frames rounded to the nearest, halves up. An image clip is length_ms * fps /
    1000 frames rounded to the nearest, halves up.
    """
    if clip["kind"] == "image":
        return _round_div(clip["length_ms"] * fps, 1000)
    source = _ceil_div(clip["out_ms"] * fps, 1000) - _ceil_div(clip["in_ms"] * fps, 1000)
    speed = clip["speed_percent"]
    if speed == 100:
        return source
    kept = min(source, _ceil_div(clip["length_ms"] * speed * fps, 100000))
    return _round_div(kept * 100, speed)


def total_frames(edit: dict) -> int:
    """The number of video frames the encoded edit has, at the edit's output fps.

    \\detail Joins clips left to right on clip_frames: a hard cut adds the clip's frames; a join
    with xfade_ms > 0 keeps the frames of the video so far that start before the xfade offset
    ((timeline so far, by length_ms) - xfade_ms, as build_command places it) times fps / 1000
    rounded to the nearest, halves up, and adds the clip's frames. Differs from total_ms * fps /
    1000 by the frames each in, out, length and offset gains or loses off the frame grid.
    """
    fps = edit["output"]["fps"]
    clips = edit["clips"]
    frames = clip_frames(clips[0], fps)
    so_far = clips[0]["length_ms"]
    for clip in clips[1:]:
        fade = clip["xfade_ms"]
        if fade > 0:
            frames = _round_div((so_far - fade) * fps, 1000)
        frames += clip_frames(clip, fps)
        so_far += clip["length_ms"] - fade
    return frames


def _title_filter(title, k, text_dir, font):
    start = title["start_ms"]
    end = start + title["duration_ms"]
    fade = title["fade_ms"]
    parts = [
        f"drawtext=fontfile='{font}'",
        f"textfile='{text_dir}/title_{k}.txt'",
        f"fontsize={title['size']}",
        "fontcolor=white",
        "borderw=3",
        "bordercolor=black@0.8",
        "x=(w-text_w)/2",
        f"y={POSITION_Y[title['position']]}",
        f"enable='between(t,{_seconds(start)},{_seconds(end)})'",
    ]
    if fade > 0:
        s, e, f = _seconds(start), _seconds(end), _seconds(fade)
        s_f, e_f = _seconds(start + fade), _seconds(end - fade)
        parts.append(f"alpha='if(lt(t,{s_f}),(t-{s})/{f},if(gt(t,{e_f}),({e}-t)/{f},1))'")
    return ":".join(parts)


def build_command(edit: dict, out_path: pathlib.Path, font: str) -> list[str]:
    """The full ffmpeg argv (starting with "ffmpeg") for a validated edit, per the plan's Design
    (inputs, -filter_complex graph, maps, encoder flags, -y out_path). Pure: equal inputs give
    equal argv; title text files are referenced as <out_path>.edit/title_<k>.txt, k from 0.

    \\detail Inputs are one -i per clip in order, then the music file when present, then one more
    -i of the same file for every video clip whose "audio" is true, in clip order; that clip's
    audio is read from this second input and its video from the first, so the audio side of
    the graph, which runs far ahead of the video side, never pulls later clips' video frames
    into the graph before the video side reaches them (without the split, a long edit buffers
    its later clips' decoded frames until memory is exhausted). An image
    clip's -i is preceded by "-loop", "1", "-framerate", "<fps>", "-t", "<length_ms as seconds,
    three decimals>". A video clip at speed_percent 100 is trimmed to in_ms..out_ms with
    setpts=PTS-STARTPTS; a sped-up clip's chain is trim=start..end,
    setpts=(PTS-STARTPTS)*100/<speed_percent>,trim=duration=<length_ms as seconds>; an image
    clip's chain has no trim=start and ends in trim=duration=<length_ms as seconds>. Every chain
    scales, pads, sets the output fps and converts to yuv420p. A clip whose "audio" is false
    (every image clip and every sped-up clip) gets anullsrc of its length_ms as audio. Clips are
    joined left to right: xfade (video) and acrossfade (audio) for a clip with xfade_ms > 0,
    with xfade=transition=custom:expr='<BLACK_EXPR>' when the clip's transition is "black" and
    xfade=transition=fade otherwise, at offset (timeline so far, by length_ms) - xfade_ms;
    concat otherwise, the video concat followed by settb=1/<fps> so its output keeps the clips'
    time base and a later xfade accepts it. One drawtext per title follows in list order; a
    title with fade_ms 0 has no alpha expression. BLACK_EXPR fades through black symmetrically:
    xfade's progress P runs from 1 to 0, the outgoing clip dims linearly to black (luma 16,
    chroma 128 of 8-bit yuv420p) over the first half and the incoming clip brightens linearly
    from black over the second, so the darkest frame is mid-fade. amix appears only with music;
    the music fade-out starts at the total minus fade_out_ms, clamped at 0. The final labels are
    [vout] and [aout].

    Overlays: after the music input and the per-clip audio inputs, one input per overlay, clips
    in order and each clip's overlays in order, each a plain "-i", "<image>" (one frame, no
    -loop: a looped image input decodes frames ahead of a clip that starts late in the cut and
    can stall the graph). A video clip with overlays
    ends its chain (after format=yuv420p) in an intermediate label instead of [v<k>]; then per
    overlay an overlay filter onto the previous label:
    overlay=x=<x>:y=<y>:eof_action=repeat:enable='gte(t,<a>)*lt(t,<b>)' with
    a = (from_ms - in_ms) * 100 / speed_percent / 1000 and
    b = (to_ms - in_ms) * 100 / speed_percent / 1000 seconds (three decimals), the single image
    frame repeated for the whole clip; the last one is
    followed by ,format=yuv420p and ends in [v<k>]. So an overlay shows exactly while the
    clip's source time is in [from_ms, to_ms), and it fades with the clip in a join. A clip
    dict without an "overlays" key has none. Clips without overlays give the same argv as
    without the feature.
    """
    output = edit["output"]
    clips = edit["clips"]
    width, height, fps = output["width"], output["height"], output["fps"]
    text_dir = f"{out_path}.edit"
    argv = ["ffmpeg"]
    for clip in clips:
        if clip["kind"] == "image":
            argv += ["-loop", "1", "-framerate", str(fps), "-t", _seconds(clip["length_ms"])]
        argv += ["-i", clip["file"]]
    music = edit["music"]
    if music is not None:
        argv += ["-i", music["file"]]
    audio_input = {}
    for k, clip in enumerate(clips):
        if clip["audio"]:
            audio_input[k] = len(clips) + (music is not None) + len(audio_input)
            argv += ["-i", clip["file"]]
    overlay_input = {}
    next_input = len(clips) + (music is not None) + len(audio_input)
    for k, clip in enumerate(clips):
        for j, overlay in enumerate(clip.get("overlays", [])):
            overlay_input[(k, j)] = next_input
            next_input += 1
            argv += ["-i", overlay["image"]]

    chains = []
    frame = (
        f"scale={width}:{height}:force_original_aspect_ratio=decrease,"
        f"pad={width}:{height}:(ow-iw)/2:(oh-ih)/2,fps={fps},format=yuv420p"
    )
    for k, clip in enumerate(clips):
        start, end = _seconds(clip["in_ms"]), _seconds(clip["out_ms"])
        length = _seconds(clip["length_ms"])
        overlays = clip.get("overlays", [])
        out = f"vb{k}" if overlays else f"v{k}"
        if clip["kind"] == "image":
            chains.append(f"[{k}:v]{frame},trim=duration={length}[{out}]")
        elif clip["speed_percent"] != 100:
            chains.append(
                f"[{k}:v]trim=start={start}:end={end},"
                f"setpts=(PTS-STARTPTS)*100/{clip['speed_percent']},"
                f"trim=duration={length},{frame}[{out}]"
            )
        else:
            chains.append(f"[{k}:v]trim=start={start}:end={end},setpts=PTS-STARTPTS,{frame}[{out}]")
        for j, overlay in enumerate(overlays):
            speed = clip["speed_percent"]
            a = _seconds((overlay["from_ms"] - clip["in_ms"]) * 100 / speed)
            b = _seconds((overlay["to_ms"] - clip["in_ms"]) * 100 / speed)
            last = j == len(overlays) - 1
            target = f"v{k}" if last else f"vo{k}_{j}"
            tail = ",format=yuv420p" if last else ""
            chains.append(
                f"[{out}][{overlay_input[(k, j)]}:v]overlay=x={overlay['x']}:y={overlay['y']}:"
                f"eof_action=repeat:enable='gte(t,{a})*lt(t,{b})'{tail}[{target}]"
            )
            out = target
        if clip["audio"]:
            chains.append(
                f"[{audio_input[k]}:a]atrim=start={start}:end={end},"
                f"asetpts=PTS-STARTPTS,aresample=48000[a{k}]"
            )
        else:
            chains.append(f"anullsrc=r=48000:cl=stereo,atrim=duration={length}[a{k}]")

    video, audio = "v0", "a0"
    so_far = clips[0]["length_ms"]
    for k in range(1, len(clips)):
        clip = clips[k]
        fade = clip["xfade_ms"]
        if fade > 0:
            d = _seconds(fade)
            chains.append(
                f"[{video}][v{k}]xfade={XFADE_TRANSITION[clip['transition']]}:"
                f"duration={d}:"
                f"offset={_seconds(so_far - fade)}[vj{k}]"
            )
            chains.append(f"[{audio}][a{k}]acrossfade=d={d}[aj{k}]")
        else:
            chains.append(f"[{video}][v{k}]concat=n=2:v=1:a=0,settb=1/{fps}[vj{k}]")
            chains.append(f"[{audio}][a{k}]concat=n=2:v=0:a=1[aj{k}]")
        video, audio = f"vj{k}", f"aj{k}"
        so_far += clip["length_ms"] - fade

    titles = edit["titles"]
    if titles:
        for k, title in enumerate(titles):
            label = "vout" if k == len(titles) - 1 else f"vt{k}"
            chains.append(f"[{video}]{_title_filter(title, k, text_dir, font)}[{label}]")
            video = label
    else:
        chains.append(f"[{video}]null[vout]")

    if music is None:
        chains.append(f"[{audio}]anull[aout]")
    else:
        index = len(clips)
        fade_in, fade_out = _seconds(music["fade_in_ms"]), _seconds(music["fade_out_ms"])
        fade_out_start = _seconds(max(0, so_far - music["fade_out_ms"]))
        chains.append(f"[{audio}]volume={music['game_gain_db']}dB[ag]")
        chains.append(
            f"[{index}:a]atrim=start=0:end={_seconds(so_far)},asetpts=PTS-STARTPTS,"
            f"afade=t=in:d={fade_in},afade=t=out:st={fade_out_start}:d={fade_out},"
            f"volume={music['gain_db']}dB[am]"
        )
        chains.append("[ag][am]amix=inputs=2:duration=first:normalize=0[aout]")

    argv += ["-filter_complex", ";".join(chains), "-map", "[vout]", "-map", "[aout]"]
    argv += ["-c:v", "libx264", "-preset", "slow", "-crf", str(output["crf"])]
    argv += ["-pix_fmt", "yuv420p", "-c:a", "aac", "-b:a", "192k", "-movflags", "+faststart"]
    argv += ["-y", str(out_path)]
    return argv


def _resolve_font(font):
    """Returns the font path: `font` when set, else the fc-match bold DejaVu Sans file."""
    if font is not None:
        return font
    if shutil.which("fc-match") is not None:
        result = subprocess.run(
            ["fc-match", "-f", "%{file}", "DejaVu Sans:bold"],
            capture_output=True,
            text=True,
            check=False,
        )
        if result.returncode == 0 and result.stdout.strip():
            return result.stdout.strip()
    raise EditError('no font found; set "font"')


def _refuse_unquotable(label, value):
    """Raises EditError when `value` contains ' or :, which the filtergraph quoting cannot carry."""
    if "'" in value or ":" in value:
        raise EditError(f"{label} path must not contain ' or ': {value}")


def _run(argv):
    args = [a for a in argv if a != "--dry-run"]
    dry_run = len(args) != len(argv)
    if len(args) != 2:
        print(USAGE, file=sys.stderr)
        return 2
    out_path = pathlib.Path(args[1])
    edit = load_edit(pathlib.Path(args[0]))
    _refuse_unquotable("output", str(out_path))
    _refuse_unquotable("font", edit["font"] or "")

    if dry_run:
        font = edit["font"] if edit["font"] is not None else FONT_PLACEHOLDER
        print(f"# total_ms {total_ms(edit)}")
        print(f"# total_frames {total_frames(edit)}")
        for arg in build_command(edit, out_path, font):
            print(shlex.quote(arg))
        return 0

    inputs = [c["file"] for c in edit["clips"]]
    if edit["music"] is not None:
        inputs.append(edit["music"]["file"])
    inputs += [o["image"] for c in edit["clips"] for o in c.get("overlays", [])]
    for file in inputs:
        if not pathlib.Path(file).is_file():
            raise EditError(f"missing file '{file}'")
    font = _resolve_font(edit["font"])
    _refuse_unquotable("font", font)
    text_dir = pathlib.Path(f"{out_path}.edit")
    text_dir.mkdir(parents=True, exist_ok=True)
    for k, title in enumerate(edit["titles"]):
        (text_dir / f"title_{k}.txt").write_text(title["text"], encoding="utf-8")
    result = subprocess.run(build_command(edit, out_path, font), check=False)
    if result.returncode != 0:
        if result.returncode < 0:
            print(f"edit: ffmpeg killed by signal {-result.returncode}", file=sys.stderr)
        else:
            print(f"edit: ffmpeg exited with code {result.returncode}", file=sys.stderr)
        return 1
    return 0


def main(argv: list[str]) -> int:
    """CLI: EDIT.json OUT.mp4 [--dry-run]; returns the exit code (0, 1 ffmpeg failed with
    `edit: ffmpeg exited with code N` or `edit: ffmpeg killed by signal N` on stderr, 2 bad
    input). Wrong argument count prints usage to stderr and returns 2.

    \\detail A bad, missing or unreadable edit list (messages of load_edit), a missing input file
    (`missing file '<path>'`, for a clip's video or image file, the music file or an overlay
    image), an unresolvable font (`no font found; set "font"`) or an output or
    font path containing ' or : (`<label> path must not contain ' or ': <value>`, <label> being
    `output` or `font`; checked also on the path fc-match returns) prints "edit: <message>" to
    stderr and returns 2. --dry-run prints
    "# total_ms <T>", "# total_frames <F>" (total_frames) and then the ffmpeg argv, one
    shlex-quoted argument per line (the font prints as <fc-match> when unset); it creates no
    file, runs no subprocess and checks no input
    file. A real run writes the title text files to <OUT>.edit/ and passes ffmpeg's stderr through.
    """
    try:
        return _run(argv)
    except EditError as err:
        print(f"edit: {err}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
