# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Group `panel`: the editor in the real configure panel, started by ./run_map_editor: its tab, the
map list, open, save, bake, a failed bake and a gone source, then the same map from disk. Works on
maps/zz_editor_check_source, a copy of ubdev_testbed that it removes again."""
import contextlib
import os
import pathlib
import re
import shutil
import signal
import subprocess
import tempfile
import time
import zipfile

from session import EDITOR_PAGE, OPEN_QUESTION, ROOT, EditorPage, answering, check_bundle

NAME = "zz_editor_check"
COPY = ROOT / f"maps/{NAME}_source"
BAKED = ROOT / f"bazel-bin/maps/{NAME}.map.ubd"
CONFIG = {
    "active.cfg": "player = tester\n",
    "tester.player.cfg": "player_name = player\nplayer_color = #FFFFFF\neffect_color = #00FFFF\n"
                         "player_uid = 687007b3f55507ee\ntutorial_completed = true\n",
    "other.player.cfg": "player_name = other\nplayer_color = #FFFFFF\neffect_color = #00FFFF\n"
                        "player_uid = 11d2c4a09b7e3f58\ntutorial_completed = true\n",
}
QUESTION = "The map editor has unsaved changes. Choose another player and lose them?"
QUIT_QUESTION = ("Quit the panel? This also closes every game and server started from it."
                 " The map editor has unsaved changes; they will be lost.")
BAKE_TIMEOUT_MS = 400000


def maps_status():
    """git's view of the maps folder."""
    return subprocess.run(["git", "status", "--porcelain", "maps"], cwd=ROOT, capture_output=True,
                          text=True, check=True).stdout


def contents(folder):
    """{relative path: bytes} of every file below `folder`."""
    return {str(p.relative_to(folder)): p.read_bytes() for p in folder.rglob("*") if p.is_file()}


def write_copy():
    """Writes the group's own map source, a copy of ubdev_testbed under its name."""
    shutil.copytree(ROOT / "maps/ubdev_testbed_source", COPY)
    manifest = COPY / "ubdev_testbed.json"
    text = manifest.read_text().replace('"name": "ubdev_testbed"', f'"name": "{NAME}"')
    manifest.unlink()
    (COPY / f"{NAME}.json").write_text(text)


@contextlib.contextmanager
def map_copy():
    """The map source the group writes, there for the duration; a left-over one is replaced. The
    map baked from it is removed before and after."""
    shutil.rmtree(COPY, ignore_errors=True)
    BAKED.unlink(missing_ok=True)
    try:
        write_copy()
        yield
    finally:
        shutil.rmtree(COPY, ignore_errors=True)
        BAKED.unlink(missing_ok=True)


@contextlib.contextmanager
def running_panel(tmp, config_files):
    """The panel's address, while it runs: ./run_map_editor with the configs `config_files`
    ({name: text}) and an xdg-open that opens nothing, everything of one start in a folder of its
    own below `tmp`. The panel and what it started are stopped at the end. Raises RuntimeError when
    no address appears within 20 s."""
    folder = pathlib.Path(tempfile.mkdtemp(prefix="panel_", dir=tmp))
    stub, config, log = folder / "bin", folder / "config", folder / "panel.log"
    stub.mkdir()
    (stub / "xdg-open").write_text("#!/bin/sh\nexit 0\n")
    (stub / "xdg-open").chmod(0o755)
    config.mkdir()
    for name, text in config_files.items():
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
    """Opens map `name` from the dropdown, accepting every question on the way; returns the status
    line."""
    with answering(editor.page, accept=True):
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
    set_status = "(text) => { document.getElementById('status').textContent = text; }"
    page.evaluate(set_status, "one\ntwo\nthree")
    page.wait_for_timeout(200)
    fit = page.evaluate("""() => ({
        page: document.documentElement.scrollHeight, window: innerHeight,
        frame: document.getElementById('editor-frame').getBoundingClientRect().bottom })""")
    session.check("three status lines: no page overflow, the editor ends inside the window",
                  fit["page"] <= fit["window"] and fit["frame"] <= fit["window"] + .01, fit)
    page.evaluate(set_status, "")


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


