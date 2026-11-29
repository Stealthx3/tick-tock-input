// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// tick-tock-first-test: milestone M1, the roadmap's first test (plan section 6;
// case study pp. 11, 20 and 29). A pie opens at the cursor on Meta, lists the
// open windows from libtaskmanager and activates the chosen window, on Plasma
// Wayland, with no KWin plugin.
//
// How Meta arrives, and the pointer position with it (the engine's check-first
// question): a KWin script (kwinscript/, JavaScript, no compiled plugin)
// registers Meta as a global shortcut, reads workspace.cursorPos when it fires
// and calls SummonAt(x, y) over D-Bus. Summon() without a position is kept for
// other callers: it shows the surface and waits for the compositor to report
// the pointer, falling back to the screen center.
//
// This is a prototype host, not the shell's final structure: the window list
// pie belongs to tick-tock-windows, and Meta's home pie to tick-tock-home-search.

#include <QCursor>
#include <QEnterEvent>
#include <QDBusConnection>
#include <QDBusError>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QIcon>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QtMath>

#include <LayerShellQt/Window>
#include <taskmanager/abstracttasksmodel.h>
#include <taskmanager/tasksmodel.h>

using namespace Qt::StringLiterals;
using TaskManager::AbstractTasksModel;

class FirstTest : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.ticktock.FirstTest")
    Q_PROPERTY(QString LastSummon READ lastSummon)
    Q_PROPERTY(QString LastActivated READ lastActivated)
    Q_PROPERTY(bool IsOpen READ isOpen)
    Q_PROPERTY(int SliceCount READ sliceCount)

public:
    FirstTest(QQuickWindow *window, QObject *root)
        : m_window(window)
        , m_root(root)
        , m_controller(root->property("controller").value<QObject *>())
        , m_input(root->property("input").value<QObject *>())
    {
        m_tasks.setGroupMode(TaskManager::TasksModel::GroupDisabled);
        m_tasks.setFilterByVirtualDesktop(false);
        m_tasks.setFilterByActivity(false);
        m_tasks.setFilterByScreen(false);
        m_tasks.setFilterMinimized(false);
        // PLACEHOLDER order: most recently used first. The window pie's order
        // is tick-tock-windows' to define.
        m_tasks.setSortMode(TaskManager::TasksModel::SortLastActivated);

        connect(m_input, SIGNAL(pointerSeen(qreal, qreal)), this, SLOT(onPointerSeen(qreal, qreal)));
        connect(m_input, SIGNAL(summonRequested(QString, qreal, qreal, bool, int)), this, SLOT(onSummonRequested(QString, qreal, qreal, bool, int)));
        connect(m_controller, SIGNAL(activated(QStringList, QString, QVariantMap)), this, SLOT(onActivated(QStringList, QString, QVariantMap)));
        connect(m_controller, SIGNAL(closed(CloseReason)), this, SLOT(onClosed()));
        // The pie surface learns the pointer position from the compositor when
        // it appears under the pointer (wl_pointer.enter). Listen at the window
        // too: an Enter event can come before any hover reaches an item.
        m_window->installEventFilter(this);
        m_fallback.setSingleShot(true);
        connect(&m_fallback, &QTimer::timeout, this, [this] {
            if (m_pending) {
                // No enter arrived. Qt may still know where the pointer last
                // was over this surface; otherwise open centered.
                const QPoint c = m_window->mapFromGlobal(QCursor::pos());
                if (QRect(QPoint(), m_window->size()).contains(c) && !c.isNull()) {
                    summonAt(c.x(), c.y(), u"qcursor"_s);
                } else {
                    summonAt(m_window->width() / 2.0, m_window->height() / 2.0, u"fallback-center"_s);
                }
            }
        });
    }

    QString lastSummon() const
    {
        return m_lastSummon;
    }
    QString lastActivated() const
    {
        return m_lastActivated;
    }
    bool isOpen() const
    {
        return m_controller->property("open").toBool();
    }
    int sliceCount() const
    {
        return m_sliceCount;
    }

