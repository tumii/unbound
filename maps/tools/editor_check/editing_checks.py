# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Group `editing`: every tool but the feature ones, and most panel fields, from file:// on several
maps: handles, keys, brushes, regions, zones, objectives, bounds, map settings, layers and each
structure kind, with what was edited saved, reopened and, where it matters, baked. Not worked: the
fields concave, edge, thickness_mm, styled, a structure's mirror, ground_relative and colours, the
map's structure colours, bounds grid_spacing_mm, skybox face_size and yaw_deg, a layer's z_step_mm,
grid_color and height_line_color, and the brush's smooth strength."""
import json
import math
import shutil
import zipfile

from session import (
    NEW_QUESTION, OPEN_QUESTION, ROOT, EditorPage, answering, bake, changed_keys, check_bake,
    check_bundle, check_kept, near, pack)

CELL_MM = 2000
NO_KEY_RESIZE = "cannot resize this shape with keys"
BOUNDED = "bounded (pair exists only inside its solid layer_gap regions)"
SKY = "skybox/x.png"


def fresh(session, name):
    """A newly loaded editor with map `name` open."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    editor.open(session.map_bundle(name))
    return editor


def handle_px(editor, kind, index, role, nth=0):
    """The page pixel of the `nth` plan handle with this role."""
    handles = [h for h in editor.handles(kind, index) if h["role"] == role]
    return editor.px(*handles[nth]["world"])


def check_box_handles(session, editor):
    """Placing a box and dragging its plan handles. Leaves the box selected with yaw 0."""
    count = editor.count("structure")
    editor.key("b")
    wanted = editor.click_plan(0, 0)
    box = editor.record("structure", 0)
    session.check("B places a selected box and returns to Select", editor.count("structure") == count + 1
                  and editor.heading() == f"structure {count}" and editor.active_tool() == "select"
                  and near(box["center_mm"][:2], wanted), (editor.heading(), editor.active_tool()))
    editor.look_at(*box["center_mm"][:2], 16000)
    reach = {"corner": (0, 1), "edgeRight": (0,), "edgeLeft": (0,), "edgeTop": (1,), "edgeBottom": (1,)}
    for role, axes in reach.items():
        before = editor.record("structure", 0)
        start = handle_px(editor, "structure", 0, role)
        end = start[0] + (37 if 0 in axes else 0), start[1] - (29 if 1 in axes else 0)
        reached = editor.world("plan", end)
        editor.drag(start, end)
        after = editor.record("structure", 0)
        half = list(before["half_mm"])
        for i in axes:
            half[i] = abs(reached[i] - before["center_mm"][i])
        session.check(f"dragging the {role} handle sets the half size it points at",
                      changed_keys(before, after) == ["half_mm"]
                      and near(after["half_mm"], half, editor.mm_per_px()), (after["half_mm"], half))
    before = editor.record("structure", 0)
    start = handle_px(editor, "structure", 0, "rotate")
    (x, y, _), radius = before["center_mm"], before["half_mm"][1] + 2000
    turn = math.radians(50)
    end = editor.px(x + radius * math.sin(turn), y + radius * math.cos(turn))
    editor.drag(start, end)
    session.check("dragging the rotate handle changes the yaw only",
                  changed_keys(before, editor.record("structure", 0)) == ["yaw_deg"],
                  editor.record("structure", 0))
    handle = handle_px(editor, "structure", 0, "rotate")
    session.check("the rotate handle ends under the pointer", near(handle, end, 2), (handle, end))
    editor.key("Control+z")


def check_box_field_and_keys(session, editor):
    """A typed size, focus under pointer moves, and the arrow keys. The box is selected."""
    editor.set_field("half x", 3500)
    half = editor.record("structure", 0)["half_mm"]
    session.check("a typed half x is committed", half[0] == 3500, half)
    editor.focus_field("half y")
    x, y = editor.at("plan", 0.3, 0.3)
    session.page.mouse.move(x, y)
    session.page.mouse.move(x + 50, y + 50, steps=5)
    focused = editor.frame.evaluate(
        "() => document.activeElement.parentElement.querySelector('label').textContent")
    session.check("a field keeps the focus while the mouse moves", focused == "half y", focused)
    editor.frame.evaluate("() => document.activeElement.blur()")

    presses = ["ArrowRight"] * 3 + ["Shift+ArrowUp"] * 2 + [
        "Control+ArrowUp", "Control+Shift+ArrowDown", "Alt+ArrowRight"]
    records = [editor.record("structure", 0)]
    for press in presses:
        editor.key(press)
        records.append(editor.record("structure", 0))
    start, end = records[0], records[-1]
    (cx, cy, cz), (hx, hy, hz) = start["center_mm"], start["half_mm"]
    session.check("arrows move and resize the box by cells",
                  near(end["center_mm"], [cx + 3 * CELL_MM + CELL_MM / 10, cy, cz + CELL_MM])
                  and near(end["half_mm"], [hx, hy + CELL_MM, max(1, hz - CELL_MM / 2)])
                  and changed_keys(start, end) == ["center_mm", "half_mm"], (start, end))
    session.check("each press is a step of its own", all(
        a != b for a, b in zip(records, records[1:])), records)
    undone = []
    for _ in presses:
        editor.key("Control+z")
        undone.append(editor.record("structure", 0))
    session.check("each key press is one undo step", undone == records[-2::-1], undone)

    editor.key("Delete")
    session.check("Delete removes the box", editor.count("structure") == 0)
    editor.key("Control+z")
    session.check("undo brings the box back", editor.model()["structures"] == [start])
    editor.select("region", 1)
    before = editor.model()
    editor.key("Shift+ArrowRight")
    session.check("a wall region has no key resize", editor.status() == NO_KEY_RESIZE
                  and editor.model() == before, editor.status())


def check_cut_handles(session, editor):
    """Selecting and dragging in the x cut, on box 0 and spawn zone 3."""
    box = editor.show_in_cuts("structure", 0)
    editor.click_above_everything()
    session.check("a click on an empty spot in the cut clears the selection", editor.heading() == "map",
                  editor.heading())
    editor.show_heights(box["minZ"], box["maxZ"])
    middle = lambda b: ((b["minX"] + b["maxX"]) / 2, (b["minZ"] + b["maxZ"]) / 2)
    editor.click(editor.cut_px("x", *middle(box)))
    session.check("a click in the cut selects the box", editor.heading() == "structure 0", editor.heading())
    tolerance = editor.mm_per_px("x")

    before = editor.record("structure", 0)
    start = editor.cut_px("x", middle(box)[0], box["maxZ"])
    end = start[0], start[1] - 30
    _, reached_z = editor.world("x", end)
    editor.drag(start, end)
    after = editor.record("structure", 0)
    session.check("the cut's top edge sets half z only", changed_keys(before, after) == ["half_mm"]
                  and after["half_mm"][:2] == before["half_mm"][:2]
                  and near(after["half_mm"][2], reached_z - middle(box)[1]), after)

    before, box = after, editor.aabb("structure", 0)
    start = editor.cut_px("x", box["minX"], middle(box)[1])
    end = start[0] - 25, start[1]
    reached_x, _ = editor.world("x", end)
    editor.drag(start, end)
    after, moved = editor.record("structure", 0), editor.aabb("structure", 0)
    session.check("the cut's left edge moves, the right one stays",
                  changed_keys(before, after) == ["center_mm", "half_mm"]
                  and after["half_mm"][1:] == before["half_mm"][1:]
                  and near(moved["maxX"], box["maxX"], tolerance)
                  and near(moved["minX"], reached_x, tolerance), (box, moved))

    before, box = after, moved
    start = editor.cut_px("x", *middle(box))
    end = start[0] + 40, start[1] - 20
    a, b = editor.world("x", start), editor.world("x", end)
    editor.drag(start, end)
    after = editor.record("structure", 0)
    cx, cy, cz = before["center_mm"]
    session.check("dragging the inside in the cut moves the box in x and z",
                  changed_keys(before, after) == ["center_mm"]
                  and near(after["center_mm"], [cx + b[0] - a[0], cy, cz + b[1] - a[1]]), after)

    editor.select("spawnZone", 3)
    box = editor.show_in_cuts("spawnZone", 3)
    session.check("placing the observer keeps the selection", editor.heading() == "spawnZone 3",
                  editor.heading())
    before = editor.record("spawnZone", 3)
    start = editor.cut_px("x", box["maxX"], middle(box)[1])
    end = start[0] + 30, start[1]
    reached_x, _ = editor.world("x", end)
    editor.drag(start, end)
    after, moved = editor.record("spawnZone", 3), editor.aabb("spawnZone", 3)
    session.check("a circle's right edge in the cut changes the radius, the left edge stays",
                  changed_keys(before, after) == ["center_mm", "radius_mm"]
                  and near(moved["minX"], box["minX"], editor.mm_per_px("x"))
                  and near(moved["maxX"], reached_x, editor.mm_per_px("x")), (box, moved))


def check_brushes(session):
    """The Raise and Smooth tools, and resizing the layers."""
    editor = fresh(session, "ubdev_testbed")
    active = editor.model()["editor"]["activeLayer"]
    layers = range(len(editor.model()["layers"]))
    before = [editor.samples(i) for i in layers]
    editor.key("r")
    editor.drag_plan((-20000, 20000), (-10000, 20000))
    after = [editor.samples(i) for i in layers]
    session.check("a raise stroke changes the active layer only",
                  [i for i in layers if after[i] != before[i]] == [active])
    editor.key("Control+z")
    session.check("one undo takes the stroke back", [editor.samples(i) for i in layers] == before)

    editor.set_field("brush raise/lower strength (mm)", 70000)
    editor.set_field("brush radius (cells)", 3)
    width = editor.model()["layers"][active]["width"]
    centre = (width // 2) * width + width // 2
    editor.click_plan(0, 0)
    peak = editor.samples(active)[centre]
    session.check("a raise beyond the range is clamped", editor.status() == "clamped at 65535"
                  and peak == 65535, (editor.status(), peak))
    editor.key("s")
    editor.click_plan(0, 0)
    session.check("Smooth lowers the peak", editor.samples(active)[centre] < peak,
                  editor.samples(active)[centre])

    editor.key("b")
    editor.click_plan(0, 0)
    editor.click_plan(-30000, -30000)
    session.check("a click beside every object opens the map panel", editor.heading() == "map",
                  editor.heading())
    objects = lambda: [editor.model()[k] for k in ("structures", "regions", "zones", "spawnZones")]
    before = objects()
    for size, mode in ((64, "resample"), (96, "cropPad")):
        editor.set_field("resize mode", mode)
        editor.set_field("new width", size)
        editor.set_field("new height", size)
        editor.panel_button("apply resize")
        sizes = [(layer["width"], layer["height"]) for layer in editor.model()["layers"]]
        session.check(f"{mode} to {size} sizes every layer", sizes == [(size, size)] * len(sizes)
                      and len(editor.samples(active)) == size * size, sizes)
    session.check("resizing leaves structures, regions and zones alone", objects() == before)
    _, bundle = editor.save()
    code, output = check_bundle(bundle)
    session.check("the saved heightmaps have the new size", code == 0 and "96x96" in output, output)


def check_untouched_layers(session):
    """A save keeps the bytes of every layer image that was not painted."""
    editor = fresh(session, "ubdev_testbed")
    source = ROOT / "maps/ubdev_testbed_source"
    manifest = json.loads((source / "ubdev_testbed.json").read_text())
    names = [layer["heightmap"] for layer in manifest["layers"]]
    if editor.model()["editor"]["activeLayer"] != 0:
        editor.set_field("active layer", "0")

    def kept():
        """Saves; whether each layer image of the download is the source file."""
        _, bundle = editor.save()
        with zipfile.ZipFile(bundle) as archive:
            return [archive.read(n) == (source / n).read_bytes() for n in names]

    editor.key("r")
    editor.drag_plan((-20000, 20000), (-10000, 20000))
    painted = kept()
    session.check("a save encodes the painted layer only", painted == [False, True, True], painted)
    editor.key("Control+z")
    undone = kept()
    session.check("after undo a save writes the source layers", undone == [True, True, True], undone)


def check_stray_layer_image(session):
    """A new layer does not take the name of a file the map already holds."""
    stray = "layer3.png"

    def add_stray(manifest, folder):
        shutil.copyfile(folder / manifest["layers"][0]["heightmap"], folder / stray)

    bundle = testbed_copy(session, "stray", add_stray)
    editor = EditorPage.from_disk(session.page, session.tmp)
    editor.open(bundle)
    editor.panel_button("add layer above")
    editor.set_field("active layer", 3)
    editor.key("r")
    editor.drag_plan((-20000, 20000), (-10000, 20000))
    painted = editor.samples(3)
    _, saved = editor.save()
    with zipfile.ZipFile(bundle) as before, zipfile.ZipFile(saved) as after:
        session.check("the stray file stays", after.read(stray) == before.read(stray))
    editor.open(saved)
    session.check("a new layer beside a stray image keeps its paint", editor.samples(3) == painted)


def check_spawn_zone_tools(session, editor):
    """The spawn zone rectangle and polygon tools and the polygon's vertices."""
    count = editor.count("spawnZone")
    editor.key("5")
    a, b = editor.drag_plan((-36000, -4000), (-28000, 4000))
    editor.set_field("team", 3)
    zone = editor.record("spawnZone", -1)
    session.check("5 draws a rectangular spawn zone", editor.count("spawnZone") == count + 1
                  and zone["shape"] == "polygon" and zone["team"] == 3
                  and near(zone["points_mm"], [[a[0], a[1]], [b[0], a[1]], [b[0], b[1]], [a[0], b[1]]]), zone)

    editor.key("6")
    first, second = editor.click_plan(-36000, 14000), editor.click_plan(-26000, 14000)
    editor.click_plan(-26000, 30000)
    hint = " -- Enter closes, Esc cancels"
    session.check("three clicks show three points", editor.status() == "polygon: 3 points" + hint,
                  editor.status())
    editor.key("Control+z")
    session.check("Ctrl+Z takes the last point back", editor.status() == "polygon: 2 points" + hint,
                  editor.status())
    editor.key("Enter")
    session.check("two points do not close a polygon", editor.status() == "polygon needs 3 points"
                  and editor.count("spawnZone") == count + 1, editor.status())
    third = editor.click_plan(-30000, 26000)
    editor.key("Enter")
    zone = editor.record("spawnZone", -1)
    session.check("the kept draft closes with a third point", editor.count("spawnZone") == count + 2
                  and near(zone["points_mm"], [first, second, third]), zone)

    editor.key("6")
    for corner in ((20000, 24000), (30000, 24000), (30000, 32000)):
        editor.click_plan(*corner)
    editor.key("Escape", "Enter")
    session.check("Esc drops the draft", editor.count("spawnZone") == count + 2)

    index = count + 1
    editor.select("spawnZone", index)
    points = zone["points_mm"]
    middle = editor.px((points[0][0] + points[1][0]) / 2, (points[0][1] + points[1][1]) / 2)
    session.page.mouse.dblclick(*middle)
    session.check("a double click on an edge adds a vertex",
                  len(editor.record("spawnZone", index)["points_mm"]) == 4)
    end = middle[0] + 10, middle[1] + 30
    wanted = editor.world("plan", end)
    editor.drag(middle, end)
    dragged = editor.record("spawnZone", index)["points_mm"]
    session.check("the new vertex follows its drag",
                  near(dragged, [points[0], list(wanted), points[1], points[2]]), dragged)
    editor.click(end)
    editor.key("Delete")
    session.check("Delete removes the pressed vertex", editor.record("spawnZone", index)["points_mm"] == points,
                  editor.record("spawnZone", index))


