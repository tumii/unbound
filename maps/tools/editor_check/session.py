# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""What the groups of the map editor check share: the results, the browser, a driver that works the
editor through its own controls, and the helpers around saved bundles (pack, bake, compare)."""
import contextlib
import json
import math
import pathlib
import subprocess
import sys
import tempfile
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[3]
MAP_COMPILE = ROOT / "bazel-bin/src/unbound/world/map_compile"
MAP_PACK = ROOT / "maps/tools/map_pack.py"
EDITOR_PAGE = ROOT / "maps/tools/editor/index.html"
CANVAS = {"plan": "planCanvas", "x": "sectionXCanvas", "y": "sectionYCanvas"}
MODEL_ARRAY = {
    "structure": "structures", "region": "regions", "spawnZone": "spawnZones", "zone": "zones",
    "objective": "objectives", "feature": "features",
}
WHEEL_FACTOR = 1.1
OPEN_QUESTION = "The map has unsaved changes. Open another map and lose them?"
NEW_QUESTION = "The map has unsaved changes. Start a new map and lose them?"

HOOK = """() => {
  const seen = window.editorCheck = {model: null, plan: null, x: null, y: null, zips: 0};
  const plan = Editor.views.drawPlan, section = Editor.views.drawSection;
  Editor.views.drawPlan = (ctx, view, model, ui) => {
    seen.model = model;
    seen.plan = {...view};
    return plan(ctx, view, model, ui);
  };
  Editor.views.drawSection = (ctx, view, model, axis, selection) => {
    seen[axis] = {...view};
    return section(ctx, view, model, axis, selection);
  };
  for (const name of ['read', 'write']) {
    const call = Editor.zip[name];
    Editor.zip[name] = (...args) => { seen.zips += 1; return call(...args); };
  }
  seen.aabb = (kind, record) => {
    const m = seen.model;
    const at = (layer, x, y) =>
      Editor.model.heightMmAt(m.layers[layer] || m.layers[0], m.cellSizeMm, x, y);
    const ground = (x, y) => at(0, x, y);
    if (kind === 'structure') return Editor.geometry.structureAabb(record, ground);
    if (kind === 'region') return Editor.geometry.regionAabb(record, at);
    if (kind === 'objective') return Editor.geometry.objectiveAabb(record);
    if (kind === 'feature') return Editor.geometry.featureAabb(record, ground);
    return Editor.geometry.zoneAabb(record, ground);
  };
}"""


class Results:
    """Counts and prints the checks of a run."""

    def __init__(self):
        self.group = ""
        self.checks = 0
        self.failed = 0

    def begin(self, group):
        """Makes `group` the group that later checks belong to."""
        self.group = group

    def check(self, name, ok, detail=""):
        """Prints one line for check `name` of the current group and counts it; `detail` is shown
        only when `ok` is false. Returns `ok`."""
        self.checks += 1
        if ok:
            print(f"ok   {self.group}: {name}", flush=True)
        else:
            self.failed += 1
            print(f"FAIL {self.group}: {name}: {str(detail).strip()}", flush=True)
        return ok


class Session:
    """What one group works with: `results`, the browser `context` and its first `page`, the
    output folder `out`, the temporary folder `tmp` and the uncaught `page_errors` so far."""

    def __init__(self, results, context, out, tmp):
        self.results = results
        self.context = context
        self.page = context.new_page()
        self.out = out
        self.tmp = tmp
        self.page_errors = []
        context.on("weberror", lambda e: self.page_errors.append(str(e.error)))

    def check(self, name, ok, detail=""):
        """Results.check of this session's results."""
        return self.results.check(name, ok, detail)

    def shot(self, name):
        """Writes a screenshot of the page to `<out>/<name>.png`."""
        self.page.screenshot(path=str(self.out / f"{name}.png"))

    def map_bundle(self, name):
        """The path of the packed source of map `name`, packed at the first call."""
        bundle = self.tmp / f"{name}.unbmap"
        if not bundle.exists():
            pack(ROOT / f"maps/{name}_source", bundle)
        return bundle


