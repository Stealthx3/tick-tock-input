<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# The on-screen keyboard by itself when no keyboard is connected

When no real keyboard is connected and a text field gets focus, Plasma Keyboard appears. That holds whatever moved the focus there: touch, a controller, a pie, the mouse or Tab. It works in the Tick-Tock session, its lock screen and the login screen. With a keyboard connected, nothing changes. The maintainer approved this on 2026-12-31.

This project has three parts of it, all in `<libexecdir>/tick-tock` (`/usr/libexec/tick-tock` on Fedora, `/usr/lib/<triplet>/libexec/tick-tock` on Debian and Ubuntu). tick-tock-shell starts and wires them.

| Part | What it does |
| --- | --- |
| `keyboard-present` | Says whether a real keyboard is connected. Exit 0: yes; 1: no; 2: udev cannot be read. `--list` prints each input device with its verdict and the reason. |
| `greeter-compositor` | The login screen's compositor, for SDDM's `CompositorCommand`. It runs `keyboard-present`, then starts `kwin_wayland` with the arguments it was given. |
| `keyboard-watcher` | Runs for the whole Tick-Tock session. It follows keyboards being plugged in and out, and tells KWin when to show the on-screen keyboard. |

## When a keyboard counts

The rule is in `src/core/keyboardrule.h`. It reads udev, so it needs no root. A device counts when all of these hold:

- udev calls it a keyboard (`ID_INPUT_KEYBOARD=1`);
- it has letter and number keys (`KEY_Q` to `KEY_P`, `KEY_A` to `KEY_L` and `KEY_1` to `KEY_0`), so power buttons, lid switches, video bus and media-key devices do not count;
- it is not a software device made through uinput (`DEVPATH` under `/devices/virtual/input`, or the virtual bus). Bluetooth LE keyboards come through uhid and still count;
- it is not a joystick or game controller (`ID_INPUT_JOYSTICK=1`);
- it is not from Valve (USB vendor 28de). A handheld's built-in controller in its default mouse-and-keyboard mode reports letter and number keys;
- it is not a mouse on the same device node (`ID_INPUT_MOUSE=1` with `ID_INPUT_KEYBOARD=1`). Wireless mice with extra buttons often report a full keyboard there. The maintainer decided this on 2026-12-31. Each node is judged on its own, so a keyboard whose mouse or touchpad has a node of its own still counts, and so does a laptop's keyboard. A touchpad on the keyboard's own node (`ID_INPUT_TOUCHPAD=1`) does not leave the keyboard out, since no mouse reports one;
- it is not the built-in keyboard port (i8042) of a handheld that has no keyboard there. The Steam Deck's port reports a laptop's full key map, so the key map cannot tell the two apart; the machine's DMI names (`/sys/class/dmi/id/sys_vendor` and `product_name`) do. The handhelds are a small table in `src/core/handheld.h`, which the matrix's device uses too: Valve Jupiter (Steam Deck LCD) and Valve Galileo (Steam Deck OLED), the names the Linux kernel's DMI quirks use. An entry's `phantomKeyboard` is set only when a public source shows it has the same phantom keyboard. On every other machine the port counts, as a laptop's keyboard should.

`keyboard-present --list` prints the machine first, then each device with its reason.

**The known cost of the mouse rule:** a keyboard with a built-in touchpad that reports as a mouse on the keyboard's own node does not count. With only such a keyboard connected, the on-screen keyboard shows on every text field. The user turns that off in the Timepiece's keyboard pie ("Never by itself" or "With touch"). On KWin 6.7 and later that choice lasts across logins until they pick "Always" again (see "In the session"). On KWin 6.6 it lasts for the session only.

`TICKTOCK_KEYBOARD_PRESENT=1` or `0` forces the answer, for tests and nested sessions, which have no input devices of their own. For the watcher, `TICKTOCK_KEYBOARD_PRESENT_FILE=<file>` reads the answer from a file holding `1` or `0`, and reads it again whenever the file changes. Writing to the file stands in for plugging a keyboard in or out.

