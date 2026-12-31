// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// keyboard-watcher: runs for the whole Tick-Tock session and shows Plasma
// Keyboard by itself while no real keyboard is connected (autoshow.h), with
// the accessibility fallback for XWayland apps (accessibilityfocus.h).
//
//   keyboard-watcher             run (the session starts it)
//   keyboard-watcher --restore   put back what a crashed run changed, then exit
//
// Exit status 1: another watcher owns org.ticktock.KeyboardWatcher, or udev
// cannot be read. It ends cleanly on SIGTERM, SIGINT and SIGHUP, putting the
// user's value back first.

#include "accessibilityfocus.h"
#include "autoshow.h"
#include "keyboardpresence.h"
#include "logging.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QSocketNotifier>

#include <csignal>
#include <sys/socket.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace
{
int signalPipe[2] = {-1, -1};

void onSignal(int)
{
    const char c = 1;
    [[maybe_unused]] const auto n = ::write(signalPipe[1], &c, 1);
}
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName(u"tick-tock-keyboard-watcher"_s);

    const QStringList args = app.arguments().mid(1);
    if (args == QStringList{u"--restore"_s}) {
        return AutoShow::restoreOffline() ? 0 : 2;
    }
    if (!args.isEmpty()) {
        fprintf(stderr, "Usage: keyboard-watcher [--restore]\n");
        return 2;
    }

    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCCritical(lcKeyboard) << "no session bus";
        return 1;
    }
    if (bus.interface()->registerService(u"org.ticktock.KeyboardWatcher"_s, QDBusConnectionInterface::DontQueueService).value()
        != QDBusConnectionInterface::ServiceRegistered) {
        qCInfo(lcKeyboard) << "another keyboard watcher runs";
        return 1;
    }

    KeyboardPresence presence;
    if (!presence.ok()) {
        return 1;
    }
    AutoShow autoShow(bus);
    AccessibilityFocus focus;
    QObject::connect(&presence, &KeyboardPresence::presentChanged, &autoShow, &AutoShow::setKeyboardPresent);
    QObject::connect(&presence, &KeyboardPresence::presentChanged, &focus, [&focus](bool present) {
        focus.setListening(!present);
    });
    QObject::connect(&focus, &AccessibilityFocus::editableTextFocused, &autoShow, &AutoShow::editableTextFocused);
    autoShow.setKeyboardPresent(presence.present());
    focus.setListening(!presence.present());

    // End cleanly: put the user's value back while KWin still runs.
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, signalPipe) == 0) {
        auto *notifier = new QSocketNotifier(signalPipe[0], QSocketNotifier::Read, &app);
        QObject::connect(notifier, &QSocketNotifier::activated, &app, [&] {
            char c;
            [[maybe_unused]] const auto n = ::read(signalPipe[0], &c, 1);
            qCInfo(lcKeyboard) << "ending";
            focus.setListening(false);
            autoShow.restore();
            app.quit();
        });
        struct sigaction sa = {};
        sa.sa_handler = onSignal;
        sigemptyset(&sa.sa_mask);
        sa.sa_flags = SA_RESTART;
        for (int sig : {SIGTERM, SIGINT, SIGHUP}) {
            sigaction(sig, &sa, nullptr);
        }
    }
    return app.exec();
}
