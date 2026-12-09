#!/usr/bin/env python3
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

"""Package-level dependency graph for src/unbound: one bazel query, a pure
collapse/check core (unit-tested by depgraph_test.py), and a small CLI.

Usage: scripts/dependency-graph.sh [--check] [--out <dir>] [--targets] [--simple]
  default   one `bazel query --output=graph` over //src/..., //unbound/...,
            //tools/... and //third_party/..., collapsed to packages (kept at target
            granularity inside `render`, and left fully uncollapsed with
            --targets), written as <out>/packages.dot (+ .svg when `dot` is
            on PATH); prints the edge list with counts.
  --simple  readable overview instead: only //src/unbound and //unbound packages
            (no tools, third_party or externals), `render` collapsed like any other
            package, transitively reduced (an edge implied by a longer path is
            dropped); writes <out>/packages_simple.mmd and .md (mermaid, for the
            IDE preview) and prints the reduced edge list. Package-level cycles
            (e.g. ui <-> render) are drawn dashed and left out of the reduction.
  --check   additionally: exit 1 naming (a) every cycle (Tarjan over the
            checked graph -- packages, and targets inside `render`, since
            `render` is kept at target granularity), (b) every edge absent
            from scripts/dependency_rules.txt, (c) `world` reaching `stb`.
            Exit 0 when clean.
rules file: one line per allowed edge `pkg -> pkg` or `render:target ->
            pkg|render:target`; `#` comments; `app -> *` shorthand allowed
            for the shell only; `* -> common` allows every in-edge of `common`.
naming    `//src/unbound/<pkg>[/...]:<t>` -> `<pkg>` (`render:<t>` in render);
          `//unbound/<path>:<t>` -> `<path>`, the full package path below
          //unbound (`//unbound/common:x` -> `common`, a future
          `//unbound/common/sub:x` -> `common/sub`). A //unbound package
          must not share its collapsed name with a //src/unbound package;
          while the tree migrates such a pair would silently merge (hiding
          its edges as self-loops), so every collapsing run (default and
          --check, not --targets) exits 2 naming each colliding package.
          --targets keeps full labels.
limit     the graph holds only cc_library/cc_binary targets of this repo
          (QUERY_EXPRESSION): external repos (`@repo//...`), aliases, tests and
          non-cc rules never appear, so neither the graph nor --check can count
          or verify third-party edges. Do not cite it for those.
"""

from __future__ import annotations

import argparse
import re
import shutil
import subprocess
import sys
from pathlib import Path

GRANULAR_PACKAGES = frozenset({"render"})

# Build-tool targets whose stb_image/json dependency is deliberately kept out
# of the game graph (world/BUILD.bazel's own comment on map_compile_lib):
# excluded from the checked graph entirely, not just from the stb rule, since
# they are tooling, not game code.
TOOL_EXEMPT_LABELS = frozenset(
    {
        "//src/unbound/world:map_compile_lib",
        "//src/unbound/world:map_compile",
        "//src/unbound/world:map_export",
        "//src/unbound/world:map_compile_test",
    }
)

QUERY_EXPRESSION = (
    'let s = kind("cc_(library|binary) rule", '
    "//src/... + //unbound/... + //tools/... + //third_party/...) "
    "in deps($s) intersect $s"
)
r"""\brief The query selecting the graph: every cc_library/cc_binary under //src, //unbound,
  //tools and //third_party, with exactly the direct edges among those selected targets.
\detail `deps($s) intersect $s` keeps only edges whose both ends are selected targets, so
  external (`@repo//...`) deps, tests and non-cc rules never appear. A plain pattern query
  under `--output=graph` is not used because it silently drops real direct edges (e.g.
  `//src/unbound/animation:arm_chain -> //unbound/common:units`, also reached through
  `//unbound/common:vec3`).
"""

