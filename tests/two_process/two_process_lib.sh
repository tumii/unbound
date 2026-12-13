# Shared helpers for the two-process tests: they run the real client binary (`//src/unbound/app:main`)
# as server and as 2D clients on SDL's offscreen video driver, with no display, no GPU and no
# sound device. Sourced, never executed. Every function that fails a check calls tp_fail.

declare -A TP_PID=()
declare -A TP_LOG=()
declare -A TP_STATUS=()
TP_LOG_ORDER=()
TP_PLAY=""
TP_PORT=""

# tp_fail <text>: prints <text> and the last 40 lines of every log started so far to stderr, exit 1.
tp_fail() {
  echo "FAIL: $*" >&2
  local name
  for name in "${TP_LOG_ORDER[@]}"; do
    echo "---- last 40 lines of ${TP_LOG[$name]} ----" >&2
    tail -n 40 "${TP_LOG[$name]}" >&2 || true
  done
  exit 1
}

# tp_init <play binary>: sets TP_PLAY to the binary's absolute path, exports SDL_VIDEO_DRIVER=offscreen
#   and SDL_AUDIO_DRIVER=dummy, unsets DISPLAY and WAYLAND_DISPLAY.
# Pre: the binary exists and is executable; otherwise tp_fail "no play binary at <path>".
tp_init() {
  local path="$1"
  if [[ ! -x "$path" ]]; then
    tp_fail "no play binary at $path"
  fi
  TP_PLAY="$(realpath "$path")"
  export SDL_VIDEO_DRIVER=offscreen
  export SDL_AUDIO_DRIVER=dummy
  unset DISPLAY WAYLAND_DISPLAY
}

# tp_free_port: prints a UDP port on 127.0.0.1 that was free a moment ago (python3, bind to port 0).
tp_free_port() {
  python3 -c '
import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.bind(("127.0.0.1", 0))
print(s.getsockname()[1])
s.close()
'
}

# tp_cfg <dir> <domain> <line>...: appends each line to <dir>/default.<domain>.cfg, creating <dir>.
tp_cfg() {
  local dir="$1" domain="$2"
  shift 2
  mkdir -p "$dir"
  local line
  for line in "$@"; do
    echo "$line" >> "$dir/default.$domain.cfg"
  done
}

# tp_client_cfg <dir>: tp_cfg for a 2D client. Graphics: `render_mode = 2d`, `window_mode = windowed`,
#   `window_width = 1280`, `window_height = 720`. Player: `tutorial_completed = true`.
tp_client_cfg() {
  local dir="$1"
  tp_cfg "$dir" graphics "render_mode = 2d" "window_mode = windowed" "window_width = 1280" \
    "window_height = 720"
  tp_cfg "$dir" player "tutorial_completed = true"
}

# tp_start <name> <cwd> <timeout_s> <play args...>: starts `timeout <timeout_s> TP_PLAY <args...>` in the
#   background with cwd <cwd>, stdout and stderr to <cwd>/<name>.log; remembers its pid and log by name.
#   The binary runs under `stdbuf -oL -eL`, so its lines reach the log as they are printed instead of
#   at exit; the polling helpers depend on that.
tp_start() {
  local name="$1" cwd="$2" timeout_s="$3"
  shift 3
  mkdir -p "$cwd"
  local log="$cwd/$name.log"
  if [[ -z "${TP_LOG[$name]:-}" ]]; then
    TP_LOG_ORDER+=("$name")
  fi
  TP_LOG[$name]="$log"
  unset "TP_STATUS[$name]"
  (cd "$cwd" && exec timeout "$timeout_s" stdbuf -oL -eL "$TP_PLAY" "$@") > "$log" 2>&1 &
  TP_PID[$name]=$!
}

# tp_wait_line <name> <ere> <timeout_s>: returns 0 as soon as a line of <name>'s log matches <ere>
#   (grep -E); tp_fail when the process exits first or <timeout_s> passes (polls every 100 ms).
tp_wait_line() {
  local name="$1" ere="$2" timeout_s="$3"
  local ticks=$((timeout_s * 10)) i
  for ((i = 0; i < ticks; ++i)); do
    if grep -qE -- "$ere" "${TP_LOG[$name]}"; then
      return 0
    fi
    if ! kill -0 "${TP_PID[$name]}" 2> /dev/null; then
      if grep -qE -- "$ere" "${TP_LOG[$name]}"; then
        return 0
      fi
      tp_fail "$name exited before a line matching '$ere'"
    fi
    sleep 0.1
  done
  tp_fail "$name printed no line matching '$ere' within ${timeout_s} s"
}

# tp_finish <name>: waits for <name> and stores its exit status; prints nothing.
tp_finish() {
  local name="$1" rc=0
  wait "${TP_PID[$name]}" || rc=$?
  TP_STATUS[$name]=$rc
}