@contextlib.contextmanager
def browser_session(playwright, chromium, results, out, tmp):
    """A Session in a headless Chromium with a fresh profile below `tmp`; closed at the end, where a
    browser that Ctrl+C has already ended counts as closed."""
    context = playwright.chromium.launch_persistent_context(
        tempfile.mkdtemp(prefix="profile_", dir=tmp), executable_path=str(chromium), headless=True,
        ignore_default_args=["--hide-scrollbars"], viewport={"width": 1280, "height": 720},
        accept_downloads=True)
    try:
        context.set_default_timeout(10000)
        yield Session(results, context, out, tmp)
    finally:
        with contextlib.suppress(Exception):
            context.close()


@contextlib.contextmanager
def answering(page, accept):
    """While it lasts, every dialog of `page` is accepted (with `accept`) or else dismissed. Yields
    the list of (type, message) of the dialogs it answered, filled as they come; its listener is
    removed at the end."""
    answered = []

    def answer(dialog):
        answered.append((dialog.type, dialog.message))
        if accept:
            dialog.accept()
        else:
            dialog.dismiss()

    page.on("dialog", answer)
    try:
        yield answered
    finally:
        page.remove_listener("dialog", answer)


class EditorPage:
    """Drives one loaded editor page or frame through its own controls, with mouse and keyboard."""

    def __init__(self, page, tmp, frame=None):
        """`page` owns the mouse and the keyboard; `frame` holds the editor when it is not the page
        itself. Saved bundles go below `tmp`. The editor must be loaded; every navigation needs a
        new EditorPage, which installs the hook that records the model and the views."""
        self.page = page
        self.frame = frame or page
        self.tmp = tmp
        self.saves = 0
        self.frame.evaluate(HOOK)

    @classmethod
    def from_disk(cls, page, tmp):
        """Loads the editor from file:// in `page`."""
        page.goto(EDITOR_PAGE.as_uri())
        return cls(page, tmp)

    def model(self):
        """The live model as plain data (no heightmap samples)."""
        return self.frame.evaluate("""() => JSON.parse(JSON.stringify(editorCheck.model,
            (key, value) => key === 'samples' || key === 'otherFiles' ? undefined : value))""")

    def record(self, kind, index):
        """The live record of one object, e.g. record("structure", 0)."""
        return self.model()[MODEL_ARRAY[kind]][index]

    def count(self, kind):
        """How many objects of `kind` the model has."""
        return len(self.model()[MODEL_ARRAY[kind]])

    def samples(self, layer):
        """The heightmap samples of layer `layer`, row by row."""
        return self.frame.evaluate("(i) => Array.from(editorCheck.model.layers[i].samples)", layer)

    def aabb(self, kind, index):
        """The object's bounding box in world mm: minX, maxX, minY, maxY, minZ, maxZ."""
        return self.frame.evaluate(
            "([kind, name, i]) => editorCheck.aabb(kind, editorCheck.model[name][i])",
            [kind, MODEL_ARRAY[kind], index])

    def status(self):
        """The status line's text."""
        return self.frame.evaluate("() => document.getElementById('statusLine').textContent")

    def wait_status(self, start, timeout=10000):
        """Waits until the status line starts with `start`, and returns it."""
        self.frame.wait_for_function(
            "(s) => document.getElementById('statusLine').textContent.startsWith(s)",
            arg=start, timeout=timeout)
        return self.status()

    def run_check(self):
        """Clicks Check and returns the status line."""
        self.frame.click("#checkButton")
        return self.status()

    def heading(self):
        """The property panel's heading, e.g. "map" or "structure 3"."""
        return self.frame.evaluate("() => document.querySelector('#propertyPanel h3').textContent")

    def tool(self, name):
        """Clicks the palette button data-tool=`name`."""
        self.frame.click(f"[data-tool={name}]")

    def active_tool(self):
        """The data-tool of the marked palette button."""
        return self.frame.evaluate(
            "() => document.querySelector('[data-tool].active').getAttribute('data-tool')")

    def key(self, *keys):
        """Presses each key or chord in turn, e.g. key("Shift+ArrowUp")."""
        for key in keys:
            self.page.keyboard.press(key)

    def views(self):
        """The last drawn views, {"plan", "x", "y"}; a cut is None until it was drawn."""
        return self.frame.evaluate("""() => structuredClone(
            {plan: editorCheck.plan, x: editorCheck.x, y: editorCheck.y})""")

    def canvas_box(self, view):
        """The page pixel box (x, y, width, height) of a view's canvas inside its borders."""
        canvas = self.frame.locator("#" + CANVAS[view])
        outer = canvas.bounding_box()
        left, top, width, height = canvas.evaluate(
            "(e) => [e.clientLeft, e.clientTop, e.clientWidth, e.clientHeight]")
        return outer["x"] + left, outer["y"] + top, width, height

    def at(self, view, fx, fy):
        """The whole page pixel at the fractions (fx, fy) of a view's canvas."""
        x, y, width, height = self.canvas_box(view)
        return round(x + width * fx), round(y + height * fy)

    def px(self, x_mm, y_mm):
        """The page pixel of a plan point under the current view."""
        sx, sy = self.frame.evaluate(
            "([x, y]) => Editor.views.worldToScreen(editorCheck.plan, x, y)", [x_mm, y_mm])
        left, top, _, _ = self.canvas_box("plan")
        return round(left + sx), round(top + sy)

    def cut_px(self, axis, along_mm, z_mm):
        """The page pixel of a point in the cut `axis`."""
        sx, sy = self.frame.evaluate(
            "([axis, a, z]) => Editor.views.sectionWorldToScreen(editorCheck[axis], a, z)",
            [axis, along_mm, z_mm])
        left, top, _, _ = self.canvas_box(axis)
        return round(left + sx), round(top + sy)

    def world(self, view, pixel):
        """The world point under a page pixel: (x, y) in the plan, (along, z) in a cut."""
        left, top, _, _ = self.canvas_box(view)
        v = self.views()[view]
        dx = (pixel[0] - left - v["width"] / 2) * v["cellMm"] / v["zoom"]
        dy = pixel[1] - top - v["height"] / 2
        if view == "plan":
            return v["panXMm"] + dx, v["panYMm"] - dy * v["cellMm"] / v["zoom"]
        return v["panAlongMm"] + dx, v["zPanMm"] - dy / v["zZoom"]

    def mm_per_px(self, view="plan"):
        """The world length of one pixel across `view`."""
        v = self.views()[view]
        return v["cellMm"] / v["zoom"]

    def click(self, pixel, button="left"):
        """Clicks a page pixel."""
        self.page.mouse.click(*pixel, button=button)

    def drag(self, start_px, end_px, button="left"):
        """Press, move in steps, release."""
        self.page.mouse.move(*start_px)
        self.page.mouse.down(button=button)
        self.page.mouse.move(*end_px, steps=4)
        self.page.mouse.up(button=button)

    def drag_plan(self, start_mm, end_mm):
        """Drags the left button between two plan points; returns the world points of the two
        pixels it used."""
        start, end = self.px(*start_mm), self.px(*end_mm)
        reached = self.world("plan", start), self.world("plan", end)
        self.drag(start, end)
        return reached

    def click_plan(self, x_mm, y_mm):
        """Clicks a plan point; returns the world point of the pixel it used."""
        pixel = self.px(x_mm, y_mm)
        reached = self.world("plan", pixel)
        self.click(pixel)
        return reached

    def _wheel(self, view, steps, read, shift=False):
        """Turns the wheel `steps` notches (positive zooms in) at the centre of `view`, one at a
        time until `read` (a JavaScript expression) changed; stops early where it no longer does."""
        self.page.mouse.move(*self.at(view, 0.5, 0.5))
        if shift:
            self.page.keyboard.down("Shift")
        for _ in range(abs(steps)):
            before = self.frame.evaluate(f"() => {read}")
            if view == "plan" and before == (200 if steps > 0 else 0.5):
                break
            self.page.mouse.wheel(0, -100 if steps > 0 else 100)
            self.frame.wait_for_function(f"(before) => {read} !== before", arg=before)
        if shift:
            self.page.keyboard.up("Shift")

    def _centre(self, view, target_px):
        """Pans with right drags until the point `target_px()` stands at the centre of `view`,
        within 1 px on the axes that view pans."""
        for _ in range(60):
            cx, cy = self.at(view, 0.5, 0.5)
            x, y = target_px()
            if abs(cx - x) <= 1 and abs(cy - y) <= 1:
                return
            _, _, width, height = self.canvas_box(view)
            dx = max(-0.8 * width, min(0.8 * width, cx - x))
            dy = max(-0.8 * height, min(0.8 * height, cy - y))
            start = round(cx - dx / 2), round(cy - dy / 2)
            self.drag(start, (start[0] + round(dx), start[1] + round(dy)), button="right")
        raise RuntimeError(f"the {view} view does not reach its target")

    def look_at(self, x_mm, y_mm, width_mm):
        """Pans and zooms the plan until the point is centred and about `width_mm` is in sight."""
        view = self.views()["plan"]
        in_sight = view["width"] * view["cellMm"] / view["zoom"]
        steps = math.floor(math.log(in_sight / width_mm) / math.log(WHEEL_FACTOR) + 1e-9)
        if steps < 0:
            self._wheel("plan", steps, "editorCheck.plan.zoom")
        self._centre("plan", lambda: self.px(x_mm, y_mm))
        if steps > 0:
            self._wheel("plan", steps, "editorCheck.plan.zoom")
            self._centre("plan", lambda: self.px(x_mm, y_mm))

    def look_at_object(self, kind, index):
        """look_at with the object's bounding box filling about a third of the plan. Returns the
        box."""
        box = self.aabb(kind, index)
        _, _, width, height = self.canvas_box("plan")
        extent = max(box["maxX"] - box["minX"], (box["maxY"] - box["minY"]) * width / height)
        self.look_at((box["minX"] + box["maxX"]) / 2, (box["minY"] + box["maxY"]) / 2, 3 * extent)
        return box

    def place_observer(self, x_mm, y_mm):
        """Middle-clicks a plan point, which must be in sight."""
        self.click(self.px(x_mm, y_mm), button="middle")

    def show_heights(self, z_min_mm, z_max_mm):
        """Sets the cuts' height window so that the range fills about half of it, centred. The
        observer must be placed."""
        view = self.views()["x"]
        span = view["height"] / view["zZoom"]
        steps = round(math.log(span / (2 * (z_max_mm - z_min_mm))) / math.log(WHEEL_FACTOR))
        middle = (z_min_mm + z_max_mm) / 2
        aim = lambda: (self.at("x", 0.5, 0.5)[0], self.cut_px("x", 0, middle)[1])
        if steps < 0:
            self._wheel("x", steps, "editorCheck.x.zZoom", shift=True)
        self._centre("x", aim)
        if steps > 0:
            self._wheel("x", steps, "editorCheck.x.zZoom", shift=True)
            self._centre("x", aim)

    def click_above_everything(self):
        """Clicks in the x cut above every object, where nothing can be hit. The observer must be
        placed. Changes the height window."""
        top = self.frame.evaluate("""(arrays) => Math.max(...Object.entries(arrays).flatMap(
            ([kind, name]) => editorCheck.model[name].map((r) => editorCheck.aabb(kind, r).maxZ)))""",
                                  MODEL_ARRAY)
        self.show_heights(top + 5000, top + 10000)
        self.click(self.at("x", 0.5, 0.5))

    def show_in_cuts(self, kind, index):
        """Brings the object into view, places the observer on its centre and shows its height
        range. Returns its bounding box."""
        box = self.look_at_object(kind, index)
        self.place_observer((box["minX"] + box["maxX"]) / 2, (box["minY"] + box["maxY"]) / 2)
        self.show_heights(box["minZ"], box["maxZ"])
        return box

    def select(self, kind, index):
        """Selects that object by clicking it, in the plan or else in the x cut. Raises
        RuntimeError when no click reaches it. May move the view and the observer."""
        wanted = f"{kind} {index}"
        self.tool("select")
        steps = sorted(((i + 0.5) / 7, (j + 0.5) / 7) for i in range(7) for j in range(7))
        steps.sort(key=lambda s: math.hypot(s[0] - 0.5, s[1] - 0.5))
        box = self.look_at_object(kind, index)
        mix = lambda low, high, t: low + (high - low) * t
        for fx, fy in steps:
            self.click(self.px(mix(box["minX"], box["maxX"], fx), mix(box["minY"], box["maxY"], fy)))
            if self.heading() == wanted:
                return
        self.show_in_cuts(kind, index)
        for fx, fz in steps:
            if self.heading() != "map":
                self.click_above_everything()
                self.show_heights(box["minZ"], box["maxZ"])
            self.click(self.cut_px(
                "x", mix(box["minX"], box["maxX"], fx), mix(box["minZ"], box["maxZ"], fz)))
            if self.heading() == wanted:
                return
        raise RuntimeError(f"no click reaches {wanted}")

    def handles(self, kind, index):
        """The drag handles the editor offers for an object in the plan: a list of {role, world}."""
        return self.frame.evaluate(
            "([kind, index]) => Editor.views.selectionHandles(editorCheck.model, {kind, index})",
            [kind, index])

    def _row(self, label):
        """The position of the panel row with exactly this label, or None."""
        index = self.frame.evaluate(
            """(label) => [...document.querySelectorAll('#propertyPanel .field')].findIndex(
                (row) => row.querySelector('label').textContent === label)""", label)
        return None if index < 0 else index

    def _inputs(self, label):
        """A locator for the inputs of the panel row `label`. Raises RuntimeError when absent."""
        row = self._row(label)
        if row is None:
            raise RuntimeError(f"no field {label!r} in the panel of {self.heading()}")
        return self.frame.locator("#propertyPanel .field").nth(row).locator("input, select, textarea")

    def labels(self, input_type=None):
        """The labels of the panel's rows, in order; with `input_type` (e.g. "number") only of the
        rows whose first input has that type."""
        return self.frame.evaluate(
            """(type) => [...document.querySelectorAll('#propertyPanel .field')]
                .filter((row) => !type || row.querySelector('input, select, textarea').type === type)
                .map((row) => row.querySelector('label').textContent)""", input_type)

    def field(self, label):
        """The value of the panel field `label`; None when there is none. A checkbox gives a bool,
        a number field a number, a colour row ["#rrggbb", alpha], anything else its text."""
        if self._row(label) is None:
            return None
        return self._inputs(label).evaluate_all("""(inputs) => {
            const first = inputs[0];
            if (first.type === 'checkbox') return first.checked;
            if (first.type === 'number') return first.value === '' ? '' : Number(first.value);
            if (first.type === 'color') return [first.value, Number(inputs[1].value)];
            return first.value; }""")

    def options(self, label):
        """The options the panel's select `label` offers."""
        return self._inputs(label).first.evaluate("(e) => [...e.options].map((o) => o.value)")

    def set_field(self, label, value):
        """Commits `value` in the panel field `label` as a user would. Raises when it is absent. A
        colour row takes ("#rrggbb", alpha). No field has the focus afterwards."""
        first = self._inputs(label).first
        kind = first.evaluate("(e) => e.type")
        if kind == "select-one":
            first.select_option(str(value))
        elif kind == "checkbox":
            if first.is_checked() != value:
                first.click()
        elif kind == "color":
            first.fill(value[0])
            self._inputs(label).nth(1).fill(str(value[1]))
        else:
            first.fill(str(value))
            first.press("Tab" if kind == "textarea" else "Enter")
        self.frame.evaluate("() => document.activeElement.blur()")

    def focus_field(self, label):
        """Clicks into the panel field `label`."""
        self._inputs(label).first.click()

    def panel_button(self, text):
        """Clicks the property panel's button `text`."""
        self.frame.locator("#propertyPanel button", has_text=text).click()

    def panel_text(self):
        """The property panel's visible text."""
        return self.frame.locator("#propertyPanel").inner_text()

    def save(self):
        """Saves from disk mode. Returns (manifest dict, bundle path)."""
        with self.page.expect_download() as download:
            self.frame.click("#saveButton")
        self.saves += 1
        folder = self.tmp / "saves"
        folder.mkdir(exist_ok=True)
        bundle = folder / f"{self.saves:03}_{download.value.suggested_filename}"
        download.value.save_as(str(bundle))
        self.wait_status("saved ")
        return read_manifest(bundle), bundle

    def open(self, bundle):
        """Opens a .unbmap and waits until it is drawn, accepting every question on the way. Raises
        RuntimeError when the editor refuses it."""
        self.frame.evaluate("""() => {
            editorCheck.previous = editorCheck.model;
            document.getElementById('statusLine').textContent = ''; }""")
        self.frame.set_input_files("#openInput", [])
        with answering(self.page, accept=True):
            self.frame.set_input_files("#openInput", str(bundle))
            self.frame.wait_for_function("""() => editorCheck.model !== editorCheck.previous ||
                document.getElementById('statusLine').textContent.startsWith('open failed')""")
        if self.status().startswith("open failed"):
            raise RuntimeError(self.status())


