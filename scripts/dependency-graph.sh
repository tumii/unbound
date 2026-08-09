#!/usr/bin/env bash
# Regenerates the package-level dependency graph for src/unbound.
#
# Emits two artifacts into the repo's git-ignored generated/ directory:
#   generated/packages.dot / generated/packages.svg
#     -- all packages (logic + graphical + 3rd party)
#
# Requires: bazel, graphviz (`dot`). Run from anywhere inside the repo.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"
cd "$root"

out_dir="$root/generated"
mkdir -p "$out_dir"

edges="$(mktemp)"
trap 'rm -f "$edges"' EXIT

bazel query 'kind("cc_(library|binary) rule", //src/...)' 2>/dev/null | sort | while read -r t; do
  bazel query "labels(deps, $t)" 2>/dev/null | while read -r d; do
    case "$d" in
      //src/*|//third_party/*|@mp-units*|@imgui*) printf '%s %s\n' "$t" "$d" >> "$edges" ;;
    esac
  done
done

python3 - "$edges" "$out_dir/packages.dot" <<'PY'
import re, sys
edges_path, out_path = sys.argv[1], sys.argv[2]

def pkg(label):
    if label.startswith('@'):
        return label[1:].split('/')[0].split('//')[0]
    if label.startswith('//third_party/'):
        return label.split('/')[3].split(':')[0]
    if label.startswith('//src/unbound/'):
        return label.split('/')[4].split(':')[0]
    return label

third_party = {'mp-units', 'sdl3', 'imgui'}
graphical = {'render', 'render3d', 'input', 'app'}

pe = set()
for line in open(edges_path):
    a, b = line.split()
    pa, pb = pkg(a), pkg(b)
    if pa and pb and pa != pb:
        pe.add((pa, pb))

def style(p):
    if p in third_party:
        return 'shape=box, style="filled,rounded", fillcolor="#ffd9b3", color="#cc6600"'
    if p in graphical:
        return 'shape=box, style=filled, fillcolor="#f8c6c6", color="#aa2222"'
    return 'shape=box, style=filled, fillcolor="#c6e0f8", color="#2255aa"'

nodes = {n for e in pe for n in e}
with open(out_path, 'w') as f:
    f.write('digraph deps {\n  rankdir=TB;\n  node [fontname="Helvetica"];\n  edge [color="#888888"];\n')
    for n in sorted(nodes):
        f.write(f'  "{n}" [{style(n)}];\n')
    for a, b in sorted(pe):
        f.write(f'  "{a}" -> "{b}";\n')
    f.write('}\n')
PY

dot -Tsvg "$out_dir/packages.dot" -o "$out_dir/packages.svg"
echo "wrote $out_dir/packages.dot and $out_dir/packages.svg"