# tp_exit_is <name> <code>: tp_fail unless <name>'s stored exit status equals <code>.
tp_exit_is() {
  local name="$1" code="$2"
  if [[ "${TP_STATUS[$name]:-unset}" != "$code" ]]; then
    tp_fail "$name exit status is ${TP_STATUS[$name]:-unset}, expected $code"
  fi
}

# tp_start_server <name> <cwd> <cfg dir> <profile dir> <profile_s>: picks a port with tp_free_port and
#   runs tp_start <name> <cwd> <profile_s + 30> --serve --port <p> --config-dir <cfg dir>
#   --profile-out <profile dir> --profile-seconds <profile_s>. Then waits (20 s) for `^\[serve\] '`.
#   When the process exits before that line, retries with a new port, at most 3 starts, then tp_fail.
#   Sets TP_PORT.
tp_start_server() {
  local name="$1" cwd="$2" cfg="$3" prof="$4" profile_s="$5"
  local attempt i
  for attempt in 1 2 3; do
    TP_PORT="$(tp_free_port)"
    tp_start "$name" "$cwd" "$((profile_s + 30))" --serve --port "$TP_PORT" --config-dir "$cfg" \
      --profile-out "$prof" --profile-seconds "$profile_s"
    for ((i = 0; i < 200; ++i)); do
      if grep -qE '^\[serve\] '"'" "${TP_LOG[$name]}"; then
        return 0
      fi
      if ! kill -0 "${TP_PID[$name]}" 2> /dev/null; then
        break
      fi
      sleep 0.1
    done
    if kill -0 "${TP_PID[$name]}" 2> /dev/null; then
      tp_fail "$name printed no '[serve] ' line within 20 s"
    fi
    tp_finish "$name"
  done
  tp_fail "$name did not start after 3 attempts"
}

# tp_run <name> <cwd> <timeout_s> <play args...>: tp_start then tp_finish (a foreground run).
tp_run() {
  tp_start "$@"
  tp_finish "$1"
}

# tp_expect <name> <ere>: tp_fail unless some line of <name>'s log matches <ere>.
tp_expect() {
  if ! grep -qE -- "$2" "${TP_LOG[$1]}"; then
    tp_fail "$1: no line matches '$2'"
  fi
}

# tp_expect_none <name> <ere>: tp_fail if any line matches.
tp_expect_none() {
  if grep -qE -- "$2" "${TP_LOG[$1]}"; then
    tp_fail "$1: a line matches '$2'"
  fi
}

# tp_expect_after <name> <ere_a> <ere_b>: tp_fail unless a line matching <ere_b> comes directly after
#   the first line matching <ere_a>.
tp_expect_after() {
  local name="$1" ere_a="$2" ere_b="$3" next
  next="$(grep -E -A1 -m1 -- "$ere_a" "${TP_LOG[$name]}" | sed -n 2p || true)"
  if ! grep -qE -- "$ere_b" <<< "$next"; then
    tp_fail "$name: the line after the first '$ere_a' does not match '$ere_b'"
  fi
}

# tp_expect_load_lines <name> <stem>: tp_fail unless the log's lines that start with `[load] <stem>: `
#   are, in this order: `read map <n> ms`, `overview <n> ms`, `overview and zones <n> ms`,
#   `total <n> ms` (<n> a whole number), and no other `[load] ` line exists.
tp_expect_load_lines() {
  local name="$1" stem="$2"
  local lines
  lines="$(grep -E '^\[load\] ' "${TP_LOG[$name]}" || true)"
  local expected=(
    "^\[load\] $stem: read map [0-9]+ ms\$"
    "^\[load\] $stem: overview [0-9]+ ms\$"
    "^\[load\] $stem: overview and zones [0-9]+ ms\$"
    "^\[load\] $stem: total [0-9]+ ms\$"
  )
  local got=()
  if [[ -n "$lines" ]]; then
    mapfile -t got <<< "$lines"
  fi
  if ((${#got[@]} != ${#expected[@]})); then
    tp_fail "$name: expected ${#expected[@]} [load] lines for $stem, found ${#got[@]}"
  fi
  local i
  for ((i = 0; i < ${#expected[@]}; ++i)); do
    if ! grep -qE -- "${expected[$i]}" <<< "${got[$i]}"; then
      tp_fail "$name: [load] line $((i + 1)) '${got[$i]}' does not match '${expected[$i]}'"
    fi
  done
}

# tp_expect_json_summary <dir>: tp_fail unless <dir>/trace.json exists and <dir>/summary.json parses
#   (python3 json) to an object whose `threads` is a non-empty list.
tp_expect_json_summary() {
  local dir="$1"
  if [[ ! -f "$dir/trace.json" ]]; then
    tp_fail "missing $dir/trace.json"
  fi
  if ! python3 -c '
import json, sys
d = json.load(open(sys.argv[1]))
assert isinstance(d, dict) and isinstance(d.get("threads"), list) and d["threads"]
' "$dir/summary.json" 2> /dev/null; then
    tp_fail "$dir/summary.json is not an object with a non-empty threads list"
  fi
}
