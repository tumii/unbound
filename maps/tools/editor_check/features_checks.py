# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Group `features`: picking, moving, editing and placing rocks, crystals, cliffs and block
features. Works on ubdev_rock_garden from file://: features 0 to 3 are rocks, 4 to 8 trilithons,
9 the altar, 10 the cliff and 11 a crystal."""
from session import EditorPage, changed_keys, check_bake, check_kept, near

CELL_MM = 2000
CLIFF = 10
CLIFF_POINT_MM = 34000, -15000


def check_picking(session, editor):
    """A cliff is hit on its band only, not in its bounding box."""
    box = editor.aabb("feature", CLIFF)
    x, y = editor.click_plan(31000, 25000)
    session.check("a click in the cliff's box off its band selects nothing",
                  box["minX"] < x < box["maxX"] and box["minY"] < y < box["maxY"]
                  and editor.heading() == "map", (box, (x, y), editor.heading()))
    editor.click_plan(*CLIFF_POINT_MM)
    session.check("a click on the band selects the cliff", editor.heading() == f"feature {CLIFF}",
                  editor.heading())
    look = editor.frame.locator("#propertyPanel select").first
    session.check("the cliff's look is fixed", look.is_disabled()
                  and editor.options("look") == ["cliff"], editor.options("look"))


def check_cliff_moves(session, editor):
    """Arrow keys move the whole cliff, Ctrl+arrow its two heights. The cliff is selected."""
    start = editor.record("feature", CLIFF)
    editor.key("ArrowRight")
    moved = editor.record("feature", CLIFF)
    session.check("Right moves every cliff point one cell",
                  moved["points_mm"] == [[x + CELL_MM, y] for x, y in start["points_mm"]]
                  and changed_keys(start, moved) == ["points_mm"], moved)
    editor.key("Control+ArrowUp")
    raised = editor.record("feature", CLIFF)
    session.check("Ctrl+Up raises both cliff heights one cell",
                  raised["z_mm"] == [z + CELL_MM for z in start["z_mm"]]
                  and changed_keys(moved, raised) == ["z_mm"], raised)
    editor.key("Control+z", "Control+z")
    session.check("two undos bring the cliff back", editor.record("feature", CLIFF) == start)


def check_cliff_points(session, editor):
    """Dragging, inserting and deleting cliff points. The cliff is selected."""
    start = editor.record("feature", CLIFF)["points_mm"]
    _, end = editor.drag_plan(start[1], (start[1][0] - 4000, start[1][1] + 3000))
    points = editor.record("feature", CLIFF)["points_mm"]
    session.check("dragging cliff point 1 moves only that point",
                  near(points, [start[0], list(end), *start[2:]]), points)

    middle = editor.px((points[0][0] + points[1][0]) / 2, (points[0][1] + points[1][1]) / 2)
    wanted = editor.world("plan", middle)
    session.page.mouse.dblclick(*middle)
    longer = editor.record("feature", CLIFF)["points_mm"]
    session.check("a double click on the first segment inserts point 1",
                  near(longer, [points[0], list(wanted), *points[1:]]), longer)
    editor.click(middle)
    editor.key("Delete")
    session.check("Delete removes the pressed point", editor.record("feature", CLIFF)["points_mm"] == points,
                  editor.record("feature", CLIFF)["points_mm"])

    editor.click_plan(*points[1])
    counts = []
    for _ in range(3):
        editor.key("Delete")
        counts.append(len(editor.record("feature", CLIFF)["points_mm"]))
    session.check("three Deletes leave 3, 2 and 2 points", counts == [3, 2, 2], counts)
    session.check("the last Delete is refused", editor.status() == "cliff needs 2 points", editor.status())
    editor.key("Control+z", "Control+z")
    session.check("undo restores the 4 points", editor.record("feature", CLIFF)["points_mm"] == points)


def check_trilithon(session, editor):
    """A blocks feature moves as a whole and is not edited in the panel."""
    editor.select("feature", 4)
    session.check("a trilithon's panel points to the manifest",
                  "3 blocks; edit them in the manifest" in editor.panel_text(), editor.panel_text())
    before = editor.record("feature", 4)["blocks"]
    start, end = editor.drag_plan((0, 7000), (3000, 9000))
    after = editor.record("feature", 4)["blocks"]
    dx, dy = end[0] - start[0], end[1] - start[1]
    session.check("dragging a trilithon moves its three blocks alike", dx > 0 and all(
        near(b["center_mm"], [a["center_mm"][0] + dx, a["center_mm"][1] + dy, a["center_mm"][2]])
        and changed_keys(a, b) == ["center_mm"] for a, b in zip(before, after)), after)


def check_rock_panel(session, editor):
    """A rock's tilt and look."""
    baseline, _ = editor.save()
    editor.select("feature", 2)
    before = editor.aabb("feature", 2)
    editor.set_field("tilt_deg", 60)
    after = editor.aabb("feature", 2)
    session.check("a steeper tilt widens the rock's box", all(
        after[f"max{axis}"] - after[f"min{axis}"] > before[f"max{axis}"] - before[f"min{axis}"]
        for axis in "XY"), (before, after))
    check_kept(session, editor, "rock tilt", baseline, ["features[2].tilt_deg"], [("feature", 2)])
    editor.select("feature", 2)
    message = "features[2]: tilt_deg must be in [0, 90]"
    editor.set_field("tilt_deg", 95)
    session.check("Check refuses a tilt of 95", message in editor.run_check(), editor.status())
    editor.set_field("tilt_deg", 60)
    session.check("Check takes a tilt of 60", message not in editor.run_check(), editor.status())
    editor.select("feature", 0)
    session.check("a rock's look offers rock and crystal", editor.options("look") == ["rock", "crystal"],
                  editor.options("look"))


