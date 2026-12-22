# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Group `views`: the page's layout at several window sizes, the plan and the two cuts showing the
same stretch of map, wheel, pans and middle click, and drags that lose their release. Works on
ubdev_testbed from file://."""
import json

from session import CANVAS, EditorPage, near

OTHER_AXIS = {"x": "y", "y": "x"}
PAN = {"x": "panXMm", "y": "panYMm"}


def fire(editor, event, target="window"):
    """Dispatches the event the JavaScript expression `event` makes, at `target`."""
    editor.frame.evaluate("() => { " + target + ".dispatchEvent(" + event + "); }")


def objects_json(editor):
    """Every object of the model as one string, to compare."""
    model = editor.model()
    return json.dumps([model[name] for name in (
        "regions", "structures", "spawnZones", "zones", "objectives", "features")])


def observer(editor):
    """The observer's [x, y] in world mm."""
    return editor.model()["editor"]["observerMm"]


def check_layout(session, editor, tag, panel_may_scroll_sideways=False):
    """Checks that the page does not overflow its window, that every part is in sight and that each
    canvas draws at its own pixel size."""
    session.page.wait_for_timeout(200)
    page = editor.frame.evaluate("""() => ({
        page: [document.documentElement.scrollWidth, document.documentElement.scrollHeight],
        window: [innerWidth, innerHeight],
        panel: [propertyPanel.scrollWidth, propertyPanel.clientWidth],
        parts: ['toolbar', 'planCanvas', 'sectionXCanvas', 'sectionYCanvas', 'controlPanel'].map((id) => {
          const e = document.getElementById(id), b = e.getBoundingClientRect();
          return {id, box: [b.left, b.top, b.right, b.bottom],
                  backing: [e.width, e.height], client: [e.clientWidth, e.clientHeight]}; })})""")
    if not panel_may_scroll_sideways:
        session.check(f"{tag}: panel fits its column", page["panel"][0] <= page["panel"][1], page["panel"])
    session.check(f"{tag}: no page overflow", page["page"][0] <= page["window"][0]
                  and page["page"][1] <= page["window"][1], page)
    for part in page["parts"]:
        left, top, right, bottom = part["box"]
        session.check(f"{tag}: {part['id']} in sight", left >= 0 and top >= 0
                      and right <= page["window"][0] + .01 and bottom <= page["window"][1] + .01, part)
        if "Canvas" in part["id"]:
            session.check(f"{tag}: {part['id']} backing = client", part["backing"] == part["client"], part)


def check_synced(session, editor, tag):
    """Checks that both cuts show exactly the plan's stretch of map and one height range."""
    views = editor.views()
    plan = views["plan"]
    for axis, side in (("x", "width"), ("y", "height")):
        cut = views[axis]
        half_plan = plan[side] / 2 * plan["cellMm"] / plan["zoom"]
        half_cut = cut["width"] / 2 * cut["cellMm"] / cut["zoom"]
        session.check(f"{tag}: {axis} cut spans the plan", near(half_plan, half_cut)
                      and near(cut["panAlongMm"], plan[PAN[axis]]), (half_plan, half_cut))
    x, y = views["x"], views["y"]
    session.check(f"{tag}: same height range", near(x["height"] / x["zZoom"], y["height"] / y["zZoom"])
                  and x["zPanMm"] == y["zPanMm"], (x, y))


def drag_from_centre(editor, view, button, dx, dy):
    """Drags by (dx, dy) pixels from the centre of a view."""
    x, y = editor.at(view, 0.5, 0.5)
    editor.drag((x, y), (x + dx, y + dy), button=button)


def pick(editor):
    """Clicks along the plan until something is selected; returns the pixel."""
    for fx in range(2, 39):
        for fy in (0.5, 0.35, 0.65):
            pixel = editor.at("plan", fx / 40, fy)
            editor.click(pixel)
            if editor.heading() != "map":
                return pixel
    raise RuntimeError("nothing to select")


