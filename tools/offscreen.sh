#!/usr/bin/env bash
# Run the app in a private headless sway, save an image of its window, and close
# the window. Nothing opens on the desktop of the user.
#
#   tools/offscreen.sh <image.png> <command> [argument...]
#   tools/offscreen.sh image.png build/gcc/usdeed/bin/usdeed
#
# The command is the app, or a tool that runs it, such as valgrind. It starts in
# an empty folder, so give each path in its arguments as an absolute path. It
# also gets an empty XDG_CONFIG_HOME.
#
# The exit status is the one of the command, or 125 if this script fails.
#
# OFFSCREEN_TIMEOUT: seconds for the image and the exit of the app (default 30).
# OFFSCREEN_WAIT: if not empty, save no image and do not close the window: wait
# for the app to exit by itself.
# OFFSCREEN_NO_DISPLAY: if not empty, the command gets no display, and no image
# is saved.
#
# OFFSCREEN_SOFTWARE: if not empty, draw with the CPU also when there is a GPU.
#
# It draws with the first GPU that the user can open, or else with the CPU. The
# two do not give exactly the same pixels.
#
# It needs sway, swaymsg, grim, identify (ImageMagick), and setpriv.

fail() {
  echo "offscreen.sh: $*" >&2
  exit 125
}

(($# >= 2)) || fail "usage: offscreen.sh <image.png> <command> [argument...]"

image=$(realpath -m -- "$1") || fail "bad image path: $1"
shift
app=$1
shift
# A path, not a name in PATH: the command starts in another folder.
if [[ $app == */* ]]; then
  app=$(realpath -e -- "$app") || fail "no such command"
fi

# Nothing of the session of the user can reach sway or the app.
unset DISPLAY WAYLAND_DISPLAY WAYLAND_SOCKET SWAYSOCK I3SOCK DBUS_SESSION_BUS_ADDRESS

# In /tmp: the path of a Unix socket has a short limit.
dir=$(mktemp -d /tmp/offscreen.XXXXXX) || fail "cannot make a folder"
sway_pid=
app_pid=
closed=

# Stops only the processes that this script started.
cleanup() {
  local pid
  for pid in $app_pid $sway_pid; do
    kill "$pid" 2>/dev/null || continue
    for _ in {1..50}; do
      kill -0 "$pid" 2>/dev/null || break
      sleep 0.1
    done
    kill -KILL "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
  done
  rm -rf "$dir"
}
trap cleanup EXIT
trap 'exit 125' HUP INT TERM

# Without this, a Wayland client with no WAYLAND_DISPLAY opens "wayland-0" of
# the user.
export XDG_RUNTIME_DIR=$dir
# The app saves its layout there: never read or change the one of the user.
export XDG_CONFIG_HOME=$dir/config
mkdir "$dir/cwd" || fail "cannot make a folder"
deadline=$((SECONDS + ${OFFSCREEN_TIMEOUT:-30}))

wait_a_moment() {
  ((SECONDS < deadline)) || fail "timeout: $1"
  sleep 0.1
}

gpu=
if [[ -z $OFFSCREEN_SOFTWARE ]]; then
  for node in /dev/dri/renderD*; do
    if [[ -r $node && -w $node ]]; then
      gpu=$node
      break
    fi
  done
fi
if [[ -n $gpu ]]; then
  # sway must also use the GPU: its software renderer cannot read the images
  # that the app draws there.
  export WLR_RENDERER=gles2 WLR_RENDER_DRM_DEVICE=$gpu
else
  # Software OpenGL. It offers 4.5 at most, and the app asks for GLSL 4.60.
  export WLR_RENDERER=pixman LIBGL_ALWAYS_SOFTWARE=1 \
    MESA_GL_VERSION_OVERRIDE=4.6COMPAT MESA_GLSL_VERSION_OVERRIDE=460
fi
echo "offscreen.sh: OpenGL on ${gpu:-the CPU}" >&2

if [[ -z $OFFSCREEN_NO_DISPLAY ]]; then
  # No Xwayland, so no DISPLAY. No border: the window fills the whole output.
  cat >"$dir/sway.conf" <<'CONF'
xwayland disable
default_border none
output * resolution 1280x720
CONF
  export SWAYSOCK=$dir/sway.sock
  # pdeathsig: sway also stops if this script is killed with SIGKILL.
  WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 \
    setpriv --pdeathsig TERM sway -c "$dir/sway.conf" >"$dir/sway.log" 2>&1 &
  sway_pid=$!
  until swaymsg -t get_version >/dev/null 2>&1 && [[ -S $dir/wayland-1 ]]; do
    if ! kill -0 "$sway_pid" 2>/dev/null; then
      cat "$dir/sway.log" >&2
      fail "sway did not start"
    fi
    wait_a_moment "sway did not start"
  done
  export WAYLAND_DISPLAY=wayland-1
fi

(cd "$dir/cwd" && exec setpriv --pdeathsig TERM "$app" "$@") &
app_pid=$!

if [[ -z $OFFSCREEN_NO_DISPLAY && -z $OFFSCREEN_WAIT ]]; then
  # The image is ready when it has the text of the panels (many colors), and two
  # captures in a row are the same.
  while kill -0 "$app_pid" 2>/dev/null; do
    if grim "$dir/new.png"; then
      colors=$(identify -format %k "$dir/new.png") || fail "identify failed"
      if ((colors > 16)) && cmp -s "$dir/new.png" "$dir/old.png"; then
        cp "$dir/new.png" "$image" || fail "cannot write $image"
        break
      fi
      mv "$dir/new.png" "$dir/old.png"
    fi
    wait_a_moment "no image of the app"
  done

  if kill -0 "$app_pid" 2>/dev/null; then
    # Closes the window as a user does. usdeed also quits on SIGINT and SIGTERM,
    # but the command can be an other program: a signal kills it, with no leak
    # report and no coverage.
    swaymsg '[title="usdeed"] kill' >/dev/null || fail "cannot close the window"
    closed=1
  fi
fi

while kill -0 "$app_pid" 2>/dev/null; do
  wait_a_moment "the app did not exit"
done
wait "$app_pid"
status=$?
app_pid=

# An app that exits by itself before the image is an error.
if [[ -z $OFFSCREEN_NO_DISPLAY$OFFSCREEN_WAIT && -z $closed && $status == 0 ]]; then
  fail "the app exited before the image"
fi
exit "$status"