def check_placing(session, editor):
    """The Rock, Crystal and Cliff tools."""
    editor.look_at(0, 0, 140000)
    count = editor.count("feature")
    editor.key("k")
    wanted = editor.click_plan(-10000, -30000)
    rock = editor.record("feature", -1)
    session.check("K places an upright rock on the ground", editor.count("feature") == count + 1
                  and rock["look"] == "rock" and rock["tilt_deg"] == 0 and rock["ground_relative"]
                  and near(rock["center_mm"][:2], wanted), rock)
    editor.key("y")
    wanted = editor.click_plan(-20000, 25000)
    crystal = editor.record("feature", -1)
    session.check("Y places a crystal leaning toward +x on the ground", editor.count("feature") == count + 2
                  and crystal["look"] == "crystal" and crystal["tilt_deg"] > 0
                  and crystal["tilt_toward_deg"] == 0 and crystal["ground_relative"]
                  and near(crystal["center_mm"][:2], wanted), crystal)
    editor.key("c")
    first = editor.click_plan(5000, 20000)
    editor.key("Enter")
    session.check("a cliff of one point is refused", editor.status() == "cliff needs 2 points"
                  and editor.count("feature") == count + 2, editor.status())
    second = editor.click_plan(15000, 25000)
    editor.key("Enter")
    cliff = editor.record("feature", -1)
    session.check("C, two clicks and Enter place a cliff", editor.count("feature") == count + 3
                  and cliff["form"] == "cliff" and near(cliff["points_mm"], [first, second]), cliff)


def check_cut_and_keys(session, editor):
    """Picking a rock in the x cut, and a chord that is no tool key."""
    box = editor.show_in_cuts("feature", 0)
    editor.click_above_everything()
    editor.show_heights(box["minZ"], box["maxZ"])
    empty = editor.heading()
    editor.click(editor.cut_px("x", (box["minX"] + box["maxX"]) / 2, (box["minZ"] + box["maxZ"]) / 2))
    session.check("a click in the x cut selects the rock", empty == "map" and editor.heading() == "feature 0",
                  (empty, editor.heading()))
    editor.tool("select")
    editor.key("Control+c")
    session.check("Ctrl+C keeps the Select tool", editor.active_tool() == "select", editor.active_tool())


def run(session):
    """Runs the group."""
    editor = EditorPage.from_disk(session.page, session.tmp)
    editor.open(session.map_bundle("ubdev_rock_garden"))
    check_picking(session, editor)
    check_cliff_moves(session, editor)
    check_cliff_points(session, editor)
    check_trilithon(session, editor)
    check_rock_panel(session, editor)
    check_placing(session, editor)
    check_cut_and_keys(session, editor)
    before = editor.model()["features"]
    _, bundle = editor.save()
    editor.open(bundle)
    session.check("all features are kept after save and reopen", editor.model()["features"] == before)
    check_bake(session, "rock garden", bundle)
