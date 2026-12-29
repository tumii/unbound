#!/usr/bin/env bash
# The exit-1 start-up paths of the real binary and the [load] lines of 2D local play.
set -euo pipefail

play="$(realpath "$1")"
here="$(dirname "$(realpath "${BASH_SOURCE[0]}")")"
# shellcheck source=two_process_lib.sh
source "$here/two_process_lib.sh"
tp_init "$play"

root="$TEST_TMPDIR/errors"
hint='and check `map_path` in the config\.$'

d="$root/serve_bad_map"
tp_cfg "$d/cfg" server "map_path = maps/no_such_map.map.ubd" "upnp = false"
tp_run serve_bad_map "$d" 30 --serve --port "$(tp_free_port)" --config-dir "$d/cfg"
tp_exit_is serve_bad_map 1
tp_expect serve_bad_map "^Failed to load map 'maps/no_such_map\.map\.ubd': "
tp_expect serve_bad_map "$hint"
tp_expect_none serve_bad_map "^\[serve\] '"

d="$root/local_bad_map"
tp_client_cfg "$d/cfg"
tp_cfg "$d/cfg" server "map_path = maps/no_such_map.map.ubd" "upnp = false"
tp_run local_bad_map "$d" 30 --play --config-dir "$d/cfg" --profile-out "$d/prof" --profile-seconds 5
tp_exit_is local_bad_map 1
tp_expect local_bad_map "^Failed to load map 'maps/no_such_map\.map\.ubd': "
tp_expect local_bad_map "$hint"

d="$root/serve_refused_mode"
tp_cfg "$d/cfg" server "game_mode = slice_wars" "map_path = ubd_drop" "upnp = false"
tp_run serve_refused_mode "$d" 30 --serve --port "$(tp_free_port)" --config-dir "$d/cfg"
tp_exit_is serve_refused_mode 1
tp_expect serve_refused_mode '^slice_wars needs a slice-wars map: '
tp_expect_none serve_refused_mode "^\[serve\] '"

d="$root/host_refused_mode"
tp_client_cfg "$d/cfg"
tp_cfg "$d/cfg" server "game_mode = slice_wars" "map_path = ubd_drop" "upnp = false"
tp_run host_refused_mode "$d" 30 --host --port "$(tp_free_port)" --config-dir "$d/cfg" \
  --profile-out "$d/prof" --profile-seconds 5
tp_exit_is host_refused_mode 1
tp_expect host_refused_mode '^slice_wars needs a slice-wars map: '

d="$root/replay_missing"
tp_client_cfg "$d/cfg"
tp_run replay_missing "$d" 30 --replay "$d/missing.replay.ubd" --config-dir "$d/cfg"
tp_exit_is replay_missing 1
tp_expect replay_missing "^replay: $d/missing\.replay\.ubd: "

# ISSUE 26-12-25-00 A local game can hang while it quits
d="$root/local_load_lines"
tp_client_cfg "$d/cfg"
tp_cfg "$d/cfg" server "map_path = ubd_drop" "game_mode = duel" "upnp = false"
tp_run local_load_lines "$d" 30 --play --config-dir "$d/cfg" --profile-out "$d/prof" --profile-seconds 5
tp_exit_is local_load_lines 0
tp_expect_load_lines local_load_lines ubd_drop
