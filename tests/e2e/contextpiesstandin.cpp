// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-contextpies-standin: stands in for tick-tock-context-pies' host in
// the menu-bar Alt tap's end-to-end test. It owns org.ticktock.ContextPies on
// the session bus, exports /ContextPies (org.ticktock.ContextPies) with
// ShowMenuBar(s window, i x, i y) -> b, and writes each call it receives to
// the log file named on its command line.
//
// Usage: ticktock-contextpies-standin <log file>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QFile>
#include <QTimer>

#include <chrono>

class ContextPiesStandIn : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.ContextPies")

public:
    explicit ContextPiesStandIn(const QString &log)
        : m_log(log)
    {
    }

public Q_SLOTS:
    Q_SCRIPTABLE bool ShowMenuBar(const QString &window, int x, int y)
    {
        write(QStringLiteral("ShowMenuBar %1 %2,%3").arg(window.isEmpty() ? QStringLiteral("-") : QStringLiteral("window")).arg(x).arg(y));
        return true;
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
        qCritical("usage: ticktock-contextpies-standin <log file> [--active-pie]");
        return 2;
    }
    if (argc > 2 && qstrcmp(argv[2], "--active-pie") == 0) {
        // Stands in for an open pie instead: its process owns the engine's
        // one-pie name (tick-tock-pie-engine's ActivePie).
        if (!QDBusConnection::sessionBus().registerService(QStringLiteral("org.ticktock.ActivePie"))) {
            qCritical("ticktock-contextpies-standin: cannot take org.ticktock.ActivePie on the session bus");
            return 1;
        }
        return app.exec();
    }
    ContextPiesStandIn standIn(QString::fromLocal8Bit(argv[1]));
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(QStringLiteral("/ContextPies"), &standIn, QDBusConnection::ExportScriptableSlots)
        || !bus.registerService(QStringLiteral("org.ticktock.ContextPies"))) {
        qCritical("ticktock-contextpies-standin: cannot take org.ticktock.ContextPies on the session bus");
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

#include "contextpiesstandin.moc"
