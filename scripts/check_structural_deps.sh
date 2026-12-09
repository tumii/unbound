#!/bin/sh
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Structural dependency assertions that a package-level rules file (scripts/dependency_rules.txt)
# can't express: label existence, intra-target reachability, and specific deps()/rdeps() membership.
# Run by scripts/dependency-graph.sh --check (chained after depgraph.py's own --check), or by hand.
# Most assertions are one `bazel query`; the include and genrule assertions are greps over the
# tracked sources. The first that fails prints its name and the offending output, then exits 1. Exits 0 when every assertion holds.
#
# usage: scripts/check_structural_deps.sh
set -eu

repo_root=$(cd "$(dirname "$0")/.." && pwd)
cd "$repo_root"

fail() {
    name="$1"
    output="$2"
    echo "check_structural_deps.sh: FAILED: $name" >&2
    if [ -n "$output" ]; then
        echo "$output" >&2
    fi
    exit 1
}

# Assertions 1-5 fail when their query errors: a query error never reads as "no offending label".
# 1. render3d/render_api are not packages -- every label lives in //src/unbound/render. Checked on
# the tracked files (no BUILD file under either directory), since querying a package that does not
# exist is itself an error.
out=$(git ls-files 'src/unbound/render3d/*' 'src/unbound/render_api/*' | grep -E '(^|/)BUILD(\.bazel)?$' || true)
if [ -n "$out" ]; then
    fail "no package (BUILD file) under src/unbound/render3d or src/unbound/render_api" "$out"
fi

# 2. nothing under render depends on app ("app has no in-edges").
if ! out=$(bazel query 'somepath(//src/unbound/render:all, //src/unbound/app:all)' 2>/dev/null); then
    fail "bazel query 'somepath(//src/unbound/render:all, //src/unbound/app:all)' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "somepath(//src/unbound/render:all, //src/unbound/app:all) is empty" "$out"
fi

# 3. the 2D and 3D backends never depend on each other.
if ! out=$(bazel query 'somepath(//src/unbound/render:backend_2d, //src/unbound/render:backend_3d)' 2>/dev/null); then
    fail "bazel query 'somepath(//src/unbound/render:backend_2d, //src/unbound/render:backend_3d)' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "backend_2d does not reach backend_3d" "$out"
fi
if ! out=$(bazel query 'somepath(//src/unbound/render:backend_3d, //src/unbound/render:backend_2d)' 2>/dev/null); then
    fail "bazel query 'somepath(//src/unbound/render:backend_3d, //src/unbound/render:backend_2d)' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "backend_3d does not reach backend_2d" "$out"
fi

# 4. input:keymap and input:bindings stay config- and SDL-free (input_sampler.hpp/:input is
# the only SDL-touching target in this package).
if ! input_deps=$(bazel query 'deps(//src/unbound/input:keymap + //src/unbound/input:bindings)' 2>/dev/null); then
    fail "bazel query 'deps(//src/unbound/input:keymap + //src/unbound/input:bindings)' succeeds" "$input_deps"
fi
out=$(printf '%s\n' "$input_deps" | grep -E '^//src/unbound/config|third_party/sdl3' || true)
if [ -n "$out" ]; then
    fail "deps(//src/unbound/input:keymap + //src/unbound/input:bindings) is free of config and sdl3" "$out"
fi

# 5. only physics's own targets (and the packages scripts/dependency_rules.txt already allows, e.g.
# server/client/net/app/testing) may depend on the simulation kernel -- audio, render and ui never
# (assertion 11 keeps them off physics altogether).
if ! sim_rdeps=$(bazel query 'rdeps(//src/..., //src/unbound/physics:sim)' 2>/dev/null); then
    fail "bazel query 'rdeps(//src/..., //src/unbound/physics:sim)' succeeds" "$sim_rdeps"
fi
out=$(printf '%s\n' "$sim_rdeps" | grep -v '^//src/unbound/physics' | grep -E '^//src/unbound/(audio|render|ui)[:/]' || true)
if [ -n "$out" ]; then
    fail "rdeps(//src/..., //src/unbound/physics:sim) outside physics/ has no audio/render/ui member" "$out"
fi

# 6. //unbound/common is the leaf of pure types and definitions: nothing
# under it may depend on anything in //src. Fails (never passes vacuously)
# when the query errors or //unbound/common/... matches no target.
if ! targets=$(bazel query '//unbound/common/...' 2>&1); then
    fail "bazel query //unbound/common/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/common' || true)" ]; then
    fail "//unbound/common/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/common/...) intersect //src/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/common/...) intersect //src/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/common/...) contains no //src/... label" "$out"
fi