public Q_SLOTS:
    /// Meta, from KWin's modifier-only shortcut.
    void Summon()
    {
        if (isOpen()) {
            QMetaObject::invokeMethod(m_controller, "dismiss");
        }
        m_clock.start();
        m_pending = true;
        QMetaObject::invokeMethod(m_input, "resetPointer");
        m_window->show();
        m_window->requestActivate();
        m_fallback.start(400); // PLACEHOLDER wait for the pointer position
    }

    /// Meta, from the KWin script, with the pointer position KWin had when
    /// Meta was pressed (global compositor coordinates).
    void SummonAt(int x, int y)
    {
        if (isOpen()) {
            QMetaObject::invokeMethod(m_controller, "dismiss");
        }
        m_clock.start();
        m_pending = true;
        m_window->show();
        m_window->requestActivate();
        const QRect screen = m_window->screen() ? m_window->screen()->geometry() : QRect();
        summonAt(x - screen.x(), y - screen.y(), u"kwin-script"_s);
    }

    /// Test hook: the direction of the slice named `label` in the open pie,
    /// in degrees clockwise from 12 o'clock, or -1.
    double SliceDirection(const QString &label)
    {
        const QVariantList levels = m_controller->property("levels").toList();
        if (levels.isEmpty()) {
            return -1;
        }
        for (const QVariant &s : levels.last().toMap().value(u"slices"_s).toList()) {
            const QVariantMap slice = s.toMap();
            if (slice.value(u"label"_s).toString() == label) {
                return slice.value(u"center"_s).toDouble();
            }
        }
        return -1;
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_window && m_pending && event->type() == QEvent::Enter) {
            const QPointF p = static_cast<QEnterEvent *>(event)->position();
            summonAt(p.x(), p.y(), u"window-enter"_s);
        }
        return QObject::eventFilter(watched, event);
    }

private Q_SLOTS:
    void onPointerSeen(qreal x, qreal y)
    {
        if (m_pending) {
            summonAt(x, y, u"pointer-enter"_s);
        }
    }

    void onSummonRequested(const QString &kind, qreal x, qreal y, bool held, int mode)
    {
        if (kind != "home"_L1) {
            return; // context pies come with tick-tock-context-pies
        }
        const QByteArray menu = windowMenu();
        QVariant ok;
        QMetaObject::invokeMethod(m_root, "summonMenu", Q_RETURN_ARG(QVariant, ok), Q_ARG(QVariant, QString::fromUtf8(menu)), Q_ARG(QVariant, x),
                                  Q_ARG(QVariant, y), Q_ARG(QVariant, mode), Q_ARG(QVariant, held));
        if (!ok.toBool()) {
            qWarning("tick-tock-first-test: the window menu was refused: %s", qPrintable(m_controller->property("lastError").toString()));
            m_window->hide();
        }
    }

    void onActivated(const QStringList &path, const QString &type, const QVariantMap &args)
    {
        Q_UNUSED(path)
        if (type != "window.activate"_L1) {
            return;
        }
        const QString id = args.value(u"window"_s).toString();
        for (int row = 0; row < m_tasks.rowCount(); ++row) {
            const QModelIndex index = m_tasks.index(row, 0);
            const QVariantList ids = index.data(AbstractTasksModel::WinIdList).toList();
            if (!ids.isEmpty() && ids.first().toString() == id) {
                m_lastActivated = index.data(Qt::DisplayRole).toString();
                qInfo("tick-tock-first-test: activating \"%s\"", qPrintable(m_lastActivated));
                m_tasks.requestActivate(index);
                return;
            }
        }
        qWarning("tick-tock-first-test: window %s is gone", qPrintable(id));
    }

    void onClosed()
    {
        m_window->hide();
    }

