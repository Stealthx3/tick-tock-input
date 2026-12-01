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
KWINSCRIPT="$1"; FAKE="$2"; TESTWIN="$3"; STANDIN="$4"
id=tick-tock-menubar-alt

if [ -n "${TICKTOCK_TEST_KEEP:-}" ]; then
    top="$TICKTOCK_TEST_KEEP"; rm -rf "$top"; mkdir -p "$top"
else
    top=$(mktemp -d); trap 'rm -rf "$top"' EXIT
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
    printf '[Plugins]\n%sEnabled=true\n' "$id" >"$home/config/kwinrc"
    cat >"$home/session.sh" <<'SESSION'
#!/bin/sh
export QT_QPA_PLATFORM=wayland
h="$TT_HOME"; r="$h/result"
"$TT_STANDIN" "$h/calls.log" >"$h/standin.log" 2>&1 &
"$TT_TESTWIN" Alpha "$h/windows.log" >"$h/alpha.log" 2>&1 &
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
"$TT_FAKE" keydown 56 sleep 60 key 15 sleep 60 keyup 56 sleep 600 keydown 56 sleep 60 key 33 sleep 60 keyup 56 sleep 800
echo "after_chords=$(tr '\n' ';' <"$h/calls.log" 2>/dev/null)" >>"$r"
echo "alpha=$(grep -c 'Alpha active' "$h/windows.log" 2>/dev/null)" >>"$r"
kill $(jobs -p) 2>/dev/null
exit 0
SESSION
    chmod +x "$home/session.sh"
    TT_HOME="$home" TT_FAKE="$FAKE" TT_TESTWIN="$TESTWIN" TT_STANDIN="$STANDIN" \
    XDG_CONFIG_HOME="$home/config" XDG_DATA_HOME="$home/data" XDG_RUNTIME_DIR="$home/runtime" KWIN_WAYLAND_NO_PERMISSION_CHECKS=1 LIBGL_ALWAYS_SOFTWARE=1 \
    QT_LOGGING_RULES="kwin_scripting.debug=true" \
        timeout 90 dbus-run-session -- kwin_wayland --virtual --width 1280 --height 800 --no-lockscreen \
        --exit-with-session "$home/session.sh" >"$home/kwin.log" 2>&1
    echo "--- $1"; cat "$home/result" 2>/dev/null
}

run plain
run menu

ok=1
grep -q '^alpha=[1-9]' "$top/plain/result" 2>/dev/null || { echo "FAIL: the test window never became active (plain)"; ok=0; }
grep -q '^after_tap=$' "$top/plain/result" 2>/dev/null || { echo "FAIL: Alt over a window with no exported menu bar called the host"; ok=0; }
grep -q '^after_tap=ShowMenuBar window 300,200;$' "$top/menu/result" 2>/dev/null || { echo "FAIL: Alt tapped alone did not call ShowMenuBar(window, 300, 200) once"; ok=0; }
grep -q '^after_chords=ShowMenuBar window 300,200;$' "$top/menu/result" 2>/dev/null || { echo "FAIL: Alt+Tab or Alt+F called ShowMenuBar"; ok=0; }
if [ "$ok" = 1 ]; then
    echo "ok: Alt tapped alone calls the menu-bar pie for a window that exports its menu bar, and only then"
    exit 0
fi
for s in plain menu; do
    echo "--- kwin ($s)"; grep -v '^dbus-daemon' "$top/$s/kwin.log" | grep -i -E 'tick-tock|script|shortcut|error|warn' | tail -n 20
    echo "--- standin ($s)"; cat "$top/$s/standin.log" 2>/dev/null
done
exit 1
