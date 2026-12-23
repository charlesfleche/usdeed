#!/usr/bin/env bash
# Start the app with tools/offscreen.sh.
#
#   testApp.sh start|ui|noDisplay|noEGL <command> [argument...]

mode=$1
shift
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
  "$offscreen" "$dir/image.png" "$@"
  ;;
ui)
  # The UI tests of the app: it exits by itself, with an error if one failed.
  USDEED_UI_TESTS=1 OFFSCREEN_WAIT=1 "$offscreen" "$dir/image.png" "$@"
  ;;
noDisplay)
  OFFSCREEN_NO_DISPLAY=1 expect_error "$@"
  ;;
noEGL)
  # No EGL driver for the app.
  __EGL_VENDOR_LIBRARY_FILENAMES=/dev/null expect_error "$@"
  ;;
*)
  echo "testApp.sh: unknown mode: $mode" >&2
  exit 1
  ;;
esac
