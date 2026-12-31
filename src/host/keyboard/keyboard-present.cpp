// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// keyboard-present: is a real keyboard connected? (src/core/keyboardrule.h)
//
//   keyboard-present          exit 0: a real keyboard is present
//                             exit 1: none
//                             exit 2: error (udev cannot be read)
//   keyboard-present --list   also print each input device with its verdict
//                             and the reason
//
// TICKTOCK_KEYBOARD_PRESENT=1 or 0 forces the answer (tests, nested sessions).
// The greeter's compositor wrapper runs it before KWin starts; standard C++
// only, so it starts fast.

#include "udevinput.h"

#include <cstdio>
#include <cstring>

using namespace ticktock::input;

namespace
{
std::string get(const DeviceProperties &p, const char *key)
{
    const auto it = p.find(key);
    return it == p.end() ? std::string() : it->second;
}

int usage(FILE *to)
{
    std::fprintf(to,
                 "Usage: keyboard-present [--list]\n"
                 "Exit 0 when a real keyboard is connected, 1 when none is, 2 on error.\n"
                 "  --list  print each input device with its verdict and reason\n"
                 "TICKTOCK_KEYBOARD_PRESENT=1 or 0 forces the answer.\n");
    return to == stdout ? 0 : 2;
}
}

int main(int argc, char **argv)
{
    bool list = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--list") == 0) {
            list = true;
        } else if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            return usage(stdout);
        } else {
            std::fprintf(stderr, "keyboard-present: unknown argument %s\n", argv[i]);
            return usage(stderr);
        }
    }

    if (const auto forced = forcedKeyboardPresence()) {
        if (list) {
            std::printf("TICKTOCK_KEYBOARD_PRESENT=%d forces the answer\n", *forced ? 1 : 0);
            std::printf("verdict: %s\n", *forced ? "a real keyboard is present" : "no real keyboard");
        }
        return *forced ? 0 : 1;
    }

    Udev udev;
    const auto devices = udev.inputDevices();
    if (!devices) {
        std::fprintf(stderr, "keyboard-present: %s\n", udev.error().c_str());
        return 2;
    }
    const MachineInfo machine = readMachine();
    if (list) {
        const HandheldModel *handheld = handheldWithoutBuiltInKeyboard(machine);
        std::printf("machine: %s %s%s\n", machine.vendor.empty() ? "(unknown)" : machine.vendor.c_str(), machine.product.c_str(),
                    handheld ? " (a handheld with no keyboard on its built-in keyboard port)" : "");
    }
    bool present = false;
    for (const DeviceProperties &device : *devices) {
        const KeyboardVerdict verdict = judgeKeyboard(device, machine);
        present = present || verdict.counts;
        if (list) {
            std::string name = get(device, "NAME");
            if (name.size() >= 2 && name.front() == '"' && name.back() == '"') {
                name = name.substr(1, name.size() - 2);
            }
            std::printf("%s\t%s\t%s\t%s\n", get(device, "DEVNAME").c_str(), name.empty() ? "(no name)" : name.c_str(),
                        verdict.counts ? "counts" : "does not count", verdict.reason.c_str());
        }
    }
    if (list) {
        std::printf("verdict: %s\n", present ? "a real keyboard is present" : "no real keyboard");
    }
    return present ? 0 : 1;
}
