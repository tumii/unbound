#!/usr/bin/env python3
r"""\brief One-off mechanical rename driven by the compiler: rewrites every member access that a
  struct regrouping broke (`state.body` -> `state.live.body`) until the tree builds.

Usage: python3 tools/refactor/compose_entities.py MAPPING [--max-rounds N]
  MAPPING   `entities` (PlayerState, ProjectileState, DeployableState, FlagState into spawn/live
            parts) or `rules` (WorldState's session rules into WorldState::rules).

Each round runs `bazel build //... <manual targets> --keep_going` with no clang error limit, reads every
`no member named 'M' in 'unbound::T'` error and inserts the group prefix in front of `M` at the
reported column when (T, M) is in the mapping. Two moved leaves are rewritten whole:
`live.arm.weapon` -> `spawn.arm_weapon` and `live.vitals.hold_until_release` ->
`spawn.hold_until_release`. Stops when a round fixes nothing and prints the errors left.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from collections import defaultdict
from pathlib import Path

AGENT_SPAWN = ("agent_id", "team_id", "suit_type", "loadout")
AGENT_LIVE = ("projectiles_spawned", "body", "vitals", "slots", "arm", "grapple", "melee", "look")
PROJECTILE_SPAWN = ("id", "owner", "owner_team", "spawn_timestamp", "weapon")
PROJECTILE_LIVE = ("position", "prev_position", "velocity", "should_despawn", "motion",
                   "armed_remaining_ns", "attached_agent", "attach_offset", "left_map_at")
PROJECTILE_SCRATCH = ("impact_solid", "stuck_this_tick", "bounced_this_tick", "struck_agent")
DEPLOYABLE_SPAWN = ("id", "owner", "team_id", "center", "half_extents", "yaw", "hitpoints_max",
                    "shield_max", "kind", "payload", "mine_hovers")
DEPLOYABLE_LIVE = ("hitpoints", "shield", "last_damage", "mine_armed", "mine_nearest_mm",
                   "mine_arm_remaining_ns", "mine_armed_at", "mine_alert", "aim_yaw", "aim_pitch",
                   "aim_yaw_rate", "fire_cooldown_remaining_ns", "rounds_fired",
                   "burst_remaining", "marked_agent", "tracked_agent")
FLAG_SPAWN = ("team_id", "stand")
FLAG_LIVE = ("phase", "position", "velocity", "holder", "return_remaining_ns", "launches",
             "grabbed_at", "grabbed_from")
RULES = ("slice", "constraint", "friendly_fire", "flag_return_ns")


def groupTable(pairs: list[tuple[str, str, tuple[str, ...]]]) -> dict[tuple[str, str], str]:
    r"""\brief The (type, member) -> group prefix table built from (type, group, members) rows."""
    table: dict[tuple[str, str], str] = {}
    for type_name, group, members in pairs:
        for member in members:
            table[(type_name, member)] = group
    return table


MAPPINGS = {
    "entities": groupTable([
        ("PlayerState", "spawn", AGENT_SPAWN),
        ("PlayerState", "live", AGENT_LIVE),
        ("ProjectileState", "spawn", PROJECTILE_SPAWN),
        ("ProjectileState", "live", PROJECTILE_LIVE),
        ("ProjectileState", "scratch", PROJECTILE_SCRATCH),
        ("DeployableState", "spawn", DEPLOYABLE_SPAWN),
        ("DeployableState", "live", DEPLOYABLE_LIVE),
        ("FlagState", "spawn", FLAG_SPAWN),
        ("FlagState", "live", FLAG_LIVE),
    ]),
    "rules": groupTable([("WorldState", "rules", RULES)]),
}

LEAF_MOVES = {
    ("AgentArm", "weapon"): ("live.arm.", "spawn.arm_"),
    ("AgentVitals", "hold_until_release"): ("live.vitals.", "spawn."),
}

ERROR = re.compile(
    r"^(?P<path>[^:\s]+):(?P<line>\d+):(?P<col>\d+): error: no member named '(?P<member>\w+)' "
    r"in '(?:const )?(?:unbound::)?(?P<type>\w+)'")


def manualTargets() -> list[str]:
    r"""\brief Every `manual`-tagged rule (the smoke probes), which `//...` does not build."""
    result = subprocess.run(["bazel", "query", 'attr(tags, "manual", kind(rule, //...))'],
                            capture_output=True, text=True, check=False)
    return [line for line in result.stdout.splitlines() if line.startswith("//")]


def runBuild() -> str:
    r"""\brief Runs the keep-going build of the whole tree and of the manual targets and returns
      its combined output."""
    result = subprocess.run(
        ["bazel", "build", "//...", *manualTargets(), "--keep_going", "--copt=-ferror-limit=0"],
        capture_output=True, text=True, check=False)
    return result.stdout + result.stderr


def planEdits(output: str, mapping: dict[tuple[str, str], str]):
    r"""\brief The edits one build output asks for, per file: (line, col, member, type) sets."""
    edits: dict[str, set[tuple[int, int, str, str]]] = defaultdict(set)
    for raw in output.splitlines():
        match = ERROR.match(raw)
        if not match:
            continue
        key = (match["type"], match["member"])
        if key not in mapping and key not in LEAF_MOVES:
            continue
        path = match["path"]
        if not Path(path).is_file() or path.startswith(("bazel-", "external/")):
            continue
        edits[path].add((int(match["line"]), int(match["col"]), match["member"], match["type"]))
    return edits


def applyEdits(edits, mapping) -> tuple[int, list[str]]:
    r"""\brief Applies `edits` in place, right to left on each line; returns the count and the
      leaf moves it could not rewrite (no `live.arm.`/`live.vitals.` in front)."""
    count = 0
    skipped: list[str] = []
    for path, items in edits.items():
        lines = Path(path).read_text().split("\n")
        for line_no, col, member, type_name in sorted(items, key=lambda e: (e[0], -e[1])):
            text = lines[line_no - 1]
            start = col - 1
            if text[start:start + len(member)] != member:
                skipped.append(f"{path}:{line_no}:{col} {member} (column mismatch)")
                continue
            if (type_name, member) in LEAF_MOVES:
                old_prefix, new_prefix = LEAF_MOVES[(type_name, member)]
                if not text[:start].endswith(old_prefix):
                    skipped.append(f"{path}:{line_no}:{col} {type_name}::{member}")
                    continue
                cut = start - len(old_prefix)
                text = text[:cut] + new_prefix + text[start:]
            else:
                text = text[:start] + mapping[(type_name, member)] + "." + text[start:]
            lines[line_no - 1] = text
            count += 1
        Path(path).write_text("\n".join(lines))
    return count, skipped


def main() -> int:
    r"""\brief Runs build-and-rewrite rounds until a round fixes nothing."""
    parser = argparse.ArgumentParser()
    parser.add_argument("mapping", choices=sorted(MAPPINGS))
    parser.add_argument("--max-rounds", type=int, default=30)
    args = parser.parse_args()
    mapping = MAPPINGS[args.mapping]
    for round_index in range(args.max_rounds):
        output = runBuild()
        count, skipped = applyEdits(planEdits(output, mapping), mapping)
        print(f"round {round_index}: {count} edits", flush=True)
        for entry in skipped:
            print("  skipped " + entry)
        if count == 0:
            errors = [line for line in output.splitlines() if ": error:" in line]
            print("\n".join(sorted(set(errors))))
            return 0 if not errors else 1
    return 1


if __name__ == "__main__":
    sys.exit(main())
