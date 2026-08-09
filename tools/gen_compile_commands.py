#!/usr/bin/env python3
"""Regenerates compile_commands.json (for clangd/clang-tidy) from Bazel's
build graph. Re-run after adding source files or BUILD targets.

Usage: tools/gen_compile_commands.py
"""

import json
import subprocess
from pathlib import Path

WORKSPACE_ROOT = Path(__file__).resolve().parent.parent


def systemize_external_includes(args):
    """Rewrite vendored (`external/...`) `-I`/`-iquote` flags to `-isystem`.

    Bazel emits third-party dep include dirs (mp-units, imgui, ...) as plain
    `-I`, which makes clang-tidy analyze *their* headers as user code -- for
    mp-units that's ~39k naming-convention warnings generated then suppressed
    on every staged file, making the pre-commit hook slow. Marking them
    `-isystem` makes clang/clang-tidy treat them as system headers and skip
    analyzing them, so the naming check only ever looks at this repo's own
    `src/unbound/**`. This touches only the tooling DB (clangd/clang-tidy), never
    the real Bazel build.
    """
    out = []
    i = 0
    while i < len(args):
        arg = args[i]
        if arg.startswith("-I") and arg != "-I" and "external/" in arg[2:]:
            out += ["-isystem", arg[2:]]  # combined -I<path>
        elif arg in ("-I", "-iquote") and i + 1 < len(args) and "external/" in args[i + 1]:
            out += ["-isystem", args[i + 1]]  # separated -I / -iquote <path>
            i += 1
        else:
            out.append(arg)
        i += 1
    return out


def main():
    aquery = subprocess.run(
        ["bazel", "aquery", 'mnemonic("CppCompile", //...)', "--output=jsonproto"],
        cwd=WORKSPACE_ROOT,
        capture_output=True,
        text=True,
        check=True,
    )
    execroot = subprocess.run(
        ["bazel", "info", "execution_root"],
        cwd=WORKSPACE_ROOT,
        capture_output=True,
        text=True,
        check=True,
    ).stdout.strip()

    entries = []
    for action in json.loads(aquery.stdout).get("actions", []):
        args = action["arguments"]
        if "-c" not in args:
            continue
        src_file = args[args.index("-c") + 1]
        entries.append({
            # "directory" resolves the relative -I/-iquote flags in
            # "arguments" (e.g. external/.../imgui) -- those only exist
            # under Bazel's execroot, not the workspace root.
            "directory": execroot,
            "arguments": systemize_external_includes(args),
            # "file" is absolute and points at the real, editable source
            # file (not the execroot's copy), so clangd/clang-tidy -fix
            # operate on what you're actually editing.
            "file": str(WORKSPACE_ROOT / src_file),
        })

    out_path = WORKSPACE_ROOT / "compile_commands.json"
    out_path.write_text(json.dumps(entries, indent=2))
    print(f"Wrote {len(entries)} entries to {out_path}")


if __name__ == "__main__":
    main()
