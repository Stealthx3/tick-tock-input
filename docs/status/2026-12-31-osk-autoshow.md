# The on-screen keyboard by itself when no keyboard is connected (2026-12-31, branch `feat/osk-autoshow`)

**Status:** ready for review. This is tick-tock-input's part of the proposal the maintainer approved on 2026-12-31 (show Plasma Keyboard when no keyboard is connected). How it works: [docs/onscreen-keyboard.md](../onscreen-keyboard.md).

## What was done

- **The rule** "a real keyboard is connected" (`src/core/keyboardrule.{h,cpp}`, standard C++). udev keyboard with letter and number keys; not uinput; not a joystick; not Valve (28de); not a mouse on the same node; not the built-in keyboard port of a handheld listed by DMI (Steam Deck LCD and OLED). Bluetooth LE keyboards, which come through uhid, count.
- **`keyboard-present`** (`<libexecdir>/tick-tock/keyboard-present`). Exit 0, 1 or 2, and `--list`. libudev is loaded at run time, so the build needs no udev headers and the tool starts without Qt.
- **`greeter-compositor`** (`<libexecdir>/tick-tock/greeter-compositor`, POSIX sh) for SDDM's `CompositorCommand`. With no keyboard, it sets KWin 6.6's `KWIN_IM_SHOW_ALWAYS=1` and puts a `kwinrc` with `VirtualKeyboardMode=2` first in `XDG_CONFIG_DIRS` for KWin 6.7 and later (`<datadir>/tick-tock/greeter-osk/kwinrc`). It adds `--inputmethod plasma-keyboard` unless one was given.
- **`keyboard-watcher`** (`<libexecdir>/tick-tock/keyboard-watcher`), a small process of its own. This project has no input process that runs for the whole session: its host parts are KWin scripts and a prototype. It follows udev hot-plug and sets KWin's `mode` (6.7+) or `enabled` (6.6), keeping the user's value and putting it back. It adds the AT-SPI fallback for XWayland apps. It owns `org.ticktock.KeyboardWatcher` and exits 1 when another run owns it. `--restore` puts a crashed run's value back.

## Found on the way

