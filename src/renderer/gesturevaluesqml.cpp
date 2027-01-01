// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "gesturevaluesqml.h"

GestureValuesQml::GestureValuesQml(QObject *parent)
    : QObject(parent)
    , m_values(ticktock::input::gestureValues())
{
}

#include "moc_gesturevaluesqml.cpp"
