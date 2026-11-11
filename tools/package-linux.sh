#!/usr/bin/env bash
# Builds the Linux playtest tarball in the dev image (tools/docker/Dockerfile), so its glibc and
# libstdc++ floor is that image's and not the host's, copies it to dist-out/, then unpacks it in
# the stock image the dev image is built from (no dev packages) and fails if the client has an
# unresolved library.
#
#   tools/package-linux.sh        # -> dist-out/unbound-linux-x64.tar.gz
#
# Needs docker. Bazel's convenience symlinks in the checkout are left alone, so the host's
# bazel-bin and ./play keep pointing at the host build.
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
name=unbound-linux-x64.tar.gz
stock_image="$(sed -n 's/^FROM //p' "$root/tools/docker/Dockerfile" | head -n 1)"

"$root/tools/docker/run.sh" bash -euo pipefail -c '
    symlinks=--experimental_convenience_symlinks=ignore
    bazel build "$symlinks" //dist:unbound_linux_tar
    bin="$(bazel info "$symlinks" bazel-bin)"
    mkdir -p dist-out
    cp -f "$bin/dist/'"$name"'" dist-out/
    printf "glibc floor: %s\n" "$(objdump -T "$bin/src/unbound/app/main" | grep -o "GLIBC_[0-9.]*" | sort -uV | tail -n 1)"
'

docker run --rm -v "$root/dist-out:/pkg:ro" "$stock_image" bash -euo pipefail -c '
    cd /tmp
    tar -xzf /pkg/'"$name"'
    test -x unbound/unbound
    ldd unbound/unbound | tee ldd.txt
    if grep -q "not found" ldd.txt; then echo "FAIL: unresolved library" >&2; exit 1; fi
'
echo "OK: $root/dist-out/$name"
