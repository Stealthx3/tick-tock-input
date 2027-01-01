// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// The org.ticktock.input module's singleton: the core version, and the
// installed matrix's rows for code outside a PieInputArea, such as a host that
// opens a pie from its own surface and needs the input's mode (rule 1.9).

#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>
#include <qqmlregistration.h>

#include <memory>

namespace ticktock::input
{
struct Matrix;
}

class ModuleInfo : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString coreVersion READ coreVersion CONSTANT)
    /// Why the installed matrix could not be read; empty when it was.
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)
    /// This machine is a PC handheld, such as a Steam Deck (handheld.h). It
    /// says nothing about the rows in use: see `device`.
    Q_PROPERTY(bool handheld READ handheld CONSTANT)
    /// The device whose matrix rows are in use, as modeFor() answers:
    /// "desktop" or "pc-handheld" (format 16, installedmatrix.h). Empty with
    /// no matrix.
    Q_PROPERTY(QString device READ device CONSTANT)

public:
    explicit ModuleInfo(QObject *parent = nullptr);
    ~ModuleInfo() override;

    QString coreVersion() const;
    QString lastError() const;
    bool handheld() const;
    QString device();

    /// The installed matrix row's pie mode as PieController.Mode (0 node
    /// chain, 1 child ring), or -1 when there is no row for `input` (or no
    /// matrix: see lastError). `input` is a row name: "mouse", "touchpad",
    /// "keyboard", "pen", "touch-screen".
    Q_INVOKABLE int modeFor(const QString &input);
    /// The installed matrix row's press and hold timing (format 4): {ms,
    /// tolerance, isGuess, note}, or an empty map when it has none.
    Q_INVOKABLE QVariantMap holdTiming(const QString &input);

Q_SIGNALS:
    void lastErrorChanged();

private:
    const ticktock::input::Matrix *matrix();

    std::unique_ptr<ticktock::input::Matrix> m_matrix;
    bool m_loaded = false;
    QString m_lastError;
};
