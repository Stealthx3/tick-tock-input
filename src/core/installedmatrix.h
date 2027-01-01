// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The matrix file a program reads, and the device whose rows apply in it.

#pragma once

#include "input.h"

#include <string>

namespace ticktock::input
{

/// TICKTOCK_INPUT_MATRIX, or the installed desktop-release1.json; empty when neither.
std::string installedMatrixPath();

/// The device whose rows apply (format 16's `devices`). TICKTOCK_INPUT_DEVICE
/// says: "desktop", "pc-handheld", or "auto", which asks isHandheld(). Unset
/// it is DefaultRowsDevice.
std::string rowsDevice();

/// PC handhelds keep the desktop's rows until every surface that opens a pie
/// takes its mode from the matrix: several write the node chain themselves
/// (docs/matrix-data.md, "Devices"). "auto" then turns the handheld's on.
inline constexpr const char *DefaultRowsDevice = "desktop";

/// Reads the matrix file at `path` and puts rowsDevice()'s rows in place. An
/// unreadable file is an error that names it.
MatrixReadResult readMatrixFile(const std::string &path);

/// The same for installedMatrixPath().
MatrixReadResult readInstalledMatrix();

}