# 7. //unbound/game holds the game rules over the //unbound/common tables:
# like common, nothing under it may depend on anything in //src. Fails (never
# passes vacuously) when the query errors or //unbound/game/... matches no
# target.
if ! targets=$(bazel query '//unbound/game/...' 2>&1); then
    fail "bazel query //unbound/game/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/game' || true)" ]; then
    fail "//unbound/game/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/game/...) intersect //src/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/game/...) intersect //src/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/game/...) contains no //src/... label" "$out"
fi

# 8. //unbound/modelling holds the geometric facts of suits and weapons as integer data: it
# depends on //unbound/common only, so nothing under it may depend on anything in //src or
# //unbound/game. Fails (never passes vacuously) when the query errors or
# //unbound/modelling/... matches no target.
if ! targets=$(bazel query '//unbound/modelling/...' 2>&1); then
    fail "bazel query //unbound/modelling/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/modelling' || true)" ]; then
    fail "//unbound/modelling/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/modelling/...) intersect (//src/... + //unbound/game/...)' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/modelling/...) intersect (//src/... + //unbound/game/...)' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/modelling/...) contains no //src/... or //unbound/game/... label" "$out"
fi

# 9. //unbound/state holds the game state as pure data: it depends on nothing in //src. Fails
# (never passes vacuously) when the query errors or //unbound/state/... matches no target.
if ! targets=$(bazel query '//unbound/state/...' 2>&1); then
    fail "bazel query //unbound/state/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/state' || true)" ]; then
    fail "//unbound/state/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/state/...) intersect //src/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/state/...) intersect //src/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/state/...) contains no //src/... label" "$out"
fi

# 10. //unbound/kinematics holds the shared pure geometry and game tuning over the datums: its
# libraries depend on //unbound/{state,modelling,common,game,structure} only. Fails
# (never passes vacuously) when the query errors or //unbound/kinematics/... matches no library.
if ! targets=$(bazel query 'kind(cc_library, //unbound/kinematics/...)' 2>&1); then
    fail "bazel query 'kind(cc_library, //unbound/kinematics/...)' succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/kinematics' || true)" ]; then
    fail "//unbound/kinematics/... matches at least one cc_library" "$targets"
fi
kinematics_allowed='//unbound/kinematics/... + //unbound/state/... + //unbound/modelling/... + //unbound/common/... + //unbound/game/... + //unbound/structure/...'
if ! out=$(bazel query "deps(kind(cc_library, //unbound/kinematics/...)) intersect (//src/... + //unbound/...) except ($kinematics_allowed)" 2>/dev/null); then
    fail "bazel query 'deps(kind(cc_library, //unbound/kinematics/...)) intersect (//src/... + //unbound/...) except (allowed)' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "the //unbound/kinematics libraries reach only state, modelling, common, game and structure" "$out"
fi

# 11. presentation reads the datums, never the simulation: no target under render, ui, audio or
# animation depends, directly or transitively, on anything in //src/unbound/physics (they read
# //unbound/state and //unbound/kinematics instead). Fails (never passes vacuously) when the query
# errors or the four packages match no target.
presentation='//src/unbound/render/... + //src/unbound/ui/... + //src/unbound/audio/... + //src/unbound/animation/...'
if ! targets=$(bazel query "$presentation" 2>&1); then
    fail "bazel query '$presentation' succeeds" "$targets"
fi
for package in render ui audio animation; do
    if [ -z "$(printf '%s\n' "$targets" | grep "^//src/unbound/$package:" || true)" ]; then
        fail "//src/unbound/$package/... matches at least one target" "$targets"
    fi
done
if ! out=$(bazel query "deps($presentation) intersect //src/unbound/physics/..." 2>/dev/null); then
    fail "bazel query 'deps(render + ui + audio + animation) intersect //src/unbound/physics/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(render + ui + audio + animation) contains no //src/unbound/physics label" "$out"
fi

# 12. //unbound/structure holds the structure primitives and their styles as pure data: it depends
# on nothing outside itself. Fails (never passes vacuously) when the query errors or
# //unbound/structure/... matches no target.
if ! targets=$(bazel query '//unbound/structure/...' 2>&1); then
    fail "bazel query //unbound/structure/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/structure' || true)" ]; then
    fail "//unbound/structure/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/structure/...) intersect (//src/... + //unbound/...) except //unbound/structure/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/structure/...) intersect (//src/... + //unbound/...) except //unbound/structure/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/structure/...) contains no label outside //unbound/structure" "$out"
fi