private:
    void summonAt(qreal x, qreal y, const QString &source)
    {
        m_pending = false;
        m_fallback.stop();
        const qint64 ms = m_clock.elapsed();
        m_lastSummon = u"%1,%2,%3,%4"_s.arg(qRound(x)).arg(qRound(y)).arg(ms).arg(source);
        qInfo("tick-tock-first-test: pointer at %d,%d from %s, %lld ms after Meta", qRound(x), qRound(y), qPrintable(source), ms);
        QMetaObject::invokeMethod(m_input, "modifierTapped", Q_ARG(QString, u"Meta"_s), Q_ARG(qreal, x), Q_ARG(qreal, y));
    }

    QByteArray windowMenu()
    {
        QJsonArray items;
        for (int row = 0; row < m_tasks.rowCount(); ++row) {
            const QModelIndex index = m_tasks.index(row, 0);
            if (!index.data(AbstractTasksModel::IsWindow).toBool()) {
                continue;
            }
            const QVariantList ids = index.data(AbstractTasksModel::WinIdList).toList();
            if (ids.isEmpty()) {
                continue;
            }
            const QString id = ids.first().toString();
            const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
            QJsonObject item{{u"id"_s, QString(u"window:"_s + id)},
                             {u"label"_s, index.data(Qt::DisplayRole).toString()},
                             {u"description"_s, index.data(AbstractTasksModel::AppName).toString()},
                             {u"action"_s, QJsonObject{{u"type"_s, u"window.activate"_s}, {u"args"_s, QJsonObject{{u"window"_s, id}}}}}};
            if (!icon.name().isEmpty()) {
                item[u"icon"_s] = icon.name();
            }
            items.append(item);
        }
        m_sliceCount = int(items.size());
        const QJsonObject doc{{u"format"_s, u"org.ticktock.menu"_s},
                              {u"version"_s, 1},
                              {u"menu"_s,
                               QJsonObject{{u"id"_s, u"windows"_s},
                                           {u"label"_s, u"Windows"_s},
                                           {u"description"_s, u"%1 open"_s.arg(items.size())},
                                           {u"items"_s, items}}}};
        return QJsonDocument(doc).toJson(QJsonDocument::Compact);
    }

    QQuickWindow *m_window;
    QObject *m_root;
    QObject *m_controller;
    QObject *m_input;
    TaskManager::TasksModel m_tasks;
    QElapsedTimer m_clock;
    QTimer m_fallback;
    bool m_pending = false;
    QString m_lastSummon;
    QString m_lastActivated;
    int m_sliceCount = 0;
};

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(u"tick-tock-first-test"_s);
    app.setDesktopFileName(u"org.ticktock.FirstTest"_s);
    app.setQuitOnLastWindowClosed(false);

    QQmlApplicationEngine engine;
    engine.load(QUrl(u"qrc:/qt/qml/org/ticktock/firsttest/FirstTest.qml"_s));
    if (engine.rootObjects().isEmpty()) {
        qCritical("tick-tock-first-test: could not load the pie window (are org.ticktock.pieengine and org.ticktock.input installed?)");
        return 1;
    }
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());

    // A full-screen overlay that takes all input while a pie is open (rule 1.11).
    auto *layer = LayerShellQt::Window::get(window);
    layer->setLayer(LayerShellQt::Window::LayerOverlay);
    layer->setAnchors(LayerShellQt::Window::Anchors(LayerShellQt::Window::AnchorTop | LayerShellQt::Window::AnchorBottom | LayerShellQt::Window::AnchorLeft
                                                    | LayerShellQt::Window::AnchorRight));
    layer->setExclusiveZone(-1);
    layer->setKeyboardInteractivity(LayerShellQt::Window::KeyboardInteractivityExclusive);
    layer->setScope(u"tick-tock-pie"_s);

    FirstTest service(window, window);
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerObject(u"/Pie"_s, &service, QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllProperties)
        || !bus.registerService(u"org.ticktock.FirstTest"_s)) {
        qCritical("tick-tock-first-test: cannot register on the session bus: %s", qPrintable(bus.lastError().message()));
        return 1;
    }
    qInfo("tick-tock-first-test: ready; Meta calls org.ticktock.FirstTest /Pie Summon");
    return app.exec();
}

#include "main.moc"
