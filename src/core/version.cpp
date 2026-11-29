// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ticktock_input.h"
#include "ticktock_input_version.h"

namespace ticktock::input
{
std::string_view version() noexcept
{
    return TICKTOCK_INPUT_VERSION_STRING;
}
}
