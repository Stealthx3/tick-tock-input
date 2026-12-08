// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-test-menu-window <title> <log file>: a Qt Widgets main window that
// keeps its menu bar in the window, as Qt apps do in a Tick-Tock session
// (LW-72): it exports no menu bar, so KWin reports hasApplicationMenu false.
// It appends "<title> active" or "<title> inactive" to the log file whenever
// it gains or loses activation, as ticktock-test-window does.

#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QMainWindow>
#include <QMenuBar>
#include <QWindow>

int main(int argc, char **argv)
{
    // An in-window menu bar, whatever the platform theme would do with it.
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
    QApplication app(argc, argv);
    if (argc < 3) {
        return 2;
    }
    const QString title = QString::fromLocal8Bit(argv[1]);
    const QString log = QString::fromLocal8Bit(argv[2]);
    QMainWindow w;
    w.setWindowTitle(title);
    w.menuBar()->setNativeMenuBar(false);
    QMenu *file = w.menuBar()->addMenu(QStringLiteral("&File"));
    file->addAction(QStringLiteral("&Quit"), &app, &QCoreApplication::quit);
    w.menuBar()->addMenu(QStringLiteral("&Edit"))->addAction(QStringLiteral("&Copy"));
    w.setCentralWidget(new QLabel(QStringLiteral("A window that keeps its menu bar")));
    w.resize(400, 300);
    w.show();
    QObject::connect(w.windowHandle(), &QWindow::activeChanged, &w, [&w, title, log] {
        QFile f(log);
        if (f.open(QIODevice::Append)) {
            f.write((title + (w.windowHandle()->isActive() ? QStringLiteral(" active\n") : QStringLiteral(" inactive\n"))).toUtf8());
        }
    });
    return app.exec();
}
