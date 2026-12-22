#!/usr/bin/env bash
# Copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

# Shared 16-agent layout of the canned bench scenarios, sourced by tools/bench/scenarios/*.sh.
# Index k = 0..7 is team 1 at x = -35000 + 10000 k mm, y = -Y, facing +y (yaw 90); index
# k = 8..15 is team 2 at x = -35000 + 10000 (k - 8) mm, y = +Y, facing -y (yaw 270). Agent 0 is
# the ego (light). Suits: k mod 8 in {6, 7} heavy, else light for even k, medium for odd k.
# Every function appends to the global arrays `bench_args` (scene flags) and `bench_do` (the
# --do elements); `run_scenario` runs the bench with them.

bench_suit() {
    local k=$1 m=$(($1 % 8))
    if ((m == 6 || m == 7)); then
        echo heavy
    elif ((k % 2 == 0)); then
        echo light
    else
        echo medium
    fi
}

bench_x() {
    echo $((-35000 + 10000 * ($1 % 8)))
}

# layout <Y> [<k>=<weapons>...]: the 16 agents, with per-agent `weapons=` overrides (`;`-separated).
# With `bench_arm` set (an --arm-item value) every agent carries that arm item.
layout() {
    local y=$1
    shift
    declare -A weapons=()
    local entry
    for entry in "$@"; do weapons[${entry%%=*}]=${entry#*=}; done
    bench_args+=(--suit light --ego-team 1 --spawn-xy "$(bench_x 0),-${y}")
    if [[ -n "${weapons[0]:-}" ]]; then bench_args+=(--weapons "${weapons[0]//;/,}"); fi
    if [[ -n "${bench_arm:-}" ]]; then bench_args+=(--arm-item "$bench_arm"); fi
    bench_do+=("0:look:90,0@0")
    local k team yy yaw spec
    for k in $(seq 1 15); do
        if ((k < 8)); then team=1 yy=-$y yaw=90; else team=2 yy=$y yaw=270; fi
        spec="suit=$(bench_suit "$k"),x=$(bench_x "$k"),y=${yy},team=${team},yaw=${yaw}"
        if [[ -n "${weapons[$k]:-}" ]]; then spec+=",weapons=${weapons[$k]}"; fi
        if [[ -n "${bench_arm:-}" ]]; then spec+=",arm=${bench_arm}"; fi
        bench_args+=(--agent "$spec")
    done
}

# switch_all <slot> <k>...: `<k>:switch:<slot>@0` for each k.
switch_all() {
    local slot=$1 k
    shift
    for k in "$@"; do bench_do+=("${k}:switch:${slot}@0"); done
}

# strafe_all: every agent strafes in 2500 ms segments alternating l and r from 0 to UNTIL_MS.
strafe_all() {
    local k at len dir
    for k in $(seq 0 15); do
        at=0 dir=l
        while ((at < UNTIL_MS)); do
            len=$((UNTIL_MS - at < 2500 ? UNTIL_MS - at : 2500))
            bench_do+=("${k}:move:${dir}:${len}@${at}")
            at=$((at + 2500))
            if [[ $dir == l ]]; then dir=r; else dir=l; fi
        done
    done
}

# opposite <k>: the agent across the field (k +- 8).
opposite() {
    if (($1 < 8)); then echo $(($1 + 8)); else echo $(($1 - 8)); fi
}

# lasers: the laser scenario's actions on top of the layout and the strafing.
lasers() {
    local k
    bench_args+=(--laser)
    for k in 1 2 3 9 10 11; do
        bench_do+=("${k}:aim_at:$(opposite "$k")@0" "${k}:laser:${UNTIL_MS}@0")
    done
    for k in 6 7 14 15; do
        bench_do+=("${k}:switch:4@0" "${k}:aim_at:$(opposite "$k")@0")
    done
}

# ropes: the rope scenario's actions on top of `layout 18500` with bench_arm=grapple. Agents with
# k mod 4 = 3 cast over the channel every 3000 ms (the hook flies its full range and retracts); the
# others hook the far side of the channel, step back until the rope bends over the near lip, then
# strafe with a step back between the turns.
ropes() {
    local k yaw at i len
    local dirs=(l b r b)
    for k in $(seq 0 15); do
        yaw=90
        if ((k >= 8)); then yaw=270; fi
        if ((k % 4 == 3)); then
            bench_do+=("${k}:look:${yaw},10@0")
            for at in $(seq $((100 + k / 4 * 750)) 3000 $((UNTIL_MS - 700))); do
                bench_do+=("${k}:throw_hold:600@${at}")
            done
            continue
        fi
        bench_do+=("${k}:look:${yaw},-30@0" "${k}:throw_hold:600@100" "${k}:move:b:1500@1200")
        at=2700 i=0
        while ((at < UNTIL_MS)); do
            len=$((UNTIL_MS - at < 600 ? UNTIL_MS - at : 600))
            bench_do+=("${k}:move:${dirs[i % 4]}:${len}@${at}")
            at=$((at + 600)) i=$((i + 1))
        done
    done
}

# run_scenario <name> <out_dir> [extra scene flags...]; `bench_flags` (may be unset) go before --scene.
run_scenario() {
    local name=$1 out=$2
    shift 2
    local joined
    if [[ -z "${bench_flags+x}" ]]; then bench_flags=(); fi
    joined=$(IFS=,; echo "${bench_do[*]}")
    # BENCH_WRAP is a command prefix and is word-split on purpose.
    # shellcheck disable=SC2086
    ${BENCH_WRAP:-} bazel-bin/tools/bench/bench --out "$out" --label "$name" \
        "${bench_flags[@]}" --scene --map "$MAP" --until "$UNTIL_MS" "${bench_args[@]}" --do "$joined" "$@"
}