def read_manifest(bundle):
    """The parsed manifest of a bundle."""
    with zipfile.ZipFile(bundle) as archive:
        name = next(n for n in archive.namelist()
                    if "/" not in n and n.endswith(".json") and n != "editor.json")
        return json.loads(archive.read(name))


def pack(source_dir, out):
    """Packs a map source folder with map_pack.py."""
    subprocess.run([sys.executable, str(MAP_PACK), "pack", str(source_dir), "-o", str(out)],
                   check=True, stdout=subprocess.DEVNULL)


def check_bundle(bundle):
    """Runs map_pack.py check on a bundle. Returns (exit code, output)."""
    done = subprocess.run([sys.executable, str(MAP_PACK), "check", str(bundle)],
                          capture_output=True, text=True, check=False)
    return done.returncode, done.stdout + done.stderr


def bake(bundle):
    """Runs map_compile on a bundle. Returns (exit code, stderr)."""
    folder = pathlib.Path(tempfile.mkdtemp(prefix="bake_", dir=pathlib.Path(bundle).parent))
    with zipfile.ZipFile(bundle) as archive:
        archive.extractall(folder)
        manifest = next(n for n in archive.namelist()
                        if "/" not in n and n.endswith(".json") and n != "editor.json")
    done = subprocess.run([str(MAP_COMPILE), str(folder / manifest), str(folder / "out.map.ubd")],
                          capture_output=True, text=True, check=False)
    return done.returncode, done.stderr


