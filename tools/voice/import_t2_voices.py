#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Imports the Tribes 2 voice lines from the user's own Tribes 2 install into a local voice pack.

Usage: import_t2_voices.py SOURCE [--set NAME] [--out DIR] [--list-sets]
SOURCE: a .vl2 archive or a directory searched recursively for *.vl2 (T2's GameData/base).
Writes <out>/<stem>.wav (PCM16 mono, the source rate) for each T2_LINES entry the set has;
<out> defaults to <first ancestor of this script's directory with a sounds/ subdirectory>/
sounds/voice/t2_<set lowercased>. Exit 0 when at least one line is written (or --list-sets found
a set), 2 for every usage or input error. Python standard library only. The files it writes are
Tribes 2 assets: keep them local, never commit or redistribute them.

--set defaults to Male1 and is matched case-insensitively. --list-sets prints each set name
found, one per line, sorted case-insensitively, and writes nothing. On success it prints
"wrote <n> of 37 lines to <out>" and a hint to select the pack. A mapped member that fails to
decode (a bad WAV, a corrupt compressed stream, an unsupported compression method or an
encrypted member) prints "skip <entry>: <reason>" and the run continues; an existing output file is
overwritten and other files in <out> are left alone. Exit 2 cases: SOURCE missing, no .vl2
under it, no voice set found, --set not among the sets (the available ones are printed), no
--out and no sounds ancestor, zero lines written, or an argument error.
"""
import argparse
import io
import pathlib
import struct
import sys
import wave
import zipfile
import zlib

T2_LINES: dict[str, str] = {
    "shazbot": "gbl.shazbot",
    "quiet": "gbl.quiet",
    "wait": "gbl.wait",
    "move": "vqk.move",
    "oops": "gbl.oops",
    "thanks": "gbl.thanks",
    "anytime": "gbl.anytime",
    "dont_know": "gbl.dunno",
    "woohoo": "gbl.woohoo",
    "hi": "gbl.hi",
    "yes": "gbl.yes",
    "no": "gbl.no",
    "sorry": "vqk.sorry",
    "help": "vqk.help",
    "bye": "gbl.bye",
    "will_capture": "slf.att.flag",
    "will_attack": "slf.att.attack",
    "will_defend": "slf.def.defend",
    "will_stay_on_flag": "slf.def.flag",
    "defend_our_flag": "def.flag",
    "have_flag": "flg.flag",
    "give_flag": "flg.give",
    "retrieve_flag": "flg.retrieve",
    "flag_secure": "flg.secure",
    "take_flag": "flg.take",
    "too_bad": "gbl.aww",
    "best_you_can": "gbl.obnoxious",
    "greatest": "gbl.brag",
    "graceful": "gbl.sarcasm",
    "when_learn": "gbl.when",
    "awesome": "gbl.awesome",
    "good_game": "gbl.goodgame",
    "nice_move": "gbl.nice",
    "great_shot": "gbl.shooting",
    "you_rock": "gbl.rock",
    "cover_me": "def.me",
    "incoming_from": "wrn.enemy",
}
"""Our voice-line stem -> T2 file base name without extension (37 entries)."""

_STEP = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
    449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066,
    2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
]
_INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def _expand(nib, pred, idx):
    """One IMA ADPCM nibble: the next (predictor, step index) from the current ones."""
    step = _STEP[idx]
    diff = step >> 3
    if nib & 1:
        diff += step >> 2
    if nib & 2:
        diff += step >> 1
    if nib & 4:
        diff += step
    pred = pred - diff if nib & 8 else pred + diff
    return max(-32768, min(32767, pred)), max(0, min(88, idx + _INDEX[nib & 7]))


def _chunks(data):
    """The RIFF/WAVE chunks of `data` as {id: payload}, first of each id; ValueError without a header."""
    if len(data) < 12 or data[0:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("no RIFF/WAVE header")
    chunks = {}
    pos = 12
    while pos + 8 <= len(data):
        cid = data[pos : pos + 4]
        (size,) = struct.unpack_from("<I", data, pos + 4)
        chunks.setdefault(cid, data[pos + 8 : pos + 8 + size])
        pos += 8 + size + (size & 1)
    return chunks


def decode_ima_adpcm_wav(data: bytes) -> tuple[int, list[int]]:
    """Decodes a RIFF/WAVE file of IMA ADPCM (format tag 0x11), mono, 4 bits per sample.

    Returns (sample rate, int16 samples). Block layout: block_align bytes per block; the
    first 4 are an int16 LE predictor (the block's first sample), a uint8 step index and a
    reserved byte; every following byte gives two samples, low nibble first, by the IMA
    expansion (the standard IMA ADPCM step table of 89 entries, 7 .. 32767; index table
    [-1, -1, -1, -1, 2, 4, 6, 8] by nibble & 7; predictor clamped to int16, index to 0..88). A last block shorter than block_align is
    decoded through its last byte; a remainder under 4 bytes is ignored. With a fact chunk,
    the result is cut to its sample count (never padded).
    Raises ValueError for: no RIFF/WAVE header; no fmt or no data chunk; format tag other than
    0x11; channels other than 1; bits per sample other than 4; block_align < 5; a block's step
    index above 88.
    """
    chunks = _chunks(data)
    fmt = chunks.get(b"fmt ")
    if fmt is None or len(fmt) < 16:
        raise ValueError("no fmt chunk")
    body = chunks.get(b"data")
    if body is None:
        raise ValueError("no data chunk")
    tag, channels, rate, _, block_align, bits = struct.unpack_from("<HHIIHH", fmt, 0)
    if tag != 0x11:
        raise ValueError("format tag 0x%x is not IMA ADPCM" % tag)
    if channels != 1:
        raise ValueError("%d channels, expected 1" % channels)
    if bits != 4:
        raise ValueError("%d bits per sample, expected 4" % bits)
    if block_align < 5:
        raise ValueError("block_align %d below 5" % block_align)
    samples = []
    for start in range(0, len(body), block_align):
        block = body[start : start + block_align]
        if len(block) < 4:
            break
        pred, idx = struct.unpack_from("<hB", block, 0)
        if idx > 88:
            raise ValueError("step index %d above 88" % idx)
        samples.append(pred)
        for byte in block[4:]:
            pred, idx = _expand(byte & 0x0F, pred, idx)
            samples.append(pred)
            pred, idx = _expand(byte >> 4, pred, idx)
            samples.append(pred)
    fact = chunks.get(b"fact")
    if fact is not None and len(fact) >= 4:
        (count,) = struct.unpack_from("<I", fact, 0)
        del samples[count:]
    return rate, samples


def pcm16_wav(rate: int, samples: list[int]) -> bytes:
    """A RIFF/WAVE file of 16-bit PCM, one channel, `rate` Hz, holding `samples` (int16 range).

    The fmt chunk is 16 bytes, format tag 1; then the data chunk. Empty samples give an empty
    data chunk.
    """
    buffer = io.BytesIO()
    with wave.open(buffer, "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(rate)
        out.writeframes(struct.pack("<%dh" % len(samples), *samples))
    return buffer.getvalue()


def _archives(source):
    """The .vl2 files of `source` (itself when it is a file), in sorted path order."""
    if source.is_file():
        return [source]
    return sorted(p for p in source.rglob("*") if p.is_file() and p.name.lower().endswith(".vl2"))


def find_voice_sets(source: pathlib.Path) -> dict[str, dict[str, tuple[pathlib.Path, str]]]:
    """Voice sets under `source`, a pathlib.Path (required: it is probed with exists, is_file and
    rglob): a .vl2 file or a directory searched recursively for *.vl2.

    Keys are set names as spelled in the archive (first spelling wins); each maps the lowercased
    file base name without extension to (archive path, member name). A member counts when its
    path is exactly audio/voice/<Set>/<base>.wav, case-insensitive on audio, voice and .wav.
    Archives are read in sorted path order; the first holding a set and base wins. A file that
    is not a zip is skipped with one printed line. A missing source gives {}.
    """
    if not source.exists():
        return {}
    sets = {}
    spelling = {}
    for archive in _archives(source):
        try:
            with zipfile.ZipFile(archive) as zf:
                names = zf.namelist()
        except (zipfile.BadZipFile, OSError):
            print("skip %s: not a zip" % archive)
            continue
        for name in names:
            parts = name.split("/")
            if len(parts) != 4 or parts[0].lower() != "audio" or parts[1].lower() != "voice":
                continue
            if not parts[2] or not parts[3].lower().endswith(".wav"):
                continue
            key = spelling.setdefault(parts[2].lower(), parts[2])
            base = parts[3][: -len(".wav")].lower()
            sets.setdefault(key, {}).setdefault(base, (archive, name))
    return sets


def _default_out(set_name):
    """<first ancestor of this script's directory, itself first, with sounds/>/sounds/voice/t2_<set>; None without one."""
    here = pathlib.Path(__file__).resolve().parent
    for directory in (here, *here.parents):
        if (directory / "sounds").is_dir():
            return directory / "sounds" / "voice" / ("t2_" + set_name.lower())
    return None


def main(argv: list[str]) -> int:
    """The command line above; returns the exit code."""
    parser = argparse.ArgumentParser(description="Import Tribes 2 voice lines into a local voice pack.")
    parser.add_argument("source", type=pathlib.Path, help="a .vl2 archive or T2's GameData/base folder")
    parser.add_argument("--set", default="Male1", help="voice set (default Male1)")
    parser.add_argument("--out", type=pathlib.Path, help="output folder")
    parser.add_argument("--list-sets", action="store_true", help="print the voice sets and exit")
    try:
        args = parser.parse_args(argv)
    except SystemExit:
        return 2
    if not args.source.exists():
        print("%s does not exist" % args.source)
        return 2
    if not _archives(args.source):
        print("no .vl2 archive in %s" % args.source)
        return 2
    sets = find_voice_sets(args.source)
    if not sets:
        print("no voice set in %s" % args.source)
        return 2
    names = sorted(sets, key=str.lower)
    if args.list_sets:
        for name in names:
            print(name)
        return 0
    chosen = next((n for n in names if n.lower() == args.set.lower()), None)
    if chosen is None:
        print("no voice set %s; available: %s" % (args.set, ", ".join(names)))
        return 2
    out = args.out if args.out is not None else _default_out(chosen)
    if out is None:
        print("no sounds folder above %s; pass --out" % pathlib.Path(__file__).resolve().parent)
        return 2
    members = sets[chosen]
    written = 0
    for stem, base in T2_LINES.items():
        entry = members.get(base.lower())
        if entry is None:
            continue
        archive, member = entry
        try:
            with zipfile.ZipFile(archive) as zf:
                data = zf.read(member)
            rate, samples = decode_ima_adpcm_wav(data)
        except (
            ValueError,
            struct.error,
            zipfile.BadZipFile,
            OSError,
            zlib.error,
            NotImplementedError,
            RuntimeError,
        ) as error:
            print("skip %s: %s" % (member, error))
            continue
        out.mkdir(parents=True, exist_ok=True)
        (out / (stem + ".wav")).write_bytes(pcm16_wav(rate, samples))
        written += 1
    if written == 0:
        print("no line of set %s written" % chosen)
        return 2
    print("wrote %d of %d lines to %s" % (written, len(T2_LINES), out))
    print(
        "set voice_pack_deep, voice_pack_core or voice_pack_merc = t2_%s in the sound settings"
        " and restart" % chosen.lower()
    )
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
