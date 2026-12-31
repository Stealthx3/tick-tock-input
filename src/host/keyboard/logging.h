// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QLoggingCategory>

// Every decision the keyboard watcher makes, at info level (the journal);
// QT_LOGGING_RULES="org.ticktock.input.keyboard.debug=true" adds the rest.
Q_DECLARE_LOGGING_CATEGORY(lcKeyboard)
