# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Group `panel`: the editor in the real configure panel, started by ./run_map_editor: its tab, the
map list, open, save, bake, a failed bake and a gone source, then the same map from disk. Works on
maps/zz_editor_check_source, a copy of ubdev_testbed that it removes again."""
import base64
import contextlib
import os
import re
import shutil
import signal
import subprocess
import time
import zipfile

from session import EDITOR_PAGE, ROOT, EditorPage, check_bundle

NAME = "zz_editor_check"
COPY = ROOT / f"maps/{NAME}_source"
BAKED = ROOT / f"bazel-bin/maps/{NAME}.map.ubd"
CONFIG = {
    "active.cfg": "player = tester\n",
    "tester.player.cfg": "player_name = player\nplayer_color = #FFFFFF\neffect_color = #00FFFF\n"
                         "player_uid = 687007b3f55507ee\ntutorial_completed = true\n",
}
BAKE_TIMEOUT_MS = 400000


def maps_status():
    """git's view of the maps folder."""
    return subprocess.run(["git", "status", "--porcelain", "maps"], cwd=ROOT, capture_output=True,
                          text=True, check=True).stdout


def contents(folder):
    """{relative path: bytes} of every file below `folder`."""
    return {str(p.relative_to(folder)): p.read_bytes() for p in folder.rglob("*") if p.is_file()}


@contextlib.contextmanager
def map_copy():
    """The map source the group writes, there for the duration; a left-over one is replaced. The
    map baked from it is removed before and after."""
    shutil.rmtree(COPY, ignore_errors=True)
    BAKED.unlink(missing_ok=True)
    try:
        shutil.copytree(ROOT / "maps/ubdev_testbed_source", COPY)
        manifest = COPY / "ubdev_testbed.json"
        text = manifest.read_text().replace('"name": "ubdev_testbed"', f'"name": "{NAME}"')
        manifest.unlink()
        (COPY / f"{NAME}.json").write_text(text)
        yield
    finally:
        shutil.rmtree(COPY, ignore_errors=True)
        BAKED.unlink(missing_ok=True)


@contextlib.contextmanager
def running_panel(tmp):
    """The panel's address, while it runs: ./run_map_editor with its own configs and an xdg-open
    that opens nothing. The panel and what it started are stopped at the end. Raises RuntimeError
    when no address appears within 20 s."""
    stub, config, log = tmp / "bin", tmp / "config", tmp / "panel.log"
    stub.mkdir()
    (stub / "xdg-open").write_text("#!/bin/sh\nexit 0\n")
    (stub / "xdg-open").chmod(0o755)
    config.mkdir()
    for name, text in CONFIG.items():
        (config / name).write_text(text)
    env = dict(os.environ, PATH=f"{stub}:{os.environ['PATH']}", UNBOUND_CONFIG_DIR=str(config))
    with open(log, "w", encoding="utf-8") as output:
        panel = subprocess.Popen(["stdbuf", "-oL", str(ROOT / "run_map_editor")], env=env, cwd=tmp,
                                 stdout=output, stderr=output, start_new_session=True)
    try:
        deadline = time.monotonic() + 20
        found = None
        while found is None and panel.poll() is None and time.monotonic() < deadline:
            time.sleep(0.1)
            found = re.search(r"launcher at (http[^ #\s]*)", log.read_text(encoding="utf-8"))
        if found is None:
            raise RuntimeError(f"the panel gave no address: {log.read_text(encoding='utf-8')[-300:]!r}")
        yield found.group(1)
    finally:
        with contextlib.suppress(ProcessLookupError):
            os.killpg(panel.pid, signal.SIGTERM)
        try:
            panel.wait(timeout=10)
        except subprocess.TimeoutExpired:
            os.killpg(panel.pid, signal.SIGKILL)
            panel.wait()


def open_tab(session, base):
    """Loads the panel on its map editor page; returns the editor in its frame."""
    session.page.goto(base + "#editor")
    options = session.page.frame_locator("#editor-frame").locator("#mapSelect option")
    options.nth(1).wait_for(state="attached")
    frame = next(f for f in session.page.frames if f.url.endswith("/editor/"))
    return EditorPage(session.page, session.tmp, frame)


def pick(editor, name):
    """Opens map `name` from the dropdown; returns the status line."""
    editor.frame.select_option("#mapSelect", name)
    editor.frame.wait_for_function(
        "(end) => document.getElementById('statusLine').textContent.endsWith(end)",
        arg=f"(maps/{name}_source)")
    return editor.status()


