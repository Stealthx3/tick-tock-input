// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "keyboardrule.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <sstream>

namespace ticktock::input
{

namespace
{

std::string value(const DeviceProperties &device, const std::string &key)
{
    const auto it = device.find(key);
    return it == device.end() ? std::string() : it->second;
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
        return char(std::tolower(c));
    });
    return s;
}

// The USB vendor: PRODUCT ("3/28de/1205/111": bus/vendor/product/version, hex,
// as the kernel's input device reports it, uinput devices included), else
// ID_VENDOR_ID from the USB parent.
std::string vendorOf(const DeviceProperties &device)
{
    const std::string product = value(device, "PRODUCT");
    const auto first = product.find('/');
    if (first != std::string::npos) {
        const auto second = product.find('/', first + 1);
        std::string vendor = lower(product.substr(first + 1, second == std::string::npos ? std::string::npos : second - first - 1));
        vendor.erase(0, std::min(vendor.find_first_not_of('0'), vendor.size()));
        if (!vendor.empty()) {
            return vendor;
        }
    }
    std::string vendor = lower(value(device, "ID_VENDOR_ID"));
    vendor.erase(0, std::min(vendor.find_first_not_of('0'), vendor.size()));
    return vendor;
}

// KEY_1..KEY_0, KEY_Q..KEY_P, KEY_A..KEY_L (linux/input-event-codes.h).
struct KeyRange {
    int first;
    int last;
    const char *name;
};
constexpr KeyRange letterAndNumberKeys[] = {
    {2, 11, "number keys (KEY_1 to KEY_0)"},
    {16, 25, "letter keys (KEY_Q to KEY_P)"},
    {30, 38, "letter keys (KEY_A to KEY_L)"},
};

}

bool bitmapHasKey(const std::string &bitmap, int code, int wordBits)
{
    if (code < 0 || wordBits <= 0 || wordBits > 64) {
        return false;
    }
    std::vector<std::string> words;
    std::istringstream in(bitmap);
    for (std::string w; in >> w;) {
        words.push_back(w);
    }
    const std::size_t index = std::size_t(code / wordBits); // from the lowest word
    if (index >= words.size()) {
        return false;
    }
    const std::string &word = words[words.size() - 1 - index];
    if (word.size() > 16 || word.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) {
        return false;
    }
    const unsigned long long bits = std::strtoull(word.c_str(), nullptr, 16);
    return (bits >> (code % wordBits)) & 1ULL;
}

const HandheldModel *handheldWithoutBuiltInKeyboard(const MachineInfo &machine)
{
    for (const HandheldModel &model : handheldsWithoutBuiltInKeyboard) {
        if (machine.vendor == model.vendor && machine.product == model.product) {
            return &model;
        }
    }
    return nullptr;
}

KeyboardVerdict judgeKeyboard(const DeviceProperties &device, int wordBits)
{
    return judgeKeyboard(device, MachineInfo{}, wordBits);
}

KeyboardVerdict judgeKeyboard(const DeviceProperties &device, const MachineInfo &machine, int wordBits)
{
    if (value(device, "ID_INPUT_KEYBOARD") != "1") {
        return {false, "not a keyboard (no ID_INPUT_KEYBOARD)"};
    }
    // uinput devices have no parent, so they sit in /devices/virtual/input.
    // Not all of /devices/virtual: Bluetooth LE keyboards come through uhid,
    // in /devices/virtual/misc/uhid, and are real.
    const std::string product = value(device, "PRODUCT");
    if (value(device, "DEVPATH").rfind("/devices/virtual/input/", 0) == 0 || product.rfind("6/", 0) == 0) {
        return {false, "virtual device (uinput or another software device)"};
    }
    if (value(device, "ID_INPUT_JOYSTICK") == "1") {
        return {false, "joystick or game controller"};
    }
    if (vendorOf(device) == "28de") {
        return {false, "Valve device (vendor 28de): a built-in or Steam controller"};
    }
    if (value(device, "ID_INPUT_MOUSE") == "1") {
        return {false, "a mouse that also reports keys on its node"};
    }
    // The built-in keyboard port: i8042, bus 0x11 in PRODUCT.
    if (value(device, "DEVPATH").rfind("/devices/platform/i8042/", 0) == 0 || product.rfind("11/", 0) == 0) {
        if (const HandheldModel *handheld = handheldWithoutBuiltInKeyboard(machine)) {
            return {false, std::string("built-in keyboard port of a ") + handheld->name + ", which has no keyboard there"};
        }
    }
    const std::string key = value(device, "KEY");
    for (const KeyRange &range : letterAndNumberKeys) {
        for (int code = range.first; code <= range.last; ++code) {
            if (!bitmapHasKey(key, code, wordBits)) {
                return {false, std::string("lacks ") + range.name};
            }
        }
    }
    return {true, "keyboard with letter and number keys"};
}

bool anyRealKeyboard(const std::vector<DeviceProperties> &devices, const MachineInfo &machine, int wordBits)
{
    return std::any_of(devices.begin(), devices.end(), [&](const DeviceProperties &d) {
        return judgeKeyboard(d, machine, wordBits).counts;
    });
}

bool anyRealKeyboard(const std::vector<DeviceProperties> &devices, int wordBits)
{
    return anyRealKeyboard(devices, MachineInfo{}, wordBits);
}

}