QUERY_ARGV = ("bazel", "query", "--output=graph", "--notool_deps", QUERY_EXPRESSION)
r"""\brief The full argv `runBazelQuery` executes.
\detail `--notool_deps` drops exec-configuration (tool) edges, which would otherwise add the
  shader-embed edges (`render:*_frag/_vert -> //tools/shaders:embed`) and the
  `app:main`/`app:server_main -> world:map_compile` edges, none of which are link-time game
  dependencies.
"""


def pkgOf(label: str, granular: frozenset[str] = GRANULAR_PACKAGES) -> str:
    r"""\brief Collapses one bazel label to its package name.
    \pre No `//unbound/<p>` package collapses to the same name as a `//src/unbound/<p>` package
      (`findNameCollisions` detects a violation; this function would silently merge them).
    \detail Every `//src/unbound/render` sub-target keeps `render:<target>` granularity (the
      intra-package layering the rules file enforces); every other `//src/unbound` package
      collapses to its bare name (`granular` applies to `//src/unbound` labels only).
      A `//unbound/<path>:<target>` label collapses to `<path>` (e.g. `//unbound/common:x` ->
      `common`, `//unbound/common/sub:x` -> `common/sub`).
      External labels (`@repo//...`) collapse to the repo name; anything unrecognised is
      returned unchanged so a caller can still spot it in a violation message.
    """
    if label.startswith("@"):
        return label[1:].split("//", 1)[0]
    if label.startswith("//third_party/"):
        return label[len("//third_party/") :].split("/")[0].split(":")[0]
    if label.startswith("//tools/"):
        return "tools/" + label[len("//tools/") :].split("/")[0].split(":")[0]
    if label.startswith("//unbound/"):
        return label[len("//unbound/") :].partition(":")[0]
    if label.startswith("//src/unbound/"):
        rest = label[len("//src/unbound/") :]
        pkg_path, _, target = rest.partition(":")
        pkg_name = pkg_path.split("/")[0]
        if pkg_name in granular:
            return f"{pkg_name}:{target}" if target else pkg_name
        return pkg_name
    return label


def parseDot(text: str) -> list[tuple[str, str]]:
    r"""\brief Parses a `bazel query --output=graph` dot file into raw target-level edges.
    \detail Bazel merges nodes with identical outgoing edges into one dot node whose label joins
      every target name with a literal `\\n`; each side of an edge line is expanded back into one
      edge per target it names, so the caller never sees the merged form.
    """
    edges: list[tuple[str, str]] = []
    edge_line = re.compile(r'^"(.*)"\s*->\s*"(.*)"$')
    for raw_line in text.splitlines():
        line = raw_line.strip()
        match = edge_line.match(line)
        if not match:
            continue
        lhs_targets = match.group(1).split("\\n")
        rhs_targets = match.group(2).split("\\n")
        for lhs in lhs_targets:
            for rhs in rhs_targets:
                edges.append((lhs, rhs))
    return edges


def findNameCollisions(labels: list[str] | set[str]) -> list[str]:
    r"""\brief Names every collapsed package name that both a `//unbound/...` label and a
      `//src/unbound/...` label in `labels` map to (the violation of `pkgOf`'s \pre).
    \detail The `//src/unbound` side is compared by its first path segment (`render` for any
      `//src/unbound/render:t`, regardless of granularity); the `//unbound` side by its full
      collapsed path. Returns one message per colliding name, sorted by name, each naming the
      name and one example label per side; empty when there is no collision or no label of
      either tree. Other labels are ignored.
    """
    src_names: dict[str, str] = {}
    top_names: dict[str, str] = {}
    for label in sorted(labels):
        if label.startswith("//src/unbound/"):
            name = label[len("//src/unbound/") :].partition(":")[0].split("/")[0]
            src_names.setdefault(name, label)
        elif label.startswith("//unbound/"):
            top_names.setdefault(pkgOf(label), label)
    return [
        f"package name collision: {name} ({top_names[name]} vs {src_names[name]})"
        for name in sorted(set(src_names) & set(top_names))
    ]


