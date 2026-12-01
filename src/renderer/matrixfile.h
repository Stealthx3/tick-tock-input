// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Where the installed matrix is, and how its rows read in QML: shared by
// PieInputArea and the ModuleInfo singleton.

#pragma once

#include <QString>
#include <QVariantMap>

#include <input.h>

namespace ticktock::input::qml
{
/// TICKTOCK_INPUT_MATRIX, or the installed desktop-release1.json; empty when neither.
QString defaultMatrixPath();
/// PieController.Mode for a mode: 0 node chain, 1 child ring.
inline int controllerMode(PieMode mode)
{
    return mode == PieMode::ChildRing ? 1 : 0;
}
/// The row's pie mode as PieController.Mode, or -1 when the matrix has no such row.
int modeFor(const Matrix *matrix, const QString &input);
/// The row's hold timing as {ms, tolerance, isGuess, note}, or an empty map.
QVariantMap holdTiming(const Matrix *matrix, const QString &input);
}
