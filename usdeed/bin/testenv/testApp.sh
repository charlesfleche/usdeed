#!/usr/bin/env bash
# Start the app with tools/offscreen.sh.
#
#   testApp.sh start|ui|noDisplay|noEGL|iniHome|iniNone|signal|signalTwice|signalHidden
#     <command> [argument...]
#
# The script also runs itself inside offscreen.sh, to send signals to the app:
#   testApp.sh send <signal> <command> [argument...]
#   testApp.sh sendTwice <signal> <fifo> <command> [argument...]
#   testApp.sh sendHidden <signal> <command> [argument...]

mode=$1
shift

# Starts the app.
start_app() {
  # pdeathsig: the app stops if offscreen.sh stops this script.
  setpriv --pdeathsig KILL "$@" &
  pid=$!
}

# Waits for the window of the app: then it handles the signals.
wait_window() {
  until swaymsg '[title="usdeed"] focus' >/dev/null 2>&1; do
    kill -0 "$pid" 2>/dev/null || { echo "no window of the app" >&2; exit 1; }
    sleep 0.1
  done
}

case $mode in
send)
  signal=$1
  shift
  start_app "$@"
  wait_window
  kill -s "$signal" "$pid"
  wait "$pid"
  exit
  ;;
sendHidden)
  signal=$1
  shift
  start_app "$@"
  wait_window
  # On a workspace that is not shown, the app blocks when it swaps its buffers.
  swaymsg '[title="usdeed"] move container to workspace hidden' >/dev/null ||
    exit 1
  sleep 1
  kill -s "$signal" "$pid"
  wait "$pid"
  exit
  ;;
sendTwice)
  signal=$1 fifo=$2
  shift 2
  start_app "$@"
  # The app reads imgui.ini at its first frame: give it an empty one.
  : >"$fifo"
  wait_window
  kill -s "$signal" "$pid"
  sleep 1
  kill -0 "$pid" 2>/dev/null ||
    { echo "the first signal stopped the stuck app" >&2; exit 1; }
  kill -s "$signal" "$pid"
  wait "$pid"
  exit
  ;;
esac

offscreen=$(dirname -- "$0")/../../../tools/offscreen.sh
dir=$(mktemp -d) || exit 1
trap 'rm -rf "$dir"' EXIT

# The app must stop with an error of its own, not crash.
expect_error() {
  "$offscreen" "$dir/image.png" "$@" 2>&1 | tee "$dir/log"
  local status=${PIPESTATUS[0]}
  [[ $status == 1 ]] || { echo "exit status $status, not 1" >&2; exit 1; }
  grep -q 'ui\.cpp' "$dir/log" || { echo "no error of the app" >&2; exit 1; }
}

case $mode in
start)
  # offscreen.sh succeeds only with an image that is not empty.
  # The app saves imgui.ini when it exits.
  "$offscreen" "$dir/image.png" env "XDG_CONFIG_HOME=$dir/config" "$@" || exit 1
  [[ -s $dir/config/usdeed/imgui.ini ]] ||
    { echo "no imgui.ini in XDG_CONFIG_HOME" >&2; exit 1; }
  ;;
iniHome)
  # A relative XDG_CONFIG_HOME does not count: the file goes in HOME.
  "$offscreen" "$dir/image.png" env XDG_CONFIG_HOME=relative "HOME=$dir/home" \
    "$@" || exit 1
  [[ -s $dir/home/.config/usdeed/imgui.ini ]] ||
    { echo "no imgui.ini in HOME/.config" >&2; exit 1; }
  ;;
iniNone)
  # No usable folder: the app saves no imgui.ini, also not in its current
  # folder. Libraries can write other files there.
  mkdir "$dir/cwd" || exit 1
  "$offscreen" "$dir/image.png" env -C "$dir/cwd" XDG_CONFIG_HOME=relative \
    HOME=relative "$@" || exit 1
  [[ -z $(find "$dir/cwd" -name imgui.ini) ]] ||
    { echo "imgui.ini in the current folder" >&2; exit 1; }
  ;;
ui)
  # The UI tests of the app: it exits by itself, with an error if one failed.
  # TF_DEBUG makes OpenUSD print each error, also one that a delegate gets, as
  # the one of the Diagnostic panel, or that a TfErrorMark holds.
  TF_DEBUG=TF_PRINT_ALL_POSTED_ERRORS_TO_STDERR USDEED_UI_TESTS=1 \
    OFFSCREEN_WAIT=1 "$offscreen" "$dir/image.png" "$@" 2>&1 | tee "$dir/log"
  status=${PIPESTATUS[0]}
  [[ $status == 0 ]] || exit "$status"
  # Also no error of OpenUSD: a coding or runtime error, or one with another
  # code, which has a source line, as a warning and a status have. A test that
  # causes an error on purpose adds its text here.
  if grep -E '(Coding|Runtime) Error( \(secondary thread\))?: |: in .* at line [0-9]+ of ' \
    "$dir/log" |
    grep -vE '^(Warning|Status)' |
    grep -vF -e 'An error of the UI tests' \
      -e 'ed::UiTestAction failed: the test fails' \
      -e 'the name must end with .usda' >"$dir/errors"; then
    echo "errors of OpenUSD in the UI tests:" >&2
    cat "$dir/errors" >&2
    exit 1
  fi
  ;;
signal)
  # Ctrl-C and SIGTERM quit the app as a closed window does: exit status 0, and
  # imgui.ini is saved.
  for signal in INT TERM; do
    OFFSCREEN_WAIT=1 "$offscreen" "$dir/image.png" \
      env "XDG_CONFIG_HOME=$dir/$signal" "$0" send "$signal" "$@" || exit 1
    [[ -s $dir/$signal/usdeed/imgui.ini ]] ||
      { echo "no imgui.ini after SIG$signal" >&2; exit 1; }
  done
  ;;
signalHidden)
  # One signal also ends an app that is blocked, and cannot quit by itself.
  OFFSCREEN_WAIT=1 "$offscreen" "$dir/image.png" \
    env "XDG_CONFIG_HOME=$dir/config" "$0" sendHidden TERM "$@"
  status=$?
  # 142: killed by SIGALRM. This relies on the driver: it blocks the swap of a
  # window that is not visible. With one that does not, the app quits with 0.
  [[ $status == 142 ]] || { echo "exit status $status, not 142" >&2; exit 1; }
  ;;
signalTwice)
  # A second signal kills an app that is stuck. Here it is stuck when it quits:
  # imgui.ini is a FIFO, and nobody reads what the app writes in it.
  mkdir -p "$dir/config/usdeed" && mkfifo "$dir/config/usdeed/imgui.ini" ||
    exit 1
  OFFSCREEN_WAIT=1 "$offscreen" "$dir/image.png" \
    env "XDG_CONFIG_HOME=$dir/config" "$0" sendTwice INT \
    "$dir/config/usdeed/imgui.ini" "$@"
  status=$?
  # 130: killed by SIGINT.
  [[ $status == 130 ]] || { echo "exit status $status, not 130" >&2; exit 1; }
  ;;
noDisplay)
  OFFSCREEN_NO_DISPLAY=1 expect_error "$@"
  ;;
noEGL)
  # No EGL driver for the app. Only for the app: sway can need the driver.
  expect_error env __EGL_VENDOR_LIBRARY_FILENAMES=/dev/null "$@"
  ;;
*)
  echo "testApp.sh: unknown mode: $mode" >&2
  exit 1
  ;;
esac