# 13. //unbound is self-contained: no target under it, tests included, depends on anything in
# //src. Fails (never passes vacuously) when the query errors or //unbound/... matches no target.
if ! targets=$(bazel query '//unbound/...' 2>&1); then
    fail "bazel query //unbound/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/' || true)" ]; then
    fail "//unbound/... matches at least one target" "$targets"
fi
if ! out=$(bazel query 'deps(//unbound/...) intersect //src/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/...) intersect //src/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/...) contains no //src/... label" "$out"
fi

# 14. //src/unbound/shell holds the app shell's frame logic, SDL- and ImGui-free and off the session
# stack: no target under it, tests included, depends on SDL3 or ImGui (//third_party/sdl3,
# @sdl3_src, @sdl3_windows, @imgui) or on anything in //src/unbound/{app,physics,server,client,net,
# sync,platform,session}, and of //src/unbound/replay only :status, :format and :time_remap.
# Fails (never passes vacuously) when the query errors or //src/unbound/shell/... matches no target.
if ! targets=$(bazel query '//src/unbound/shell/...' 2>&1); then
    fail "bazel query //src/unbound/shell/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//src/unbound/shell' || true)" ]; then
    fail "//src/unbound/shell/... matches at least one target" "$targets"
fi
if ! shell_deps=$(bazel query 'deps(//src/unbound/shell/...)' 2>/dev/null); then
    fail "bazel query 'deps(//src/unbound/shell/...)' succeeds" "$shell_deps"
fi
out=$(printf '%s\n' "$shell_deps" | grep -E '^(//third_party/sdl3|//third_party/imgui|@+[^/]*(sdl3|imgui)[^/]*//)|^//src/unbound/(app|physics|server|client|net|sync|platform|session)[:/]|^//src/unbound/replay[:/]' | grep -vE '^//src/unbound/replay:(status|format|time_remap|status\.hpp|replay_format\.(hpp|cpp)|time_remap\.(hpp|cpp))$' || true)
if [ -n "$out" ]; then
    fail "deps(//src/unbound/shell/...) has no SDL3, ImGui, app, physics, server, client, net, sync, platform or session label, and of replay only :status, :format and :time_remap" "$out"
fi

# 15. the simulation never times itself through the recorder: no library or binary in the sim-side
# packages depends, directly or transitively, on //unbound/profile. Tests are left out: a sim-side
# test may link presentation targets (e.g. ui:event_log -> render:api, which carries the HUD's
# live profiles) without the simulation itself reaching the recorder. Fails (never passes vacuously) when the
# query errors, //unbound/profile/... or the sim-side set matches no target.
sim_side='//src/unbound/physics/... + //src/unbound/sync/... + //src/unbound/net/... + //src/unbound/server/... + //src/unbound/client/... + //src/unbound/rules/... + //src/unbound/visibility/... + //src/unbound/preview/... + //src/unbound/animation/... + //unbound/kinematics/... + //unbound/state/... + //unbound/common/... + //unbound/game/... + //unbound/modelling/... + //unbound/structure/...'
if ! targets=$(bazel query "//unbound/profile/... + $sim_side" 2>&1); then
    fail "bazel query '//unbound/profile/... + sim-side packages' succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//unbound/profile' || true)" ]; then
    fail "//unbound/profile/... matches at least one target" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//src/unbound/physics' || true)" ]; then
    fail "the sim-side packages match at least one target" "$targets"
fi
if ! out=$(bazel query "deps(kind('cc_library|cc_binary', $sim_side)) intersect //unbound/profile/..." 2>/dev/null); then
    fail "bazel query 'deps(sim-side packages) intersect //unbound/profile/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(the libraries and binaries of physics, sync, net, server, client, rules, visibility, preview, animation, kinematics, state, common, game, modelling, structure) contains no //unbound/profile label" "$out"
fi

# 16. //unbound/profile is std only: it depends on nothing first-party outside itself. Fails (never
# passes vacuously) when the query errors or //unbound/profile/... matches no target.
if ! out=$(bazel query 'deps(//unbound/profile/...) intersect (//src/... + //unbound/... + //tools/... + //third_party/...) except //unbound/profile/...' 2>/dev/null); then
    fail "bazel query 'deps(//unbound/profile/...) intersect first-party except //unbound/profile/...' succeeds" "$out"
fi
if [ -n "$out" ]; then
    fail "deps(//unbound/profile/...) contains no first-party label outside //unbound/profile" "$out"
fi

