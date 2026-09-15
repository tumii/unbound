#!/usr/bin/env python3
"""Serves the browser map editor (maps/tools/editor/) over HTTP so it can list, open,
save-in-place and bake the maps under maps/*_source/ (PLAN-map-editor-launcher.md).
Pure stdlib (argparse, http.server, json, os, pathlib, re, subprocess, threading,
webbrowser, urllib.parse); imports map_pack from its own directory.

Usage:
    ./run_map_editor [--port 8765] [--no-browser] [--maps-dir DIR] [--editor-dir DIR]

Binds 127.0.0.1 only: the save endpoint writes into the working tree, and nothing
outside this machine may reach it. That is the whole security model.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import threading
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import map_pack

MAP_NAME_RE = re.compile(r"^[a-z0-9_]+$")

_STATIC_MIME_TYPES = {
    ".html": "text/html",
    ".js": "text/javascript",
}


def list_map_sources(maps_dir):
    """Sorted list of map stems for every '<stem>_source/' directory directly under
    maps_dir whose file tree satisfies map_pack.manifest_entry_name (exactly one
    root-level *.json besides editor.json). Non-source directories, plain files and
    'classic_import' are skipped silently. Returns [] for a missing maps_dir. Never
    raises for filesystem content."""
    if not os.path.isdir(maps_dir):
        return []
    stems = []
    for entry in os.listdir(maps_dir):
        if not entry.endswith("_source"):
            continue
        full = os.path.join(maps_dir, entry)
        if not os.path.isdir(full):
            continue
        names = []
        for root, dirs, filenames in os.walk(full):
            dirs[:] = sorted(d for d in dirs if d != "__pycache__")
            for filename in filenames:
                rel = os.path.relpath(os.path.join(root, filename), full)
                names.append(rel.replace(os.sep, "/"))
        try:
            map_pack.manifest_entry_name(names)
        except ValueError:
            continue
        stems.append(entry[: -len("_source")])
    return sorted(stems)


def source_dir_for(maps_dir, name):
    """os.path.join(maps_dir, name + "_source") when name matches MAP_NAME_RE, else
    None. Pure; does not touch the filesystem."""
    if not MAP_NAME_RE.match(name):
        return None
    return os.path.join(maps_dir, name + "_source")


def route(method, path):
    """Parses a request line into (kind, name) with kind in {"static", "maps_list",
    "bundle_get", "bundle_put", "bake_post", "bake_get", "not_found",
    "method_not_allowed"}; name is the map stem for the bundle/bake kinds (validated
    against MAP_NAME_RE -- an invalid stem is "not_found"), the file name for
    "static" ("index.html" for "/"; any path with a "/" after the leading one or a
    ".." component is "not_found"). Query strings are ignored. Pure."""
    split = urlsplit(path)
    clean = split.path

    if clean == "/api/maps":
        if method != "GET":
            return ("method_not_allowed", None)
        return ("maps_list", None)

    if clean == "/api/bake":
        if method != "GET":
            return ("method_not_allowed", None)
        return ("bake_get", None)

    if clean.startswith("/api/bake/"):
        if method != "POST":
            return ("method_not_allowed", None)
        name = clean[len("/api/bake/"):]
        if not MAP_NAME_RE.match(name):
            return ("not_found", None)
        return ("bake_post", name)

    if clean.startswith("/maps/") and clean.endswith(".unbmap"):
        name = clean[len("/maps/"): -len(".unbmap")]
        if not MAP_NAME_RE.match(name):
            return ("not_found", None)
        if method == "GET":
            return ("bundle_get", name)
        if method == "PUT":
            return ("bundle_put", name)
        return ("method_not_allowed", None)

    if method != "GET":
        return ("method_not_allowed", None)

    filename = "index.html" if clean == "/" else clean[1:]
    if "/" in filename or ".." in filename.split("/"):
        return ("not_found", None)
    return ("static", filename)


def bundle_bytes(maps_dir, name):
    """map_pack.pack_dir of the map's source directory. Raises FileNotFoundError
    when the directory is absent and ValueError when it is not a map source (both
    map to 404 in the handler)."""
    source_dir = os.path.join(maps_dir, name + "_source")
    if not os.path.isdir(source_dir):
        raise FileNotFoundError(source_dir)
    return map_pack.pack_dir(source_dir)


def save_bundle(maps_dir, name, data):
    """Unpacks data into source_dir_for(maps_dir, name): replaces files with
    matching entry names, leaves other files alone, creates the directory and
    subdirectories as needed. Returns the number of files written. Raises
    ValueError (handler: 400) when data is not a zip, an entry name is unsafe
    (map_pack.unpack_bytes), the manifest entry is not '<name>.json', or
    map_pack.check_bundle reports findings (message: findings joined by "; "). On
    ValueError nothing has been written."""
    import zipfile

    try:
        files = map_pack.unpack_bytes(data)
    except zipfile.BadZipFile as e:
        raise ValueError(f"not a zip: {e}") from e

    manifest_name = map_pack.manifest_entry_name(list(files.keys()))
    expected = name + ".json"
    if manifest_name != expected:
        raise ValueError(
            f"bundle manifest is '{manifest_name}', expected '{expected}'"
        )

    findings = map_pack.check_bundle(files)
    if findings:
        raise ValueError("; ".join(findings))

    source_dir = source_dir_for(maps_dir, name)
    for entry_name, content in files.items():
        dest = os.path.join(source_dir, *entry_name.split("/"))
        os.makedirs(os.path.dirname(dest) or source_dir, exist_ok=True)
        with open(dest, "wb") as f:
            f.write(content)
    return len(files)


def bake_command(name):
    """["bazel", "build", "//maps:<name>_fpsmap_gen"]. Pure."""
    return ["bazel", "build", f"//maps:{name}_fpsmap_gen"]


def tail_lines(text, count):
    """The last `count` lines of text joined by "\\n" (fewer when text has fewer;
    "" for ""). Pure."""
    if text == "":
        return ""
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines = lines[:-1]
    return "\n".join(lines[-count:])


class BakeJob:
    """One background bake at a time. start(name, cwd) runs bake_command(name)
    with stdout+stderr captured in a daemon thread and returns True, or returns
    False without starting when a bake is running. status() is the JSON-able dict
    documented in the plan's HTTP table ({"state": "idle"} / "running" / "done"
    with exitCode and tail = last tail_lines lines). Constructor takes
    runner=subprocess.run for tests to inject a fake and tail_lines=20."""

    def __init__(self, runner=subprocess.run, tail_lines=20):
        self._runner = runner
        self._tail_lines = tail_lines
        self._lock = threading.Lock()
        self._state = {"state": "idle"}
        self._running = False

    def start(self, name, cwd):
        """Starts a background bake of `name` with working directory `cwd`. Returns
        True and transitions status() to "running" immediately, or returns False
        without starting anything when a bake is already running."""
        with self._lock:
            if self._running:
                return False
            self._running = True
            self._state = {"state": "running", "name": name}

        def run():
            result = self._runner(
                bake_command(name),
                cwd=cwd,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
            )
            output = result.stdout or ""
            with self._lock:
                self._state = {
                    "state": "done",
                    "name": name,
                    "exitCode": result.returncode,
                    "tail": tail_lines(output, self._tail_lines),
                }
                self._running = False

        threading.Thread(target=run, daemon=True).start()
        return True

    def status(self):
        """The current JSON-able status dict, as documented on the class."""
        with self._lock:
            return dict(self._state)
