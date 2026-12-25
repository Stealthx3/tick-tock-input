#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# A window that opens while a pie is up, mid-click and mid-touch, in a
# headless nested KWin (kwin_wayland --virtual). KWin activates the new window
# (its focus stealing prevention lets a new window have the focus), which
# deactivates the pie's surface; Qt Quick then drops the surface's pointer
# grabs. The pie (a stand-in surface as the hosts make it, with a
# PieInputArea) still gets each stroke's release, and nothing is cancelled.
# Whether the pie gets the keyboard back is its host's part (home-search,
# context-pies), not tested here.
#
# Usage: test-new-window.sh <ticktock-control-standin> <qml import path>
#                           <matrix> <ticktock-fake-input> <ticktock-test-window>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
# The live (not zombie) processes of process group $group: "pid name ...".
group_alive() {
    ps -e -o pid=,pgid=,stat=,comm= 2>/dev/null \
        | awk -v g="$group" '$2 == g && $3 !~ /^Z/ { printf "%s %s ", $1, $4 }'
}
STANDIN="$1"; QMLPATH="$2"; MATRIX="$3"; FAKE="$4"; TESTWIN="$5"

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
fi
mkdir -p "$home/config" "$home/runtime" "$home/data"
chmod 700 "$home/runtime"

cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
export QT_QPA_PLATFORM=wayland QT_QUICK_BACKEND=software
h="$TT_HOME"
pids=""
trap 'kill $pids 2>/dev/null' EXIT
# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130).
"$TT_FAKE" sleep 600000 &
pids="$pids $!"
wait_for() { # <file> <line>
    for i in $(seq 1 50); do
        grep -qx "$2" "$1" 2>/dev/null && return 0
        sleep 0.2
    done
    echo "timeout: no '$2' in $(basename "$1")" >>"$h/errors.log"
    return 1
}
# A window that opens while the stroke is down: it is activated.
new_window() { # <title>
    echo "--- $1 opens" >>"$h/pie.log"
    "$TT_TESTWIN" "$1" "$h/windows.log" >>"$h/windows.err" 2>&1 &
    pids="$pids $!"
    wait_for "$h/windows.log" "$1 active"
}
"$TT_TESTWIN" Below "$h/windows.log" >"$h/windows.err" 2>&1 &
pids="$pids $!"
wait_for "$h/windows.log" "Below active"
QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" QT_FORCE_STDERR_LOGGING=1 \
    QT_LOGGING_RULES="org.ticktock.input.debug=true;qt.quick.focus=true" "$TT_STANDIN" pointer "$h/pie.log" >"$h/pie.err" 2>&1 &
pids="$pids $!"
wait_for "$h/pie.log" ready
# A click held for 2.5 s; one fake-input call, so that the button stays down
# (KWin lets go of what a fake-input client holds when it quits).
echo "--- click" >>"$h/pie.log"
"$TT_FAKE" move 600 380 sleep 100 move 640 400 sleep 200 down left sleep 2500 move 700 400 sleep 100 up left sleep 400 &
fake=$!
sleep 0.8
new_window New
wait "$fake"
# A finger held the same way. The seat offers touch only while a fake-input
# client is connected: the pie's client takes it first.
echo "--- touch" >>"$h/pie.log"
"$TT_FAKE" sleep 500 touch-down 0 500 300 touch-frame sleep 2500 touch-move 0 560 300 touch-frame sleep 100 touch-up 0 touch-frame sleep 400 &
fake=$!
sleep 1.3
new_window Newer
wait "$fake"
exit 0
SESSION
chmod +x "$home/session.sh"

unset WAYLAND_DISPLAY
TT_HOME="$home" TT_STANDIN="$STANDIN" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid timeout 120 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
    --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1 &
group=$!
wait $group
# What ends late on its own gets a few seconds; then the group goes.
left=$(group_alive)
for i in $(seq 1 50); do
    [ -z "$left" ] && break
    sleep 0.1
    left=$(group_alive)
done
env kill -s KILL -- "-$group" 2>/dev/null

ok=1
[ -z "$left" ] || { echo "FAIL: left running after the session: $left"; ok=0; }
[ ! -s "$home/errors.log" ] || { echo "FAIL: $(cat "$home/errors.log")"; ok=0; }
# Each stroke's part of the pie's log: the controller's pointer calls.
stroke() { # <click|touch>
    awk -v s="--- $1" '/^--- (click|touch)$/{ on = ($0 == s) } on && /^pointer/' "$home/pie.log" 2>/dev/null | tr '\n' ','
}
# The new window took the activation from the pie while the stroke was down:
# otherwise this test tests nothing.
deactivated() { # <click|touch>
    awk -v s="--- $1" '/^--- (click|touch)$/{ on = ($0 == s) } on && / opens$/{ opened = 1 } on && opened && /^inactive$/{ n++ } END { print n + 0 }' "$home/pie.log" 2>/dev/null
}
for s in click touch; do
    [ "$(deactivated $s)" -ge 1 ] || { echo "FAIL: $s: the new window did not take the activation from the pie"; ok=0; }
done
[ "$(stroke click)" = "pointerPressed 640 400,pointerReleased 700 400," ] \
    || { echo "FAIL: click: got '$(stroke click)', expected the press at 640,400 and its release at 700,400"; ok=0; }
[ "$(stroke touch)" = "pointerPressed 500 300,pointerReleased 560 300," ] \
    || { echo "FAIL: touch: got '$(stroke touch)', expected the press at 500,300 and its release at 560,300"; ok=0; }
if [ "$ok" = 1 ]; then
    echo "ok: a window that opens mid-click or mid-touch deactivates the pie, and the pie still gets the release"
    exit 0
fi
for f in pie.log windows.log; do echo "--- $f"; tail -n 25 "$home/$f" 2>/dev/null; done
echo "--- pie.err"; grep -E 'cancel|deactivat|grab' "$home/pie.err" | tail -n 15
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | tail -n 15
exit 1
