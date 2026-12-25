#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Milestone M1's exit check, end to end in a headless nested KWin
# (kwin_wayland --virtual), with no KWin plugin:
#   a pie opens at the cursor on Meta and switches windows.
# Two plain windows open (Alpha, then Beta, which ends up active). The pointer
# moves to (500, 400) and Meta is tapped through KWin's fake-input protocol.
# KWin runs the first test's KWin script (installed in the nested session's own
# data folder), which reads the pointer position and calls the app over D-Bus.
# The pie must open exactly at (500, 400); then a click toward Alpha's slice
# must activate Alpha.
#
# Usage: test-first-test.sh <tick-tock-first-test> <qml import path> <matrix>
#                           <ticktock-fake-input> <ticktock-test-window>
#                           <kwin script package folder>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
# The live (not zombie) processes of process group $group: "pid name ...".
group_alive() {
    ps -e -o pid=,pgid=,stat=,comm= 2>/dev/null \
        | awk -v g="$group" '$2 == g && $3 !~ /^Z/ { printf "%s %s ", $1, $4 }'
}
APP="$1"; QMLPATH="$2"; MATRIX="$3"; FAKE="$4"; TESTWIN="$5"; KWINSCRIPT="$6"

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
fi
mkdir -p "$home/config" "$home/runtime" "$home/data/kwin/scripts"
chmod 700 "$home/runtime"
cp -r "$KWINSCRIPT" "$home/data/kwin/scripts/tick-tock-first-test"
cat >"$home/config/kwinrc" <<CONF
[Plugins]
tick-tock-first-testEnabled=true
CONF

# The nested session's script: static text that reads its settings from the
# environment KWin passes down.
cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
export QT_QPA_PLATFORM=wayland
dbus-update-activation-environment WAYLAND_DISPLAY QT_QPA_PLATFORM XDG_RUNTIME_DIR XDG_CONFIG_HOME XDG_DATA_HOME 2>/dev/null
h="$TT_HOME"; r="$h/result"
# What this script starts is killed by PID: dash's $(jobs -p) is always empty.
pids=""
trap 'kill $pids 2>/dev/null' EXIT
# One fake input device for the whole session, as a computer keeps its
# mouse: the nested KWin has none of its own, and each $TT_FAKE call adds one
# and takes it away again, so the seat would gain and lose its pointer with
# every call (tick-tock-table#141, tick-tock-home-search#130).
"$TT_FAKE" sleep 600000 &
pids="$pids $!"
prop() {
    dbus-send --session --print-reply=literal --dest=org.ticktock.FirstTest /Pie org.freedesktop.DBus.Properties.Get \
        string:org.ticktock.FirstTest "string:$1" 2>/dev/null | sed 's/^ *variant *//; s/^ *//; s/ *$//'
}
"$TT_TESTWIN" Alpha "$h/windows.log" >"$h/alpha.log" 2>&1 &
pids="$pids $!"
sleep 1
"$TT_TESTWIN" Beta "$h/windows.log" >"$h/beta.log" 2>&1 &
pids="$pids $!"
sleep 1.5
QML_IMPORT_PATH="$TT_QMLPATH" TICKTOCK_INPUT_MATRIX="$TT_MATRIX" QT_FORCE_STDERR_LOGGING=1 \
    QT_LOGGING_RULES="org.ticktock.input.debug=true" WAYLAND_DEBUG="${TT_WAYLAND_DEBUG:-0}" "$TT_APP" >"$h/app.log" 2>&1 &
pids="$pids $!"
for i in $(seq 1 50); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.FirstTest 2>/dev/null | grep -q 'boolean true' && break
    sleep 0.2
done

# Meta as keydown and keyup with a pause between, as a chord holds a key.
"$TT_FAKE" move 500 400 sleep 300 keydown 125 sleep 60 keyup 125 sleep 900
echo "summon=$(prop LastSummon)" >>"$r"
echo "open_after_meta=$(prop IsOpen)" >>"$r"
echo "slices=$(prop SliceCount)" >>"$r"
angle=$(dbus-send --session --print-reply=literal --dest=org.ticktock.FirstTest /Pie \
    org.ticktock.FirstTest.SliceDirection string:Alpha 2>/dev/null | awk '{print $NF}')