# 17. OS socket and windows headers stay behind platform/: a tracked file under src/ or unbound/
# that includes one must be a .cpp under src/unbound/platform/, or platform/socket_os.hpp itself,
# so no public header drags <winsock2.h> and its `near`/`far`/`min`/`max` macros into includers.
# The header names match case-insensitively (<Windows.h>, <WinSock2.h>).
os_headers='windows\.h|winsock2\.h|ws2tcpip\.h|iphlpapi\.h|sys/socket\.h|netinet/in\.h|netinet/tcp\.h|arpa/inet\.h'
out=$(git ls-files 'src/**' 'unbound/**' | xargs grep -inE "^[[:space:]]*#[[:space:]]*include[[:space:]]*[<\"]($os_headers)[>\"]" 2>/dev/null \
    | grep -vE '^[^:]*src/unbound/platform/[^:/]*\.cpp:|^[^:]*src/unbound/platform/socket_os\.hpp:' || true)
if [ -n "$out" ]; then
    fail "os-headers-in-platform: OS socket/windows headers are included only by platform/*.cpp and platform/socket_os.hpp" "$out"
fi

# 18. socket_os.hpp is for translation units only: every includer is a .cpp or .cc file.
out=$(git ls-files 'src/**' 'unbound/**' | xargs grep -nE '^[[:space:]]*#[[:space:]]*include[[:space:]]*"[^"]*socket_os\.hpp"' 2>/dev/null \
    | grep -vE '^[^:]*\.(cpp|cc):' || true)
if [ -n "$out" ]; then
    fail "socket-os-from-cpp-only: socket_os.hpp is included only from .cpp and .cc files" "$out"
fi

# 19. a genrule runs its tool through a py_binary/sh_binary or a toolchain, never a bare host
# interpreter (absent on a Windows host). Every `cmd`/`cmd_bash` value is read whole (its string
# literals joined, across lines), and no command in it -- at its start or after `&&`, `||`, `;`,
# `|`, `(` or a newline -- is python3, python, bash, sh or perl.
if ! out=$(git ls-files '*BUILD.bazel' '*.bzl' | python3 -c '
import re, sys
interp = re.compile(r"(?:^|&&|\|\||;|\||\(|\n)\s*(?:python3?|bash|sh|perl)(?:\s|$)")
literal = re.compile(r"\"\"\"(.*?)\"\"\"|\x27\x27\x27(.*?)\x27\x27\x27|\"((?:[^\"\\\n]|\\.)*)\"|\x27((?:[^\x27\\\n]|\\.)*)\x27", re.S)
for path in sys.stdin.read().split():
    text = open(path, encoding="utf-8").read()
    for m in re.finditer(r"\bcmd(?:_bash)?\s*=\s*", text):
        depth, i = 0, m.end()
        while i < len(text):
            lit = literal.match(text, i)
            if lit:
                i = lit.end()
                continue
            c = text[i]
            if c in "([{":
                depth += 1
            elif c in ")]}":
                if depth == 0:
                    break
                depth -= 1
            elif c in ",\n" and depth == 0:
                break
            i += 1
        value = "".join(next(g for g in x.groups() if g is not None) for x in literal.finditer(text, m.end(), i))
        value = value.replace("\\n", "\n")
        if interp.search(value):
            line = text.count("\n", 0, m.start()) + 1
            print(f"{path}:{line}: {value}")
'); then
    fail "the genrule cmd scan runs" "$out"
fi
if [ -n "$out" ]; then
    fail "no-bare-interpreter-in-genrule: no command of a genrule cmd or cmd_bash is python3, python, bash, sh or perl" "$out"
fi

# 20. //src/unbound/session holds the session threads' code, SDL- and ImGui-free and below app: no
# target under it, tests included, depends on SDL3 or ImGui (//third_party/sdl3, @sdl3_src,
# @sdl3_windows, @imgui) or on anything in //src/unbound/app. Fails (never passes vacuously) when
# the query errors or //src/unbound/session/... matches no target.
if ! targets=$(bazel query '//src/unbound/session/...' 2>&1); then
    fail "bazel query //src/unbound/session/... succeeds" "$targets"
fi
if [ -z "$(printf '%s\n' "$targets" | grep '^//src/unbound/session' || true)" ]; then
    fail "//src/unbound/session/... matches at least one target" "$targets"
fi
if ! session_deps=$(bazel query 'deps(//src/unbound/session/...)' 2>/dev/null); then
    fail "bazel query 'deps(//src/unbound/session/...)' succeeds" "$session_deps"
fi
out=$(printf '%s\n' "$session_deps" | grep -E '^(//third_party/sdl3|//third_party/imgui|@+[^/]*(sdl3|imgui)[^/]*//)|^//src/unbound/app[:/]' || true)
if [ -n "$out" ]; then
    fail "deps(//src/unbound/session/...) has no SDL3, ImGui or app label" "$out"
fi

echo "check_structural_deps.sh: all structural assertions pass"
exit 0