def changed_keys(before, after):
    """The sorted paths at which two manifests differ, e.g. ["structures[0].half_mm"]. An added or
    removed list entry is named by its index. A list that holds no objects counts as one value."""
    paths = []

    def walk(path, a, b):
        if a == b:
            return
        if isinstance(a, dict) and isinstance(b, dict):
            for key in a.keys() | b.keys():
                here = f"{path}.{key}" if path else key
                if key in a and key in b:
                    walk(here, a[key], b[key])
                else:
                    paths.append(here)
        elif (isinstance(a, list) and isinstance(b, list)
              and all(isinstance(entry, dict) for entry in a + b)):
            for i in range(max(len(a), len(b))):
                if i < len(a) and i < len(b):
                    walk(f"{path}[{i}]", a[i], b[i])
                else:
                    paths.append(f"{path}[{i}]")
        else:
            paths.append(path)

    walk("", before, after)
    return sorted(paths)


def near(a, b, tolerance=1e-3):
    """Whether two numbers, or two equally long sequences of them, agree within `tolerance`."""
    if isinstance(a, (list, tuple)):
        return len(a) == len(b) and all(near(p, q, tolerance) for p, q in zip(a, b))
    return abs(a - b) <= tolerance


def check_kept(session, editor, name, baseline, paths, objects):
    """Checks that an edit is kept: the saved manifest differs from `baseline` only at `paths`, and
    after reopening the bundle the records of `objects` ([(kind, index)]) are the ones from before
    the save. Leaves the reopened map on screen, nothing selected. Returns (manifest, bundle)."""
    records = [editor.record(*o) for o in objects]
    manifest, bundle = editor.save()
    changed = changed_keys(baseline, manifest)
    session.check(f"{name}: only the edited keys are saved", changed == sorted(paths),
                  f"changed {changed}, expected {sorted(paths)}")
    editor.open(bundle)
    reopened = [editor.record(*o) for o in objects]
    session.check(f"{name}: kept after save and reopen", reopened == records,
                  f"{reopened} was {records}")
    return manifest, bundle


def check_bake(session, name, bundle):
    """Checks that map_compile bakes `bundle`."""
    code, stderr = bake(bundle)
    session.check(f"{name}: bakes", code == 0, f"exit {code}: {stderr.strip()}")
