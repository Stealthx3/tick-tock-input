// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "handheld.h"

#include <cstdlib>
#include <fstream>

namespace ticktock::input
{

namespace
{
std::string firstLine(const std::string &path)
{
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    while (!line.empty() && (line.back() == ' ' || line.back() == '\r' || line.back() == '\t')) {
        line.pop_back();
    }
    return line;
}
}

const HandheldModel *handheldModel(const MachineInfo &machine)
{
    for (const HandheldModel &model : handhelds) {
        if (machine.vendor == model.vendor && machine.product == model.product) {
            return &model;
        }
    }
    return nullptr;
}

MachineInfo readMachine()
{
    const char *dir = std::getenv("TICKTOCK_DMI_DIR");
    const std::string base = dir && *dir ? dir : "/sys/class/dmi/id";
    return {firstLine(base + "/sys_vendor"), firstLine(base + "/product_name")};
}

bool isHandheld()
{
    if (const char *forced = std::getenv("TICKTOCK_HANDHELD")) {
        const std::string value = forced;
        if (value == "1" || value == "0") {
            return value == "1";
        }
    }
    return handheldModel(readMachine()) != nullptr;
}

}
