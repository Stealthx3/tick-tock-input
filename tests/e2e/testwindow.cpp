// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-test-window <title> <log file>: a plain window for the end-to-end
// tests. It appends "<title> active" or "<title> inactive" to the log file
// whenever it gains or loses activation.

#include <QFile>
#include <QGuiApplication>
#include <QPainter>
#include <QRasterWindow>

class TestWindow : public QRasterWindow
{
public:
    TestWindow(const QString &title, const QString &log)
        : m_log(log)
    {
        setTitle(title);
        resize(400, 300);
        connect(this, &QWindow::activeChanged, this, [this] {
            QFile f(m_log);
            if (f.open(QIODevice::Append)) {
                f.write((this->title() + (isActive() ? QStringLiteral(" active\n") : QStringLiteral(" inactive\n"))).toUtf8());
            }
        });
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter(this).fillRect(QRect(QPoint(), size()), isActive() ? Qt::darkCyan : Qt::gray);
    }

private:
    QString m_log;
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3) {
        return 2;
    }
    TestWindow w(QString::fromLocal8Bit(argv[1]), QString::fromLocal8Bit(argv[2]));
    w.show();
    return app.exec();
}
