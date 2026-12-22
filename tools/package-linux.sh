#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Builds the Linux playtest tarballs (client and dedicated server) in the dev image
# (tools/docker/Dockerfile), so their glibc and libstdc++ floor is that image's and not the
# host's, copies them to dist-out/, then unpacks them in the stock image the dev image is built
# from (no dev packages) and fails if the client, its map_compile or the server has an unresolved
# library, or if the packaged SDL lacks the Wayland, PipeWire, PulseAudio, ALSA or X11 backend.
#
#   tools/package-linux.sh   # -> dist-out/unbound-linux-x64.tar.gz
#                            #    dist-out/unbound-server-linux-x64.tar.gz
#                            #    dist-out/unbound-classic-{t1,t2,ta}.zip
#                            #    dist-out/unbound-maps-raw-{ubd,t1,t2,ta}.zip
#
#   tools/package-linux.sh --config=playtest   # the same, built with a .bazelrc config
#
# Needs docker. Bazel's convenience symlinks in the checkout are left alone, so the host's
# bazel-bin and ./play keep pointing at the host build.
set -euo pipefail
config=""
case "${1:-}" in
    --config=?*) config="$1" ;;
    "") ;;
    *) echo "usage: $0 [--config=NAME]" >&2; exit 2 ;;
esac
root="$(cd "$(dirname "$0")/.." && pwd)"
tars=(unbound-linux-x64.tar.gz unbound-server-linux-x64.tar.gz)
zips=(unbound-classic-t1.zip unbound-classic-t2.zip unbound-classic-ta.zip
    unbound-maps-raw-ubd.zip unbound-maps-raw-t1.zip unbound-maps-raw-t2.zip unbound-maps-raw-ta.zip)
names=("${tars[@]}" "${zips[@]}")
stock_image="$(sed -n 's/^FROM //p' "$root/tools/docker/Dockerfile" | head -n 1)"

"$root/tools/docker/run.sh" bash -euo pipefail -c '
    flags=(--experimental_convenience_symlinks=ignore)
    if [ -n "$1" ]; then flags+=("$1"); fi
    shift
    bazel build "${flags[@]}" //dist:unbound_linux_tar //dist:unbound_server_linux_tar //dist:classic_t1_zip //dist:classic_t2_zip //dist:classic_ta_zip //dist:raw_ubd_zip //dist:raw_t1_zip //dist:raw_t2_zip //dist:raw_ta_zip
    bin="$(bazel info "${flags[@]}" bazel-bin)"
    mkdir -p dist-out
    for name in "$@"; do cp -f "$bin/dist/$name" dist-out/; done
    sdl="$(bazel info "${flags[@]}" execution_root)/$(bazel cquery "${flags[@]}" --output=files //third_party/sdl3:runtime_so)"
    for lib in libwayland-client.so.0 libpipewire-0.3.so.0 libpulse.so.0 libasound.so.2 libX11.so.6; do
        if strings -a "$sdl" | grep -cx "$lib" >/dev/null; then
            echo "SDL backend: $lib"
        else
            echo "FAIL: libSDL3.so.0 was built without $lib (missing -dev headers in the image?)" >&2
            exit 1
        fi
    done
    for exe in src/unbound/app/main src/unbound/app/server_main src/unbound/world/map_compile; do
        printf "glibc floor (%s): %s\n" "${exe##*/}" "$(objdump -T "$bin/$exe" | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -n 1)"
    done
' package "$config" "${names[@]}"

docker run --rm -v "$root/dist-out:/pkg:ro" "$stock_image" bash -euo pipefail -c '
    cd /tmp
    for name in "$@"; do tar -xzf "/pkg/$name"; done
    for exe in unbound/unbound unbound/map_compile unbound-server/unbound-server; do
        test -x "$exe"
        ldd "$exe" | tee ldd.txt
        if grep -q "not found" ldd.txt; then echo "FAIL: unresolved library in $exe" >&2; exit 1; fi
    done
' verify "${tars[@]}"
for name in "${names[@]}"; do echo "OK: $root/dist-out/$name"; done
