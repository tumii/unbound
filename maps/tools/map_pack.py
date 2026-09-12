#!/usr/bin/env python3
"""Packs/unpacks/checks the portable map bundle format (PLAN-map-editor-web.md):
a `<name>.unbmap` file is a zip of exactly one `maps/<name>_source/` directory,
entries stored at the archive root (no directory prefix). Pure stdlib
(zipfile, json, struct, argparse), like maps/tools/ter_to_source.py.

Usage:
    python3 maps/tools/map_pack.py pack   maps/testbed_source            [-o testbed.unbmap]
    python3 maps/tools/map_pack.py unpack testbed.unbmap                  [-o maps/testbed_source] [--force]
    python3 maps/tools/map_pack.py check  testbed.unbmap | maps/testbed_source

`pack` writes `<dir_basename_without _source>.unbmap` to the cwd by default and
fails (exit 2) when the source directory does not have exactly one root-level
`*.json` besides an optional `editor.json`. `unpack` writes to
`maps/<name>_source` by default (name from the bundle's own manifest entry),
refuses to overwrite an existing directory unless `--force`, and rejects any
entry whose name is absolute or has a `..` component. `check` reports every
`check_bundle` finding for a bundle or an already-unpacked source directory,
exit 0 (`ok: ...`) or 1 (one finding per line).
"""
import argparse
import io
import json
import os
import struct
import sys
import zipfile

_PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def manifest_entry_name(names):
    """The bundle's manifest entry: the one root-level '*.json' whose name is not
    'editor.json'. Raises ValueError('bundle must contain exactly one manifest
    *.json at its root, found N') when there are zero or several. Entries in
    subdirectories ('skybox/x.json') never count."""
    candidates = [
        n for n in names
        if "/" not in n and n.endswith(".json") and n != "editor.json"
    ]
    if len(candidates) != 1:
        raise ValueError(
            "bundle must contain exactly one manifest *.json at its root, found "
            f"{len(candidates)}"
        )
    return candidates[0]


def read_png_header(data):
    """(width, height, bit_depth, color_type) from a PNG's IHDR. Raises
    ValueError('not a PNG') on a bad signature or a first chunk that is not IHDR."""
    if len(data) < 8 + 8 + 13 or data[:8] != _PNG_SIGNATURE:
        raise ValueError("not a PNG")
    length = struct.unpack(">I", data[8:12])[0]
    tag = data[12:16]
    if tag != b"IHDR" or length != 13:
        raise ValueError("not a PNG")
    width, height, bit_depth, color_type = struct.unpack(">IIBB", data[16:26])
    return width, height, bit_depth, color_type


def _is_safe_relative_path(path):
    if not path or path.startswith("/"):
        return False
    return not any(part == ".." for part in path.split("/"))


