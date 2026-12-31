#!/usr/bin/env bash
# Start the app with tools/offscreen.sh.
#
#   testApp.sh start|ui|noDisplay|noEGL|iniHome|iniNone <command> [argument...]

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
  USDEED_UI_TESTS=1 OFFSCREEN_WAIT=1 "$offscreen" "$dir/image.png" "$@"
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