## What KWin offers, by release

KWin shows its input method when an app turns on Wayland text input, which Qt and GTK apps do when a text field gets focus. It does so only if it thinks the keyboard should show. That depends on the KWin release (checked in KWin's source):

| KWin | Controls | Shows on a mouse, Tab or controller focus when |
| --- | --- | --- |
| 6.6 | D-Bus `enabled` (on or off) | KWin was started with `KWIN_IM_SHOW_ALWAYS=1`. It reads this once, at start. |
| 6.7 and later | D-Bus `mode`: 0 never, 1 touch and pen, 2 any input. `enabled` and `KWIN_IM_SHOW_ALWAYS` are gone. | `mode` is 2. KWin also reads it from `kwinrc` (`[Wayland] VirtualKeyboardMode`) at start. |

KWin 6.7.0 brought `mode` (KWin commit 0dfd7c30, "replace enablement with visibility modes for the virtual keyboard"). Fedora 45's KWin 6.8.4 has it. Ubuntu 26.04's KWin 6.6.7 does not.

## In the session

`keyboard-watcher` decides by the KWin release:

- **KWin 6.7 and later:** with no keyboard, it sets `mode` to 2. When a keyboard comes back, it puts back the value `mode` had before.
- **KWin 6.6:** the Tick-Tock session starts KWin with `KWIN_IM_SHOW_ALWAYS=1`. The watcher then turns `enabled` on when there is no keyboard and off when there is one, since that KWin would otherwise show the keyboard on every field. The watcher finds out whether KWin has the variable from the user's `plasma-kwin_wayland.service` (a drop-in's `Environment=`), then its own environment. If KWin has no such variable, the watcher only turns `enabled` on when there is no keyboard, and puts the old value back when one comes.
  - **Nothing set up, nothing changed:** while KWin has no on-screen keyboard chosen (`available` false, which on 6.6 means only that no input method is set and does not follow `enabled`), the watcher writes nothing, so Plasma shows no notice at login and logout. It applies once `available` turns true.
  - **A keyboard shown by hand turns itself off again:** with a real keyboard connected, the lock screen's button and "Show keyboard" items turn `enabled` on and call `forceActivate()`. Once the keyboard has shown and been hidden again, the watcher turns `enabled` off, or KWin would show it on every field for the rest of the session. The user's own value is still what goes back when the session ends. If the keyboard never shows, `enabled` stays on until the next time it shows and hides: a time limit could turn it off while the lock screen still waits for Plasma Keyboard to start, and leaving it on costs at most one extra appearance. A "Show keyboard" item that also turns `enabled` off after hiding writes the same value, so the two do not fight.

What the user chose is respected:

- If the user changes the value while the watcher manages it (the Timepiece's keyboard pie, Plasma's applet), the user's value stays, and the watcher does not put anything back.
- **On KWin 6.7 and later the choice lasts.** When the user moves `mode` away from the 2 the watcher set ("Never by itself" or "With touch"), the watcher remembers that in its state file and leaves `mode` alone at later logins and at each plug or unplug, and the accessibility fallback stays quiet too. This lasts until the user sets "Always" (2) themselves.
  - "Never by itself" (0) that was already set, for example while a keyboard was connected, is left alone too: no KWin release has it as its default, so someone chose it. "With touch" (1) is the default, so there the watcher cannot know, and sets 2 when no keyboard is connected.
  - "Show keyboard" items set 2 for a moment and put the old value back once the keyboard hides (or after 10 s). So a 2 counts as the user's choice only once it has settled: the keyboard hidden and the value unchanged for 12 s, or as read when the watcher starts at login. Moving away from 2 counts at once, since those items never do that.
  - **Not on KWin 6.6.** There, the way back would be turning `enabled` on, which is also what the lock screen's button does to show the keyboard by hand, and it leaves it on. The two cannot be told apart, so on 6.6 a user's "off" lasts for the session only.
