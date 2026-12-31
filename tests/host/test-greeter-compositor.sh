#!/bin/sh
# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# greeter-compositor (src/host/keyboard/greeter-compositor.in) with a stand-in
# KWin that prints what it was given, and keyboard-present's answer forced.
# Usage: test-greeter-compositor.sh <greeter-compositor> <keyboard-present>
set -u
WRAPPER=$1
TOOL=$2
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
cat >"$dir/kwin" <<'KWIN'
#!/bin/sh
echo "args: $*"
echo "show-always: ${KWIN_IM_SHOW_ALWAYS:-unset}"
echo "config-dirs: ${XDG_CONFIG_DIRS:-unset}"
KWIN
chmod +x "$dir/kwin"
cat >"$dir/broken-tool" <<'TOOL'
#!/bin/sh
exit 2
TOOL
chmod +x "$dir/broken-tool"
fail=0
check() { # name, output, expected line
    if printf '%s\n' "$2" | grep -qxF -- "$3"; then
        echo "ok: $1"
    else
        echo "FAIL: $1: expected '$3' in:"; printf '%s\n' "$2"; fail=1
    fi
}
run() {
    env -u KWIN_IM_SHOW_ALWAYS XDG_CONFIG_DIRS=/etc/xdg TICKTOCK_GREETER_KWIN="$dir/kwin" \
        TICKTOCK_KEYBOARD_PRESENT_TOOL="${TOOL_OVERRIDE:-$TOOL}" TICKTOCK_GREETER_OSK_CONFIG=/osk "$@"
}

out=$(TICKTOCK_KEYBOARD_PRESENT=0 run sh "$WRAPPER" --drm --no-lockscreen 2>/dev/null)
check "no keyboard: KWin 6.6's variable" "$out" "show-always: 1"
check "no keyboard: KWin 6.7's kwinrc first" "$out" "config-dirs: /osk:/etc/xdg"
check "no keyboard: Plasma Keyboard added" "$out" "args: --drm --no-lockscreen --inputmethod plasma-keyboard"

out=$(TICKTOCK_KEYBOARD_PRESENT=1 run sh "$WRAPPER" --drm 2>/dev/null)
check "keyboard: no variable" "$out" "show-always: unset"
check "keyboard: config dirs unchanged" "$out" "config-dirs: /etc/xdg"
check "keyboard: Plasma Keyboard still the input method" "$out" "args: --drm --inputmethod plasma-keyboard"

out=$(TICKTOCK_KEYBOARD_PRESENT=0 run sh "$WRAPPER" --inputmethod /usr/bin/other-keyboard --drm 2>/dev/null)
check "the caller's input method stays" "$out" "args: --inputmethod /usr/bin/other-keyboard --drm"
out=$(TICKTOCK_KEYBOARD_PRESENT=0 run sh "$WRAPPER" --inputmethod=other 2>/dev/null)
check "the caller's input method stays (=)" "$out" "args: --inputmethod=other"

out=$(TOOL_OVERRIDE="$dir/broken-tool" run sh "$WRAPPER" --drm 2>/dev/null)
check "udev unreadable: KWin starts unchanged" "$out" "show-always: unset"
check "udev unreadable: config dirs unchanged" "$out" "config-dirs: /etc/xdg"

# The real tool answers on this machine (any verdict) and lists devices.
"$TOOL" --list >"$dir/list" 2>&1
status=$?
case $status in
    0 | 1)
        echo "ok: keyboard-present answers ($status)"
        grep -q '^verdict: ' "$dir/list" || { echo "FAIL: no verdict line"; fail=1; }
        ;;
    2)
        # A container without libudev: said, not failed.
        if grep -q 'cannot load libudev' "$dir/list"; then
            echo "note: no libudev here; keyboard-present says so and exits 2"
        else
            echo "FAIL: keyboard-present exit 2:"; cat "$dir/list"; fail=1
        fi
        ;;
    *) echo "FAIL: keyboard-present exit $status:"; cat "$dir/list"; fail=1 ;;
esac
# The machine comes from DMI: a Steam Deck's is named in --list.
mkdir -p "$dir/dmi"
echo Valve >"$dir/dmi/sys_vendor"
echo Galileo >"$dir/dmi/product_name"
if TICKTOCK_DMI_DIR="$dir/dmi" "$TOOL" --list 2>&1 | grep -qxF "machine: Valve Galileo (a handheld with no keyboard on its built-in keyboard port)"; then
    echo "ok: keyboard-present names a Steam Deck"
elif TICKTOCK_DMI_DIR="$dir/dmi" "$TOOL" --list 2>&1 | grep -q 'cannot load libudev'; then
    echo "note: no libudev here; the machine line was not checked"
else
    echo "FAIL: no machine line for a Steam Deck:"; TICKTOCK_DMI_DIR="$dir/dmi" "$TOOL" --list 2>&1 | head -3; fail=1
fi
TICKTOCK_KEYBOARD_PRESENT=0 "$TOOL"; [ $? = 1 ] || { echo "FAIL: forced 0"; fail=1; }
TICKTOCK_KEYBOARD_PRESENT=1 "$TOOL"; [ $? = 0 ] || { echo "FAIL: forced 1"; fail=1; }
"$TOOL" --bogus 2>/dev/null; [ $? = 2 ] || { echo "FAIL: bad argument"; fail=1; }
exit $fail