def collapse(
    raw_edges: list[tuple[str, str]],
    granular: frozenset[str] = GRANULAR_PACKAGES,
    exempt: frozenset[str] = frozenset(),
) -> set[tuple[str, str]]:
    r"""\brief Maps raw target-level edges to package-level edges, dropping self-loops.
    \detail `exempt` labels are dropped as edge sources before collapsing (their own deps never
      become graph edges), which is how tool-only targets like `map_compile_lib` stay invisible
      to the checked graph without excluding the rest of their package.
    """
    out: set[tuple[str, str]] = set()
    for lhs, rhs in raw_edges:
        if lhs in exempt:
            continue
        pkg_lhs, pkg_rhs = pkgOf(lhs, granular), pkgOf(rhs, granular)
        if pkg_lhs and pkg_rhs and pkg_lhs != pkg_rhs:
            out.add((pkg_lhs, pkg_rhs))
    return out


def findCycles(edges: list[tuple[str, str]]) -> list[list[str]]:
    r"""\brief Tarjan's algorithm over `edges`, returning every non-trivial strongly connected
      component (a real cycle) plus every single-node self-loop.
    \detail Iterative to avoid Python's recursion limit on a large graph; component order within
      each cycle is Tarjan's pop order, not necessarily the walk order.
    """
    adjacency: dict[str, list[str]] = {}
    nodes: set[str] = set()
    for lhs, rhs in edges:
        nodes.add(lhs)
        nodes.add(rhs)
        adjacency.setdefault(lhs, []).append(rhs)

    index_of: dict[str, int] = {}
    lowlink: dict[str, int] = {}
    on_stack: dict[str, bool] = {}
    stack: list[str] = []
    next_index = [0]
    sccs: list[list[str]] = []

    def strongConnect(root: str) -> None:
        call_stack: list[tuple[str, int]] = [(root, 0)]
        while call_stack:
            node, child_index = call_stack[-1]
            if child_index == 0:
                index_of[node] = next_index[0]
                lowlink[node] = next_index[0]
                next_index[0] += 1
                stack.append(node)
                on_stack[node] = True
            children = adjacency.get(node, [])
            if child_index < len(children):
                call_stack[-1] = (node, child_index + 1)
                child = children[child_index]
                if child not in index_of:
                    call_stack.append((child, 0))
                elif on_stack.get(child):
                    lowlink[node] = min(lowlink[node], index_of[child])
            else:
                call_stack.pop()
                if call_stack:
                    parent = call_stack[-1][0]
                    lowlink[parent] = min(lowlink[parent], lowlink[node])
                if lowlink[node] == index_of[node]:
                    component: list[str] = []
                    while True:
                        member = stack.pop()
                        on_stack[member] = False
                        component.append(member)
                        if member == node:
                            break
                    sccs.append(component)

    for node in sorted(nodes):
        if node not in index_of:
            strongConnect(node)

    cycles: list[list[str]] = []
    for component in sccs:
        if len(component) > 1:
            cycles.append(sorted(component))
        elif component[0] in adjacency.get(component[0], []):
            cycles.append(component)
    return cycles


def reaches(edges: list[tuple[str, str]], source: str, target: str) -> bool:
    r"""\brief True when `target` is reachable from `source` by following `edges` forward."""
    adjacency: dict[str, list[str]] = {}
    for lhs, rhs in edges:
        adjacency.setdefault(lhs, []).append(rhs)
    frontier = [source]
    seen: set[str] = set()
    while frontier:
        node = frontier.pop()
        if node == target:
            return True
        if node in seen:
            continue
        seen.add(node)
        frontier.extend(adjacency.get(node, []))
    return False


Rules = tuple[set[tuple[str, str]], set[str]]