def check_opening(session, editor):
    """An empty page takes a middle click, then the map opens and the observer shows the cuts."""
    editor.click((700, 200), button="middle")
    session.check("middle click without a map raises nothing", not session.page_errors,
                  session.page_errors)
    check_layout(session, editor, "no map")
    editor.open(session.map_bundle("ubdev_testbed"))
    status = editor.status()
    session.check("the status names the map", status.startswith("ubdev_testbed: 3 layers, 41x41"), status)
    session.check("the banner is hidden", editor.frame.locator("#banner").is_hidden())
    cuts = [editor.frame.locator("#" + CANVAS[axis]) for axis in ("x", "y")]
    session.check("both cuts are hidden without an observer", all(cut.is_hidden() for cut in cuts))
    sizes = "() => [sectionXCanvas.width, sectionYCanvas.height]"
    before = editor.frame.evaluate(sizes)
    editor.key("b")
    boxes = editor.count("structure")
    pixel = editor.at("plan", 0.45, 0.55)
    wanted = editor.world("plan", pixel)
    editor.click(pixel, button="middle")
    session.check("middle click places the observer with Box active", near(observer(editor), wanted, 1)
                  and editor.count("structure") == boxes, (observer(editor), wanted))
    session.check("both cuts are visible with an observer", all(cut.is_visible() for cut in cuts))
    session.check("placing the observer reflows nothing", before == editor.frame.evaluate(sizes))
    editor.key("v")


def check_sizes(session, editor):
    """The layout at the window sizes with all three views, and with an object's panel."""
    for width, height in ((1280, 720), (1920, 1080), (1280, 1024), (1280, 657)):
        session.page.set_viewport_size({"width": width, "height": height})
        check_layout(session, editor, f"{width}x{height}")
        check_synced(session, editor, f"{width}x{height}")
        session.shot(f"views-{width}x{height}")
    session.page.set_viewport_size({"width": 1280, "height": 720})
    session.page.wait_for_timeout(200)
    pick(editor)
    check_layout(session, editor, "selected")
    session.shot("views-1280x720-selected")


def check_wheel_and_pans(session, editor):
    """Wheel, Shift+wheel, pans, middle click and Fit height, in the plan and in both cuts."""
    page = session.page
    page.set_viewport_size({"width": 1920, "height": 1080})
    page.wait_for_timeout(200)
    pixel = editor.at("plan", 0.2, 0.3)
    page.mouse.move(*pixel)
    held, zoom = editor.world("plan", pixel), editor.views()["plan"]["zoom"]
    for _ in range(3):
        page.mouse.wheel(0, -100)
        page.wait_for_timeout(100)
    now = editor.world("plan", pixel)
    session.check("plan wheel keeps the cursor point", near(held, now, .01)
                  and near(editor.views()["plan"]["zoom"], zoom * 1.1 ** 3), (held, now))
    check_synced(session, editor, "after plan wheel")
    for axis, i in (("x", 0), ("y", 1)):
        check_cut_input(session, editor, axis, i)
    session.shot("views-1920x1080-panned")

    before = editor.views()
    editor.frame.click("#fitHeightButton")
    fit = editor.views()
    session.check("Fit height refits", fit["x"]["zZoom"] < before["x"]["zZoom"])
    drag_from_centre(editor, "x", "right", 0, 30)
    editor.key("h")
    session.check("H refits", editor.views()["x"] == fit["x"])
    before = editor.views()["plan"]
    drag_from_centre(editor, "plan", "middle", 80, 50)
    session.check("middle drag does not pan", editor.views()["plan"] == before)
    for how in ("right", "space"):
        before = editor.views()["plan"]
        if how == "space":
            page.keyboard.down("Space")
        drag_from_centre(editor, "plan", "left" if how == "space" else how, 80, 50)
        if how == "space":
            page.keyboard.up("Space")
        after, mm = editor.views()["plan"], before["cellMm"] / before["zoom"]
        session.check(f"plan {how} drag pans", near(after["panXMm"], before["panXMm"] - 80 * mm, .01)
                      and near(after["panYMm"], before["panYMm"] + 50 * mm, .01), (before, after))
    for axis in ("x", "y"):
        before = editor.views()
        page.keyboard.down("Space")
        drag_from_centre(editor, axis, "left", 60, 40)
        page.keyboard.up("Space")
        check_cut_panned(session, editor, f"{axis} cut Space+left pans", axis, before)
    editor.open(session.map_bundle("ubdev_testbed"))
    editor.click(editor.at("plan", 0.45, 0.55), button="middle")
    reopened = editor.views()["x"]
    session.check("opening a map refits the height", reopened["zPanMm"] == fit["x"]["zPanMm"]
                  and reopened["zZoom"] == fit["x"]["zZoom"], (reopened, fit["x"]))
    kept = editor.frame.evaluate("""() => ['planCanvas', 'sectionXCanvas', 'sectionYCanvas'].flatMap((id) => {
        const e = document.getElementById(id);
        return [e.dispatchEvent(new MouseEvent('contextmenu', {cancelable: true})),
                e.dispatchEvent(new MouseEvent('mousedown', {cancelable: true, button: 1}))]; })""")
    session.check("contextmenu and middle mousedown cancelled", not any(kept), kept)


