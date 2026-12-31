// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The rule "a real keyboard is connected", for showing the on-screen keyboard
// by itself when none is (proposal of 2026-12-31, approved by the maintainer).
// It reads one input device's udev properties, as `udevadm info` lists them
// for /dev/input/eventN, with the parent inputN's KEY, PRODUCT and NAME added.
// Standard C++ only; the host layer reads udev (src/host/keyboard).
//
// A device counts when all of these hold:
//   - udev calls it a keyboard (ID_INPUT_KEYBOARD=1);
//   - it is not on the virtual bus: uinput and other software devices
//     (DEVPATH under /devices/virtual/input, or BUS_VIRTUAL in PRODUCT).
//     Bluetooth LE keyboards, which come through uhid
//     (/devices/virtual/misc/uhid), still count;
//   - it is not a joystick or game controller (ID_INPUT_JOYSTICK=1);
//   - it is not from Valve (USB vendor 28de): a handheld's built-in controller
//     in its mouse-and-keyboard mode reports nearly a full keyboard;
//   - it is not a mouse on the same node (ID_INPUT_MOUSE=1): wireless mice
//     with extra buttons often report a full keyboard there (the maintainer's
//     decision, 2026-12-31). Each node is judged alone, so a keyboard whose
//     mouse or touchpad has a node of its own still counts. A touchpad on the
//     keyboard's node (ID_INPUT_TOUCHPAD) does not leave it out: no mouse
//     reports one;
//   - it is not the built-in keyboard port (i8042) of a handheld that has no
//     keyboard there (handheldsWithoutBuiltInKeyboard): the port reports a
//     laptop's full key map, so only the machine (DMI) tells them apart;
//   - it has letter and number keys: KEY_Q to KEY_P, KEY_A to KEY_L and KEY_1
//     to KEY_0 are all in its key bitmap. Power buttons, video bus, lid and
//     media-key devices fail this.

#pragma once

#include <map>
#include <string>
#include <vector>

namespace ticktock::input
{

using DeviceProperties = std::map<std::string, std::string>;

struct KeyboardVerdict {
    bool counts = false; ///< A real keyboard.
    std::string reason; ///< Why, in plain words, for logs and `keyboard-present --list`.
};

/// The machine, from DMI (/sys/class/dmi/id/sys_vendor and product_name).
struct MachineInfo {
    std::string vendor;
    std::string product;
};

struct HandheldModel {
    const char *vendor;
    const char *product;
    const char *name;
};

/// Handhelds whose built-in keyboard port (i8042) reports a full keyboard
/// though none is there. A model joins only when a public source shows it
/// has the same phantom keyboard. DMI names as in the Linux kernel's
/// drivers/gpu/drm/drm_panel_orientation_quirks.c.
inline constexpr HandheldModel handheldsWithoutBuiltInKeyboard[] = {
    {"Valve", "Jupiter", "Steam Deck (LCD)"},
    {"Valve", "Galileo", "Steam Deck (OLED)"},
};

/// The table's entry for `machine`, or nullptr.
const HandheldModel *handheldWithoutBuiltInKeyboard(const MachineInfo &machine);

/// Bits in one word of a udev key bitmap: the kernel writes `unsigned long`s.
constexpr int nativeBitmapWordBits = int(sizeof(unsigned long) * 8);

/// Judges one device on `machine`. `wordBits` is the size of a word in the
/// KEY bitmap (property sets from 64-bit machines pass 64).
KeyboardVerdict judgeKeyboard(const DeviceProperties &device, const MachineInfo &machine, int wordBits = nativeBitmapWordBits);
/// The same on a machine that is not in the handheld table.
KeyboardVerdict judgeKeyboard(const DeviceProperties &device, int wordBits = nativeBitmapWordBits);

/// True when any of `devices` counts.
bool anyRealKeyboard(const std::vector<DeviceProperties> &devices, const MachineInfo &machine, int wordBits = nativeBitmapWordBits);
bool anyRealKeyboard(const std::vector<DeviceProperties> &devices, int wordBits = nativeBitmapWordBits);

/// Whether key code `code` is set in a udev KEY bitmap ("1f 0 ff..."): hex
/// words separated by spaces, the highest word first.
bool bitmapHasKey(const std::string &bitmap, int code, int wordBits = nativeBitmapWordBits);

}
