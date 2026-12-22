# The portable Linux dev environment: everything `bazel build //...`, tools/run_tests.sh, the
# merge-gate scripts, the pre-commit hook, the scene viewer and the Claude Code agent loop need,
# on top of a stock Ubuntu LTS. The checkout itself is bind-mounted, never copied in.
# Build and run it through tools/docker/run.sh (or .devcontainer/devcontainer.json).
FROM ubuntu:26.04

ARG BAZELISK_VERSION=v1.29.0
ARG BAZELISK_SHA256_AMD64=5a408715e932c0250d28bd84555f12edbf70117de42f9181691c736eacc4a992
ARG BAZELISK_SHA256_ARM64=e20e8b0f4f240091b7a55bf17b9398bd4f40ee70ae0208dff95dd4c445fb4010
ARG TARGETARCH=amd64
# The host user's ids, so files the container writes into the bind-mounted checkout stay theirs.
ARG UID=1000
ARG GID=1000
# Set to 0 to leave Claude Code out of the image.
ARG INSTALL_CLAUDE_CODE=1

ENV DEBIAN_FRONTEND=noninteractive
SHELL ["/bin/bash", "-o", "pipefail", "-c"]

# clang-21 is the reference compiler and this release's default clang; clang-format and
# clang-tidy must be the same major version so the pre-commit hook formats identically everywhere.
# The X11, Wayland, ALSA, PulseAudio and PipeWire headers are what SDL3's CMake configure needs (its backends are dlopen'd, so
# nothing links them). Mesa's Vulkan drivers include lavapipe, the CPU fallback the scene viewer
# renders on when no GPU is passed in. glslc is for tools/shaders/recompile.sh.
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential ca-certificates curl git glslc less openssh-client python3 unzip zip \
        clang-21 lld-21 clang-format-21 clang-tidy-21 \
        libasound2-dev libx11-dev libxcursor-dev libxext-dev libxfixes-dev libxi-dev \
        libxrandr-dev libxss-dev libxtst-dev \
        libwayland-dev libegl-dev libxkbcommon-dev libdecor-0-dev libpulse-dev libpipewire-0.3-dev \
        libvulkan1 mesa-vulkan-drivers vulkan-tools xvfb xauth \
        bubblewrap ripgrep socat \
    && rm -rf /var/lib/apt/lists/*

# .bazelrc names the Arch Linux path of clang-21; the link makes it valid here, so the image needs
# no .bazelrc.local (which would be shared with the host through the bind mount).
RUN mkdir -p /usr/lib/llvm21/bin \
    && ln -s /usr/bin/clang-21 /usr/lib/llvm21/bin/clang-21 \
    && ln -s /usr/bin/clang-format-21 /usr/local/bin/clang-format \
    && ln -s /usr/bin/clang-tidy-21 /usr/local/bin/clang-tidy

# Bazelisk as `bazel`; it runs the version pinned in .bazelversion.
RUN case "$TARGETARCH" in \
        amd64) sha="$BAZELISK_SHA256_AMD64" ;; \
        arm64) sha="$BAZELISK_SHA256_ARM64" ;; \
        *) echo "unsupported architecture $TARGETARCH" >&2; exit 1 ;; \
    esac \
    && curl -fsSL -o /usr/local/bin/bazel \
        "https://github.com/bazelbuild/bazelisk/releases/download/${BAZELISK_VERSION}/bazelisk-linux-${TARGETARCH}" \
    && echo "$sha  /usr/local/bin/bazel" | sha256sum -c - \
    && chmod +x /usr/local/bin/bazel

# The stock image's `ubuntu` user holds uid 1000; replace it with `dev` at the host's ids.
RUN userdel -r ubuntu 2>/dev/null || true \
    && (getent group "$GID" >/dev/null || groupadd -g "$GID" dev) \
    && useradd -m -s /bin/bash -u "$UID" -g "$GID" dev \
    && mkdir -p /home/dev/.cache/bazel \
    && chown -R "$UID:$GID" /home/dev/.cache

# SDL tries X11 first (a forwarded display) and falls back to its offscreen driver, so the hidden
# window the scene viewer and --model-shot open needs no display at all.
ENV SDL_VIDEO_DRIVER=x11,offscreen

USER dev
WORKDIR /home/dev

RUN if [ "$INSTALL_CLAUDE_CODE" = 1 ]; then curl -fsSL https://claude.ai/install.sh | bash; fi
ENV PATH=/home/dev/.local/bin:$PATH
