// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Whether this machine is a PC handheld, such as a Steam Deck: the one place
// that knows, for the keyboard rule (keyboardrule.h), the matrix's device
// (installedmatrix.h) and any component that asks. The machine says so by its
// DMI names, which everyone may read. Standard C++ only.

#pragma once

#include <string>

namespace ticktock::input
{

/// The machine, from DMI (/sys/class/dmi/id/sys_vendor and product_name).
struct MachineInfo {
    std::string vendor;
    std::string product;
};

struct HandheldModel {
    const char *vendor;
    const char *product;
    const char *name;
    /// Its built-in keyboard port (i8042) reports a full keyboard though none
    /// is there. Set only when a public source shows it.
    bool phantomKeyboard;
};

/// The handhelds known. DMI names as in the Linux kernel's
/// drivers/gpu/drm/drm_panel_orientation_quirks.c.
inline constexpr HandheldModel handhelds[] = {
    {"Valve", "Jupiter", "Steam Deck (LCD)", true},
    {"Valve", "Galileo", "Steam Deck (OLED)", true},
};

/// The table's entry for `machine`, or nullptr.
const HandheldModel *handheldModel(const MachineInfo &machine);

/// This machine, from DMI. TICKTOCK_DMI_DIR reads another folder (tests).
MachineInfo readMachine();

/// Whether this machine is a PC handheld. TICKTOCK_HANDHELD=1 or 0 forces the
/// answer (tests, nested sessions). Read afresh at each call.
bool isHandheld();

}