def parseRules(text: str) -> Rules:
    r"""\brief Parses `scripts/dependency_rules.txt` into (allowed pairs, wildcard-from packages).
    \detail One `lhs -> rhs` per non-comment, non-blank line; `rhs == "*"` adds `lhs` to the
      wildcard set instead of a pair (that package's every out-edge is allowed). `lhs == "*"`
      stays in the pairs as `("*", rhs)`: `check` reads it as "every in-edge of `rhs` is allowed".
    """
    allowed: set[tuple[str, str]] = set()
    wildcard_from: set[str] = set()
    for raw_line in text.splitlines():
        line = raw_line.split("#", 1)[0].strip()
        if not line or "->" not in line:
            continue
        lhs, rhs = (part.strip() for part in line.split("->", 1))
        if rhs == "*":
            wildcard_from.add(lhs)
        else:
            allowed.add((lhs, rhs))
    return allowed, wildcard_from


def check(edges: list[tuple[str, str]] | set[tuple[str, str]], rules: Rules) -> list[str]:
    r"""\brief Pure check core: every violation `edges` has against `rules`, or an empty list.
    \detail Three violation classes, always all three even if one already fired for the same
      edge: (1) every cycle, package or (inside `render`) target level, as `cycle: a -> b -> a`;
      (2) every edge absent from `rules` (an `app -> *`-style wildcard on the source covers any
      of that source's out-edges, a `* -> common`-style pair any in-edge of that target), as `disallowed edge: a -> b`; (3) `world` reaching `stb`
      transitively, regardless of the rules file, as `world reaches stb`. An empty `edges` always
      passes (no cycle, no disallowed edge, no reachability).
    """
    edge_list = list(edges)
    violations: list[str] = []
    for cycle in findCycles(edge_list):
        violations.append("cycle: " + " -> ".join(cycle + [cycle[0]]))
    allowed, wildcard_from = rules
    for lhs, rhs in sorted(edge_list):
        if lhs in wildcard_from:
            continue
        if (lhs, rhs) not in allowed and ("*", rhs) not in allowed:
            violations.append(f"disallowed edge: {lhs} -> {rhs}")
    if reaches(edge_list, "world", "stb"):
        violations.append("world reaches stb")
    return violations


def formatCounts(edges: set[tuple[str, str]]) -> str:
    r"""\brief Renders `edges` as one line per source, its targets, and its out-edge count."""
    by_source: dict[str, list[str]] = {}
    for lhs, rhs in edges:
        by_source.setdefault(lhs, []).append(rhs)
    lines = []
    for lhs in sorted(by_source):
        targets = sorted(by_source[lhs])
        lines.append(f"{lhs} -> {', '.join(targets)}  ({len(targets)})")
    return "\n".join(lines)


def writeDot(edges: set[tuple[str, str]], path: Path) -> None:
    r"""\brief Writes `edges` as a graphviz dot file at `path`."""
    nodes = sorted({node for edge in edges for node in edge})
    with path.open("w") as handle:
        handle.write("digraph deps {\n  rankdir=TB;\n")
        handle.write(
            '  node [fontname="Helvetica", shape=box, style=filled, '
            'fillcolor="#c6e0f8", color="#2255aa"];\n'
        )
        handle.write('  edge [color="#888888"];\n')
        for node in nodes:
            handle.write(f'  "{node}";\n')
        for lhs, rhs in sorted(edges):
            handle.write(f'  "{lhs}" -> "{rhs}";\n')
        handle.write("}\n")


def computeRanks(nodes: list[str], edges: set[tuple[str, str]]) -> dict[str, int]:
    r"""\brief A rough left-to-right column index for every node in `nodes`.
    \detail Relaxes `rank[b] >= rank[a] + 1` for every edge `a -> b`, capped at `len(nodes)`
      passes so a genuine cycle (the very thing this graph exists to show) still terminates
      instead of growing forever; not a true topological sort when the graph has one.
    """
    rank = {node: 0 for node in nodes}
    for _ in range(len(nodes) + 1):
        changed = False
        for lhs, rhs in edges:
            candidate = min(rank[lhs] + 1, len(nodes))
            if candidate > rank[rhs]:
                rank[rhs] = candidate
                changed = True
        if not changed:
            break
    return rank


