// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "installedmatrix.h"
#include "gesturevalues.h"
#include "handheld.h"

#include <QFile>
#include <QStandardPaths>

#include <cstdlib>

namespace ticktock::input
{

std::string installedMatrixPath()
{
    if (const QByteArray env = qgetenv("TICKTOCK_INPUT_MATRIX"); !env.isEmpty()) {
        return QString::fromLocal8Bit(env).toStdString();
    }
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("tick-tock/input/desktop-release1.json")).toStdString();
}

std::string rowsDevice()
{
    const char *env = std::getenv("TICKTOCK_INPUT_DEVICE");
    std::string device = env && *env ? env : DefaultRowsDevice;
    if (device == "auto") {
        device = isHandheld() ? HandheldDevice : DesktopDevice;
    }
    return device;
}

MatrixReadResult readMatrixFile(const std::string &path)
{
    MatrixReadResult r;
    QFile f(QString::fromStdString(path));
    if (path.empty() || !f.open(QIODevice::ReadOnly)) {
        r.errors.push_back("cannot read the input matrix " + (path.empty() ? std::string("(not installed)") : path));
        return r;
    }
    r = readMatrix(f.readAll().toStdString());
    if (r.matrix) {
        r.matrix->useDevice(rowsDevice()); // one this file does not have leaves its first device's rows
    }
    for (std::string &error : r.errors) {
        error = path + ": " + error;
    }
    return r;
}

MatrixReadResult readInstalledMatrix()
{
    return readMatrixFile(installedMatrixPath());
}

const GestureValues &gestureValues()
{
    static const GestureValues values = [] {
        const MatrixReadResult r = readInstalledMatrix();
        if (!r.matrix) {
            qWarning("tick-tock-input: %s; using the built-in gesture values", r.errors.front().c_str());
        }
        return r.matrix ? r.matrix->values : GestureValues{};
    }();
    return values;
}

}
