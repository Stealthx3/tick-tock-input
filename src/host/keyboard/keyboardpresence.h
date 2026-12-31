// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Whether a real keyboard is connected (src/core/keyboardrule.h), kept up to
// date with udev's hot-plug events.
//
// For tests and nested sessions, which have no input devices of their own:
//   TICKTOCK_KEYBOARD_PRESENT=1 or 0 fixes the answer;
//   TICKTOCK_KEYBOARD_PRESENT_FILE=<file> reads it from a file holding 1 or 0,
//   again whenever the file changes (a stand-in for plugging in).

#pragma once

#include <QObject>
#include <QStringList>

#include <keyboardrule.h>

#include <memory>

class QFileSystemWatcher;
class QSocketNotifier;
class QTimer;

namespace ticktock::input
{
class Udev;
}

class KeyboardPresence : public QObject
{
    Q_OBJECT

public:
    explicit KeyboardPresence(QObject *parent = nullptr);
    ~KeyboardPresence() override;

    /// False when udev cannot be read and nothing forces an answer.
    bool ok() const
    {
        return m_ok;
    }
    bool present() const
    {
        return m_present;
    }

Q_SIGNALS:
    void presentChanged(bool present);

private:
    void check();
    void checkFile();

    std::unique_ptr<ticktock::input::Udev> m_udev;
    QSocketNotifier *m_notifier = nullptr;
    QTimer *m_settle = nullptr;
    QFileSystemWatcher *m_fileWatcher = nullptr;
    QString m_file;
    QStringList m_counted;
    ticktock::input::MachineInfo m_machine;
    bool m_ok = false;
    bool m_present = true;
};