echo "alpha_direction=$angle" >>"$r"
# A loose flick toward Alpha, well past the drawn pie (rule 1.12), then a
# click. One fake-input connection for all of it: each new connection adds a
# fake pointer device in KWin, and the client re-creates its pointer.
path=""
for d in 60 120 200 320; do
    path="$path move $(awk -v a="$angle" -v d="$d" 'BEGIN { r = a * 3.14159265 / 180; printf "%d %d", 500 + d * sin(r), 400 - d * cos(r) }') sleep 40"
done
"$TT_FAKE" sleep 300 $path click left sleep 900
echo "open_after_click=$(prop IsOpen)" >>"$r"
echo "activated=$(prop LastActivated)" >>"$r"
echo "alpha_last=$(grep '^Alpha ' "$h/windows.log" | tail -n 1)" >>"$r"
exit 0
SESSION
chmod +x "$home/session.sh"

# Headless (CI), or a window on the lab display when TICKTOCK_LAB_DISPLAY names
# its socket (tick-tock-shell/scripts/in-container.sh), so it can be watched.
if [ -n "${TICKTOCK_LAB_DISPLAY:-}" ] && [ -S "$TICKTOCK_LAB_DISPLAY" ]; then
    backend=""
    export WAYLAND_DISPLAY="$TICKTOCK_LAB_DISPLAY"
else
    backend="--virtual"
    unset WAYLAND_DISPLAY
fi

TT_WAYLAND_DEBUG="${TICKTOCK_WAYLAND_DEBUG:-0}" TT_HOME="$home" TT_APP="$APP" TT_QMLPATH="$QMLPATH" TT_MATRIX="$MATRIX" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    setsid timeout 120 dbus-run-session -- kwin_wayland $backend --width 1280 --height 800 --no-lockscreen \
    --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1 &
# Its own process group, killed whole at the end (IN-18).
group=$!
wait $group
# Anything of the session still running a few seconds on leaked: the
# session script and the stand-ins must end it themselves. The wait is for
# what ends late on its own (dbus-run-session does not wait for its
# dbus-daemon; the stand-ins quit a second after the bus goes), and a
# zombie has ended (a container's init may never reap it). Then the group
# goes, whatever.
left=$(group_alive)
for i in $(seq 1 50); do
    [ -z "$left" ] && break
    sleep 0.1
    left=$(group_alive)
done
env kill -s KILL -- "-$group" 2>/dev/null

echo "--- result"; cat "$home/result" 2>/dev/null
ok=1
if [ -n "$left" ]; then
    echo "FAIL: left running after the session: $left"; ok=0
fi
grep -q '^summon=500,400,' "$home/result" 2>/dev/null || { echo "FAIL: the pie did not open at the pointer (500,400)"; ok=0; }
grep -q '^open_after_meta=.*true' "$home/result" 2>/dev/null || { echo "FAIL: Meta did not open the pie"; ok=0; }
grep -q '^open_after_click=.*false' "$home/result" 2>/dev/null || { echo "FAIL: the click did not close the pie"; ok=0; }
grep -q '^activated=Alpha' "$home/result" 2>/dev/null || { echo "FAIL: Alpha was not chosen"; ok=0; }
grep -q '^alpha_last=Alpha active' "$home/result" 2>/dev/null || { echo "FAIL: Alpha did not become the active window"; ok=0; }
if [ "$ok" = 1 ]; then
    echo "ok: the pie opened at the cursor on Meta and switched to Alpha, in a nested kwin_wayland with no KWin plugin"
    exit 0
fi
echo "--- app"; tail -n 20 "$home/app.log" 2>/dev/null
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | tail -n 15
exit 1
