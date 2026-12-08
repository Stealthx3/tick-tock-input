#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The menu-bar Alt tap's KWin script (src/host/menubaralt), end to end in a
# headless nested KWin, with a stand-in for tick-tock-context-pies' host
# (ticktock-contextpies-standin, which logs ShowMenuBar calls). A test window
# is the active window. Two sessions:
#  - "plain": the script as installed. The test window exports no menu bar
#    (hasApplicationMenu is false), so tapping Alt must call nothing;
#  - "menu": the same script with exportsMenuBar() answering true, since a
#    test window with an exported menu bar needs Plasma's appmenu. Alt tapped
#    alone at (300, 200) must call ShowMenuBar(window, 300, 200) once, and
#    Alt+Tab and Alt+F after it must call nothing more.
#
# Usage: test-menubar-alt.sh <kwin script package folder> <ticktock-fake-input>
#                            <ticktock-test-window> <ticktock-contextpies-standin>
# TICKTOCK_TEST_KEEP=<dir> keeps the logs there.
set -u
# The live (not zombie) processes of process group $group: "pid name ...".
group_alive() {
    ps -e -o pid=,pgid=,stat=,comm= 2>/dev/null \
        | awk -v g="$group" '$2 == g && $3 !~ /^Z/ { printf "%s %s ", $1, $4 }'
}
KWINSCRIPT="$1"; FAKE="$2"; TESTWIN="$3"; STANDIN="$4"
id=tick-tock-menubar-alt

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    top="$TICKTOCK_TEST_KEEP"; rm -rf "$top"; mkdir -p "$top"
else
    top=$(mktemp -d)
    # On failure the logs stay for diagnosis in the test's build folder
    # (ctest's working directory), failed-logs/<test>/, which CI keeps.
    keep_logs() {
        if [ "${failed:-0}" = 1 ]; then
            kept="$PWD/failed-logs/$(basename "$0" .sh)"
            rm -rf "$kept"; mkdir -p "$kept"
            for s in plain menu; do
                [ -d "$top/$s" ] || continue
                mkdir -p "$kept/$s"
                for f in "$top/$s"/*.log "$top/$s/result" "$top/$s/session.sh" "$top/$s/kwin.status"; do [ -f "$f" ] && cp "$f" "$kept/$s/"; done
            done
            echo "logs kept in $kept"
        fi
        rm -rf "$top"
    }
    trap keep_logs EXIT
fi

# Skipped (exit 77) without a render node: KWin 6.8's virtual backend cannot
# composite then (it has no QPainter compositor) and quits during these
# sessions, even with the switcher not drawn (tick-tock-shell#35's Arch job).
# tick-tock-windows' tests skip the same way.
if [ ! -e /dev/dri/renderD128 ]; then
    echo "skipped: no render node (/dev/dri/renderD128): KWin cannot composite in this container"
    exit 77
fi

# run <name>: one nested KWin session in $top/<name>.
run() {
    home="$top/$1"
    mkdir -p "$home/config" "$home/runtime" "$home/data/kwin/scripts"
    chmod 700 "$home/runtime"
    pkg="$home/data/kwin/scripts/$id"
    cp -r "$KWINSCRIPT" "$pkg"
    rm -f "$pkg/CMakeLists.txt"
    if [ "$1" = menu ]; then
        sed -i 's/return w\.hasApplicationMenu;/return true; \/\/ test: as if the window exported its menu bar/' "$pkg/contents/code/main.js"
        grep -q 'return true; // test' "$pkg/contents/code/main.js" || { echo "FAIL: the test could not stub exportsMenuBar()"; exit 1; }
    fi
    # A window switcher of the test's own, selected below: Alt+Tab goes
    # through KWin's TabBox (its grab, its walk, a drawn internal window) but
    # not through the stock thumbnail_grid, whose live window thumbnails need
    # GPU textures that a GPU-less CI container does not have (KWin crashed
    # there, exit 139). tick-tock-windows' tests do the same with their deck.
    sw="$home/data/kwin/tabbox/tick-tock-test-switcher"
    mkdir -p "$sw/contents/ui"
    cat >"$sw/metadata.json" <<'JSON'
{ "KPackageStructure": "KWin/WindowSwitcher", "KPlugin": { "Id": "tick-tock-test-switcher", "Name": "Tick-Tock test switcher", "License": "GPL-2.0-or-later" } }
JSON
    cat >"$sw/contents/ui/main.qml" <<'QML'
// Test only: the selected window's caption in a small window, no thumbnails.
import QtQuick
import QtQuick.Window
import org.kde.kwin as KWin

KWin.TabBoxSwitcher {
    id: tabBox
    onVisibleChanged: if (visible) console.log("tick-tock-test-switcher shown")
    Window {
        flags: Qt.BypassWindowManagerHint | Qt.FramelessWindowHint
        visible: tabBox.visible
        width: 320
        height: 48
        color: "#202020"
        Text {
            anchors.centerIn: parent
            color: "white"
            text: tabBox.model && tabBox.currentIndex >= 0
                ? String(tabBox.model.data(tabBox.model.index(tabBox.currentIndex, 0), Qt.DisplayRole)) : ""
        }
    }
}
QML
    printf '[Plugins]\n%sEnabled=true\n\n[TabBox]\nLayoutName=tick-tock-test-switcher\n' "$id" >"$home/config/kwinrc"
    cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
export QT_QPA_PLATFORM=wayland
h="$TT_HOME"; r="$h/result"
# What this script starts is killed by PID: dash's $(jobs -p) is always empty.
pids=""
trap 'kill $pids 2>/dev/null' EXIT
"$TT_STANDIN" "$h/calls.log" >"$h/standin.log" 2>&1 &
pids="$pids $!"
"$TT_TESTWIN" Alpha "$h/windows.log" >"$h/alpha.log" 2>&1 &
pids="$pids $!"
for i in $(seq 1 50); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.ContextPies 2>/dev/null | grep -q 'boolean true' && grep -q 'Alpha active' "$h/windows.log" 2>/dev/null && break
    sleep 0.2
done
sleep 0.5
# Alt (evdev 56) tapped alone, as keydown and keyup with a pause between.
"$TT_FAKE" move 300 200 sleep 300 keydown 56 sleep 60 keyup 56 sleep 800
echo "after_tap=$(tr '\n' ';' <"$h/calls.log" 2>/dev/null)" >>"$r"
# Alt+Tab (15) and Alt+F (33): chords, not taps.
# Alt held past the switcher's show delay, so it is drawn.
"$TT_FAKE" keydown 56 sleep 60 key 15 sleep 400 keyup 56 sleep 600
echo "after_alt_tab=$(tr '\n' ';' <"$h/calls.log" 2>/dev/null)" >>"$r"
"$TT_FAKE" keydown 56 sleep 60 key 33 sleep 60 keyup 56 sleep 800
echo "after_chords=$(tr '\n' ';' <"$h/calls.log" 2>/dev/null)" >>"$r"
# A Tick-Tock pie open (its process owns org.ticktock.ActivePie): Alt tapped
# alone opens no menu-bar pie over it (IN-6).
"$TT_STANDIN" "$h/pie.log" --active-pie >"$h/pie-standin.log" 2>&1 &
piepid=$!
for i in $(seq 1 25); do
    dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner \
        string:org.ticktock.ActivePie 2>/dev/null | grep -q 'boolean true' && break
    sleep 0.2
done
"$TT_FAKE" move 300 200 sleep 100 keydown 56 sleep 60 keyup 56 sleep 800
kill $piepid 2>/dev/null
echo "over_pie=$(tr '\n' ';' <"$h/calls.log" 2>/dev/null)" >>"$r"
echo "alpha=$(grep -c 'Alpha active' "$h/windows.log" 2>/dev/null)" >>"$r"
# KWin must still be there at the end: a compositor that went away during the
# chords makes their line meaningless.
if dbus-send --session --print-reply --dest=org.freedesktop.DBus / org.freedesktop.DBus.NameHasOwner string:org.kde.KWin 2>/dev/null | grep -q 'boolean true'; then
    echo "kwin_alive=1" >>"$r"
else
    echo "kwin_alive=0" >>"$r"
fi
echo "done=1" >>"$r"
exit 0
SESSION
    chmod +x "$home/session.sh"
    # QT_QUICK_BACKEND=software: in a container with no GPU, KWin's internal
    # windows (the Alt+Tab switcher) get no GPU buffers, Qt Quick's RHI fails
    # and KWin crashes (tick-tock-windows' status, its run-e2e.sh); drawn in
    # software, the switcher shows and Alt+Tab is covered whole.
    TT_HOME="$home" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" TT_STANDIN="$STANDIN" \
    XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    QT_LOGGING_RULES="kwin_scripting.debug=true;kwin_tabbox.debug=true;qml.debug=true;js.debug=true" QT_FORCE_STDERR_LOGGING=1 QT_QUICK_BACKEND=software \
        setsid timeout 90 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
        --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1 &
    # Its own process group (IN-18): killed whole once the session is read.
    group=$!
    wait $group
    echo "kwin exit status $?" >"$home/kwin.status"
    # If KWin went away early, the session script may still be finishing:
    # read the result only once it is done (or plainly never will be).
    for i in $(seq 1 30); do
        grep -q '^done=1$' "$home/result" 2>/dev/null && break
        sleep 0.2
    done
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
    echo "--- $1 ($(cat "$home/kwin.status"))"; cat "$home/result" 2>/dev/null
    [ -n "$left" ] && echo "left=$left" >>"$home/result"
}

run plain
run menu

ok=1
for s in plain menu; do
    grep -q '^done=1$' "$top/$s/result" 2>/dev/null || { echo "FAIL: the $s session did not finish (KWin went away early?)"; ok=0; }
    grep -q '^kwin_alive=1$' "$top/$s/result" 2>/dev/null || { echo "FAIL: KWin was gone by the end of the $s session (the chord checks mean nothing then)"; ok=0; }
done
grep -h '^left=' "$top/plain/result" "$top/menu/result" 2>/dev/null | grep -q . && { echo "FAIL: left running after a session: $(grep -h '^left=' "$top/plain/result" "$top/menu/result")"; ok=0; }
grep -q 'tick-tock-test-switcher shown' "$top/plain/kwin.log" 2>/dev/null || { echo "FAIL: Alt+Tab did not show the window switcher (plain)"; ok=0; }
grep -q '^alpha=[1-9]' "$top/plain/result" 2>/dev/null || { echo "FAIL: the test window never became active (plain)"; ok=0; }
grep -q '^after_tap=$' "$top/plain/result" 2>/dev/null || { echo "FAIL: Alt over a window with no exported menu bar called the host"; ok=0; }
grep -q '^after_tap=ShowMenuBar window 300,200;$' "$top/menu/result" 2>/dev/null || { echo "FAIL: Alt tapped alone did not call ShowMenuBar(window, 300, 200) once"; ok=0; }
grep -q '^after_chords=ShowMenuBar window 300,200;$' "$top/menu/result" 2>/dev/null \
    || { grep -q '^after_chords=' "$top/menu/result" 2>/dev/null && echo "FAIL: Alt+Tab or Alt+F called ShowMenuBar" || echo "FAIL: no result after the chords (menu)"; ok=0; }
grep -q '^over_pie=ShowMenuBar window 300,200;$' "$top/menu/result" 2>/dev/null || { echo "FAIL: Alt over an open Tick-Tock pie called ShowMenuBar again"; ok=0; }
if [ "$ok" = 1 ]; then
    echo "ok: Alt tapped alone calls the menu-bar pie for a window that exports its menu bar, and only then"
    exit 0
fi
failed=1
for s in plain menu; do
    echo "--- kwin ($s, last lines)"; grep -v '^dbus-daemon' "$top/$s/kwin.log" | tail -n 25
    echo "--- standin ($s)"; cat "$top/$s/standin.log" 2>/dev/null
done
exit 1