def writeFallbackSvg(edges: set[tuple[str, str]], path: Path) -> None:
    r"""\brief Writes `edges` as a self-contained SVG, used when `dot` isn't on PATH.
    \detail A plain rank-layered box-and-arrow layout (computeRanks), not graphviz's algorithm,
      but produced with the standard library only -- lets docs/graphs/*.svg exist even on a
      machine without graphviz installed.
    """
    nodes = sorted({node for edge in edges for node in edge})
    box_w, box_h = 190, 34
    col_width, row_height, margin = 230, 54, 40
    if not nodes:
        path.write_text('<svg xmlns="http://www.w3.org/2000/svg" width="200" height="80"/>\n')
        return
    ranks = computeRanks(nodes, edges)
    columns: dict[int, list[str]] = {}
    for node in nodes:
        columns.setdefault(ranks[node], []).append(node)
    positions: dict[str, tuple[int, int]] = {}
    for column, members in columns.items():
        for row, node in enumerate(sorted(members)):
            positions[node] = (margin + column * col_width, margin + row * row_height)
    width = margin * 2 + (max(columns) + 1) * col_width
    height = margin * 2 + max(len(members) for members in columns.values()) * row_height
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        'font-family="Helvetica" font-size="11">',
        '<defs><marker id="arrow" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="6" '
        'markerHeight="6" orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" '
        'fill="#888888"/></marker></defs>',
    ]
    for lhs, rhs in sorted(edges):
        ax, ay = positions[lhs]
        bx, by = positions[rhs]
        x1, y1 = ax + box_w, ay + box_h / 2
        x2, y2 = bx, by + box_h / 2
        parts.append(
            f'<line x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}" stroke="#888888" '
            'stroke-width="1" marker-end="url(#arrow)"/>'
        )
    for node in nodes:
        x, y = positions[node]
        label = node.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")
        parts.append(
            f'<rect x="{x}" y="{y}" width="{box_w}" height="{box_h}" '
            'fill="#c6e0f8" stroke="#2255aa"/>'
        )
        parts.append(
            f'<text x="{x + box_w / 2}" y="{y + box_h / 2 + 4}" text-anchor="middle">'
            f"{label}</text>"
        )
    parts.append("</svg>")
    path.write_text("\n".join(parts) + "\n")


def isGameLabel(label: str) -> bool:
    r"""\brief True for a label under `//src/unbound` or `//unbound` (the game's own packages)."""
    return label.startswith("//src/unbound/") or label.startswith("//unbound/")


def cycleEdges(edges: set[tuple[str, str]]) -> set[tuple[str, str]]:
    r"""\brief The edges of `edges` whose both ends lie in one strongly connected component."""
    cyclic: set[tuple[str, str]] = set()
    for component in findCycles(list(edges)):
        members = set(component)
        cyclic |= {(a, b) for a, b in edges if a in members and b in members}
    return cyclic


def transitiveReduction(edges: set[tuple[str, str]]) -> set[tuple[str, str]]:
    r"""\brief Drops every edge `a -> b` for which another path `a ->* b` exists.
    \detail Edges inside a strongly connected component (a package-level cycle) are kept as they
      are and ignored when searching for the alternative path, because transitive reduction is
      not defined on a cycle. Conservative: an edge that is only implied through a cycle stays.
    """
    cyclic = cycleEdges(edges)
    acyclic = edges - cyclic
    kept = set(cyclic)
    for edge in acyclic:
        if not reaches(list(acyclic - {edge}), edge[0], edge[1]):
            kept.add(edge)
    return kept


