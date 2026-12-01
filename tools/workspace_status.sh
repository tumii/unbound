#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Bazel workspace status: the commit the build is made from.
commit="$(git rev-parse HEAD 2>/dev/null)" || commit=""
echo "STABLE_GIT_COMMIT ${commit:-unknown}"
