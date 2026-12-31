// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "keyboardpresence.h"
#include "logging.h"
#include "udevinput.h"

#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSocketNotifier>
#include <QTimer>

using namespace Qt::StringLiterals;
using namespace ticktock::input;

KeyboardPresence::KeyboardPresence(QObject *parent)
    : QObject(parent)
{
    if (const auto forced = forcedKeyboardPresence()) {
        m_ok = true;
        m_present = *forced;
        qCInfo(lcKeyboard) << "TICKTOCK_KEYBOARD_PRESENT fixes the answer:" << (m_present ? "a keyboard" : "no keyboard");
        return;
    }
    m_file = qEnvironmentVariable("TICKTOCK_KEYBOARD_PRESENT_FILE");
    if (!m_file.isEmpty()) {
        // Watch the folder too: an editor or `echo >` may replace the file.
        m_fileWatcher = new QFileSystemWatcher(this);
        m_fileWatcher->addPath(QFileInfo(m_file).absolutePath());
        m_fileWatcher->addPath(m_file);
        connect(m_fileWatcher, &QFileSystemWatcher::fileChanged, this, &KeyboardPresence::checkFile);
        connect(m_fileWatcher, &QFileSystemWatcher::directoryChanged, this, &KeyboardPresence::checkFile);
        m_ok = true;
        m_present = true;
        checkFile();
        return;
    }

    m_machine = readMachine();
    if (const HandheldModel *handheld = handheldWithoutBuiltInKeyboard(m_machine)) {
        qCInfo(lcKeyboard).nospace() << "this machine is a " << handheld->name << ": its built-in keyboard port does not count";
    }
    m_udev = std::make_unique<Udev>();
    if (!m_udev->ok()) {
        qCWarning(lcKeyboard) << "cannot read udev:" << QString::fromStdString(m_udev->error());
        return;
    }
    // A device arrives as several udev events (inputN, eventN, mouseN...):
    // look once they have settled.
    m_settle = new QTimer(this);
    m_settle->setSingleShot(true);
    m_settle->setInterval(300);
    connect(m_settle, &QTimer::timeout, this, &KeyboardPresence::check);
    const int fd = m_udev->startMonitor();
    if (fd >= 0) {
        m_notifier = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, [this] {
            if (m_udev->drainMonitor()) {
                m_settle->start();
            }
        });
    } else {
        qCWarning(lcKeyboard) << "no hot-plug events:" << QString::fromStdString(m_udev->error());
    }
    m_ok = true;
    check();
}

KeyboardPresence::~KeyboardPresence() = default;

void KeyboardPresence::check()
{
    const auto devices = m_udev->inputDevices();
    if (!devices) {
        qCWarning(lcKeyboard) << "cannot list input devices:" << QString::fromStdString(m_udev->error());
        return;
    }
    QStringList counted;
    for (const DeviceProperties &device : *devices) {
        const KeyboardVerdict verdict = judgeKeyboard(device, m_machine);
        const auto name = device.find("NAME");
        const auto node = device.find("DEVNAME");
        const QString label = (node != device.end() ? QString::fromStdString(node->second) : u"?"_s) + u' '
            + (name != device.end() ? QString::fromStdString(name->second) : QString());
        qCDebug(lcKeyboard) << label << (verdict.counts ? "counts:" : "does not count:") << QString::fromStdString(verdict.reason);
        if (verdict.counts) {
            counted << label;
        }
    }
    const bool present = !counted.isEmpty();
    if (counted != m_counted) {
        m_counted = counted;
        if (present) {
            qCInfo(lcKeyboard) << "real keyboards:" << counted;
        }
    }
    if (present != m_present) {
        m_present = present;
        Q_EMIT presentChanged(present);
    }
}

void KeyboardPresence::checkFile()
{
    if (!m_fileWatcher->files().contains(m_file) && QFile::exists(m_file)) {
        m_fileWatcher->addPath(m_file);
    }
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const QByteArray v = file.readAll().trimmed();
    if (v != "0" && v != "1") {
        return;
    }
    const bool present = v == "1";
    if (present != m_present) {
        m_present = present;
        qCInfo(lcKeyboard).noquote() << m_file << (present ? "says a keyboard is connected" : "says no keyboard is connected");
        Q_EMIT presentChanged(present);
    }
}
