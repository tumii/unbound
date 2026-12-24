#!/usr/bin/env bash
# A server with max_players = 1 and max_spectators = 0: the first 2D client connects, the second is
# refused as full.
set -euo pipefail

play="$(realpath "$1")"
here="$(dirname "$(realpath "${BASH_SOURCE[0]}")")"
# shellcheck source=two_process_lib.sh
source "$here/two_process_lib.sh"
tp_init "$play"

case_dir="$TEST_TMPDIR/full"
mkdir -p "$case_dir"
tp_cfg "$case_dir/server_cfg" server "max_players = 1" "max_spectators = 0" "upnp = false" \
  "map_path = ubd_drop" "game_mode = duel"
tp_client_cfg "$case_dir/client_cfg"
tp_cfg "$case_dir/client_cfg" server "map_path = ubd_drop"

tp_start_server server "$case_dir" "$case_dir/server_cfg" "$case_dir/server_prof" 22
port="$TP_PORT"
tp_start c1 "$case_dir" 60 --connect 127.0.0.1 --port "$port" --config-dir "$case_dir/client_cfg" \
  --profile-out "$case_dir/c1_prof" --profile-seconds 12
tp_wait_line c1 '^\[net\] connected -- choose a spawn$' 20
tp_start c2 "$case_dir" 60 --connect 127.0.0.1 --port "$port" --config-dir "$case_dir/client_cfg" \
  --profile-out "$case_dir/c2_prof" --profile-seconds 4
tp_finish c2
tp_finish c1
tp_finish server

tp_exit_is server 0
tp_expect server ", max 1 players, "
tp_exit_is c1 0
tp_expect c1 'connected -- choose a spawn'
tp_expect_none c1 'refused the join'
tp_exit_is c2 0
tp_expect c2 "^\[net\] 127\.0\.0\.1:$port refused the join -- the server is full\$"
tp_expect_none c2 'connected -- choose a spawn'