- The watcher puts the user's value back when it ends, when the session ends.
- KWin writes these values to `kwinrc`, so the watcher keeps what to put back, and the remembered choice, in `$XDG_STATE_HOME/tick-tock/keyboard-autoshow.json`. If a session crashes, the next run puts the value right. `keyboard-watcher --restore` does the same with no watcher running: through KWin if KWin runs, otherwise straight into `kwinrc`. It keeps the remembered choice.

**Apps without Wayland text input** (XWayland and X11-only apps) are invisible to KWin's own path. While no keyboard is connected, the watcher listens on the accessibility bus (AT-SPI) for focus moving to editable text. If KWin reports that the active app takes no Wayland text input (`activeClientSupportsTextInput` false), the watcher calls `forceActivate()` and KWin shows a plain keyboard. The watcher listens for one event type and asks one question per focus change, and never walks the accessibility tree. It hears only apps that already send accessibility events. It does not turn accessibility on for every app.

KWin 6.6 and 6.7 show a panel only once KWin itself thinks it should show (`allow()` runs only then). There, `forceActivate()` works because the variable or `mode` 2 is already in place. KWin 6.8 also lets `forceActivate()` show it alone.

**Hiding with a click elsewhere** (checked in nested KWin 6.6.7 and 6.8.4, no keyboard, Plasma Keyboard up):

- A click on the desktop, a surface that takes focus, hides it, and it stays hidden.
- A click on a part of the same window that takes focus (the field loses it) hides it.
- A click on empty window background, where the field keeps its focus, leaves it up. That is the app's choice and KWin's: the field still takes text. The watcher cannot hear pointer clicks under Wayland. Hiding there would need a compiled KWin plugin or a KWin change (an input filter that hides the panel on a click outside the focused text field), which Tick-Tock does not ship.
- A click back in the field brings it up again. That holds after the field lost focus, and also when the field kept focus and the keyboard had been hidden through KWin.

Every decision goes to the journal under the logging category `org.ticktock.input.keyboard`. `QT_LOGGING_RULES="org.ticktock.input.keyboard.debug=true"` adds each device's verdict and each focus change.

## In the login screen

`greeter-compositor` sets both releases' switches when no real keyboard is connected:

- `KWIN_IM_SHOW_ALWAYS=1`, for KWin 6.6;
- a `kwinrc` holding only `[Wayland] VirtualKeyboardMode=2`, put first in `XDG_CONFIG_DIRS`, for KWin 6.7 and later. The greeter user's own `kwinrc` still wins if it sets the key.

Each KWin ignores the other's switch. `--inputmethod plasma-keyboard` is added unless the caller passed an `--inputmethod`. With a keyboard, or when udev cannot be read, KWin starts unchanged. The check runs once, when the login screen starts. A keyboard plugged in while it shows does not hide the on-screen keyboard.

## Tests

- `tick-tock-input.core.keyboard-rule`: the rule against udev property sets. Read from real devices: a Steam Deck OLED's four nodes (built-in keyboard port, the controller's keyboard and mouse nodes, the gamepad) and a wireless mouse with a keyboard on its node. Written by hand after typical `udevadm` output: a USB, a laptop and a Bluetooth LE keyboard, a keyboard with a touchpad on its node, a power button, video bus, lid, a uinput keyboard, Steam's virtual gamepad, a gamepad with keys and a media remote. It checks the Deck with and without a USB keyboard, the Deck's port under a laptop's DMI, and the mouse alone, with a keyboard and on a Deck.
- `tick-tock-input.host.keyboard-watcher`: the watcher against stand-ins for KWin 6.7+ (`mode`) and 6.6 (`enabled`), the user's systemd manager and AT-SPI, on a private session bus. It covers following the keyboard, the user's choice staying and lasting across logins (6.7+), a "Show keyboard" 2-and-back that changes nothing, a keyboard shown by hand turning off again and nothing changing while no keyboard is set up (6.6), crash recovery, `--restore`, the variable read from the KWin unit, and the accessibility fallback.
- `tick-tock-input.host.greeter-compositor`: the wrapper with a stand-in KWin, and `keyboard-present` on the machine it runs on.
