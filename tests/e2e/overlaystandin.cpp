// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-overlay-standin: stands in for plasmashell's widget overlay router
// (tick-tock-table's OverlayRouter) in the overlay gesture's end-to-end test.
// It owns org.kde.plasmashell on the session bus, exports
// /org/ticktock/Table/Overlay (org.ticktock.Table.Overlay) and writes each
// call it receives to the log file named on its command line.
//
// Usage: ticktock-overlay-standin <log file>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QFile>
#include <QTimer>

#include <chrono>

class OverlayStandIn : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.Table.Overlay")

public:
    explicit OverlayStandIn(const QString &log)
        : m_log(log)
    {
    }

public Q_SLOTS:
    Q_SCRIPTABLE void Summon(const QString &output)
    {
        write(QStringLiteral("Summon \"%1\"").arg(output));
    }
    Q_SCRIPTABLE void Press(const QString &output)
    {
        write(QStringLiteral("Press \"%1\"").arg(output));
    }
    Q_SCRIPTABLE void Release()
    {
        write(QStringLiteral("Release"));
    }

private:
    void write(const QString &line)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append | QIODevice::Text)) {
            f.write(line.toUtf8() + '\n');
        }
    }
    QString m_log;
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        qCritical("usage: ticktock-overlay-standin <log file>");
        return 2;
    }
    OverlayStandIn standIn(QString::fromLocal8Bit(argv[1]));
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/org/ticktock/Table/Overlay"), &standIn, QDBusConnection::ExportScriptableSlots)
        || !bus.registerService(QStringLiteral("org.kde.plasmashell"))) {
        qCritical("ticktock-overlay-standin: cannot take org.kde.plasmashell on the session bus");
        return 1;
    }
    // A stand-in never outlives its test (IN-18): it quits when the test's
    // session bus goes away, and after two minutes in any case.
    QTimer::singleShot(std::chrono::minutes(2), &app, &QCoreApplication::quit);
    QTimer busGone;
    QObject::connect(&busGone, &QTimer::timeout, &app, [] {
        if (!QDBusConnection::sessionBus().isConnected()) {
            QCoreApplication::quit();
        }
    });
    busGone.start(std::chrono::seconds(1));
    return app.exec();
}

#include "overlaystandin.moc"
