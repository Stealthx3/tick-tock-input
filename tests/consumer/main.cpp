// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include <ticktock_input.h>

#include <cstdio>

int main()
{
    const auto v = ticktock::input::version();
    std::printf("found tick-tock-input %.*s\n", int(v.size()), v.data());
    return v.empty() ? 1 : 0;
}
