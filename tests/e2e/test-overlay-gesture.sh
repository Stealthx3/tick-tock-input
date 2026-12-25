#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The overlay gesture's KWin script (src/host/overlaygesture), end to end in a
# headless nested KWin, with a stand-in. KWin's fake-input protocol has no
# touchpad gestures, so the real four-finger pinch cannot be made here (it is
# on the Linux machine checklist, docs/status.md). Instead:
#  - the script's own main.qml loads in KWin as a component (OverlayGesture),
#    so its PinchGestureHandler and DBusCall are checked against this KWin: if
#    either failed, the component and the whole test script would not load;
#  - a test main.qml beside it adds a ShortcutHandler (Meta+F12) that calls
#    the same summon() the pinch calls;
#  - ticktock-overlay-standin owns org.kde.plasmashell and logs the call,
#    which must be Summon("") on /org/ticktock/Table/Overlay.
#
# Usage: test-overlay-gesture.sh <kwin script package folder>
#                                <ticktock-fake-input> <ticktock-overlay-standin>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
# The live (not zombie) processes of process group $group: "pid name ...".
group_alive() {
    ps -e -o pid=,pgid=,stat=,comm= 2>/dev/null \
        | awk -v g="$group" '$2 == g && $3 !~ /^Z/ { printf "%s %s ", $1, $4 }'
}
KWINSCRIPT="$1"; FAKE="$2"; STANDIN="$3"
id=tick-tock-overlay-gesture

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    home="$TICKTOCK_TEST_KEEP"; rm -rf "$home"; mkdir -p "$home"
else
    home=$(mktemp -d); trap 'rm -rf "$home"' EXIT
fi
mkdir -p "$home/config" "$home/runtime" "$home/data/kwin/scripts"
chmod 700 "$home/runtime"
pkg="$home/data/kwin/scripts/$id"
cp -r "$KWINSCRIPT" "$pkg"
rm -f "$pkg/CMakeLists.txt"
ui="$pkg/contents/ui"
mv "$ui/main.qml" "$ui/OverlayGesture.qml"
cat >"$ui/main.qml" <<'QML'
// Test only: the real script as a component, plus a shortcut that does what
// the pinch does.
import QtQuick
import org.kde.kwin

Item {
    OverlayGesture {
        id: gesture
    }
    ShortcutHandler {
        name: "tick-tock-overlay-gesture-test"
        text: "Tick-Tock overlay gesture (test)"
        sequence: "Meta+F12"
        onActivated: gesture.summon()
    }
}
QML
cat >"$home/config/kwinrc" <<CONF
[Plugins]
${id}Enabled=true
CONF

cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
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
"$TT_STANDIN" "$h/calls.log" >"$h/standin.log" 2>&1 &
pids="$pids $!"
for i in $(seq 1 50); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.kde.plasmashell 2>/dev/null | grep -q 'boolean true' && break
    sleep 0.2
done
sleep 1
# Meta+F12 as a chord: Meta held while F12 (evdev 88) is tapped.
"$TT_FAKE" keydown 125 sleep 60 key 88 sleep 60 keyup 125 sleep 1000
echo "calls=$(tr '\n' ';' <"$h/calls.log" 2>/dev/null)" >>"$r"
exit 0
SESSION
chmod +x "$home/session.sh"

# Its own process group, killed whole at the end: nothing the session started
# outlives the test, even when timeout ends it (IN-18).
TT_HOME="$home" TT_FAKE="$FAKE" TT_STANDIN="$STANDIN" \
XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
QT_LOGGING_RULES="kwin_scripting.debug=true" \
    setsid timeout 90 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
    --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1 &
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
grep -q '^calls=Summon "";$' "$home/result" 2>/dev/null || { echo "FAIL: the script did not call Summon(\"\") once"; ok=0; }
if [ "$ok" = 1 ]; then
    echo "ok: the overlay gesture script loads in KWin and calls the Table's Summon(\"\")"
    exit 0
fi
echo "--- kwin"; grep -v '^dbus-daemon' "$home/kwin.log" | grep -i -E 'tick-tock|script|qml|error|warn' | tail -n 25
echo "--- standin"; cat "$home/standin.log" 2>/dev/null
exit 1