def check_tab(session, editor):
    """The editor's button and its frame in the panel, before anything was clicked."""
    page = session.page
    editor.key("b")
    session.check("B works right after the page loads", editor.active_tool() == "box", editor.active_tool())
    editor.key("v")
    served = editor.frame.evaluate("() => fetch('editor.js', {cache: 'no-store'}).then((r) => r.text())")
    session.check("the panel serves the editor of this tree",
                  served == EDITOR_PAGE.with_name("editor.js").read_text(encoding="utf-8"),
                  "rebuild //src/unbound/app:main")
    last = page.evaluate("""() => {
        const button = [...document.querySelectorAll('#sections button')].at(-1);
        return [button.id, button.title, button.getAttribute('aria-label')]; }""")
    session.check("the map editor is the last button", last == ["nav-editor", "map editor", "map editor"], last)
    for width, height in ((1920, 1080), (1280, 720)):
        page.set_viewport_size({"width": width, "height": height})
        page.wait_for_timeout(200)
        fit = page.evaluate("""() => {
            const e = document.documentElement;
            const box = (id) => document.getElementById(id).getBoundingClientRect();
            const frame = box('editor-frame');
            return {page: [e.scrollWidth, e.scrollHeight], window: [innerWidth, innerHeight],
                    bar: box('sections').bottom, frame: [frame.left, frame.top, frame.right, frame.bottom]}; }""")
        left, top, right, bottom = fit["frame"]
        session.check(f"panel {width}x{height}: no page overflow",
                      fit["page"][0] <= width and fit["page"][1] <= height, fit)
        session.check(f"panel {width}x{height}: the editor fills the window below the buttons",
                      left == 0 and right == width and top >= fit["bar"] - .01 and bottom <= height + .01, fit)


def check_open(session, editor):
    """The dropdown lists every source and opens one. Leaves the group's own map open."""
    names = editor.frame.evaluate("() => [...mapSelect.options].slice(1).map((o) => o.value)")
    folders = sorted(d.name[:-len("_source")] for d in (ROOT / "maps").glob("*_source"))
    session.check("the list is every source folder, sorted", names == folders, (names, folders))
    status = pick(editor, "ubdev_testbed")
    session.check("ubdev_testbed opens with three layers", ": 3 layers" in status, status)
    pick(editor, NAME)


def check_leave_and_return(session, editor):
    """Draws a box and visits another page of the panel. Returns the number of boxes before."""
    page = session.page
    boxes = editor.count("structure")
    editor.tool("box")
    editor.click(editor.at("plan", 0.5, 0.5))
    session.check("a box is drawn", editor.count("structure") == boxes + 1)
    start = editor.at("plan", 0.3, 0.3)
    page.mouse.move(*start)
    page.mouse.wheel(0, -100)
    page.wait_for_timeout(150)
    editor.drag(start, (start[0] + 40, start[1] + 30), button="right")
    keys = "panXMm", "panYMm", "zoom"
    before = editor.model()["structures"], [editor.views()["plan"][k] for k in keys]
    page.click("#nav-settings")
    away = page.locator("#editor-frame").is_hidden()
    page.click("#nav-editor")
    page.locator("#editor-frame").wait_for(state="visible")
    page.wait_for_timeout(200)
    after = editor.model()["structures"], [editor.views()["plan"][k] for k in keys]
    session.check("leaving the page and coming back keeps the box, pan and zoom",
                  away and after == before, (away, before, after))
    return boxes


def same_samples(editor, before, after):
    """Whether two 16-bit PNG files decode to the same bit depth, size and samples."""
    return editor.frame.evaluate("""async (files) => {
        const [a, b] = await Promise.all(files.map((text) =>
            Editor.png.decodeGray(Uint8Array.from(atob(text), (c) => c.charCodeAt(0)))));
        return a.bitDepth === b.bitDepth && a.width === b.width && a.height === b.height &&
            a.samples.length > 0 && a.samples.every((v, i) => v === b.samples[i]); }""",
                                 [base64.b64encode(data).decode() for data in (before, after)])


def check_save(session, editor):
    """Save writes into the source folder. Returns the saved layer files, {name: bytes}."""
    before = contents(COPY)
    editor.frame.click("#saveButton")
    status = editor.wait_status("sav")
    session.check("save status", re.fullmatch(
        rf"saved maps/{NAME}_source \(\d+ files\) — Bake to rebuild", status), status)
    after = contents(COPY)
    changed = {n for n in before.keys() | after.keys() if before.get(n) != after.get(n)}
    layers = [n for n in after if n.endswith(".png")]
    session.check("only the manifest, editor.json and layer images change",
                  changed == {f"{NAME}.json", "editor.json", *layers}, changed)
    session.check("the layer images hold the same samples",
                  len(layers) == 3 and all(same_samples(editor, before[n], after[n]) for n in layers), layers)
    session.check("the dropdown keeps the map after a save",
                  editor.frame.evaluate("() => mapSelect.value") == NAME)
    return {n: after[n] for n in layers}