def check_wall_objective_bounds(session, editor):
    """The wall region, objective and bounds tools."""
    editor.look_at(0, 0, 100000)
    count = editor.count("region")
    editor.key("2")
    start, end = editor.click_plan(20000, 20000), editor.click_plan(32000, 28000)
    wall = editor.record("region", -1)
    session.check("2 and two clicks place a wall region", editor.count("region") == count + 1
                  and wall["shape"] == "wall" and near([wall["from_mm"], wall["to_mm"]], [start, end]), wall)
    count = editor.count("objective")
    editor.key("f")
    wanted = editor.click_plan(30000, -30000)
    flag = editor.record("objective", -1)
    session.check("F places an objective", editor.count("objective") == count + 1
                  and near(flag["position_mm"][:2], wanted), flag)
    editor.key("o")
    a, b = editor.drag_plan((-6000, -34000), (36000, 34000))
    bounds = editor.model()["playBounds"]
    session.check("O draws the play bounds", near([bounds["xMm"], bounds["yMm"]],
                                                  [[a[0], b[0]], [a[1], b[1]]]), bounds)
    message = "spawn_zone 0 anchor outside play_bounds"
    session.check("Check names the spawn zone outside the bounds", message in editor.run_check(),
                  editor.status())
    editor.key("Control+z")
    session.check("without the bounds Check has no such finding", message not in editor.run_check(),
                  editor.status())