- **`mode` came in KWin 6.7.0, not 6.8.** It replaced `enabled` (KWin commit 0dfd7c30). 6.7 and later have no `enabled` and ignore `KWIN_IM_SHOW_ALWAYS`. So that variable alone cannot work on a 6.7+ login screen, which explains the community reports in the proposal. The wrapper sets both releases' switches.
- **KWin's environment cannot be read:** `kwin_wayland` has file capabilities, so `/proc/<pid>/environ` belongs to root. The watcher reads the variable from the user's `plasma-kwin_wayland.service` instead (then its own environment).
- **`forceActivate()`:** on KWin 6.6 and 6.7 the panel shows only once KWin's own "should show" check has let it (`allow()`). It works here because the variable or `mode` 2 is in place whenever no keyboard is connected. KWin 6.8 lets `forceActivate()` show it alone.
- **The Steam Deck's built-in keyboard port** ("AT Translated Set 2 keyboard", i8042) reports a laptop's full key map. The first version of this branch relied on a wrong note that it had only a few keys, and would have counted it, so auto-show would never have started on the Deck. Now the machine decides: on a machine whose DMI names are in a small table of handhelds (Valve Jupiter and Galileo, as in the Linux kernel's DMI quirks), that port does not count. On every other machine it counts as a laptop's keyboard.
- **A mouse that also reports a keyboard on its node** no longer counts (the maintainer's decision, 2026-12-31). Wireless mice with extra buttons do this. The cost: a keyboard whose built-in touchpad reports as a mouse on the keyboard's own node is not counted either, so the on-screen keyboard shows on every field there. A touchpad on the keyboard's node (`ID_INPUT_TOUCHPAD`) does not leave the keyboard out.
- **A mode picked in the Timepiece's pie lasts for the session only.** At the next login with no keyboard, the watcher sets "any input" again (`userChoiceAtTheNextLogin` pins this). No lasting setting was built.

## Tests

- New: `core.keyboard-rule`, `host.keyboard-watcher` and `host.greeter-compositor` (docs/onscreen-keyboard.md, "Tests").
- The fixtures: the Steam Deck's four nodes and the wireless mouse are values read from real devices. The others are written by hand after typical `udevadm` output (the test file says which). The first version's "handheld volume keys" and its Deck controller key map were made up from a wrong note and are gone.
- The whole build and test suite pass in the `arch-plasma` image (KWin 6.8.4) and the `ubuntu-plasma` image (KWin 6.6.7). The Plasma-free build passes too.
- **Live, in headless nested KWin sessions** with their own D-Bus and config folders. The Dell was unreachable. Each check used Plasma Keyboard, a full-screen Qt window with a text field, KWin's fake input for the mouse and Tab, and the watcher with its file stand-in for plugging in.
  - KWin 6.6.7 (Ubuntu 26.04, started with `KWIN_IM_SHOW_ALWAYS=1`):
    - With a keyboard: `enabled` off, and Tab to the field shows nothing.
    - With no keyboard: `enabled` on, and Tab to the field and a mouse click in it each show the keyboard. Clicking a button hides it.
    - A GTK 3 entry under XWayland: the AT-SPI focus event led to `forceActivate()`, and the keyboard showed.
    - Plugging in and out followed. When the watcher ended, `enabled` went back to the user's value.
  - KWin 6.8.4 (Arch, Plasma Keyboard 6.8.4):
    - With a keyboard: `mode` stays 1, and Tab shows nothing.
    - With no keyboard: `mode` 2, and Tab and a mouse click show the keyboard.
    - The old value came back when the watcher ended.
    - `forceActivate()` called on an XWayland window showed the keyboard. In that container, though, neither X11 test app sent AT-SPI focus events, so there the whole fallback chain is checked only by the unit test.
  - `greeter-compositor` on both releases: with no keyboard, 6.6.7's `willShowOnActive()` and 6.8.4's `mode` 2 say the keyboard shows on any input. With a keyboard, neither does. Plasma Keyboard was KWin's input method in both.

- **On the Steam Deck OLED itself** (Fedora 45, `keyboard-present` built for Fedora 45 and run from `~/tt-work`, read-only), with a USB keyboard plugged in, `--list` named the machine as a handheld and answered "present". Only the USB keyboard's node counted. The built-in keyboard port was left out for the machine, the controller's keyboard node for Valve, and a mouse that reports keys for being a mouse.

## Open points

- A hand check on the Steam Deck (Fedora 45) in a session: the USB keyboard out (expect "none"), the lock screen, and SDDM with the wrapper.
- Typing through the shown keyboard was not checked in these sessions, only that it shows.
- Each change of `mode` on KWin 6.7+ makes KWin ask plasmashell for an on-screen notice ("virtual keyboard mode changed"). So one may show when the session starts with no keyboard, and on each plug or unplug. Not checked, since these sessions ran no plasmashell.
- On KWin 6.6 with a keyboard connected, the watcher turns `enabled` off (KWin started with the variable would otherwise show the keyboard on every field). The Timepiece's "Show keyboard" then needs to turn `enabled` on first. On 6.7+ nothing changes for it.
- No lasting way to turn auto-show off (see above).

## Interface needs (tick-tock-shell)

- Package `keyboard-present`, `greeter-compositor`, `keyboard-watcher` and `<datadir>/tick-tock/greeter-osk/kwinrc`.
- Start `keyboard-watcher` in the Tick-Tock session only, like the other components: an autostart entry with `Exec=tick-tock-autostart <libexecdir>/tick-tock/keyboard-watcher`, and the restart drop-in. Exit 1 means another run owns the name. It must stop before KWin, so it can put the user's value back. Check the unit ordering; this was not checked here.
- KWin 6.6 only: `KWIN_IM_SHOW_ALWAYS=1` in a drop-in's `Environment=` on `plasma-kwin_wayland.service`, Tick-Tock session only. The watcher reads it from there.
- Optional: run `keyboard-watcher --restore` from the plain-Plasma leftovers script, so a crashed Tick-Tock session's value is put back before a plain Plasma login.
- Development units: SDDM's `CompositorCommand=<libexecdir>/tick-tock/greeter-compositor <the distribution's usual KWin arguments>`. SDDM's `[General] InputMethod` likely has to stay empty, not `qtvirtualkeyboard`, so the greeter's Qt uses Wayland text input. Not checked here.
