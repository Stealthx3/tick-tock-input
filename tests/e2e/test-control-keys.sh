#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Tab, Shift+Tab, Space and Ctrl+Enter on an open control (matrix formats 13
# to 15: step-stop, primary, secondary), with real keys in a headless nested KWin
# (kwin_wayland --virtual). A window that logs
# its keys (Below) is open; over it, one after the other, a pie surface whose
# control has stops, one whose control has none, and a pie with no control.
# With stops, Tab and Shift+Tab reach stepStop(), once per press however long
# it is held, and Enter then chooses; the arrows and Esc stay as they are. Without stops, and with no
# control, Tab does nothing. Space runs the control's main action, once per
# press, also while a stop is aimed, and does nothing without one; Ctrl+Enter its
# second action, and never Enter's select too. On a pie with no control
# Ctrl+Enter is a quick-select. Below never sees a key while a pie is open.
#
# Usage: test-control-keys.sh <ticktock-control-standin> <qml import path>
#                             <matrix> <ticktock-fake-input> <ticktock-test-window>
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
"$TT_TESTWIN" Below "$h/below.log" keys >"$h/below.err" 2>&1 &
pids="$pids $!"
wait_for "$h/below.log" "Below active"
# The window does see Tab (15) while nothing is over it.
"$TT_FAKE" sleep 300 key 15 sleep 300
wait_for "$h/below.log" "Below key Tab"
for kind in stops plain pie; do
    QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" QT_FORCE_STDERR_LOGGING=1 \
        QT_LOGGING_RULES="org.ticktock.input.debug=true" "$TT_STANDIN" "$kind" "$h/$kind.log" >"$h/$kind.err" 2>&1 &
    pid=$!
    pids="$pids $pid"
    wait_for "$h/$kind.log" ready
    echo "--- $kind" >>"$h/below.log"
    # Tab, Tab, Shift (42) + Tab, Tab held for 1.2 s, Space (57), Space held
    # for 1.2 s, Ctrl (29) + Enter (28), Ctrl + keypad Enter (96) held for
    # 1.2 s with Ctrl let go first, Enter, Up (103), Right (106), Esc (1).
    "$TT_FAKE" sleep 300 key 15 sleep 100 key 15 sleep 100 \
        keydown 42 sleep 50 key 15 sleep 50 keyup 42 sleep 100 \
        keydown 15 sleep 1200 keyup 15 sleep 100 \
        key 57 sleep 100 keydown 57 sleep 1200 keyup 57 sleep 100 \
        keydown 29 sleep 50 key 28 sleep 50 keyup 29 sleep 100 \
        keydown 29 sleep 50 keydown 96 sleep 1200 keyup 29 sleep 50 keyup 96 sleep 100 \
        key 28 sleep 100 key 103 sleep 100 key 106 sleep 100 key 1 sleep 400
    echo "--- end $kind" >>"$h/below.log"
    kill "$pid" 2>/dev/null
    wait "$pid" 2>/dev/null
    sleep 0.5
done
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
expect() { # <kind> <what the controller was told>
    got=$(grep -vx ready "$home/$1.log" 2>/dev/null | tr '\n' ',')
    [ "$got" = "$2" ] || { echo "FAIL: $1: got '$got', expected '$2'"; ok=0; }
}
expect stops "stepStop 1,stepStop 1,stepStop -1,stepStop 1,primaryAction,primaryAction,secondaryAction,secondaryAction,select,step 1,step2 1,back,"
expect plain "select,step 1,step2 1,back,"
expect pie "quickSelect Ctrl+Return,quickSelect Ctrl+Enter,select,step -1,step 1,back,"
grep -qx "Below key Tab" "$home/below.log" 2>/dev/null || { echo "FAIL: the window below never logged its own Tab"; ok=0; }
leaked=$(awk '/^--- end /{ on = 0 } on && / key /{ print } /^--- (stops|plain|pie)$/{ on = 1 }' "$home/below.log" 2>/dev/null)
[ -z "$leaked" ] || { echo "FAIL: keys reached the window below: $leaked"; ok=0; }
if [ "$ok" = 1 ]; then
    echo "ok: Tab and Shift+Tab step an open control's stops, Space and Ctrl+Enter run its two actions, they do nothing on a control without them, and never reach the window below"
    exit 0
fi
for f in below.log stops.log plain.log pie.log stops.err; do echo "--- $f"; tail -n 25 "$home/$f" 2>/dev/null; done
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | tail -n 15
exit 1
