// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "matrixfile.h"

#include <QStandardPaths>

namespace ticktock::input::qml
{
QString defaultMatrixPath()
{
    if (const QByteArray env = qgetenv("TICKTOCK_INPUT_MATRIX"); !env.isEmpty()) {
        return QString::fromLocal8Bit(env);
    }
    return QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("tick-tock/input/desktop-release1.json"));
}

int modeFor(const Matrix *matrix, const QString &input)
{
    const MatrixRow *row = matrix ? matrix->row(input.toStdString()) : nullptr;
    return row ? controllerMode(row->mode) : -1;
}

QVariantMap holdTiming(const Matrix *matrix, const QString &input)
{
    const HoldTiming *h = matrix ? matrix->holdTiming(input.toStdString()) : nullptr;
    if (!h) {
        return {};
    }
    return {{QStringLiteral("ms"), h->ms},
            {QStringLiteral("tolerance"), h->tolerance},
            {QStringLiteral("isGuess"), h->isGuess},
            {QStringLiteral("note"), QString::fromStdString(h->note)}};
}
}