def check_bundle(files):
    """Every finding for a bundle given as {entry name: bytes}; empty = ok.
    Checks, in this order and reporting all of them: exactly one manifest
    (manifest_entry_name); the manifest parses as JSON with a non-empty
    'layers' array and an integer 'cell_size_mm' > 0; every layer's
    'heightmap' entry exists, is a PNG, bit depth 16, color type 0, and has
    layer 0's dimensions; every 'kind_mask' entry exists, is PNG, depth 8,
    type 0, same dimensions; a 'skybox.equirect' entry exists when named;
    every referenced path is relative without '..' components. Does NOT
    re-implement the C++ bake's geometric validation (layer ordering, bounds):
    map_compile is the gate for those."""
    findings = []
    try:
        manifest_name = manifest_entry_name(list(files.keys()))
    except ValueError as e:
        findings.append(str(e))
        return findings

    try:
        manifest = json.loads(files[manifest_name].decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as e:
        findings.append(f"manifest '{manifest_name}' is not valid JSON: {e}")
        return findings
    if not isinstance(manifest, dict):
        findings.append(f"manifest '{manifest_name}': root must be an object")
        return findings

    layers = manifest.get("layers")
    if not isinstance(layers, list) or not layers:
        findings.append(f"manifest '{manifest_name}': 'layers' must be a non-empty array")
        layers = []

    cell_size_mm = manifest.get("cell_size_mm")
    if isinstance(cell_size_mm, bool) or not isinstance(cell_size_mm, int) or cell_size_mm <= 0:
        findings.append(f"manifest '{manifest_name}': 'cell_size_mm' must be an integer > 0")

    layer0_dims = None
    for i, layer in enumerate(layers):
        if not isinstance(layer, dict):
            findings.append(f"layer {i}: not an object")
            continue

        heightmap = layer.get("heightmap")
        if not isinstance(heightmap, str):
            findings.append(f"layer {i}: missing 'heightmap'")
        elif not _is_safe_relative_path(heightmap):
            findings.append(f"layer {i} heightmap '{heightmap}': unsafe path")
        elif heightmap not in files:
            findings.append(f"layer {i} heightmap '{heightmap}': missing from bundle")
        else:
            try:
                w, h, bit_depth, color_type = read_png_header(files[heightmap])
            except ValueError as e:
                findings.append(f"layer {i} heightmap '{heightmap}': {e}")
            else:
                if bit_depth != 16:
                    findings.append(
                        f"layer {i} heightmap '{heightmap}': bit depth {bit_depth}, expected 16"
                    )
                if color_type != 0:
                    findings.append(
                        f"layer {i} heightmap '{heightmap}': color type {color_type}, "
                        "expected 0 (grayscale)"
                    )
                if layer0_dims is None:
                    layer0_dims = (w, h)
                elif (w, h) != layer0_dims:
                    findings.append(
                        f"layer {i} heightmap '{heightmap}': dimensions {w}x{h} differ from "
                        f"layer 0's {layer0_dims[0]}x{layer0_dims[1]}"
                    )

        kind_mask = layer.get("kind_mask")
        if isinstance(kind_mask, str) and kind_mask:
            if not _is_safe_relative_path(kind_mask):
                findings.append(f"layer {i} kind_mask '{kind_mask}': unsafe path")
            elif kind_mask not in files:
                findings.append(f"layer {i} kind_mask '{kind_mask}': missing from bundle")
            else:
                try:
                    kw, kh, kbit, kcolor = read_png_header(files[kind_mask])
                except ValueError as e:
                    findings.append(f"layer {i} kind_mask '{kind_mask}': {e}")
                else:
                    if kbit != 8:
                        findings.append(
                            f"layer {i} kind_mask '{kind_mask}': bit depth {kbit}, expected 8"
                        )
                    if kcolor != 0:
                        findings.append(
                            f"layer {i} kind_mask '{kind_mask}': color type {kcolor}, "
                            "expected 0 (grayscale)"
                        )
                    if (kw, kh) != (layer0_dims or (kw, kh)):
                        findings.append(
                            f"layer {i} kind_mask '{kind_mask}': dimensions {kw}x{kh} differ "
                            f"from its layer's {layer0_dims}"
                        )

    skybox = manifest.get("skybox")
    if isinstance(skybox, dict):
        equirect = skybox.get("equirect")
        if isinstance(equirect, str):
            if not _is_safe_relative_path(equirect):
                findings.append(f"skybox.equirect '{equirect}': unsafe path")
            elif equirect not in files:
                findings.append(f"skybox.equirect '{equirect}': missing from bundle")

    return findings


def _collect_source_files(source_dir):
    names = []
    for root, dirs, filenames in os.walk(source_dir):
        dirs[:] = sorted(d for d in dirs if d != "__pycache__")
        for filename in filenames:
            full = os.path.join(root, filename)
            rel = os.path.relpath(full, source_dir).replace(os.sep, "/")
            names.append(rel)
    return sorted(names)


def pack_dir(source_dir):
    """A .unbmap zip of every regular file under source_dir (recursive), entry
    names relative to source_dir with '/' separators, ZIP_DEFLATED, entries
    sorted by name (deterministic bytes for identical input trees, modulo the
    zip timestamps which are fixed to 1980-01-01). Raises ValueError from
    manifest_entry_name when the directory is not a map source."""
    names = _collect_source_files(source_dir)
    manifest_entry_name(names)

    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, "w", zipfile.ZIP_DEFLATED) as zf:
        for name in names:
            path = os.path.join(source_dir, *name.split("/"))
            with open(path, "rb") as f:
                data = f.read()
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o100644 << 16
            zf.writestr(info, data)
    return buffer.getvalue()


