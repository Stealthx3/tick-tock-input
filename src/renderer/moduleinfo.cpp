// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "moduleinfo.h"
#include "matrixfile.h"

#include <QFile>

#include <ticktock_input.h>

using namespace ticktock::input;

ModuleInfo::ModuleInfo(QObject *parent)
    : QObject(parent)
{
}

ModuleInfo::~ModuleInfo() = default;

QString ModuleInfo::coreVersion() const
{
    const auto v = ticktock::input::version();
    return QString::fromUtf8(v.data(), static_cast<qsizetype>(v.size()));
}

QString ModuleInfo::lastError() const
{
    return m_lastError;
}

const Matrix *ModuleInfo::matrix()
{
    // Read once, when first asked: the installed file does not change under
    // a running session.
    if (!m_loaded) {
        m_loaded = true;
        const QString path = qml::defaultMatrixPath();
        QFile f(path);
        if (path.isEmpty() || !f.open(QIODevice::ReadOnly)) {
            m_lastError = QStringLiteral("cannot read the input matrix %1").arg(path.isEmpty() ? QStringLiteral("(not installed)") : path);
        } else if (MatrixReadResult r = readMatrix(f.readAll().toStdString()); r.matrix) {
            m_matrix = std::make_unique<Matrix>(std::move(*r.matrix));
        } else {
            m_lastError = path + QStringLiteral(": ") + QString::fromStdString(r.errors.front());
        }
        if (!m_lastError.isEmpty()) {
            qWarning("ModuleInfo: %s", qPrintable(m_lastError));
            Q_EMIT lastErrorChanged();
        }
    }
    return m_matrix.get();
}

int ModuleInfo::modeFor(const QString &input)
{
    return qml::modeFor(matrix(), input);
}

QVariantMap ModuleInfo::holdTiming(const QString &input)
{
    return qml::holdTiming(matrix(), input);
}

#include "moc_moduleinfo.cpp"
