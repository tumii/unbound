#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Runs a command in the portable Linux dev image (tools/docker/Dockerfile), building the image
# first when it is missing or the Dockerfile changed. With no command it opens a shell.
#
#   tools/docker/run.sh                       # interactive shell in the checkout
#   tools/docker/run.sh tools/run_tests.sh    # the test suite
#   tools/docker/run.sh --gpu bazel-bin/tools/scene_viewer/scene_viewer --out ...
#   tools/docker/run.sh --x11 --gpu ./play    # play, on the host's display
#
# Options (before the command):
#   --gpu       pass the host's /dev/dri in, so Vulkan renders on its Mesa (AMD/Intel) GPU
#               instead of the lavapipe CPU fallback; NVIDIA needs the NVIDIA Container Toolkit
#               and `--gpus all` in UNBOUND_DOCKER_ARGS instead
#   --x11       forward the host's X11 display (works under XWayland too) and its sound devices
#   --host-net  share the host's network: --host/--connect/--serve and --configure's panel
#   --rebuild   rebuild the image even if it is up to date
#
# The checkout is mounted at its own host path, so git worktrees and their absolute links work
# on both sides. Bazel's output base and disk cache live in the docker volume
# `unbound-bazel-cache`; `docker volume rm unbound-bazel-cache` starts from scratch. Extra
# `docker run` arguments go in UNBOUND_DOCKER_ARGS.
#
# Environment:
#   UNBOUND_BAZEL_CACHE        a docker volume name or an absolute host directory mounted as the
#                              container's ~/.cache/bazel (default: the volume above); CI mounts a
#                              host directory so it can save the disk cache between runs
#   UNBOUND_DOCKER_BUILD_ARGS  extra `docker build` arguments, e.g. `--build-arg
#                              INSTALL_CLAUDE_CODE=0` (CI); they are part of the image tag, so an
#                              image built with them never stands in for one built without
set -euo pipefail
root="$(cd "$(dirname "$0")/../.." && pwd)"
dockerfile="$root/tools/docker/Dockerfile"

gpu=0
x11=0
host_net=0
rebuild=0
while [ "$#" -gt 0 ]; do
    case "$1" in
        --gpu) gpu=1 ;;
        --x11) x11=1 ;;
        --host-net) host_net=1 ;;
        --rebuild) rebuild=1 ;;
        --) shift; break ;;
        *) break ;;
    esac
    shift
done

# A root host user maps to the image's default ids rather than to a second root.
uid="$(id -u)"
gid="$(id -g)"
if [ "$uid" = 0 ]; then
    uid=1000
    gid=1000
fi
# shellcheck disable=SC2206 # word splitting of the user's extra build arguments is intended
extra_build_args=(${UNBOUND_DOCKER_BUILD_ARGS:-})
build_args=(--build-arg "UID=$uid" --build-arg "GID=$gid" "${extra_build_args[@]}")
if [ "${#extra_build_args[@]}" -eq 0 ]; then
    tag="$(sha256sum "$dockerfile" | cut -c1-12)-$uid-$gid"
else
    tag="$( (cat "$dockerfile"; printf '%s\n' "${extra_build_args[@]}") | sha256sum | cut -c1-12)-$uid-$gid"
fi
image="unbound-dev:$tag"

if [ "$rebuild" = 1 ] || ! docker image inspect "$image" >/dev/null 2>&1; then
    docker build "${build_args[@]}" -t "$image" -f "$dockerfile" "$root/tools/docker"
fi

cache="${UNBOUND_BAZEL_CACHE:-unbound-bazel-cache}"
args=(--rm --init -v "$root:$root" -w "$root" -v "$cache:/home/dev/.cache/bazel")
if [ -t 0 ] && [ -t 1 ]; then
    args+=(-it)
fi
if [ "$gpu" = 1 ]; then
    args+=(--device /dev/dri)
    for dev in /dev/dri/render*; do
        [ -e "$dev" ] && args+=(--group-add "$(stat -c %g "$dev")")
    done
fi
if [ "$x11" = 1 ]; then
    args+=(-e "DISPLAY=${DISPLAY:?--x11 needs DISPLAY set on the host}" -v /tmp/.X11-unix:/tmp/.X11-unix:ro)
    if [ -n "${XAUTHORITY:-}" ] && [ -f "$XAUTHORITY" ]; then
        args+=(-e XAUTHORITY=/tmp/.Xauthority -v "$XAUTHORITY:/tmp/.Xauthority:ro")
    fi
    if [ -e /dev/snd ]; then
        args+=(--device /dev/snd --group-add "$(stat -c %g /dev/snd/timer 2>/dev/null || echo audio)")
    fi
fi
if [ "$host_net" = 1 ]; then
    args+=(--network host)
fi
# Claude Code's login and settings, so the agent loop runs in the container as the host user.
if [ -d "$HOME/.claude" ]; then
    args+=(-v "$HOME/.claude:/home/dev/.claude")
    [ -f "$HOME/.claude.json" ] && args+=(-v "$HOME/.claude.json:/home/dev/.claude.json")
fi
# shellcheck disable=SC2206 # word splitting of the user's extra arguments is intended
args+=(${UNBOUND_DOCKER_ARGS:-})

if [ "$#" -eq 0 ]; then
    set -- bash
fi
exec docker run "${args[@]}" "$image" "$@"
