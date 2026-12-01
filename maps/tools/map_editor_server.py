#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Serves the browser map editor (maps/tools/editor/) over HTTP so it can list, open,
save-in-place and bake the maps under maps/*_source/.
Pure stdlib (argparse, http.server, json, os, re, subprocess, threading,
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
    """map_pack.pack_dir of the map's source directory. Raises ValueError when
    name does not match MAP_NAME_RE, FileNotFoundError when the directory is
    absent, and ValueError when it is not a map source (all three map to 404 in
    the handler)."""
    source_dir = source_dir_for(maps_dir, name)
    if source_dir is None:
        raise ValueError(f"invalid map name: {name}")
    if not os.path.isdir(source_dir):
        raise FileNotFoundError(source_dir)
    return map_pack.pack_dir(source_dir)


def save_bundle(maps_dir, name, data):
    """Unpacks data into source_dir_for(maps_dir, name): replaces files with
    matching entry names, leaves other files alone, creates the directory and
    subdirectories as needed. Returns the number of files written. Raises
    ValueError (handler: 400) when name does not match MAP_NAME_RE, data is not
    a zip, an entry name is unsafe (map_pack.unpack_bytes), the manifest entry
    is not '<name>.json', or map_pack.check_bundle reports findings (message:
    findings joined by "; "). On ValueError nothing has been written."""
    import zipfile

    source_dir = source_dir_for(maps_dir, name)
    if source_dir is None:
        raise ValueError(f"invalid map name: {name}")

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

    for entry_name, content in files.items():
        dest = os.path.join(source_dir, *entry_name.split("/"))
        os.makedirs(os.path.dirname(dest) or source_dir, exist_ok=True)
        with open(dest, "wb") as f:
            f.write(content)
    return len(files)


def bake_command(name):
    """["bazel", "build", "//maps:<name>_ubdmap_gen"]. Pure."""
    return ["bazel", "build", f"//maps:{name}_ubdmap_gen"]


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
    documented in the HTTP API ({"state": "idle"} / "running" / "done"
    with exitCode and tail = last tail_lines lines). Constructor takes
    runner=subprocess.run for tests to inject a fake and tail_lines=20. When the
    runner itself raises (bazel missing from PATH, an injected runner failing),
    the job still ends in "done" with exitCode -1 and tail = str(exception), so
    a raising runner never wedges the job in "running" forever."""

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
            try:
                result = self._runner(
                    bake_command(name),
                    cwd=cwd,
                    stdout=subprocess.PIPE,
                    stderr=subprocess.STDOUT,
                    text=True,
                )
                exit_code = result.returncode
                output = result.stdout or ""
            except Exception as e:
                exit_code = -1
                output = str(e)
            with self._lock:
                self._state = {
                    "state": "done",
                    "name": name,
                    "exitCode": exit_code,
                    "tail": tail_lines(output, self._tail_lines),
                }
                self._running = False

        threading.Thread(target=run, daemon=True).start()
        return True

    def status(self):
        """The current JSON-able status dict, as documented on the class."""
        with self._lock:
            return dict(self._state)


def _content_type(filename):
    for suffix, mime in _STATIC_MIME_TYPES.items():
        if filename.endswith(suffix):
            return mime
    return "application/octet-stream"


def _json_response(status, payload):
    body = json.dumps(payload).encode("utf-8")
    headers = {
        "Content-Type": "application/json; charset=utf-8",
        "Content-Length": str(len(body)),
        "Cache-Control": "no-store",
    }
    return status, headers, body


def handle_request(maps_dir, editor_dir, bake_job, repo_root, method, path, body):
    """The whole request/response mapping of the HTTP contract, without a socket:
    routes `method, path` (route()), then serves static files from editor_dir, the
    /api/maps listing, the /maps/<name>.unbmap GET/PUT and the /api/bake[/<name>]
    endpoints against maps_dir and bake_job (a BakeJob; its background bake's cwd
    is repo_root). Returns (status:int, headers:dict, body:bytes). `body` is the
    request body, only used for bundle_put. Every JSON response carries
    Content-Type: application/json; charset=utf-8 and Cache-Control: no-store;
    every static response carries Cache-Control: no-store and a MIME type by
    extension (.html/.js; else application/octet-stream). This is the tested
    surface for the handler (maps_editor_server_test.py); the http.server.Handler
    class below only reads the socket and calls this."""
    kind, name = route(method, path)

    if kind == "static":
        file_path = os.path.join(editor_dir, name)
        if not os.path.isfile(file_path):
            return _json_response(404, {"error": "not found"})
        with open(file_path, "rb") as f:
            data = f.read()
        headers = {
            "Content-Type": _content_type(name),
            "Content-Length": str(len(data)),
            "Cache-Control": "no-store",
        }
        return 200, headers, data

    if kind == "maps_list":
        maps = [
            {
                "name": stem,
                "dir": f"maps/{stem}_source",
                "bakeTarget": f"//maps:{stem}_ubdmap_gen",
            }
            for stem in list_map_sources(maps_dir)
        ]
        return _json_response(200, {"maps": maps})

    if kind == "bundle_get":
        try:
            data = bundle_bytes(maps_dir, name)
        except (FileNotFoundError, ValueError) as e:
            return _json_response(404, {"error": str(e)})
        headers = {
            "Content-Type": "application/octet-stream",
            "Content-Length": str(len(data)),
            "Content-Disposition": f'attachment; filename="{name}.unbmap"',
            "Cache-Control": "no-store",
        }
        return 200, headers, data

    if kind == "bundle_put":
        try:
            written = save_bundle(maps_dir, name, body)
        except ValueError as e:
            return _json_response(400, {"error": str(e)})
        return _json_response(200, {"written": written, "dir": f"maps/{name}_source"})

    if kind == "bake_post":
        started = bake_job.start(name, repo_root)
        if not started:
            running_name = bake_job.status().get("name", name)
            return _json_response(
                409, {"error": f"bake already running: {running_name}"}
            )
        return _json_response(202, {"target": f"//maps:{name}_ubdmap_gen"})

    if kind == "bake_get":
        return _json_response(200, bake_job.status())

    if kind == "method_not_allowed":
        return _json_response(405, {"error": "not found"})

    return _json_response(404, {"error": "not found"})


def _log_error_line(method, path, status, body):
    """Emits the one stdout line emitted on an error response to a
    /maps/* request, extracting the 'error' field from a JSON body when present."""
    if status < 400 or not path.startswith("/maps/"):
        return
    message = ""
    try:
        message = json.loads(body.decode("utf-8")).get("error", "")
    except (ValueError, UnicodeDecodeError):
        pass
    print(f"{method} {path} -> {status} {message}")


class Handler(BaseHTTPRequestHandler):
    """\brief The http.server glue: reads the request off the socket, calls
    handle_request with the server's maps_dir/editor_dir/bake_job/repo_root, and
    writes the response back. All behaviour lives in handle_request; this class
    adds nothing that needs testing beyond the socket plumbing."""

    protocol_version = "HTTP/1.1"

    def _dispatch(self, method):
        length = int(self.headers.get("Content-Length", 0) or 0)
        body = self.rfile.read(length) if length else b""
        status, headers, response_body = handle_request(
            self.server.maps_dir,
            self.server.editor_dir,
            self.server.bake_job,
            self.server.repo_root,
            method,
            self.path,
            body,
        )
        _log_error_line(method, self.path, status, response_body)
        self.send_response(status)
        for key, value in headers.items():
            self.send_header(key, value)
        self.end_headers()
        if response_body:
            self.wfile.write(response_body)

    def do_GET(self):
        self._dispatch("GET")

    def do_PUT(self):
        self._dispatch("PUT")

    def do_POST(self):
        self._dispatch("POST")

    def do_DELETE(self):
        self._dispatch("DELETE")

    def log_message(self, format, *args):
        pass


_THIS_DIR = os.path.dirname(os.path.abspath(__file__))
_DEFAULT_REPO_ROOT = os.path.dirname(os.path.dirname(_THIS_DIR))
_DEFAULT_MAPS_DIR = os.path.join(_DEFAULT_REPO_ROOT, "maps")
_DEFAULT_EDITOR_DIR = os.path.join(_THIS_DIR, "editor")


def main(argv=None):
    """Parses --port (default 8765), --no-browser, --maps-dir (default <repo>/maps,
    where <repo> is two levels above this file), --editor-dir (default <this
    file's dir>/editor); binds 127.0.0.1:<port>; prints "map editor at
    http://127.0.0.1:<port>/ (maps: <maps_dir>)"; opens the browser unless
    --no-browser; serves until KeyboardInterrupt. Returns 0, or 2 when the port
    is in use (message on stderr)."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--no-browser", action="store_true")
    parser.add_argument("--maps-dir", default=_DEFAULT_MAPS_DIR)
    parser.add_argument("--editor-dir", default=_DEFAULT_EDITOR_DIR)
    args = parser.parse_args(argv)

    maps_dir = os.path.abspath(args.maps_dir)
    editor_dir = os.path.abspath(args.editor_dir)
    repo_root = _DEFAULT_REPO_ROOT

    try:
        httpd = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    except OSError as e:
        print(f"map_editor_server: could not bind 127.0.0.1:{args.port}: {e}", file=sys.stderr)
        return 2

    httpd.maps_dir = maps_dir
    httpd.editor_dir = editor_dir
    httpd.bake_job = BakeJob()
    httpd.repo_root = repo_root

    url = f"http://127.0.0.1:{args.port}/"
    print(f"map editor at {url} (maps: {maps_dir})")
    if not args.no_browser:
        webbrowser.open(url)

    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        httpd.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
