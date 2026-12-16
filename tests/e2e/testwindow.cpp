// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-test-window <title> <log file> [keys]: a plain window for the end-to-end
// tests. It appends "<title> active" or "<title> inactive" to the log file
// whenever it gains or loses activation, and with "keys" also
// "<title> key <name>" for each key pressed in it.

#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QPainter>
#include <QRasterWindow>

class TestWindow : public QRasterWindow
{
public:
    TestWindow(const QString &title, const QString &log, bool keys)
        : m_log(log)
        , m_keys(keys)
    {
        setTitle(title);
        resize(400, 300);
        connect(this, &QWindow::activeChanged, this, [this] {
            write(isActive() ? QStringLiteral("active") : QStringLiteral("inactive"));
        });
    }

protected:
    void keyPressEvent(QKeyEvent *e) override
    {
        if (m_keys) {
            write(QStringLiteral("key ") + QKeySequence(e->key()).toString(QKeySequence::PortableText));
        }
    }
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(QRect(QPoint(), size()), isActive() ? Qt::darkCyan : Qt::gray);
    }

private:
    void write(const QString &what)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write((title() + QLatin1Char(' ') + what + QLatin1Char('\n')).toUtf8());
        }
    }

    QString m_log;
    const bool m_keys;
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3) {
        return 2;
    }
    TestWindow w(QString::fromLocal8Bit(argv[1]), QString::fromLocal8Bit(argv[2]), argc > 3 && qstrcmp(argv[3], "keys") == 0);
    w.show();
    return app.exec();
}