def bake_in_panel(session, editor, tag):
    """Clicks Bake and waits for its end, checking the button and the panel meanwhile. Returns the
    final status."""
    disabled = "() => bakeButton.disabled"
    editor.frame.click("#bakeButton")
    session.check(f"{tag}: the button greys out", editor.frame.evaluate(disabled))
    session.check(f"{tag}: baking status", editor.status() == f"baking {NAME}…", editor.status())
    start = time.monotonic()
    code = session.page.evaluate("() => fetch('/').then((r) => r.status)")
    session.check(f"{tag}: the panel answers during the bake", code == 200 and time.monotonic() - start < 2,
                  (code, time.monotonic() - start))
    status = editor.wait_status("bake ", BAKE_TIMEOUT_MS)
    session.check(f"{tag}: the button is back", not editor.frame.evaluate(disabled))
    return status


def check_bakes(session, editor, boxes, console):
    """A good bake, a bad map's bake and one whose source is gone. `boxes` is the number of boxes
    before the group drew one; `console` collects the page's error lines."""
    status = bake_in_panel(session, editor, "good bake")
    session.check("bake ok", status == f"bake ok: {NAME} — start a new game to play it", status)
    session.check("the baked map exists", BAKED.is_file())

    pick(editor, NAME)
    session.check("the reopened map has the box", editor.count("structure") == boxes + 1)
    editor.tool("box")
    editor.click(editor.at("plan", 0.3, 0.3))
    editor.set_field("half x", 0)
    editor.frame.click("#saveButton")
    editor.wait_status("saved ")
    console.clear()
    status = bake_in_panel(session, editor, "bad bake")
    session.check("bake failed status", status.startswith("bake failed (exit 1)"), status)
    session.check("the console has the reason", any(
        "structure.half_mm must be > 0 on a box" in line for line in console), console)

    shutil.rmtree(COPY)
    editor.frame.click("#bakeButton")
    editor.wait_status("bake failed to start")
    session.check("a gone source is refused, button back",
                  not editor.frame.evaluate("() => bakeButton.disabled"))


def check_panel(session, base):
    """Everything that needs the panel. Returns the layer files it saved."""
    console, requests = [], []
    session.page.on("console", lambda m: console.append(m.text) if m.type == "error" else None)
    session.page.on("request", lambda r: requests.append(re.sub(r"^https?://[^/]+", "", r.url)))
    editor = open_tab(session, base)
    check_tab(session, editor)
    check_open(session, editor)
    boxes = check_leave_and_return(session, editor)
    layers = check_save(session, editor)
    session.shot("panel-saved")
    check_bakes(session, editor, boxes, console)
    zips = editor.frame.evaluate("() => editorCheck.zips")
    session.check("no zip is read or written with a server", zips == 0, zips)
    editor.open(session.map_bundle("ubdev_testbed"))
    status = editor.status()
    session.check("Open takes a .unbmap in the panel",
                  status.startswith("ubdev_testbed: 3 layers") and "(maps/" not in status, status)
    asked = sorted({path for path in requests if "/api/" in path})
    session.check("the editor asks /editor/api/ only",
                  asked and all(path.startswith("/editor/api/") for path in asked), asked)
    return layers


def check_from_disk(session, layers):
    """The same map from file://: no server controls, and Save writes the same layer files."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    session.check("disk: no dropdown, no Bake", editor.frame.locator("#mapSelect").is_hidden()
                  and editor.frame.locator("#bakeButton").is_hidden())
    editor.open(session.map_bundle("ubdev_testbed"))
    _, bundle = editor.save()
    session.check("disk: Save downloads ubdev_testbed.unbmap", bundle.name.endswith("_ubdev_testbed.unbmap")
                  and editor.status() == "saved ubdev_testbed.unbmap", (bundle.name, editor.status()))
    code, output = check_bundle(bundle)
    session.check("disk: the download is a good bundle", code == 0, output)
    with zipfile.ZipFile(bundle) as archive:
        session.check("disk: the zip holds the same layer files as the server's save",
                      len(layers) == 3 and all(archive.read(n) == data for n, data in layers.items()))


def run(session):
    """Runs the group."""
    shutil.rmtree(COPY, ignore_errors=True)
    before = maps_status()
    with map_copy(), running_panel(session.tmp) as base:
        layers = check_panel(session, base)
        check_from_disk(session, layers)
    session.check("no other file below maps/ changed", maps_status() == before, maps_status())