def check_more_tools(session):
    """The Wedge, Arc, Zone circle, Observer and Lower tools."""
    editor = fresh(session, "ubdev_testbed")
    for key, kind, form, name in (("w", "structure", "kind", "wedge"), ("a", "structure", "kind", "arc"),
                                  ("4", "spawnZone", "shape", "circle")):
        count = editor.count(kind)
        editor.key(key)
        wanted = editor.click_plan(-30000 + 10000 * count, 24000)
        placed = editor.record(kind, -1)
        session.check(f"{key.upper()} places a {name}", editor.count(kind) == count + 1
                      and placed[form] == name and near(placed["center_mm"][:2], wanted), placed)
    editor.key("x")
    wanted = editor.click_plan(-20000, -10000)
    session.check("X places the observer", near(editor.model()["editor"]["observerMm"], wanted),
                  editor.model()["editor"])
    editor.key("r")
    editor.click_plan(0, 0)
    raised = editor.samples(0)
    editor.key("l")
    editor.click_plan(0, 0)
    lowered = editor.samples(0)
    width = editor.model()["layers"][0]["width"]
    centre = (width // 2) * width + width // 2
    session.check("Lower drops the samples under the brush", lowered[centre] < raised[centre]
                  and all(a <= b for a, b in zip(lowered, raised)), (raised[centre], lowered[centre]))


def check_plain_numbers(session):
    """A wedge's roll, a layer's zero height and the cell size."""
    editor = fresh(session, "ubdev_testbed")
    editor.key("w")
    editor.click_plan(-30000, 24000)
    baseline, _ = editor.save()
    editor.set_field("roll_deg", 20)
    baseline, _ = check_kept(session, editor, "roll", baseline, ["structures[0].roll_deg"], [("structure", 0)])
    session.check("roll_deg is saved as typed", baseline["structures"][0].get("roll_deg") == 20,
                  baseline["structures"][0])
    for label, path, value, read in (
            ("layer z_zero_mm", "layers[0].z_zero_mm", 150, lambda m: m["layers"][0]["z_zero_mm"]),
            ("cell_size_mm", "cell_size_mm", 4000, lambda m: m["cell_size_mm"])):
        editor.set_field(label, value)
        baseline, _ = check_kept(session, editor, label, baseline, [path], [])
        session.check(f"{label} is saved as typed and shown again",
                      read(baseline) == value and editor.field(label) == value, editor.field(label))


def check_zones(session):
    """The Zone tool, its panel, the z span and the link from a spawn zone."""
    editor = fresh(session, "ubdev_testbed")
    editor.key("7")
    a, b = editor.drag_plan((-36000, 16000), (-24000, 24000))
    zone = editor.record("zone", 0)
    session.check("7 draws an unowned capture zone", editor.count("zone") == 1 and zone["name"] == "zone 1"
                  and zone["kind"] == "capture" and zone["owner"] == 0 and len(zone["points_mm"]) == 4, zone)
    for label, value in (("name", "north"), ("owner", 2), ("kind", "course")):
        editor.set_field(label, value)
        session.check(f"zone field {label} lands in the record", editor.record("zone", 0)[label] == value,
                      editor.record("zone", 0))
    editor.set_field("shape", "circle")
    circle = editor.record("zone", 0)
    session.check("shape circle takes half the smaller extent", circle["shape"] == "circle"
                  and near(circle["radius_mm"], min(b[0] - a[0], b[1] - a[1]) / 2), circle)
    editor.set_field("shape", "polygon")
    session.check("shape polygon has four points", len(editor.record("zone", 0)["points_mm"]) == 4,
                  editor.record("zone", 0))

    baseline, _ = editor.save()
    editor.set_field("z span", True)
    editor.set_field("min", 1000)
    editor.set_field("max", 5000)
    session.check("the z span takes min and max", editor.record("zone", 0)["z_span_mm"] == [1000, 5000],
                  editor.record("zone", 0))
    check_kept(session, editor, "zone z span", baseline, ["zones[0].z_span_mm"], [("zone", 0)])
    editor.select("zone", 0)
    editor.set_field("z span", False)
    manifest, _ = editor.save()
    session.check("without the z span its key is gone", manifest == baseline, changed_keys(baseline, manifest))

    editor.select("spawnZone", 0)
    session.check("a spawn zone offers the zone by name", "0: north" in editor.options("zone"),
                  editor.options("zone"))
    editor.set_field("zone", "0: north")
    session.check("the spawn zone is linked", editor.record("spawnZone", 0)["zone"] == 0
                  and editor.field("team (0 = zone owner)") is not None, editor.labels())
    editor.select("zone", 0)
    editor.set_field("owner", 5)
    session.check("Check refuses owner 5", "zone 0: owner must be in [0, 4]" in editor.run_check(),
                  editor.status())
    editor.look_at(0, 0, 100000)
    editor.key("7")
    editor.drag_plan((20000, 22000), (32000, 32000))
    editor.set_field("name", "north")
    session.check("Check refuses a second zone of the same name",
                  'zone 1: duplicate name "north"' in editor.run_check(), editor.status())


def check_regions(session):
    """The circle and polygon region tools and their height fields."""
    editor = fresh(session, "ubdev_testbed")
    baseline, _ = editor.save()
    circle, polygon = editor.count("region"), editor.count("region") + 1
    editor.key("1")
    editor.click_plan(-32000, 22000)
    heights = "z_min_mm", "z_max_mm"
    session.check("a layer_gap region has no z fields", all(editor.field(z) is None for z in heights),
                  editor.labels())
    editor.set_field("extent", "layer_offset")
    session.check("a layer_offset region has both z fields",
                  all(editor.field(z) is not None for z in heights), editor.labels())
    editor.set_field("z_min_mm", 0)
    editor.set_field("z_max_mm", 3000)
    editor.set_field("sign", "solid")
    region = editor.record("region", circle)
    session.check("sign and the z fields land in the record",
                  [region[key] for key in ("sign", *heights)] == ["solid", 0, 3000], region)
    box = editor.show_in_cuts("region", circle)
    before = editor.record("region", circle)
    start = editor.cut_px("y", (box["minY"] + box["maxY"]) / 2, box["maxZ"])
    end = start[0], start[1] - 25
    risen = editor.world("y", end)[1] - box["maxZ"]
    editor.drag(start, end)
    after = editor.record("region", circle)
    session.check("the y cut's top edge moves z_max_mm only", changed_keys(before, after) == ["z_max_mm"]
                  and near(after["z_max_mm"], 3000 + risen), after)

    editor.look_at(0, 0, 100000)
    editor.key("3")
    corners = [editor.click_plan(*p) for p in (
        (22000, 20000), (34000, 20000), (36000, 32000), (24000, 32000))]
    editor.key("Enter")
    editor.set_field("base_layer", 1)
    placed = editor.record("region", polygon)
    session.check("3 places a polygon region", near(placed["points_mm"], corners)
                  and placed["base_layer"] == 1, placed)
    _, bundle = check_kept(session, editor, "both regions", baseline,
                           [f"regions[{circle}]", f"regions[{polygon}]"],
                           [("region", circle), ("region", polygon)])
    check_bake(session, "both regions", bundle)


def testbed_copy(session, name, change):
    """Packs a copy of ubdev_testbed after `change(manifest, folder)` edited it; returns the bundle."""
    folder = session.tmp / f"{name}_source"
    shutil.copytree(ROOT / "maps/ubdev_testbed_source", folder)
    path = folder / "ubdev_testbed.json"
    manifest = json.loads(path.read_text())
    change(manifest, folder)
    path.write_text(json.dumps(manifest))
    bundle = session.tmp / f"{name}.unbmap"
    pack(folder, bundle)
    return bundle


def add_sky(_manifest, folder):
    """Puts an image at SKY, which the manifest does not name yet."""
    (folder / SKY).parent.mkdir()
    shutil.copyfile(ROOT / "maps/ubd_drop_source/ubd_drop_sky.png", folder / SKY)


def check_map_fields(session):
    """The map panel: colours, mirror, flip, rotation, sky and the layer fields."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    editor.open(testbed_copy(session, "sky", add_sky))
    baseline, _ = editor.save()
    bounded_on = []
    for layer in range(3):
        editor.set_field("active layer", layer)
        if any(label.startswith("bounded") for label in editor.labels()):
            bounded_on.append(layer)
    session.check("only layer 1 can be bounded", bounded_on == [1], bounded_on)

    editor.set_field("active layer", 1)
    editor.set_field("fill_color", ("#804020", 0.5))
    editor.set_field("bounds color", ("#204080", 0.75))
    editor.set_field("mirror", "e")
    editor.set_field("flip_x", True)
    editor.set_field("rotate_quarter_turns", 1)
    editor.set_field("skybox equirect", SKY)
    manifest, bundle = editor.save()
    expected = ["flip_x", "layers[1].fill_color", "mirror", "play_bounds", "rotate_quarter_turns", "skybox"]
    session.check("the map fields add exactly their keys", changed_keys(baseline, manifest) == expected,
                  changed_keys(baseline, manifest))
    values = [manifest.get(key) for key in ("flip_x", "mirror", "rotate_quarter_turns")]
    session.check("the map fields save their values", values == [True, "e", 1]
                  and manifest["skybox"]["equirect"] == SKY, manifest)
    colours = manifest["layers"][1]["fill_color"], manifest["play_bounds"]["color"]
    session.check("the colours are saved within 1/255", near(
        colours, ([0x80 / 255, 0x40 / 255, 0x20 / 255, .5], [0x20 / 255, 0x40 / 255, 0x80 / 255, .75]),
        1 / 255), colours)
    session.check("the bundle is good", check_bundle(bundle)[0] == 0, check_bundle(bundle)[1])
    editor.open(bundle)
    again, bundle = editor.save()
    session.check("a reopened map is saved unchanged, its sky image with it", again == manifest
                  and check_bundle(bundle)[0] == 0, check_bundle(bundle)[1])

    editor.set_field(BOUNDED, True)
    manifest, bundle = editor.save()
    editor.open(bundle)
    session.check("bounded is saved and still ticked", manifest["layers"][1].get("bounded") is True
                  and editor.field(BOUNDED) is True, manifest["layers"])
    editor.panel_button("add layer above")
    editor.panel_button("add layer above")
    manifest, _ = editor.save()
    session.check("added layers are not bounded",
                  [bool(layer.get("bounded")) for layer in manifest["layers"]]
                  == [False, True, False, False, False], manifest["layers"])
    editor.set_field(BOUNDED, False)
    manifest, _ = editor.save()
    session.check("unticked, no layer has a bounded key",
                  not any("bounded" in layer for layer in manifest["layers"]), manifest["layers"])


def add_kinds(manifest, _folder):
    """Adds a sphere, a frustum and a capsule where nothing else stands."""
    manifest["structures"] = [
        {"kind": "sphere", "center_mm": [-30000, 30000, 10000], "radius_mm": 1500},
        {"kind": "frustum", "center_mm": [-18000, 30000, 10000], "bottom_radius_mm": 1800,
         "top_radius_mm": 1000, "half_height_mm": 1500},
        {"kind": "capsule", "center_mm": [-30000, 12000, 10000], "radius_mm": 800,
         "half_length_mm": 1200, "tilt_deg": 30},
    ]


def check_kinds(session):
    """Every number field of a sphere, a frustum and a capsule."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    editor.open(testbed_copy(session, "kinds", add_kinds))
    baseline, _ = editor.save()
    fields = {
        "sphere": ["yaw_deg", "radius_mm"],
        "frustum": ["yaw_deg", "bottom_radius_mm", "top_radius_mm", "half_height_mm"],
        "capsule": ["radius_mm", "half_length_mm", "tilt_deg", "tilt_toward_deg"],
    }
    for index, (kind, own) in enumerate(fields.items()):
        editor.select("structure", index)
        labels = editor.labels("number")
        session.check(f"{kind}: the panel has its number fields",
                      sorted(labels) == sorted(["center x", "center y", "center z", *own]), labels)
        expected = editor.record("structure", index)
        for label in labels:
            value = editor.field(label) + (5 if label.endswith("_deg") else 100)
            editor.set_field(label, value)
            if label.startswith("center "):
                expected["center_mm"]["xyz".index(label[-1])] = value
            else:
                expected[label] = value
            record = editor.record("structure", index)
            session.check(f"{kind}: {label} lands under its key", record == expected, (record, expected))
        baseline, _ = check_kept(session, editor, kind, baseline,
                                 [f"structures[{index}].{key}" for key in ["center_mm", *own]],
                                 [("structure", index)])
    session.check("capsule: no yaw_deg key", "yaw_deg" not in baseline["structures"][2],
                  baseline["structures"][2])
    editor.select("structure", 1)
    editor.set_field("bottom_radius_mm", 0)
    session.check("Check refuses a frustum without a bottom radius",
                  "bottom_radius_mm must be > 0" in editor.run_check(), editor.status())


def check_team_outline(session):
    """The "team outline" checkbox: a marked box of ubdev_side_base unticked and brought back by
    undo, and a box drawn on ubdev_testbed ticked."""
    editor = fresh(session, "ubdev_side_base")
    editor.select("structure", 0)
    session.check("a marked box has its team outline ticked and no outline_color field",
                  editor.field("team outline") is True and editor.field("outline_color") is None,
                  editor.labels())
    editor.set_field("team outline", False)
    session.check("unticked, the outline_color field shows",
                  editor.field("outline_color") is not None, editor.labels())
    manifest, _ = editor.save()
    session.check("unticked, no outline_color is saved",
                  "outline_color" not in manifest["structures"][0], manifest["structures"][0])
    editor.key("Control+z")
    manifest, _ = editor.save()
    editor.select("structure", 0)
    session.check("undo brings \"team\" and the tick back",
                  manifest["structures"][0].get("outline_color") == "team"
                  and editor.field("team outline") is True, manifest["structures"][0])

    editor = fresh(session, "ubdev_testbed")
    draw_box(editor)
    editor.set_field("team outline", True)
    manifest, _ = editor.save()
    session.check("a ticked box saves outline_color \"team\"",
                  manifest["structures"][-1].get("outline_color") == "team",
                  manifest["structures"][-1])


def check_carving(session):
    """Top insets, cuts and the carve fields on ubdev_carve_slope."""
    editor = fresh(session, "ubdev_carve_slope")
    baseline, _ = editor.save()
    editor.select("structure", 0)
    editor.set_field("top inset -x", 500)
    inset = editor.record("structure", 0)["top_inset_mm"]
    session.check("top inset -x is the first inset", inset == [500, 0, 0, 0], inset)
    check_kept(session, editor, "top inset", baseline, ["structures[0].top_inset_mm"], [("structure", 0)])

    editor.select("structure", 0)
    editor.set_field("top inset -x", 0)
    label = "cuts (host-local mm)"
    cuts = json.loads(editor.field(label))
    cuts[1]["half_mm"][2] -= 200
    editor.set_field(label, json.dumps(cuts))
    session.check("the edited cuts are committed", editor.record("structure", 0)["cuts"] == cuts,
                  editor.record("structure", 0)["cuts"])
    baseline, bundle = check_kept(session, editor, "cuts", baseline, ["structures[0].cuts[1].half_mm"],
                                  [("structure", 0)])
    check_bake(session, "cuts", bundle)
    editor.select("structure", 0)
    before = editor.model()
    editor.set_field(label, json.dumps([{"center_mm": [0, 0, 0]}]))
    error = editor.frame.locator("#propertyPanel .field-error").first.text_content()
    session.check("a cut without half_mm is refused with a reason",
                  error == "cut 0: needs center_mm and half_mm, 3 numbers each" and editor.model() == before,
                  error)

    editor.select("structure", 1)
    details = "carve_bottom_mm", "carve_inset_mm"
    session.check("a carving frustum shows the carve fields", editor.field("carve_terrain") is True
                  and all(editor.field(d) is not None for d in details), editor.labels())
    editor.set_field("carve_inset_mm", 300)
    baseline, _ = check_kept(session, editor, "carve inset", baseline, ["structures[1].carve_inset_mm"],
                             [("structure", 1)])
    session.check("carve_terrain is saved with its inset",
                  baseline["structures"][1].get("carve_terrain") is True, baseline["structures"][1])
    editor.select("structure", 1)
    editor.set_field("carve_terrain", False)
    session.check("without carving the fields are gone", all(editor.field(d) is None for d in details),
                  editor.labels())
    manifest, _ = editor.save()
    left = [key for key in manifest["structures"][1] if key.startswith("carve")]
    session.check("without carving no carve key is saved", not left, left)


def check_pipes(session):
    """The arc and bend fields on ubdev_pipe_park."""
    sloped, bend, bowl = 0, 3, 8
    editor = fresh(session, "ubdev_pipe_park")
    baseline, _ = editor.save()
    source = baseline["structures"]
    editor.select("structure", sloped)
    session.check("the sloped arc shows its slope", near(editor.field("slope"), source[sloped]["slope"], 1e-9),
                  editor.field("slope"))
    session.check("an arc has no carve field", not any(x.startswith("carve") for x in editor.labels()),
                  editor.labels())
    editor.select("structure", bowl)
    session.check("the bowl straight shows its ends", editor.field("bowl_ends") == source[bowl]["bowl_ends"],
                  editor.field("bowl_ends"))
    editor.select("structure", bend)
    shown = {key: editor.field(key) for key in ("bend_radius_mm", "bend_deg")}
    session.check("the bend shows its bend", shown == {key: source[bend][key] for key in shown}, shown)
    editor.set_field("bend_deg", 80)
    _, bundle = check_kept(session, editor, "bend", baseline, [f"structures[{bend}].bend_deg"],
                           [("structure", bend)])
    check_bake(session, "bend", bundle)
    editor.select("structure", bowl)
    editor.set_field("sweep_deg", 200)
    editor.set_field("sweep_start_deg", -100)
    session.check("Check refuses a bowl end on a wide sweep",
                  "bowl_ends needs a sweep of at most 180 degrees" in editor.run_check(), editor.status())


def check_tilt(session):
    """A tilted box on ubdev_tilt_park."""
    editor = fresh(session, "ubdev_tilt_park")
    baseline, _ = editor.save()
    editor.select("structure", 0)
    session.check("the ramp shows its pitch", editor.field("pitch_deg") == 10, editor.field("pitch_deg"))
    roles = lambda: [h["role"] for h in editor.handles("structure", 0)]
    session.check("a tilted box has the rotate handle only", roles() == ["rotate"], roles())
    before = editor.model()
    editor.key("Shift+ArrowRight")
    session.check("a tilted box has no key resize", editor.status() == NO_KEY_RESIZE
                  and editor.model() == before, editor.status())
    editor.set_field("pitch_deg", 15)
    _, bundle = check_kept(session, editor, "pitch", baseline, ["structures[0].pitch_deg"], [("structure", 0)])
    check_bake(session, "pitch", bundle)
    editor.select("structure", 0)
    editor.set_field("pitch_deg", 95)
    _, bundle = editor.save()
    code, stderr = bake(bundle)
    session.check("a pitch of 95 is refused by the bake", code == 1
                  and "structure.pitch_deg must be in [-90, 90]" in stderr, (code, stderr))

    editor.set_field("pitch_deg", 0)
    session.check("a level box has its handles back",
                  roles() == ["corner"] * 4 + ["edgeRight", "edgeLeft", "edgeTop", "edgeBottom", "rotate"], roles())
    before = editor.record("structure", 0)
    start = handle_px(editor, "structure", 0, "corner")
    end = start[0] + 20, start[1] - 20
    reached = editor.world("plan", end)
    editor.drag(start, end)
    after = editor.record("structure", 0)
    x, y, _ = before["center_mm"]
    session.check("a level box resizes by its corner", changed_keys(before, after) == ["half_mm"]
                  and near(after["half_mm"][:2], [reached[0] - x, reached[1] - y], editor.mm_per_px()), after)
    editor.key("Shift+ArrowRight")
    grown = editor.record("structure", 0)["half_mm"]
    session.check("a level box resizes by keys", near(grown[0], after["half_mm"][0] + CELL_MM / 2)
                  and grown[1:] == after["half_mm"][1:], grown)


def select_first(editor, kind, indices):
    """Selects the first object of `indices` a click reaches; returns its index."""
    for index in indices:
        try:
            editor.select(kind, index)
            return index
        except RuntimeError:
            continue
    raise RuntimeError(f"no click reaches any {kind} of {list(indices)}")


def check_drop(session):
    """Moving one sphere on ubd_drop leaves everything else alone."""
    editor = fresh(session, "ubd_drop")
    baseline, bundle = editor.save()
    code, output = check_bundle(bundle)
    session.check("a saved map keeps its sky image", code == 0, output)
    spheres = [i for i, s in enumerate(baseline["structures"]) if s["kind"] == "sphere"]
    index = select_first(editor, "structure", spheres)
    x, y, z = editor.record("structure", index)["center_mm"]
    undo_to = editor.model()["structures"]
    editor.key("ArrowRight")
    manifest, _ = editor.save()
    session.check("only the moved sphere is saved differently",
                  changed_keys(baseline, manifest) == [f"structures[{index}].center_mm"]
                  and manifest["structures"][index]["center_mm"] == [x + editor.model()["cellSizeMm"], y, z],
                  changed_keys(baseline, manifest))
    session.check("the round play bounds are kept", manifest["play_bounds"] == baseline["play_bounds"]
                  and manifest["play_bounds"]["shape"] == "circle", manifest["play_bounds"])
    editor.key("Control+z")
    manifest, _ = editor.save()
    session.check("undo and save give the first manifest", manifest == baseline
                  and editor.model()["structures"] == undo_to, changed_keys(baseline, manifest))


def check_tutorial(session):
    """A course zone with a z span on ubd_tutorial."""
    editor = fresh(session, "ubd_tutorial")
    baseline, _ = editor.save()
    index = select_first(editor, "zone", [
        i for i, z in enumerate(baseline["zones"]) if z["kind"] == "course" and "z_span_mm" in z])
    zone = baseline["zones"][index]
    session.check("a course zone shows its kind", editor.options("kind") == ["capture", "course", "flag"]
                  and editor.field("kind") == "course", editor.field("kind"))
    shown = [editor.field("min"), editor.field("max")]
    session.check("a course zone shows its z span", shown == zone["z_span_mm"], shown)
    editor.key("ArrowRight")
    place = "center_mm" if zone["shape"] == "circle" else "points_mm"
    _, bundle = check_kept(session, editor, "course zone", baseline, [f"zones[{index}].{place}"], [("zone", index)])
    check_bake(session, "course zone", bundle)


def check_stars(session):
    """The sky's star level on ubd_rabbit_hole."""
    editor = fresh(session, "ubd_rabbit_hole")
    session.check("a sky without stars shows 0", editor.field("skybox stars") == 0, editor.field("skybox stars"))
    editor.set_field("skybox stars", 1)
    manifest, _ = editor.save()
    session.check("full stars save no key", "stars" not in manifest["skybox"], manifest["skybox"])
    editor.set_field("skybox stars", 0)
    manifest, _ = editor.save()
    session.check("no stars save false", manifest["skybox"].get("stars") is False, manifest["skybox"])


def check_new_map(session):
    """New with the sizes its prompts offer."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    accept = lambda dialog: dialog.accept(dialog.default_value)
    session.page.on("dialog", accept)
    editor.frame.click("#newButton")
    session.page.remove_listener("dialog", accept)
    manifest, _ = editor.save()
    layers = editor.model()["layers"]
    session.check("New makes one layer of 64x64", len(manifest["layers"]) == 1
                  and [(layer["width"], layer["height"]) for layer in layers] == [(64, 64)], manifest)
    session.check("a new map has no kind_mask key", "kind_mask" not in json.dumps(manifest), manifest)


def reload_in_page(editor, accept):
    """Starts a reload inside the page and answers its dialogs with `accept`. Returns the (type,
    message) list of the dialogs. With `accept` it waits for the new page, and `editor` is then
    spent."""
    page = editor.page
    start = "() => { setTimeout(() => location.reload(), 0); }"
    with answering(page, accept) as answered:
        if accept:
            with page.expect_navigation():
                editor.frame.evaluate(start)
        else:
            editor.frame.evaluate(start)
            page.wait_for_timeout(1000)
    return answered


def draw_box(editor):
    """Draws one box by mouse in the middle of the plan."""
    editor.tool("box")
    editor.click(editor.at("plan", 0.5, 0.5))


def check_unsaved_edits(session):
    """Open, New and a reload ask before unsaved edits are lost, else not; Save does not ask."""
    editor = fresh(session, "ubdev_testbed")
    other = session.map_bundle("ubdev_carve_slope")
    boxes = editor.count("structure")
    draw_box(editor)
    kept = lambda: (editor.model(), editor.status(), editor.views()["plan"])
    before = kept()

    with answering(editor.page, accept=False) as asked:
        editor.frame.set_input_files("#openInput", str(other))
        editor.page.wait_for_timeout(500)
    session.check("Open asks before an edited map is lost",
                  asked == [("confirm", OPEN_QUESTION)], asked)
    session.check("a refused Open keeps the model, the status line and the view", kept() == before,
                  (editor.status(), editor.count("structure")))
    left = editor.frame.evaluate("() => document.getElementById('openInput').value")
    with answering(editor.page, accept=False) as asked:
        editor.frame.set_input_files("#openInput", str(other))
        editor.page.wait_for_timeout(500)
    session.check("a refused file can be chosen again",
                  left == "" and asked == [("confirm", OPEN_QUESTION)], (left, asked))

    with answering(editor.page, accept=False) as asked:
        editor.frame.click("#newButton")
        editor.page.wait_for_timeout(500)
    session.check("a refused New shows one question and no prompt",
                  asked == [("confirm", NEW_QUESTION)], asked)
    session.check("a refused New keeps the model", kept() == before, editor.status())

    asked = reload_in_page(editor, accept=False)
    session.check("a reload of an edited map asks once",
                  [kind for kind, _ in asked] == ["beforeunload"], asked)
    session.check("a refused reload keeps the model", editor.model() == before[0]
                  and editor.count("structure") == boxes + 1)

    editor.frame.click("#undoButton")
    undone = editor.count("structure")
    editor.frame.click("#redoButton")
    session.check("undo and redo still work after the refusals",
                  undone == boxes and editor.model() == before[0],
                  (undone, editor.count("structure")))

    with answering(editor.page, accept=True) as asked:
        editor.save()
    session.check("Save from disk asks nothing", not asked, asked)
    asked = reload_in_page(editor, accept=True)
    session.check("a reload after Save asks nothing", not asked, asked)

    editor = EditorPage(session.page, session.tmp)
    editor.open(session.map_bundle("ubdev_testbed"))
    draw_box(editor)
    drawn = editor.count("structure")
    editor.key("Control+z")
    undone = (drawn, editor.count("structure")) == (boxes + 1, boxes)
    asked = reload_in_page(editor, accept=True)
    session.check("a reload after undoing the edit asks nothing", undone and not asked,
                  (undone, asked))

    editor = EditorPage(session.page, session.tmp)
    editor.open(session.map_bundle("ubdev_testbed"))
    draw_box(editor)
    with answering(editor.page, accept=True) as asked:
        editor.frame.set_input_files("#openInput", str(other))
        editor.wait_status("ubdev_carve_slope")
    session.check("an accepted Open loads the file after one question",
                  asked == [("confirm", OPEN_QUESTION)], asked)


def run(session):
    """Runs the group."""
    editor = fresh(session, "ubdev_testbed")
    check_box_handles(session, editor)
    check_box_field_and_keys(session, editor)
    check_cut_handles(session, editor)
    check_brushes(session)
    check_untouched_layers(session)
    check_stray_layer_image(session)
    editor = fresh(session, "ubdev_testbed")
    check_spawn_zone_tools(session, editor)
    check_wall_objective_bounds(session, editor)
    check_more_tools(session)
    check_plain_numbers(session)
    check_zones(session)
    check_regions(session)
    check_map_fields(session)
    check_kinds(session)
    check_team_outline(session)
    check_carving(session)
    check_pipes(session)
    check_tilt(session)
    check_drop(session)
    check_tutorial(session)
    check_stars(session)
    check_new_map(session)
    check_unsaved_edits(session)