def check_cut_panned(session, editor, name, axis, before):
    """Checks that a drag by (60, 40) px in the cut `axis` moved the plan along that axis only and
    the height window with it."""
    after = editor.views()
    mm = before[axis]["cellMm"] / before[axis]["zoom"]
    other = PAN[OTHER_AXIS[axis]]
    session.check(name, near(after["plan"][PAN[axis]], before["plan"][PAN[axis]] - 60 * mm, .01)
                  and after["plan"][other] == before["plan"][other]
                  and near(after[axis]["zPanMm"], before[axis]["zPanMm"] + 40 / before[axis]["zZoom"], .01),
                  (before, after))


def check_cut_input(session, editor, axis, i):
    """Wheel, Shift+wheel, right drag and middle click in the cut `axis`."""
    page = session.page
    pixel = editor.at(axis, 0.25, 0.4)
    page.mouse.move(*pixel)
    held, before = editor.world(axis, pixel), editor.views()
    page.mouse.wheel(0, -100)
    page.wait_for_timeout(150)
    now, after = editor.world(axis, pixel), editor.views()
    other = PAN[OTHER_AXIS[axis]]
    session.check(f"{axis} cut wheel zooms about its cursor", near(held[0], now[0], .01)
                  and after["plan"]["zoom"] > before["plan"]["zoom"]
                  and after["plan"][other] == before["plan"][other], (held, now))
    for dx, dy in ((0, -100), (-100, 0)):
        held, before = editor.world(axis, pixel), editor.views()
        fire(editor, f"new WheelEvent('wheel', {{clientX: {pixel[0]}, clientY: {pixel[1]}, deltaX: {dx}, "
                     f"deltaY: {dy}, shiftKey: true, cancelable: true, bubbles: true}})", CANVAS[axis])
        now, after = editor.world(axis, pixel), editor.views()
        session.check(f"{axis} cut Shift+wheel ({dx},{dy}) stretches about the height",
                      near(held[1], now[1], .01) and after[axis]["zZoom"] > before[axis]["zZoom"]
                      and after["plan"] == before["plan"], (held, now))
    before = editor.views()
    drag_from_centre(editor, axis, "right", 60, 40)
    check_cut_panned(session, editor, f"{axis} cut right-drag pans", axis, before)
    check_synced(session, editor, f"after {axis} cut pan")
    pixel = editor.at(axis, 0.3, 0.3)
    wanted, before = editor.world(axis, pixel)[0], observer(editor)
    editor.click(pixel, button="middle")
    now = observer(editor)
    session.check(f"{axis} cut middle click", near(now[i], wanted, 1) and now[1 - i] == before[1 - i],
                  (now, wanted))
    editor.key("Control+z")
    session.check(f"{axis} cut middle click undoes in one step", observer(editor) == before)