def check_save(session, editor):
    """Save writes into the source folder, the changed files only. Returns the layer files,
    {name: bytes}."""
    before = contents(COPY)
    editor.frame.click("#saveButton")
    status = editor.wait_status("sav")
    session.check("save status", re.fullmatch(
        rf"saved maps/{NAME}_source \(\d+ files\) — Bake to rebuild", status), status)
    after = contents(COPY)
    changed = {n for n in before.keys() | after.keys() if before.get(n) != after.get(n)}
    layers = [n for n in after if n.endswith(".png")]
    session.check("only the manifest and editor.json change",
                  changed == {f"{NAME}.json", "editor.json"}, changed)
    session.check("the layer images keep their bytes",
                  len(layers) == 3 and all(before.get(n) == after[n] for n in layers), layers)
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


def active_player(page):
    """The config name the panel reports as the active player."""
    return page.evaluate("() => fetch('/players').then((r) => r.json()).then((s) => s.active)")


def choose_player(page, config, accept):
    """Clicks `config` in the player menu, which must be open, and answers a dialog with `accept`.
    With `accept` the click must reload the panel, which it waits for; so it also serves a choice
    that asks nothing. Returns the dialogs' messages."""
    entry = page.locator("#player-menu-list button", has_text=f"({config})")
    with answering(page, accept) as answered:
        if accept:
            with page.expect_navigation():
                entry.click()
        else:
            entry.click()
            page.wait_for_timeout(500)
    return [message for _, message in answered]


def check_questions(session, base):
    """The dropdown and the panel's quit ask before unsaved edits are lost; an accepted choice asks
    once. Ends with no unsaved edit."""
    page = session.page
    editor = open_tab(session, base)
    pick(editor, "ubdev_testbed")
    boxes = editor.count("structure")
    editor.tool("box")
    editor.click(editor.at("plan", 0.5, 0.5))
    shown = "() => mapSelect.value"
    for turn in ("first", "second"):
        with answering(page, accept=False) as asked:
            editor.frame.select_option("#mapSelect", "ubdev_carve_slope")
            page.wait_for_timeout(500)
        session.check(f"the dropdown asks the {turn} time", asked == [("confirm", OPEN_QUESTION)],
                      asked)
        value = editor.frame.evaluate(shown)
        session.check(f"a refused choice shows the old map again, {turn} time",
                      value == "ubdev_testbed" and editor.count("structure") == boxes + 1,
                      (value, editor.count("structure")))

    with answering(page, accept=False) as asked:
        page.click("#panel-quit")
        page.wait_for_timeout(500)
    session.check("quitting with an edited map asks with the longer text",
                  asked == [("confirm", QUIT_QUESTION)], asked)
    code = page.evaluate("() => fetch('/').then((r) => r.status)")
    session.check("a refused quit leaves the panel answering and the map open",
                  code == 200 and editor.count("structure") == boxes + 1,
                  (code, editor.count("structure")))
    with answering(page, accept=True) as asked:
        editor.frame.select_option("#mapSelect", "ubdev_carve_slope")
        editor.frame.wait_for_function(
            "() => document.getElementById('statusLine').textContent"
            ".endsWith('(maps/ubdev_carve_slope_source)')")
    session.check("an accepted choice opens the map after exactly one question",
                  asked == [("confirm", OPEN_QUESTION)], asked)