def unpack_bytes(data):
    """{entry name: bytes} for every file entry of a zip. Raises ValueError
    ('unsafe entry name: ...') on an absolute name or a '..' component;
    directory entries are skipped."""
    out = {}
    with zipfile.ZipFile(io.BytesIO(data)) as zf:
        for info in zf.infolist():
            if info.is_dir():
                continue
            name = info.filename
            if not _is_safe_relative_path(name):
                raise ValueError(f"unsafe entry name: {name}")
            out[name] = zf.read(info)
    return out


def _read_dir_as_files(source_dir):
    files = {}
    for name in _collect_source_files(source_dir):
        with open(os.path.join(source_dir, *name.split("/")), "rb") as f:
            files[name] = f.read()
    return files


def main(argv=None):
    """pack | unpack | check as documented in the module docstring; returns
    the exit code (0 ok, 1 check findings, 2 usage/argument errors)."""
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    pack_p = sub.add_parser("pack", help="zip a <name>_source/ directory into a .unbmap bundle")
    pack_p.add_argument("source_dir")
    pack_p.add_argument("-o", "--output")

    unpack_p = sub.add_parser("unpack", help="unzip a .unbmap bundle into a <name>_source/ directory")
    unpack_p.add_argument("bundle")
    unpack_p.add_argument("-o", "--output")
    unpack_p.add_argument("--force", action="store_true")

    check_p = sub.add_parser("check", help="report check_bundle findings for a bundle or a directory")
    check_p.add_argument("target")

    args = parser.parse_args(argv)

    if args.command == "pack":
        source_dir = args.source_dir.rstrip("/")
        try:
            data = pack_dir(source_dir)
        except (ValueError, OSError) as e:
            print(f"map_pack: {e}", file=sys.stderr)
            return 2
        base = os.path.basename(source_dir)
        if base.endswith("_source"):
            base = base[: -len("_source")]
        output = args.output or f"{base}.unbmap"
        with open(output, "wb") as f:
            f.write(data)
        print(f"wrote {output}")
        return 0

    if args.command == "unpack":
        try:
            with open(args.bundle, "rb") as f:
                data = f.read()
            files = unpack_bytes(data)
        except (ValueError, OSError, zipfile.BadZipFile) as e:
            print(f"map_pack: {e}", file=sys.stderr)
            return 2

        output = args.output
        if not output:
            try:
                stem = os.path.splitext(manifest_entry_name(list(files.keys())))[0]
            except ValueError:
                stem = os.path.splitext(os.path.basename(args.bundle))[0]
            output = os.path.join("maps", f"{stem}_source")

        if os.path.exists(output) and not args.force:
            print(f"map_pack: {output} already exists (use --force)", file=sys.stderr)
            return 2

        os.makedirs(output, exist_ok=True)
        for name, content in files.items():
            dest = os.path.join(output, *name.split("/"))
            os.makedirs(os.path.dirname(dest) or output, exist_ok=True)
            with open(dest, "wb") as f:
                f.write(content)
        print(f"unpacked {len(files)} files into {output}")
        return 0

    if args.command == "check":
        target = args.target
        try:
            if os.path.isdir(target):
                files = _read_dir_as_files(target)
            else:
                with open(target, "rb") as f:
                    data = f.read()
                files = unpack_bytes(data)
        except (ValueError, OSError, zipfile.BadZipFile) as e:
            print(f"map_pack: {e}", file=sys.stderr)
            return 2

        findings = check_bundle(files)
        if not findings:
            manifest_name = manifest_entry_name(list(files.keys()))
            manifest = json.loads(files[manifest_name].decode("utf-8"))
            layers = manifest.get("layers", [])
            width = height = 0
            if layers and isinstance(layers[0], dict):
                heightmap = layers[0].get("heightmap")
                if isinstance(heightmap, str) and heightmap in files:
                    width, height, _, _ = read_png_header(files[heightmap])
            name = os.path.splitext(manifest_name)[0]
            print(f"ok: {name} ({len(layers)} layers, {width}x{height})")
            return 0
        for line in findings:
            print(line)
        return 1

    return 2


if __name__ == "__main__":
    sys.exit(main())