def check_lost_releases(session, editor):
    """Pans and drags whose release the page does not see, or that end with another button held."""
    page = session.page
    cx, cy = editor.at("plan", 0.5, 0.5)
    ends = {
        "pointercancel": lambda: fire(editor, "new PointerEvent('pointercancel')"),
        "blur": lambda: fire(editor, "new Event('blur')"),
        "move without the button": lambda: fire(
            editor, f"new PointerEvent('pointermove', {{clientX: {cx + 60}, clientY: {cy}, buttons: 0, "
                    "bubbles: true})", "planCanvas"),
    }
    for name, end in ends.items():
        for start in ("plan", "x", "y"):
            x, y = editor.at(start, 0.5, 0.5)
            page.mouse.move(x, y)
            page.mouse.down(button="right")
            page.mouse.move(x + 20, y)
            end()
            before = editor.views()["plan"]
            page.mouse.move(x + 40, y + 10)
            session.check(f"{name} ends a pan from {start}", editor.views()["plan"] == before)
            page.mouse.up(button="right")

    editor.key("v")
    for how in ("left up first", "right up first"):
        x, y = pick(editor)
        before = objects_json(editor)
        page.mouse.move(x, y)
        page.mouse.down()
        page.mouse.move(x + 15, y + 15)
        page.mouse.down(button="right")
        page.mouse.move(x + 25, y + 15)
        first, last = ("left", "right") if how == "left up first" else ("right", "left")
        page.mouse.up(button=first)
        middle = objects_json(editor)
        page.mouse.move(x + 60, y + 40)
        if first == "left":
            session.check("a drag stops at its own release with right held", objects_json(editor) == middle)
        page.mouse.up(button=last)
        end = objects_json(editor)
        page.mouse.move(x + 90, y + 40)
        session.check(f"drag finished, {how}", objects_json(editor) == end and end != before,
                      (before[:200], end[:200]))
        editor.key("Control+z")
        session.check(f"drag is one undo step, {how}", objects_json(editor) == before)

    x, y = pick(editor)
    before = objects_json(editor)
    page.mouse.move(x, y)
    page.mouse.down()
    page.mouse.move(x + 20, y + 10)
    dragged = objects_json(editor)
    page.keyboard.down("Space")
    fire(editor, "new Event('blur')")
    editor.key("Control+z")
    session.check("blur finishes a left drag as an undo step",
                  dragged != before and objects_json(editor) == before)
    page.mouse.up()
    pan = editor.views()["plan"]
    page.mouse.move(cx, cy)
    page.mouse.down()
    page.mouse.move(cx + 20, cy)
    session.check("blur releases Space", editor.views()["plan"] == pan)
    page.mouse.up()
    page.keyboard.up("Space")
    for _ in range(5):
        if objects_json(editor) != before:
            editor.key("Control+z")
    session.check("undo takes back what the lost Space left", objects_json(editor) == before)

    page.mouse.move(cx, cy)
    page.mouse.down(button="right")
    page.mouse.move(cx + 20, cy)
    page.mouse.down()
    page.mouse.up(button="right")
    pan = editor.views()["plan"]
    page.mouse.move(cx + 50, cy)
    session.check("a pan stops at its own release with left held", editor.views()["plan"] == pan)
    page.mouse.up()


def check_typing(session, editor):
    """Keys typed in a JSON field stay in the field."""
    boxes = editor.count("structure")
    editor.key("b")
    editor.click(editor.at("plan", 0.5, 0.5))
    area = editor.frame.locator("#propertyPanel textarea").first
    before = objects_json(editor)
    area.focus()
    editor.key("End")
    text = area.input_value()
    editor.key("Backspace")
    session.check("Backspace in a JSON field deletes a character, not the object",
                  objects_json(editor) == before and len(area.input_value()) == len(text) - 1)
    editor.key("Space", "b")
    session.check("Space and tool letters are typed in a JSON field",
                  len(area.input_value()) == len(text) + 1 and editor.active_tool() != "box")
    area.fill(text)
    editor.frame.evaluate("() => document.activeElement.blur()")
    editor.key("Backspace")
    session.check("Backspace outside a field deletes the object", editor.count("structure") == boxes,
                  (editor.count("structure"), boxes))


def check_wheel_during_pan(session, editor):
    """A wheel turn during a pan keeps the grabbed point; an event without a turn changes nothing."""
    page = session.page
    for start in ("plan", "x", "y"):
        for shift in (False, True):
            x, y = editor.at(start, 0.4, 0.4)
            page.mouse.move(x, y)
            page.mouse.down(button="right")
            page.mouse.move(x + 30, y + 20)
            held = editor.world(start, (x + 30, y + 20))
            fire(editor, f"new WheelEvent('wheel', {{clientX: {x + 30}, clientY: {y + 20}, deltaY: -100, "
                         f"shiftKey: {str(shift).lower()}, bubbles: true, cancelable: true}})", CANVAS[start])
            page.mouse.move(x + 31, y + 21)
            page.mouse.move(x + 70, y + 50)
            now = editor.world(start, (x + 70, y + 50))
            page.mouse.up(button="right")
            session.check(f"wheel (shift={shift}) in a pan from {start}: the grabbed point stays held",
                          near(held, now, .01), (held, now))
    editor.frame.click("#fitHeightButton")
    for name, canvas in CANVAS.items():
        for turn in ("deltaX: 50, deltaY: 0", "deltaX: 0, deltaY: 0", "deltaX: 0, deltaY: 0, shiftKey: true"):
            before = editor.views()
            fire(editor, f"new WheelEvent('wheel', {{{turn}, bubbles: true, cancelable: true}})", canvas)
            session.check(f"wheel {{{turn}}} on {name} changes nothing", editor.views() == before)


