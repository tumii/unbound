#!/usr/bin/env bash
# One --serve process and one 2D client on the offscreen driver: the server's start-up lines, the
# profile self-stop, both replay files and the client's load and connect lines.
set -euo pipefail

play="$(realpath "$1")"
here="$(dirname "$(realpath "${BASH_SOURCE[0]}")")"
# shellcheck source=two_process_lib.sh
source "$here/two_process_lib.sh"
tp_init "$play"

case_dir="$TEST_TMPDIR/join"
mkdir -p "$case_dir"
tp_cfg "$case_dir/server_cfg" server "server_name = two process smoke" "map_path = ubd_drop" \
  "game_mode = duel" \
  "max_players = 5" "record_replays = true" "replay_fidelity = low" "upnp = false"
tp_client_cfg "$case_dir/client_cfg"
tp_cfg "$case_dir/client_cfg" server "map_path = ubd_drop"
tp_cfg "$case_dir/client_cfg" recording "client_record_replays = true" "client_replay_fidelity = low"

tp_start_server server "$case_dir" "$case_dir/server_cfg" "$case_dir/server_prof" 20
port="$TP_PORT"
tp_start client "$case_dir" 60 --connect 127.0.0.1 --port "$port" --config-dir "$case_dir/client_cfg" \
  --profile-out "$case_dir/client_prof" --profile-seconds 8
tp_finish client
tp_finish server

tp_exit_is server 0
tp_expect_after server "^\[net\] hosting version [^ ]+ on udp/$port; " \
  '^\[net\] socket buffers: send [0-9]+ B, receive [0-9]+ B'
tp_expect server "^\[serve\] 'two process smoke' on udp/$port -- map maps/ubd_drop\.map\.ubd, max 5 players, "
tp_expect server '^\[net\] first datagram from 127\.0\.0\.1:[0-9]+$'
tp_expect server '^\[host\] peer [0-9]+ left$'
tp_expect_after server '^\[serve\] --profile-seconds reached$' '^\[serve\] stopping$'
tp_expect_json_summary "$case_dir/server_prof"

shopt -s nullglob
server_replays=("$case_dir"/replays/*-ubd_drop-server-low.replay.ubd)
client_replays=("$case_dir"/replays/*-ubd_drop-client-low.replay.ubd)
shopt -u nullglob
for kind in server client; do
  declare -n files="${kind}_replays"
  if ((${#files[@]} != 1)); then
    tp_fail "expected exactly one $kind replay, found ${#files[@]}"
  fi
  base="$(basename "${files[0]}")"
  if ! [[ "$base" =~ ^[0-9]{8}-[0-9]{6}-ubd_drop-$kind-low\.replay\.ubd$ ]]; then
    tp_fail "replay name '$base' does not match the $kind pattern"
  fi
  if [[ ! -s "${files[0]}" ]]; then
    tp_fail "$kind replay ${files[0]} is empty"
  fi
  unset -n files
done

tp_exit_is client 0
tp_expect_load_lines client ubd_drop
tp_expect client "^\[net\] connecting to udp/127\.0\.0\.1:$port \.\.\.\$"
tp_expect client '^\[net\] connected -- choose a spawn$'
connecting_line="$(grep -nE "^\[net\] connecting to udp/127\.0\.0\.1:$port " "$case_dir/client.log" | head -n 1 | cut -d: -f1)"
connected_line="$(grep -nE '^\[net\] connected -- choose a spawn$' "$case_dir/client.log" | head -n 1 | cut -d: -f1)"
if ((connected_line < connecting_line)); then
  tp_fail "client: 'connected' is printed before 'connecting'"
fi
tp_expect_none client 'refused the join'
tp_expect_json_summary "$case_dir/client_prof"