def toMermaid(edges: set[tuple[str, str]]) -> str:
    r"""\brief Renders `edges` as a top-down mermaid flowchart; package-level cycle edges are
      dashed. Node ids are sanitised (`common/sub` -> `n_common_sub`) with the real name as label.
    """
    cyclic = cycleEdges(edges)
    nodeId = lambda name: "n_" + re.sub(r"\W", "_", name)
    lines = ["flowchart TD"]
    for node in sorted({n for edge in edges for n in edge}):
        lines.append(f'  {nodeId(node)}["{node}"]')
    for lhs, rhs in sorted(edges):
        arrow = "-.->" if (lhs, rhs) in cyclic else "-->"
        lines.append(f"  {nodeId(lhs)} {arrow} {nodeId(rhs)}")
    return "\n".join(lines) + "\n"


def runBazelQuery(root: Path) -> str:
    r"""\brief Runs `QUERY_ARGV` in `root` and returns its stdout (a dot graph of the direct
      edges among the selected cc targets; see `QUERY_EXPRESSION` and `QUERY_ARGV`); on a
      non-zero bazel exit, echoes bazel's stderr and raises SystemExit with that code.
    \pre `bazel` is on PATH and `root` is a bazel workspace root.
    """
    result = subprocess.run(
        list(QUERY_ARGV),
        cwd=root,
        capture_output=True,
        text=True,
        check=False,
    )
    if result.returncode != 0:
        sys.stderr.write(result.stderr)
        raise SystemExit(result.returncode)
    return result.stdout


def main(argv: list[str]) -> int:
    r"""\brief Runs the dependency-graph tool and returns the process exit code.
    \detail Queries bazel for the target graph, then: exit 2 (messages printed) when a
      `//unbound` and a `//src/unbound` package share a collapsed name (skipped with `--targets`);
      `--simple` writes the reduced game-only mermaid graph and returns 0; `--check` prints rule
      violations and returns 1, or returns 0 when clean; otherwise writes the dot and svg graph
      and returns 0. Output goes to `--out` (default `generated/`).
    """
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--out", default=None)
    parser.add_argument("--targets", action="store_true")
    parser.add_argument("--simple", action="store_true")
    args = parser.parse_args(argv)

    script_dir = Path(__file__).resolve().parent
    root = script_dir.parent
    out_dir = Path(args.out) if args.out else root / "generated"
    out_dir.mkdir(parents=True, exist_ok=True)
    rules_path = script_dir / "dependency_rules.txt"

    dot_text = runBazelQuery(root)
    raw_edges = parseDot(dot_text)

    if not args.targets:
        collisions = findNameCollisions({label for edge in raw_edges for label in edge})
        if collisions:
            for collision in collisions:
                print(collision)
            return 2

    if args.simple:
        game_edges = [(a, b) for a, b in raw_edges if isGameLabel(a) and isGameLabel(b)]
        edges = transitiveReduction(
            collapse(game_edges, granular=frozenset(), exempt=TOOL_EXEMPT_LABELS)
        )
        mermaid = toMermaid(edges)
        (out_dir / "packages_simple.mmd").write_text(mermaid)
        (out_dir / "packages_simple.md").write_text(f"```mermaid\n{mermaid}```\n")
        print(formatCounts(edges))
        return 0

    if args.check:
        edges = collapse(raw_edges, exempt=TOOL_EXEMPT_LABELS)
        rules = parseRules(rules_path.read_text()) if rules_path.exists() else (set(), set())
        violations = check(edges, rules)
        if violations:
            for violation in violations:
                print(violation)
            return 1
        print(f"dependency graph check: clean ({len(edges)} edges)")
        return 0

    if args.targets:
        edges = {(a, b) for a, b in raw_edges if a not in TOOL_EXEMPT_LABELS and a != b}
    else:
        edges = collapse(raw_edges, exempt=TOOL_EXEMPT_LABELS)

    dot_path = out_dir / "packages.dot"
    writeDot(edges, dot_path)
    svg_path = out_dir / "packages.svg"
    if shutil.which("dot"):
        subprocess.run(["dot", "-Tsvg", str(dot_path), "-o", str(svg_path)], check=False)
    else:
        writeFallbackSvg(edges, svg_path)
    print(formatCounts(edges))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
