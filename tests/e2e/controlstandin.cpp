// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// ticktock-control-standin <stops|plain|pie|pointer> <log file>: a pie surface as the
// hosts make it (a full-screen layer-shell overlay with the keyboard to
// itself) with a PieInputArea on a stand-in controller, for real keys in a
// nested session. The controller has a control open with stops and two
// actions of its own (as the music control's player pills, play or pause, and
// the player's window), one with none of these (as a dial), or no control at
// all (a plain pie). Each call it gets is a line in the log file,
// as are "ready" and "leak <key>" for a key the area let through. A pointer
// pie also logs the pointer's presses, releases and cancels, and when its
// window becomes active or inactive.

#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickWindow>

#include <LayerShellQt/Window>

#include <memory>

class Standin : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen CONSTANT)
    Q_PROPERTY(bool controlActive READ controlActive CONSTANT)

public:
    Standin(bool control, const QString &log)
        : m_control(control)
        , m_log(log)
    {
    }
    bool isOpen() const
    {
        return true;
    }
    bool controlActive() const
    {
        return m_control;
    }
    Q_INVOKABLE void step(int delta)
    {
        write(QStringLiteral("step %1").arg(delta));
    }
    Q_INVOKABLE void step2(int delta)
    {
        write(QStringLiteral("step2 %1").arg(delta));
    }
    Q_INVOKABLE void select()
    {
        write(QStringLiteral("select"));
    }
    Q_INVOKABLE bool quickSelect(const QString &shortcut)
    {
        write(QStringLiteral("quickSelect ") + shortcut);
        return false;
    }
    Q_INVOKABLE void back()
    {
        write(QStringLiteral("back"));
    }
    Q_INVOKABLE void write(const QString &line)
    {
        QFile f(m_log);
        if (f.open(QIODevice::Append)) {
            f.write((line + QLatin1Char('\n')).toUtf8());
        }
    }

private:
    const bool m_control;
    const QString m_log;
};

class StandinWithStops : public Standin
{
    Q_OBJECT

public:
    using Standin::Standin;
    Q_INVOKABLE void stepStop(int delta)
    {
        write(QStringLiteral("stepStop %1").arg(delta));
    }
    Q_INVOKABLE void primaryAction()
    {
        write(QStringLiteral("primaryAction"));
    }
    Q_INVOKABLE void secondaryAction()
    {
        write(QStringLiteral("secondaryAction"));
    }
};

// A pie the pointer is used on: each press, release and cancel the area
// passes on. Moves are left out: there are many, and when they come differs.
class PointerStandin : public Standin
{
    Q_OBJECT

public:
    using Standin::Standin;
    Q_INVOKABLE void pointerMoved(qreal, qreal)
    {
    }
    Q_INVOKABLE void pointerPressed(qreal x, qreal y)
    {
        write(QStringLiteral("pointerPressed %1 %2").arg(x).arg(y));
    }
    Q_INVOKABLE void pointerReleased(qreal x, qreal y)
    {
        write(QStringLiteral("pointerReleased %1 %2").arg(x).arg(y));
    }
    Q_INVOKABLE void pointerCancelled()
    {
        write(QStringLiteral("pointerCancelled"));
    }
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    if (argc < 3) {
        return 2;
    }
    const QString kind = QString::fromLocal8Bit(argv[1]);
    const QString log = QString::fromLocal8Bit(argv[2]);
    const bool pointer = kind == QLatin1String("pointer");
    const std::unique_ptr<Standin> host(kind == QLatin1String("stops") ? new StandinWithStops(true, log)
                                            : pointer                   ? new PointerStandin(false, log)
                                                                        : new Standin(kind == QLatin1String("plain"), log));

    QQmlEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("host"), host.get());
    QQmlComponent component(&engine);
    // The second item is a tab stop: Qt Quick would move the focus there if
    // the area let Tab through.
    component.setData(R"(
import QtQuick
import org.ticktock.input
Window {
    color: "#80202020"
    visible: false
    FocusScope {
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => host.write("leak " + event.key)
        PieInputArea {
            anchors.fill: parent
            controller: host
            focus: true
            onActiveFocusChanged: host.write(activeFocus ? "ready" : "focus lost")
        }
        Item { activeFocusOnTab: true }
    }
}
)",
                      QUrl());
    const std::unique_ptr<QObject> root(component.create());
    auto *window = qobject_cast<QQuickWindow *>(root.get());
    if (!window) {
        qCritical("ticktock-control-standin: %s", qPrintable(component.errorString()));
        return 1;
    }
    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
                                                    | LayerShellQt::Window::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    if (pointer) {
        QObject::connect(window, &QWindow::activeChanged, host.get(), [window, h = host.get()] {
            h->write(window->isActive() ? QStringLiteral("active") : QStringLiteral("inactive"));
        });
    }
    window->show();
    return app.exec();
}

#include "controlstandin.moc"