def check_reload(session, base):
    """A reload of the whole panel asks while the editor in its frame has unsaved edits, and not
    after a save. Saves into the group's own map, which must be there."""
    page = session.page
    editor = open_tab(session, base)
    pick(editor, NAME)
    boxes = editor.count("structure")
    editor.tool("box")
    editor.click(editor.at("plan", 0.7, 0.7))
    reload = "() => { setTimeout(() => location.reload(), 0); }"
    with answering(page, accept=False) as asked:
        page.evaluate(reload)
        page.wait_for_timeout(1000)
    session.check("a panel reload with an edited map asks exactly once",
                  [kind for kind, _ in asked] == ["beforeunload"], asked)
    left = editor.frame.evaluate("() => mapSelect.value"), editor.count("structure")
    session.check("a refused panel reload keeps the map and its edit", left == (NAME, boxes + 1),
                  left)
    editor.frame.click("#saveButton")
    editor.wait_status("saved ")
    with answering(page, accept=True) as asked:
        with page.expect_navigation():
            page.evaluate(reload)
    session.check("a panel reload after a save asks nothing", not asked, asked)


def check_players(session, base):
    """Choosing another player asks before it drops an edited map, and only then. Writes the
    group's own map anew. Ends with another load of the panel and `tester` active."""
    page = session.page
    write_copy()
    editor = open_tab(session, base)
    pick(editor, "ubdev_testbed")
    boxes = editor.count("structure")
    editor.tool("box")
    editor.click(editor.at("plan", 0.5, 0.5))
    page.click("#player-plate")
    messages = choose_player(page, "other", accept=False)
    session.check("choosing a player with an edited map asks", messages == [QUESTION], messages)
    session.check("no keeps the map and the player",
                  editor.count("structure") == boxes + 1 and active_player(page) == "tester",
                  (editor.count("structure"), active_player(page)))
    messages = choose_player(page, "other", accept=True)
    session.check("yes reloads with the other player", active_player(page) == "other",
                  active_player(page))
    session.check("yes asks the player question and nothing else", messages == [QUESTION],
                  messages)
    editor = open_tab(session, base)
    pick(editor, "ubdev_testbed")
    page.click("#player-plate")
    messages = choose_player(page, "tester", accept=True)
    session.check("a map just opened asks nothing",
                  not messages and active_player(page) == "tester", (messages, active_player(page)))
    editor = open_tab(session, base)
    pick(editor, NAME)
    editor.tool("box")
    editor.click(editor.at("plan", 0.5, 0.5))
    editor.frame.click("#saveButton")
    editor.wait_status("saved ")
    page.click("#player-plate")
    messages = choose_player(page, "other", accept=True)
    session.check("after a save nothing is asked",
                  not messages and active_player(page) == "other", (messages, active_player(page)))
    editor = open_tab(session, base)
    pick(editor, NAME)
    boxes = editor.count("structure")
    editor.tool("box")
    editor.click(editor.at("plan", 0.3, 0.3))
    drawn = editor.count("structure")
    editor.key("Control+z")
    page.click("#player-plate")
    undone = (drawn, editor.count("structure")) == (boxes + 1, boxes)
    messages = choose_player(page, "tester", accept=True)
    session.check("after undoing every edit nothing is asked",
                  undone and not messages and active_player(page) == "tester",
                  (undone, messages, active_player(page)))


def check_first_start(session, base):
    """The wizard of a first start at the map editor page has the keyboard."""
    page = session.page
    page.goto(base + "#editor")
    page.locator("#setup-wizard.open").wait_for(state="visible")
    page.frame_locator("#editor-frame").locator("#mapSelect option").nth(1).wait_for(state="attached")
    page.wait_for_timeout(500)
    focused = page.evaluate("() => document.activeElement.id")
    session.check("first start: the wizard's name has the focus", focused == "setup-name", focused)
    page.keyboard.type("abc")
    typed = page.input_value("#setup-name")
    session.check("first start: typed letters land in the name", typed == "abc", typed)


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
    check_questions(session, base)
    check_players(session, base)
    check_reload(session, base)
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
    with map_copy():
        with running_panel(session.tmp, CONFIG) as base:
            layers = check_panel(session, base)
            check_from_disk(session, layers)
        with running_panel(session.tmp, {}) as base:
            check_first_start(session, base)
    session.check("no other file below maps/ changed", maps_status() == before, maps_status())
