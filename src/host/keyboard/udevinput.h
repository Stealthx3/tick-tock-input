// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The input devices udev knows, for the keyboard rule (src/core/keyboardrule.h).
// libudev is loaded when first needed (libudev.so.1, which every systemd
// system has), so the build needs no udev headers and the greeter's tool
// starts with no Qt. No root: udev's database is readable by everyone.

#pragma once

#include <keyboardrule.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace ticktock::input
{

class Udev
{
public:
    Udev();
    ~Udev();
    Udev(const Udev &) = delete;
    Udev &operator=(const Udev &) = delete;

    /// libudev loaded and a context made.
    bool ok() const;
    /// What went wrong, when !ok().
    std::string error() const;

    /// Every /dev/input/event* device: its udev properties, with DEVNAME, and
    /// the parent input device's KEY, PRODUCT and NAME. Empty on error.
    std::optional<std::vector<DeviceProperties>> inputDevices();

    /// Starts listening for input devices coming and going; returns the
    /// socket to watch (non-blocking), or -1.
    int startMonitor();
    /// Takes the waiting hot-plug events; true when one was an input device.
    bool drainMonitor();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

/// The machine from DMI (sys_vendor, product_name), readable by everyone.
/// TICKTOCK_DMI_DIR reads another folder (tests).
MachineInfo readMachine();

/// The verdict the environment forces, for tests and nested sessions:
/// TICKTOCK_KEYBOARD_PRESENT=1 (a keyboard) or 0 (none). Empty when unset.
std::optional<bool> forcedKeyboardPresence();

}