def check_focus(session, editor):
    """A middle or right press commits the field being typed into and frees the keys."""
    unfocused = "() => document.activeElement === document.body"
    for button in ("middle", "right"):
        for view in ("plan", "x"):
            editor.click(editor.at("plan", 0.02, 0.02))
            field = editor.frame.locator("#propertyPanel input").first
            field.click()
            field.fill(f"typed_{button}_{view}")
            editor.click(editor.at(view, 0.5, 0.45), button=button)
            session.check(f"{button} press in {view} commits the field and frees the keys",
                          editor.model()["name"] == f"typed_{button}_{view}"
                          and editor.frame.evaluate(unfocused), editor.model()["name"])
            editor.key("b")
            session.check(f"tool key works after {button} press in {view}", editor.active_tool() == "box")
            editor.key("v")
        editor.frame.evaluate("() => { mapSelect.hidden = false; mapSelect.focus(); }")
        editor.click(editor.at("plan", 0.5, 0.45), button=button)
        session.check(f"{button} press frees the map dropdown", editor.frame.evaluate(unfocused))
        editor.frame.evaluate("() => { mapSelect.hidden = true; }")


def check_narrow_and_long_status(session, editor):
    """Narrow windows, and a status line longer than its room."""
    page = session.page
    page.set_viewport_size({"width": 700, "height": 600})
    check_layout(session, editor, "700x600")
    cut_off = editor.frame.evaluate("""() => [...document.querySelectorAll('#toolbar > button')].filter((b) =>
        b.offsetParent && b.getBoundingClientRect().right > innerWidth).map((b) => b.id)""")
    session.check("every toolbar button reachable at 700", not cut_off, cut_off)
    session.shot("views-700x600")
    page.set_viewport_size({"width": 400, "height": 600})
    check_layout(session, editor, "400x600", panel_may_scroll_sideways=True)
    heights = editor.frame.evaluate("""() => ['', 'x', 'x '.repeat(300)].map((text) => {
        statusLine.textContent = text;
        return toolbar.offsetHeight; })""")
    session.check("status never changes a wrapped toolbar", len(set(heights)) == 1, heights)
    session.shot("views-400x600")
    page.set_viewport_size({"width": 1280, "height": 720})
    page.wait_for_timeout(200)
    sizes = "() => [toolbar.offsetHeight, planCanvas.width, planCanvas.height]"
    before = editor.frame.evaluate(sizes)
    editor.frame.evaluate("() => { Editor.model.validate = () => Array(40).fill('a long finding'); }")
    editor.frame.click("#checkButton")
    page.wait_for_timeout(200)
    session.check("a long status resizes nothing", editor.frame.evaluate(sizes) == before, before)
    session.check("a long status is cut, tooltip in full", editor.frame.evaluate(
        "() => statusLine.scrollWidth > statusLine.clientWidth && "
        "statusLine.title === Array(40).fill('a long finding').join('; ')"))
    check_layout(session, editor, "long status")
    session.shot("views-1280x720-long-status")


def check_north_is_up(session):
    """A raised spot at positive y shows in the upper half of the plan."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    editor.open(session.map_bundle("ubdev_testbed"))
    editor.set_field("brush raise/lower strength (mm)", 60000)
    editor.key("r")
    editor.click_plan(-28000, 28000)
    editor.page.mouse.move(*editor.px(28000, 0))
    left, top, _, _ = editor.canvas_box("plan")
    centre_y = editor.at("plan", 0.5, 0.5)[1]
    brightness = []
    for y_mm in (28000, -28000):
        x, y = editor.px(-28000, y_mm)
        brightness.append((y, editor.frame.evaluate(
            "([x, y]) => [...planCanvas.getContext('2d').getImageData(x, y, 1, 1).data].slice(0, 3)"
            ".reduce((sum, v) => sum + v)", [round(x - left), round(y - top)])))
    (raised_y, raised), (_, other) = brightness
    session.check("a hill raised in the north is bright in the plan's upper half",
                  raised >= other + 100 and raised_y < centre_y, brightness)


def run(session):
    """Runs the group."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    check_opening(session, editor)
    check_sizes(session, editor)
    check_wheel_and_pans(session, editor)
    check_lost_releases(session, editor)
    check_typing(session, editor)
    check_wheel_during_pan(session, editor)
    check_focus(session, editor)
    check_narrow_and_long_status(session, editor)
    check_north_is_up(session)
