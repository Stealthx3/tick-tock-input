// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PieInputArea applies the matrix's intents to a controller by name: a
// gamepad's stick, trigger and D-pad, the keys' second axis and the overlay
// gesture (matrix format version 3). A mock stands in for tick-tock-controls'
// ControlHost, which has aim, pull and step2, and for a plain PieController,
// which has none of them.

#include <KConfig>
#include <KConfigGroup>
#include <QCoreApplication>
#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QKeyEvent>
#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QNativeGestureEvent>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTabletEvent>
#include <QTest>
#include <QTimer>
#include <QTouchEvent>
#include <QWheelEvent>

class MockController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open MEMBER open)
    Q_PROPERTY(bool controlActive MEMBER controlActive)
    Q_PROPERTY(int mode MEMBER mode)
    Q_PROPERTY(QString input MEMBER input)

public:
    bool open = true;
    bool isHeld = false;
    bool controlActive = true;
    int mode = 0;
    QString input = QStringLiteral("mouse");
    QStringList calls;

    Q_INVOKABLE void activationHeld(bool held)
    {
        isHeld = held; // not in `calls`: other tests list those exactly
    }

    Q_INVOKABLE void pointerMoved(qreal x, qreal y)
    {
        calls << QStringLiteral("pointerMoved %1 %2").arg(x).arg(y);
    }
    Q_INVOKABLE void step(int delta)
    {
        calls << QStringLiteral("step %1").arg(delta);
    }
    Q_INVOKABLE void select()
    {
        calls << QStringLiteral("select");
    }
    Q_INVOKABLE void back()
    {
        calls << QStringLiteral("back");
    }
    Q_INVOKABLE void zoomBy(int delta)
    {
        calls << QStringLiteral("zoomBy %1").arg(delta);
    }
};

// What tick-tock-controls' ControlHost adds for open controls.
// A controller that also records pointer presses and releases (the touch
// screen's strokes).
class MockPointerController : public MockController
{
    Q_OBJECT

public:
    Q_INVOKABLE void pointerPressed(qreal x, qreal y)
    {
        calls << QStringLiteral("pointerPressed %1 %2").arg(x).arg(y);
    }
    Q_INVOKABLE void pointerReleased(qreal x, qreal y)
    {
        calls << QStringLiteral("pointerReleased %1 %2").arg(x).arg(y);
    }
};

// A controller whose `open` notifies, as PieController's and ControlHost's do.
class MockNotifyingController : public MockPointerController
{
    Q_OBJECT
    Q_PROPERTY(bool open MEMBER open NOTIFY openChanged)

public:
    void setOpen(bool o)
    {
        open = o;
        Q_EMIT openChanged();
    }

Q_SIGNALS:
    void openChanged();
};

// A controller that closes whole (PieController's and ControlHost's dismiss()).
class MockDismissController : public MockController
{
    Q_OBJECT

public:
    Q_INVOKABLE void dismiss()
    {
        calls << QStringLiteral("dismiss");
        open = false;
    }
};

// A controller three levels deep whose back() closes it at the top.
class MockNotifyingBack : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen)

public:
    int levels = 3;
    QStringList calls;
    bool isOpen() const
    {
        return levels > 0;
    }
    Q_INVOKABLE void back()
    {
        calls << QStringLiteral("back");
        --levels;
    }
};

// PieController's pointerCancelled() (IN-2).
class MockCancelController : public MockPointerController
{
    Q_OBJECT

public:
    Q_INVOKABLE void pointerCancelled()
    {
        calls << QStringLiteral("pointerCancelled");
    }
};

// ControlHost with a press on the reel's letters: the pointer is the press's
// until it is let go.
class MockOwningController : public MockCancelController
{
    Q_OBJECT
    Q_PROPERTY(bool ownsPointer READ ownsPointer)

public:
    bool owns = true; ///< Its presses own the pointer.
    bool down = false;
    bool ownsPointer() const
    {
        return owns && down;
    }
    Q_INVOKABLE void pointerPressed(qreal x, qreal y)
    {
        down = true;
        MockPointerController::pointerPressed(x, y);
    }
    Q_INVOKABLE void pointerReleased(qreal x, qreal y)
    {
        down = false;
        MockPointerController::pointerReleased(x, y);
    }
    Q_INVOKABLE void pointerCancelled()
    {
        down = false;
        MockCancelController::pointerCancelled();
    }
    Q_INVOKABLE void dismiss()
    {
        calls << QStringLiteral("dismiss");
    }
    Q_INVOKABLE void itemContext(qreal, qreal)
    {
        calls << QStringLiteral("itemContext");
    }
    Q_INVOKABLE void turn(qreal notches)
    {
        calls << QStringLiteral("turn %1").arg(notches);
    }
    Q_INVOKABLE void twist(qreal degrees)
    {
        calls << QStringLiteral("twist %1").arg(degrees);
    }
};

// A controller that knows what is aimed (version 9: the host's itemContext).
class MockItemContextController : public MockController
{
    Q_OBJECT

public:
    Q_INVOKABLE void itemContext(qreal x, qreal y)
    {
        calls << QStringLiteral("itemContext %1 %2").arg(x).arg(y);
    }
};

class MockControlHost : public MockController
{
    Q_OBJECT
    Q_PROPERTY(bool pullAimed MEMBER pullAimed)

public:
    bool pullAimed = false;

    Q_INVOKABLE void aim(qreal angle, qreal tilt)
    {
        calls << QStringLiteral("aim %1 %2").arg(angle, 0, 'g', 6).arg(tilt, 0, 'g', 6);
    }
    Q_INVOKABLE void pull(qreal amount)
    {
        calls << QStringLiteral("pull %1").arg(amount, 0, 'g', 6);
    }
    Q_INVOKABLE void step2(int delta)
    {
        calls << QStringLiteral("step2 %1").arg(delta);
    }
    Q_INVOKABLE void twist(qreal degrees)
    {
        calls << QStringLiteral("twist %1").arg(degrees, 0, 'g', 6);
    }
};

// tick-tock-controls' ControlHost as the input layer sees it: no `input` of
// its own, and the pie it passes input on to.
// A host's QML wrapper: neither an `input` nor a `pie`.
class MockBareController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open MEMBER open)

public:
    bool open = true;
    QStringList calls;
    Q_INVOKABLE void step(int delta)
    {
        calls << QStringLiteral("step %1").arg(delta);
    }
};

// A control with stops (version 13: the music control's player pills).
class MockStopsController : public MockControlHost
{
    Q_OBJECT

public:
    Q_INVOKABLE void stepStop(int delta)
    {
        calls << QStringLiteral("stepStop %1").arg(delta);
    }
    Q_INVOKABLE void primaryAction() // version 14: play or pause
    {
        calls << QStringLiteral("primaryAction");
    }
    Q_INVOKABLE void secondaryAction() // version 15: open the player's window
    {
        calls << QStringLiteral("secondaryAction");
    }
    Q_INVOKABLE bool quickSelect(const QString &shortcut)
    {
        calls << QStringLiteral("quickSelect ") + shortcut;
        return false;
    }
};

class MockHostWithPie : public MockBareController
{
    Q_OBJECT
    Q_PROPERTY(QObject *pie MEMBER pie)

public:
    QObject *pie = nullptr;
};

class PieInputAreaTest : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;
    QTemporaryDir m_configHome;

    std::unique_ptr<QQuickItem> makeArea(QObject *controller)
    {
        QQmlComponent component(&m_engine);
        component.setData("import org.ticktock.input\nPieInputArea {}", QUrl());
        auto *item = qobject_cast<QQuickItem *>(component.create());
        if (!item) {
            qWarning() << component.errors();
            return {};
        }
        item->setProperty("matrixPath", QStringLiteral(MATRIX_FILE));
        item->setProperty("extraMatrixPaths", QStringList{QStringLiteral(CONTROLLER_DRAFT_FILE)}); // the release 2 draft
        item->setProperty("controller", QVariant::fromValue(controller));
        return std::unique_ptr<QQuickItem>(item);
    }

    static void key(QQuickItem *item, int k, Qt::KeyboardModifiers mods = Qt::NoModifier)
    {
        QKeyEvent press(QEvent::KeyPress, k, mods);
        QCoreApplication::sendEvent(item, &press);
    }

    static void ctrlWheel(QQuickItem *item, int notches)
    {
        QWheelEvent wheel(QPointF(5, 5), QPointF(5, 5), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(item, &wheel);
    }

private Q_SLOTS:
    void initTestCase()
    {
        // The tests' own ticktockrc, never the user's.
        QVERIFY(m_configHome.isValid());
        qputenv("XDG_CONFIG_HOME", m_configHome.path().toLocal8Bit());
    }

    void gamepadReachesAControl()
    {
        MockControlHost host;
        auto area = makeArea(&host);
        QVERIFY(area);
        QCOMPARE(area->property("lastError").toString(), QString());

        // The left stick, inside the dead zone first: nothing, and no switch.
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0.05), Q_ARG(qreal, -0.05));
        QCOMPARE(host.calls, QStringList());
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("mouse"));
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0.6), Q_ARG(qreal, 0));
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0.6), Q_ARG(qreal, 0)); // no change
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("controller"));
        QCOMPARE(host.mode, 1); // child rings (rule 1.9)
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0.1), Q_ARG(qreal, 0)); // back in the dead zone

        // The right trigger, then let go.
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 0.5));
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 0));

        // The D-pad and B.
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("DpadRight")), Q_ARG(bool, true));
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("DpadRight")), Q_ARG(bool, false));
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("DpadDown")), Q_ARG(bool, true));
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("B")), Q_ARG(bool, true));

        // Keys: Left on the second axis.
        key(area.get(), Qt::Key_Left);

        QCOMPARE(host.calls,
                 QStringList({QStringLiteral("aim 90 0.6"),
                              QStringLiteral("aim 0 0"),
                              QStringLiteral("pull 0.5"),
                              QStringLiteral("pull 0"),
                              QStringLiteral("step2 1"),
                              QStringLiteral("step -1"),
                              QStringLiteral("back"),
                              QStringLiteral("step2 -1")}));
    }

    void tabStepsAControlsStops()
    {
        // Sent as Qt sends them: Shift+Tab is the key Backtab, with Shift.
        const auto press = [](QQuickItem *item, int k, Qt::KeyboardModifiers mods = Qt::NoModifier, bool repeat = false) {
            QKeyEvent e(QEvent::KeyPress, k, mods, QString(), repeat);
            e.ignore();
            QCoreApplication::sendEvent(item, &e);
            return e.isAccepted();
        };
        MockStopsController music;
        auto area = makeArea(&music);
        QVERIFY(area);
        QVERIFY(press(area.get(), Qt::Key_Tab));
        QVERIFY(press(area.get(), Qt::Key_Tab, Qt::NoModifier, true)); // held: one stop per press
        QVERIFY(press(area.get(), Qt::Key_Backtab, Qt::ShiftModifier));
        QVERIFY(press(area.get(), Qt::Key_Up));
        QCOMPARE(music.calls, QStringList({QStringLiteral("stepStop 1"), QStringLiteral("stepStop -1"), QStringLiteral("step 1")}));
        // Enter after a Tab chooses, as it is let go.
        music.calls.clear();
        QVERIFY(press(area.get(), Qt::Key_Tab));
        QVERIFY(press(area.get(), Qt::Key_Return));
        QKeyEvent up(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &up);
        QCOMPARE(music.calls, QStringList({QStringLiteral("stepStop 1"), QStringLiteral("select")}));

        // A control without stops ignores Tab (no step either), and holds it.
        MockControlHost dial;
        auto other = makeArea(&dial);
        QVERIFY(other);
        QVERIFY(press(other.get(), Qt::Key_Tab));
        QVERIFY(press(other.get(), Qt::Key_Backtab, Qt::ShiftModifier));
        QCOMPARE(dial.calls, QStringList());

        // A pie with no control open: held, nothing done. No pie: it goes on.
        music.calls.clear();
        music.controlActive = false;
        QVERIFY(press(area.get(), Qt::Key_Tab));
        QVERIFY(press(area.get(), Qt::Key_Backtab, Qt::ShiftModifier));
        music.open = false;
        QVERIFY(!press(area.get(), Qt::Key_Tab));
        QVERIFY(!press(area.get(), Qt::Key_Backtab, Qt::ShiftModifier));
        QCOMPARE(music.calls, QStringList());
    }

    void spaceRunsAControlsMainAction()
    {
        const auto send = [](QQuickItem *item, QEvent::Type type, bool repeat = false) {
            QKeyEvent e(type, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" "), repeat);
            e.ignore();
            QCoreApplication::sendEvent(item, &e);
            return e.isAccepted();
        };
        // Also while a stop is aimed: Space never chooses it.
        MockStopsController music;
        auto area = makeArea(&music);
        QVERIFY(area);
        key(area.get(), Qt::Key_Tab);
        QVERIFY(send(area.get(), QEvent::KeyPress));
        QVERIFY(send(area.get(), QEvent::KeyPress, true)); // held: once per press
        QVERIFY(send(area.get(), QEvent::KeyRelease));
        QCOMPARE(music.calls, QStringList({QStringLiteral("stepStop 1"), QStringLiteral("primaryAction")}));

        // A control without a main action ignores it (no select), and holds it.
        MockControlHost dial;
        auto other = makeArea(&dial);
        QVERIFY(other);
        QVERIFY(send(other.get(), QEvent::KeyPress));
        QVERIFY(send(other.get(), QEvent::KeyRelease));
        QCOMPARE(dial.calls, QStringList());

        // A pie with no control open: held, nothing done. No pie: it goes on.
        music.calls.clear();
        music.controlActive = false;
        QVERIFY(send(area.get(), QEvent::KeyPress));
        QVERIFY(send(area.get(), QEvent::KeyRelease));
        music.open = false;
        QVERIFY(!send(area.get(), QEvent::KeyPress));
        QCOMPARE(music.calls, QStringList());
    }

    void ctrlEnterRunsAControlsSecondAction()
    {
        const auto send = [](QQuickItem *item, QEvent::Type type, int k, Qt::KeyboardModifiers mods, bool repeat = false) {
            QKeyEvent e(type, k, mods, QString(), repeat);
            e.ignore();
            QCoreApplication::sendEvent(item, &e);
            return e.isAccepted();
        };
        const Qt::KeyboardModifiers keypad = Qt::ControlModifier | Qt::KeypadModifier;
        MockStopsController music;
        auto area = makeArea(&music);
        QVERIFY(area);
        QVERIFY(send(area.get(), QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier));
        QVERIFY(!music.isHeld); // the hub does not light as for Enter
        QVERIFY(send(area.get(), QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier, true)); // held: once per press
        QVERIFY(send(area.get(), QEvent::KeyRelease, Qt::Key_Return, Qt::ControlModifier));
        QCOMPARE(music.calls, QStringList({QStringLiteral("secondaryAction")}));
        // The keypad's, with Ctrl let go first: no select either.
        QVERIFY(send(area.get(), QEvent::KeyPress, Qt::Key_Enter, keypad));
        QVERIFY(send(area.get(), QEvent::KeyRelease, Qt::Key_Enter, Qt::KeypadModifier));
        QCOMPARE(music.calls, QStringList({QStringLiteral("secondaryAction"), QStringLiteral("secondaryAction")}));

        // A control without a second action ignores it, and holds it.
        MockControlHost dial;
        auto other = makeArea(&dial);
        QVERIFY(other);
        QVERIFY(send(other.get(), QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier));
        QVERIFY(send(other.get(), QEvent::KeyRelease, Qt::Key_Return, Qt::ControlModifier));
        QCOMPARE(dial.calls, QStringList());

        // A pie with no control open: a quick-select, as before. No pie: it goes on.
        music.calls.clear();
        music.controlActive = false;
        QVERIFY(send(area.get(), QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier));
        QCOMPARE(music.calls, QStringList({QStringLiteral("quickSelect Ctrl+Return")}));
        music.open = false;
        QVERIFY(!send(area.get(), QEvent::KeyPress, Qt::Key_Return, Qt::ControlModifier));
        QCOMPARE(music.calls.size(), 1);
    }

    void plainPieController()
    {
        // A controller with one axis takes step2 as a step; aim and pull do
        // not reach a controller that lacks them.
        MockController pie;
        auto area = makeArea(&pie);
        QVERIFY(area);
        key(area.get(), Qt::Key_Right);
        QCOMPARE(pie.input, QStringLiteral("keyboard"));
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0), Q_ARG(qreal, -1));
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 1));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("step 1")}));

        // With no control open, the D-pad steps the ring and A selects.
        pie.controlActive = false;
        pie.calls.clear();
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("DpadLeft")), Q_ARG(bool, true));
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("A")), Q_ARG(bool, true));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("step -1")})); // A chooses as it is let go (version 8)
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("A")), Q_ARG(bool, false));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("step -1"), QStringLiteral("select")}));
    }

    void releaseOneHasNoController()
    {
        // Without the draft, a gamepad is not an input (release 2).
        MockControlHost host;
        auto area = makeArea(&host);
        QVERIFY(area);
        area->setProperty("extraMatrixPaths", QStringList());
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 1), Q_ARG(qreal, 0));
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("A")), Q_ARG(bool, true));
        QCOMPARE(host.calls, QStringList());
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("mouse"));
    }

    void triggerOnAPie()
    {
        // Rule 1.15 and controls' open point 22: on an open pie the right
        // trigger pulls an aimed pull slice and otherwise zooms.
        MockControlHost host;
        host.controlActive = false;
        auto area = makeArea(&host);
        QVERIFY(area);
        host.pullAimed = true;
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 0.8));
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 0));
        host.pullAimed = false;
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 0.8));
        QCOMPARE(host.calls, QStringList({QStringLiteral("pull 0.8"), QStringLiteral("pull 0"), QStringLiteral("zoomBy 1")}));
    }

    void holdTimingFromTheMatrix()
    {
        MockController pie;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QVariantMap touch;
        QMetaObject::invokeMethod(area.get(), "holdTiming", Q_RETURN_ARG(QVariantMap, touch), Q_ARG(QString, QStringLiteral("touch-screen")));
        QCOMPARE(touch.value(QStringLiteral("ms")).toInt(), 500);
        QCOMPARE(touch.value(QStringLiteral("tolerance")).toDouble(), 12.0);
        QVERIFY(touch.value(QStringLiteral("isGuess")).toBool());
        QVariantMap controller;
        QMetaObject::invokeMethod(area.get(), "holdTiming", Q_RETURN_ARG(QVariantMap, controller), Q_ARG(QString, QStringLiteral("controller")));
        QCOMPARE(controller.value(QStringLiteral("ms")).toInt(), 2000); // from the draft, loaded here
        QVariantMap mouse;
        QMetaObject::invokeMethod(area.get(), "holdTiming", Q_RETURN_ARG(QVariantMap, mouse), Q_ARG(QString, QStringLiteral("mouse")));
        QVERIFY(mouse.isEmpty());
    }

    void listScroll()
    {
        // Format 7: over a list, no pie open, the wheel and keys scroll it;
        // keys with no binding (Esc) and Ctrl and the wheel go on; the area
        // takes no presses, touches or hover.
        MockController pie;
        pie.open = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy scroll(area.get(), SIGNAL(listScrollRequested(qreal, QString)));
        area->setProperty("overList", true);
        QCOMPARE(area->acceptedMouseButtons(), Qt::NoButton);
        QVERIFY(!area->acceptTouchEvents());
        QVERIFY(!area->acceptHoverEvents());

        QKeyEvent down(QEvent::KeyPress, Qt::Key_Down, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &down);
        QVERIFY(down.isAccepted());
        QKeyEvent esc(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &esc);
        QVERIFY(!esc.isAccepted());
        QWheelEvent wheel(QPointF(5, 5), QPointF(5, 5), QPoint(0, 30), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(area.get(), &wheel);
        QVERIFY(wheel.isAccepted());
        QWheelEvent ctrl(QPointF(5, 5), QPointF(5, 5), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(area.get(), &ctrl);
        QVERIFY(ctrl.isAccepted()); // Ctrl and the wheel zoom the list

        area->setProperty("listOlderUp", true);
        key(area.get(), Qt::Key_PageUp);
        key(area.get(), Qt::Key_End);
        QCOMPARE(scroll.count(), 4);
        QCOMPARE(scroll.at(0).at(1).toString(), QStringLiteral("rows"));
        QCOMPARE(scroll.at(0).at(0).toReal(), 1.0);
        QCOMPARE(scroll.at(1).at(1).toString(), QStringLiteral("pixels")); // the wheel's pixels win
        QCOMPARE(scroll.at(1).at(0).toReal(), -30.0);
        QCOMPARE(scroll.at(2).at(1).toString(), QStringLiteral("pages"));
        QCOMPARE(scroll.at(2).at(0).toReal(), 1.0); // Page Up toward older, which lie up
        QCOMPARE(scroll.at(3).at(1).toString(), QStringLiteral("ends"));
        QCOMPARE(scroll.at(3).at(0).toReal(), 1.0);
        QCOMPARE(pie.calls, QStringList());

        area->setProperty("overList", false);
        QCOMPARE(area->acceptedMouseButtons(), Qt::AllButtons);
        key(area.get(), Qt::Key_Down);
        QCOMPARE(scroll.count(), 4);
    }

    void listZoom()
    {
        MockController pie;
        pie.open = false;
        QQuickWindow window;
        window.resize(200, 200);
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        area->setProperty("overList", true);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy zoom(area.get(), SIGNAL(listZoomRequested(int)));
        QSignalSpy clock(area.get(), SIGNAL(timepieceZoomRequested(int)));
        const auto last = [&] {
            return zoom.isEmpty() ? 0 : zoom.last().at(0).toInt();
        };

        ctrlWheel(area.get(), 1);
        QCOMPARE(zoom.count(), 1);
        QCOMPARE(last(), 1);
        key(area.get(), Qt::Key_Minus, Qt::ControlModifier);
        QCOMPARE(last(), -1);
        key(area.get(), Qt::Key_Equal, Qt::ControlModifier);
        QCOMPARE(zoom.count(), 3);

        // The touchpad's pinch reaches the area through the window.
        std::unique_ptr<QPointingDevice> pad(QTest::createTouchDevice(QInputDevice::DeviceType::TouchPad));
        QNativeGestureEvent pinch(Qt::ZoomNativeGesture, pad.get(), 2, QPointF(50, 50), QPointF(50, 50), QPointF(50, 50), 0.13, QPointF());
        QCoreApplication::sendEvent(&window, &pinch);
        QCOMPARE(zoom.count(), 4);
        QCOMPARE(last(), 1);

        QMetaObject::invokeMethod(area.get(), "touchPinch", Q_ARG(qreal, -0.07));
        QCOMPARE(zoom.count(), 4);
        QMetaObject::invokeMethod(area.get(), "touchPinch", Q_ARG(qreal, -0.07));
        QCOMPARE(last(), -1);

        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 0.9));
        QCOMPARE(zoom.count(), 6);
        QCOMPARE(clock.count(), 0);
        QCOMPARE(pie.calls, QStringList());
        area->setParentItem(nullptr);
    }

    void activateHeld()
    {
        // Press-down notification on every row; the select stays on release.
        MockPointerController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy changed(area.get(), SIGNAL(activateHeldChanged()));
        const auto held = [&] {
            return area->property("activateHeld").toBool();
        };
        const auto pad = [&](const char *button, bool down) {
            QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QString::fromLatin1(button)), Q_ARG(bool, down));
        };

        pad("A", true);
        QVERIFY(held());
        QVERIFY(pie.isHeld);
        QVERIFY(!pie.calls.contains(QStringLiteral("select")));
        pad("DpadRight", true); // stepping while holding keeps it
        pad("DpadRight", false);
        QVERIFY(held());
        pad("A", false);
        QVERIFY(!held());
        QVERIFY(!pie.isHeld);
        QVERIFY(pie.calls.contains(QStringLiteral("select")));
        QCOMPARE(changed.count(), 2);

        key(area.get(), Qt::Key_Return);
        QVERIFY(held());
        QKeyEvent up(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &up);
        QVERIFY(!held());

        pad("B", true); // back is not activate
        QVERIFY(!held());
        pad("B", false);

        pie.open = false;
        pad("A", true);
        QVERIFY(!held());
        pad("A", false);

        QQuickWindow window;
        window.resize(200, 200);
        pie.open = true;
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        QVERIFY(held());
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        QVERIFY(!held());
        QTest::mousePress(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QVERIFY(!held());
        QTest::mouseRelease(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));

        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(60, 60));
        QVERIFY(held());
        QTest::qWait(650); // a still hold on an open pie: still down
        QVERIFY(held());
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(60, 60));
        QVERIFY(!held());
        // Cancel: swapping the controller mid-press tells the old one.
        key(area.get(), Qt::Key_Return);
        QVERIFY(pie.isHeld);
        MockPointerController other;
        area->setProperty("controller", QVariant::fromValue<QObject *>(&other));
        QVERIFY(!pie.isHeld);
        QVERIFY(!held());
        area->setParentItem(nullptr);
    }

    void touchHoldOnAnOpenPie()
    {
        // Format 8, the pie navigation rule: on an open pie a press held
        // still and lifted where it was cancels, and its lift chooses nothing;
        // a hold that moves on is a stroke whose lift chooses (the hold path).
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockPointerController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const int holdMs = 500; // the touch screen row's hold (matrix data)

        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::qWait(holdMs + 150);
        QVERIFY(!pie.calls.contains(QStringLiteral("back"))); // not before the lift
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(52, 51));
        QVERIFY(pie.calls.contains(QStringLiteral("back")));
        QVERIFY(!pie.calls.join(u';').contains(QStringLiteral("pointerReleased")));
        QCOMPARE(pie.input, QStringLiteral("touch")); // the engine's name for the touch screen
        MockPointerController later;
        area->setProperty("controller", QVariant::fromValue<QObject *>(&later));
        QCOMPARE(later.input, QStringLiteral("touch"));
        area->setProperty("controller", QVariant::fromValue<QObject *>(&pie));

        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::qWait(holdMs + 150);
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(120, 50));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(120, 50));
        QVERIFY(!pie.calls.contains(QStringLiteral("back")));
        QVERIFY2(pie.calls.contains(QStringLiteral("pointerReleased 120 50")), qPrintable(pie.calls.join(u';')));
        area->setParentItem(nullptr);
    }

    void touchHoldByTheEventsTimes()
    {
        // SH-C3: on a busy machine the events come late, together. A hold is
        // judged by their own times, not by when the timer fires: a quick tap
        // handled after the timer is still a tap, and a hold whose lift came
        // before the timer is still a hold.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        MockPointerController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        const auto touch = [&](QEvent::Type type, QEventPoint::State state, quint64 at) {
            QTouchEvent e(type, screen.get(), Qt::NoModifier, {QEventPoint(0, state, QPointF(50, 50), QPointF(50, 50))});
            e.setTimestamp(at);
            QCoreApplication::sendEvent(area.get(), &e);
        };
        const auto released = [&] {
            return !pie.calls.filter(QRegularExpression(QStringLiteral("^pointerReleased"))).isEmpty();
        };

        // A tap of 100 ms on an open pie, its lift handled after the 500 ms timer.
        touch(QEvent::TouchBegin, QEventPoint::Pressed, 10000);
        QTest::qWait(650);
        touch(QEvent::TouchEnd, QEventPoint::Released, 10100);
        QVERIFY2(released(), qPrintable(pie.calls.join(u';')));
        QVERIFY(!pie.calls.contains(QStringLiteral("back")));

        // A still hold of 600 ms on an open pie, both handled before the timer.
        pie.calls.clear();
        touch(QEvent::TouchBegin, QEventPoint::Pressed, 20000);
        touch(QEvent::TouchEnd, QEventPoint::Released, 20600);
        QVERIFY2(pie.calls.contains(QStringLiteral("back")), qPrintable(pie.calls.join(u';')));
        QVERIFY(!released());

        // The same with no pie open: the hold summons, held, then lets go.
        pie.open = false;
        touch(QEvent::TouchBegin, QEventPoint::Pressed, 30000);
        touch(QEvent::TouchEnd, QEventPoint::Released, 30600);
        QCOMPARE(summon.count(), 1);
        QCOMPARE(summon.at(0).at(0).toString(), QStringLiteral("context"));
        QTest::qWait(650); // the timer, stopped at the lift, summons nothing more
        QCOMPARE(summon.count(), 1);
    }

    void touchHoldSummonsAndChoosesOnRelease()
    {
        // The maintainer's answer to the pie navigation rule: holding the
        // summoning input is the held activate. A touch held with no pie open
        // asks for the context pie, held; lifted over a slice once the pie is
        // open, that lift reaches the engine as a release, which chooses.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockPointerController pie;
        pie.open = false;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));

        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTRY_COMPARE_WITH_TIMEOUT(summon.count(), 1, 1500);
        QCOMPARE(summon.at(0).at(0).toString(), QStringLiteral("context"));
        QCOMPARE(summon.at(0).at(3).toBool(), true); // held
        pie.open = true; // the host opened it
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(120, 60));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(120, 60));
        QVERIFY2(pie.calls.contains(QStringLiteral("pointerReleased 120 60")), qPrintable(pie.calls.join(u';')));
        QVERIFY(!pie.calls.contains(QStringLiteral("back")));
        area->setParentItem(nullptr);
    }

    void mouseHeldSummonAndClick()
    {
        // The pie navigation rule's two paths with a mouse: a right press
        // summons held and its release over a slice reaches the engine as a
        // release; on an open pie a left click is a press and a release.
        QQuickWindow window;
        window.resize(200, 200);
        MockPointerController pie;
        pie.open = false;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));

        QTest::mousePress(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QCOMPARE(summon.count(), 1);
        QCOMPARE(summon.at(0).at(0).toString(), QStringLiteral("context"));
        QCOMPARE(summon.at(0).at(3).toBool(), true); // held
        pie.open = true;
        QTest::mouseMove(&window, QPoint(130, 50));
        QTest::mouseRelease(&window, Qt::RightButton, Qt::NoModifier, QPoint(130, 50));
        QVERIFY2(pie.calls.contains(QStringLiteral("pointerReleased 130 50")), qPrintable(pie.calls.join(u';')));
        QVERIFY(!pie.calls.contains(QStringLiteral("back")));

        pie.calls.clear();
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(140, 60));
        const QStringList pressAndRelease = pie.calls.filter(QRegularExpression(QStringLiteral("^pointer(Pressed|Released)")));
        QCOMPARE(pressAndRelease, QStringList({QStringLiteral("pointerPressed 140 60"), QStringLiteral("pointerReleased 140 60")}));
        area->setParentItem(nullptr);
    }

    void itemContextOrBack()
    {
        // Version 9: the context trigger on an open pie calls the
        // controller's itemContext() when it has one, else back() as before.
        MockItemContextController host;
        host.controlActive = false;
        auto area = makeArea(&host);
        QVERIFY(area);
        key(area.get(), Qt::Key_Menu);
        QCOMPARE(host.calls, QStringList({QStringLiteral("itemContext -1 -1")}));
        key(area.get(), Qt::Key_Escape);
        QCOMPARE(host.calls.last(), QStringLiteral("back"));

        MockController plain;
        plain.controlActive = false;
        auto other = makeArea(&plain);
        QVERIFY(other);
        key(other.get(), Qt::Key_Menu);
        QCOMPARE(plain.calls, QStringList({QStringLiteral("back")}));
    }

    void inputReachesThePie()
    {
        // IN-1: the engine's hint ("Press Enter to flip") needs the input in
        // use. Through a ControlHost it reaches the host's pie.
        MockController pie;
        MockHostWithPie host;
        host.pie = &pie;
        auto area = makeArea(&host);
        QVERIFY(area);
        key(area.get(), Qt::Key_Right);
        QCOMPARE(pie.input, QStringLiteral("keyboard"));
        QCOMPARE(host.calls, QStringList({QStringLiteral("step 1")}));

        // IN-12: a controller with neither gets no dynamic property.
        MockBareController bare;
        auto other = makeArea(&bare);
        QVERIFY(other);
        key(other.get(), Qt::Key_Right);
        QCOMPARE(bare.calls, QStringList({QStringLiteral("step 1")}));
        QVERIFY(bare.dynamicPropertyNames().isEmpty());
        QVERIFY(host.dynamicPropertyNames().isEmpty());
    }

    void strokesEndWithTheAreaOrThePie()
    {
        // IN-3 and IN-15: a surface hidden or disabled mid-stroke, or a pie
        // that closes another way, leaves no hold, two fingers, held summon
        // or held activate behind.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockNotifyingController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));

        // Two fingers, then the area hides before they lift: the next
        // one-finger stroke is a stroke again.
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50)).press(1, QPoint(120, 50));
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(40, 50)).move(1, QPoint(130, 50));
        area->setVisible(false);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(40, 50)).release(1, QPoint(130, 50));
        area->setVisible(true);
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(60, 60));
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(140, 60));
        QTest::qWait(50); // Qt Quick compresses touch moves to the next frame
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(140, 60));
        const QStringList strokes = pie.calls.filter(QRegularExpression(QStringLiteral("^pointer(Pressed|Released)")));
        QCOMPARE(strokes, QStringList({QStringLiteral("pointerPressed 60 60"), QStringLiteral("pointerReleased 140 60")}));

        // A touch on the closed pie, the area hidden before the hold is
        // reached: nothing is summoned.
        pie.open = false;
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::qWait(100);
        area->setEnabled(false);
        QTest::qWait(650);
        QCOMPARE(summon.count(), 0);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(50, 50));
        area->setEnabled(true);

        // A right press summoned held; the area hid before its release. Later,
        // on an open pie, a right click is the item's context, not a choice.
        QTest::mousePress(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QCOMPARE(summon.count(), 1);
        area->setVisible(false);
        area->setVisible(true);
        pie.open = true;
        pie.calls.clear();
        QTest::mouseRelease(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50)); // its release after the hide: the summon is forgotten
        QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier, QPoint(130, 50));
        QVERIFY2(!pie.calls.join(u';').contains(QStringLiteral("pointerReleased")), qPrintable(pie.calls.join(u';')));
        QVERIFY(pie.calls.contains(QStringLiteral("back")));

        // Enter held when the pie closes another way: the hub is told, and the
        // release chooses nothing on the next pie (the pie navigation rule).
        key(area.get(), Qt::Key_Return);
        QVERIFY(area->property("activateHeld").toBool());
        QVERIFY(pie.isHeld);
        pie.setOpen(false);
        QVERIFY(!area->property("activateHeld").toBool());
        QVERIFY(!pie.isHeld);
        pie.setOpen(true);
        pie.calls.clear();
        QKeyEvent up(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &up);
        QVERIFY(!pie.calls.contains(QStringLiteral("select")));
        area->setParentItem(nullptr);
    }

    void unboundInputGoesOn()
    {
        // IN-5: with no pie open, a press no binding takes goes on to what
        // lies below (a reply field under recall's area); a summoning press
        // is still taken.
        MockPointerController pie;
        pie.open = false;
        QQuickWindow window;
        window.resize(200, 200);
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QMouseEvent left(QEvent::MouseButtonPress, QPointF(50, 50), QPointF(50, 50), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &left);
        QVERIFY(!left.isAccepted());
        QMouseEvent right(QEvent::MouseButtonPress, QPointF(50, 50), QPointF(50, 50), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &right);
        QVERIFY(right.isAccepted());
        QMouseEvent rightUp(QEvent::MouseButtonRelease, QPointF(50, 50), QPointF(50, 50), Qt::RightButton, Qt::NoButton, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &rightUp);
        pie.open = true;
        QMouseEvent onPie(QEvent::MouseButtonPress, QPointF(50, 50), QPointF(50, 50), Qt::MiddleButton, Qt::MiddleButton, Qt::NoModifier);
        QCoreApplication::sendEvent(area.get(), &onPie);
        QVERIFY(onPie.isAccepted()); // an open pie holds everything (rule 1.11)
        area->setParentItem(nullptr);

        // IN-13: Ctrl and the wheel with that zoom switched off are held over
        // a list too: they do nothing, as on a pie, and never scroll it.
        {
            KConfig c(QStringLiteral("ticktockrc"));
            c.group(QStringLiteral("Input")).writeEntry("ZoomWheel", false);
            c.sync();
        }
        MockController listPie;
        listPie.open = false;
        auto list = makeArea(&listPie);
        QVERIFY(list);
        list->setProperty("overList", true);
        QSignalSpy scroll(list.get(), SIGNAL(listScrollRequested(qreal, QString)));
        QSignalSpy zoom(list.get(), SIGNAL(listZoomRequested(int)));
        QWheelEvent ctrl(QPointF(5, 5), QPointF(5, 5), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(list.get(), &ctrl);
        QVERIFY(ctrl.isAccepted());
        QCOMPARE(scroll.count(), 0);
        QCOMPARE(zoom.count(), 0);
        {
            KConfig c(QStringLiteral("ticktockrc"));
            c.group(QStringLiteral("Input")).writeEntry("ZoomWheel", true);
            c.sync();
        }
    }

    void keypadAndShiftedKeys()
    {
        // IN-4: the keypad's keys and a plus typed with Shift match the
        // keyboard row as the main block's do; they never quick-select.
        MockController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        key(area.get(), Qt::Key_Enter, Qt::KeypadModifier);
        QKeyEvent enterUp(QEvent::KeyRelease, Qt::Key_Enter, Qt::KeypadModifier);
        QCoreApplication::sendEvent(area.get(), &enterUp);
        key(area.get(), Qt::Key_Up, Qt::KeypadModifier); // NumLock off
        key(area.get(), Qt::Key_Plus, Qt::ControlModifier | Qt::ShiftModifier); // Ctrl with Shift+= on a US layout
        key(area.get(), Qt::Key_Plus, Qt::ControlModifier | Qt::KeypadModifier);
        key(area.get(), Qt::Key_Minus, Qt::ControlModifier | Qt::KeypadModifier);
        QCOMPARE(pie.calls,
                 QStringList({QStringLiteral("select"), QStringLiteral("step -1"), QStringLiteral("zoomBy 1"), QStringLiteral("zoomBy 1"), QStringLiteral("zoomBy -1")}));

        // Shift stays where it is part of the combination.
        MockItemContextController host;
        host.controlActive = false;
        auto other = makeArea(&host);
        QVERIFY(other);
        key(other.get(), Qt::Key_F10, Qt::ShiftModifier);
        QCOMPARE(host.calls, QStringList({QStringLiteral("itemContext -1 -1")}));
    }

    void pinchAndTwist()
    {
        QQuickWindow window;
        window.resize(200, 200);
        MockControlHost host; // a control is open
        auto area = makeArea(&host);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        std::unique_ptr<QPointingDevice> pad(QTest::createTouchDevice(QInputDevice::DeviceType::TouchPad));
        const auto gesture = [&](Qt::NativeGestureType type, qreal value) {
            QNativeGestureEvent e(type, pad.get(), 2, QPointF(50, 50), QPointF(50, 50), QPointF(50, 50), value, QPointF());
            QCoreApplication::sendEvent(&window, &e);
        };
        const auto twists = [&] {
            return host.calls.filter(QStringLiteral("twist")).size();
        };
        const auto zooms = [&] {
            return host.calls.filter(QStringLiteral("zoomBy")).size();
        };

        // IN-7: fingers never stay aligned. A pinch over an open control
        // zooms and does not turn it.
        gesture(Qt::BeginNativeGesture, 0);
        for (int i = 0; i < 8; ++i) {
            gesture(Qt::ZoomNativeGesture, 0.03);
            gesture(Qt::RotateNativeGesture, 1);
        }
        gesture(Qt::EndNativeGesture, 0);
        QCOMPARE(twists(), 0);
        QVERIFY(zooms() >= 1);

        // And a twist turns it, all of it, and does not zoom.
        host.calls.clear();
        gesture(Qt::BeginNativeGesture, 0);
        for (int i = 0; i < 4; ++i) {
            gesture(Qt::RotateNativeGesture, 3);
            gesture(Qt::ZoomNativeGesture, 0.005);
        }
        gesture(Qt::EndNativeGesture, 0);
        QCOMPARE(zooms(), 0);
        QCOMPARE(host.calls, QStringList({QStringLiteral("twist 9"), QStringLiteral("twist 3")}));
        area->setParentItem(nullptr);

        // IN-8: a pause ends the host's pinch; nothing of it carries over.
        MockController pie;
        pie.open = false;
        auto list = makeArea(&pie);
        QVERIFY(list);
        list->setProperty("overList", true);
        QSignalSpy zoom(list.get(), SIGNAL(listZoomRequested(int)));
        QMetaObject::invokeMethod(list.get(), "touchPinch", Q_ARG(qreal, 0.07));
        QTest::qWait(400);
        QMetaObject::invokeMethod(list.get(), "touchPinch", Q_ARG(qreal, 0.07));
        QCOMPARE(zoom.count(), 0);

        // IN-9: growing to x2 and shrinking to x0.5 are as many notches.
        QTest::qWait(400);
        QMetaObject::invokeMethod(list.get(), "touchPinch", Q_ARG(qreal, 1.0));
        const int in = zoom.count();
        QCOMPARE(in, 6); // ln 2 / ln 1.12
        QTest::qWait(400);
        QMetaObject::invokeMethod(list.get(), "touchPinch", Q_ARG(qreal, -0.5));
        QCOMPARE(zoom.count() - in, 6);
        QCOMPARE(zoom.last().at(0).toInt(), -1);
    }

    void penAndTouchpadHover()
    {
        // IN-19: a pen's tablet events reach the area (Qt Quick gives them
        // only to pointer handlers; the area takes them from its window).
        QQuickWindow window;
        window.resize(200, 200);
        MockPointerController pie;
        pie.open = false;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        QPointingDevice pen(QStringLiteral("test pen"), 4711, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                            QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
        const auto tablet = [&](QEvent::Type type, QPoint at, Qt::MouseButton button, Qt::MouseButtons buttons) {
            QTabletEvent e(type, &pen, at, window.mapToGlobal(at), buttons ? 0.5 : 0, 0, 0, 0, 0, 0, Qt::NoModifier, button, buttons);
            QCoreApplication::sendEvent(&window, &e);
            return e.isAccepted();
        };

        // The barrel (QtWayland's middle button) summons the context pie, held.
        QVERIFY(tablet(QEvent::TabletPress, QPoint(50, 50), Qt::MiddleButton, Qt::MiddleButton));
        QCOMPARE(summon.count(), 1);
        QCOMPARE(summon.at(0).at(0).toString(), QStringLiteral("context"));
        pie.open = true;
        tablet(QEvent::TabletRelease, QPoint(50, 50), Qt::MiddleButton, Qt::NoButton);
        pie.calls.clear();
        // Hover aims; the tip presses and lifts; the barrel on an open pie is
        // the item's context (back for a controller without itemContext).
        QVERIFY(tablet(QEvent::TabletMove, QPoint(120, 50), Qt::NoButton, Qt::NoButton));
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("pen"));
        tablet(QEvent::TabletPress, QPoint(120, 50), Qt::LeftButton, Qt::LeftButton);
        tablet(QEvent::TabletRelease, QPoint(120, 50), Qt::LeftButton, Qt::NoButton);
        tablet(QEvent::TabletPress, QPoint(120, 50), Qt::MiddleButton, Qt::MiddleButton);
        tablet(QEvent::TabletRelease, QPoint(120, 50), Qt::MiddleButton, Qt::NoButton);
        QCOMPARE(pie.calls, QStringList({QStringLiteral("pointerMoved 120 50"), QStringLiteral("pointerPressed 120 50"),
                                         QStringLiteral("pointerReleased 120 50"), QStringLiteral("back")}));
        // A pen hovering a closed surface is not held: what lies below keeps it.
        // Asked of the area's filter itself, since the window's own delivery
        // goes on to accept the hover afterwards.
        pie.open = false;
        {
            QTabletEvent hover(QEvent::TabletMove, &pen, QPointF(60, 60), window.mapToGlobal(QPointF(60, 60)), 0, 0, 0, 0, 0, 0, Qt::NoModifier,
                               Qt::NoButton, Qt::NoButton);
            QVERIFY(!static_cast<QObject *>(area.get())->eventFilter(&window, &hover));
        }
        pie.open = true;

        // IN-20: after the touchpad, a hover (Qt Quick's mouse) stays the
        // touchpad's; a mouse press switches back.
        std::unique_ptr<QPointingDevice> pad(QTest::createTouchDevice(QInputDevice::DeviceType::TouchPad));
        QMouseEvent padPress(QEvent::MouseButtonPress, QPointF(90, 90), QPointF(90, 90), window.mapToGlobal(QPointF(90, 90)), Qt::LeftButton,
                             Qt::LeftButton, Qt::NoModifier, pad.get());
        QCoreApplication::sendEvent(area.get(), &padPress);
        QMouseEvent padRelease(QEvent::MouseButtonRelease, QPointF(90, 90), QPointF(90, 90), window.mapToGlobal(QPointF(90, 90)), Qt::LeftButton,
                               Qt::NoButton, Qt::NoModifier, pad.get());
        QCoreApplication::sendEvent(area.get(), &padRelease);
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("touchpad"));
        QTest::mouseMove(&window, QPoint(150, 120));
        QTRY_VERIFY(pie.calls.contains(QStringLiteral("pointerMoved 150 120")));
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("touchpad"));
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(150, 120));
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("mouse"));
        area->setParentItem(nullptr);
    }

    void aPointerBackAtItsOldPixelHasMoved()
    {
        // tick-tock-timepiece#173: a click on the clock opened a pie, and one
        // move took the pointer to the very pixel where it was when the pie
        // was last open: taken for a still pointer, it aimed nothing.
        QQuickWindow window;
        window.resize(200, 200);
        MockController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // As The Timepiece binds it: hidden and disabled with no pie open.
        const auto setOpen = [&](bool open) {
            pie.open = open;
            area->setEnabled(open);
            area->setVisible(open);
            pie.calls.clear();
        };
        const QString there = QStringLiteral("pointerMoved 150 120");
        QTest::mouseMove(&window, QPoint(20, 20)); // not where the test before left it
        QTest::mouseMove(&window, QPoint(150, 120));
        QTRY_VERIFY(pie.calls.contains(there));
        for (const bool disabledOnly : {false, true}) {
            setOpen(false);
            area->setVisible(disabledOnly);
            QTest::mouseMove(&window, QPoint(40, 40));
            setOpen(true);
            QTest::mouseMove(&window, QPoint(150, 120)); // before the next frame
            QVERIFY2(pie.calls.contains(there), qPrintable(pie.calls.join(u'|')));
            // Reported again where it is: still.
            pie.calls.clear();
            QTest::mouseMove(&window, QPoint(150, 120));
            QTest::qWait(50);
            QCOMPARE(pie.calls, QStringList());
        }
        area->setParentItem(nullptr);
    }

    void aStillPointerIsNoInputWhenAKeyOpensThePie()
    {
        QQuickWindow window;
        window.resize(200, 200);
        MockController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto setOpen = [&](bool open) {
            pie.open = open;
            area->setEnabled(open);
            area->setVisible(open);
        };
        const auto staysTheKeys = [&] {
            QTest::qWait(100); // Qt Quick reports the pointer under the area
            return pie.calls.filter(QStringLiteral("pointerMoved")).isEmpty() && area->property("activeInput").toString() == u"keyboard";
        };
        QTest::mouseMove(&window, QPoint(20, 20)); // not where the test before left it
        QTest::mouseMove(&window, QPoint(150, 120));
        QTRY_VERIFY(pie.calls.contains(QStringLiteral("pointerMoved 150 120")));
        // Closed and opened again with the keys, the pointer left alone.
        key(area.get(), Qt::Key_Right);
        setOpen(false);
        QTest::qWait(50);
        pie.calls.clear();
        setOpen(true);
        QVERIFY2(staysTheKeys(), qPrintable(pie.calls.join(u'|')));
        // Moved while the pie was closed, then opened by a key the host
        // passes on with the pointer's place.
        setOpen(false);
        QTest::mouseMove(&window, QPoint(40, 40));
        QTest::qWait(50);
        pie.calls.clear();
        QMetaObject::invokeMethod(area.get(), "modifierTapped", Q_ARG(QString, QStringLiteral("Meta")), Q_ARG(qreal, 40), Q_ARG(qreal, 40));
        setOpen(true);
        QVERIFY2(staysTheKeys(), qPrintable(pie.calls.join(u'|')));
        // Then it moves: the mouse's.
        QTest::mouseMove(&window, QPoint(41, 40));
        QTRY_VERIFY(pie.calls.contains(QStringLiteral("pointerMoved 41 40")));
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("mouse"));
        area->setParentItem(nullptr);
    }

    void whereThePointerRestsIsNoInputOnANewSurface()
    {
        // The Menu key opens a context pie at the focused file, on a surface
        // of its own: the pointer, left alone somewhere else, is under it and
        // reported for the first time. It aimed the slice nearest to it.
        for (const bool byKey : {true, false}) {
            QQuickWindow window;
            window.resize(200, 200);
            MockController pie;
            pie.controlActive = false;
            auto area = makeArea(&pie);
            QVERIFY(area);
            area->setParentItem(window.contentItem());
            area->setSize(QSizeF(200, 200));
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            if (byKey) {
                QVERIFY(QMetaObject::invokeMethod(area.get(), "openedByKey"));
            }
            pie.calls.clear();
            QTest::mouseMove(&window, byKey ? QPoint(150, 120) : QPoint(151, 121));
            QTest::qWait(60);
            QCOMPARE(pie.calls.filter(QStringLiteral("pointerMoved")).isEmpty(), byKey);
            // Then it moves, however little: the mouse's again.
            QTest::mouseMove(&window, QPoint(149, 120));
            QTRY_VERIFY(pie.calls.contains(QStringLiteral("pointerMoved 149 120")));
            area->setParentItem(nullptr);
        }
    }

    void metaClosesAnOpenPie()
    {
        // HS-18 (version 11): Meta tapped with a pie open closes it whole.
        // The session blocks KWin's Meta shortcut then, so the surface sees
        // the key itself; a host's modifierTapped does the same.
        MockDismissController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        const auto meta = [&](QEvent::Type type) {
            QKeyEvent e(type, Qt::Key_Meta, type == QEvent::KeyPress ? Qt::MetaModifier : Qt::NoModifier);
            QCoreApplication::sendEvent(area.get(), &e);
        };
        meta(QEvent::KeyPress);
        meta(QEvent::KeyRelease);
        QCOMPARE(pie.calls, QStringList({QStringLiteral("dismiss")}));

        // Meta with another key is a combination, not a tap.
        pie.open = true;
        pie.calls.clear();
        meta(QEvent::KeyPress);
        key(area.get(), Qt::Key_Right, Qt::MetaModifier);
        meta(QEvent::KeyRelease);
        QVERIFY(!pie.calls.contains(QStringLiteral("dismiss")));

        QMetaObject::invokeMethod(area.get(), "modifierTapped", Q_ARG(QString, QStringLiteral("Meta")), Q_ARG(qreal, 10), Q_ARG(qreal, 10));
        QCOMPARE(pie.calls.last(), QStringLiteral("dismiss"));

        // No pie open: the surface leaves Meta to KWin's shortcut.
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        meta(QEvent::KeyPress);
        meta(QEvent::KeyRelease);
        QCOMPARE(summon.count(), 0);

        // A controller without dismiss() goes back until it is closed.
        MockNotifyingBack plain;
        auto other = makeArea(&plain);
        QVERIFY(other);
        QMetaObject::invokeMethod(other.get(), "modifierTapped", Q_ARG(QString, QStringLiteral("Meta")), Q_ARG(qreal, 10), Q_ARG(qreal, 10));
        QCOMPARE(plain.calls, QStringList({QStringLiteral("back"), QStringLiteral("back"), QStringLiteral("back")}));
    }

    void droppedStrokesAreCancelled()
    {
        // IN-2: a press that gets no release is cancelled in the engine, or
        // it stays held: a second finger, and a still hold lifted.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockCancelController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto strokes = [&] {
            return pie.calls.filter(QRegularExpression(QStringLiteral("^pointer(Pressed|Released|Cancelled)")));
        };

        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::touchEvent(&window, screen.get()).stationary(0).press(1, QPoint(120, 50));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(50, 50)).release(1, QPoint(120, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerCancelled")}));

        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(60, 60));
        QTest::qWait(650);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(60, 60));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 60 60"), QStringLiteral("pointerCancelled")}));
        QCOMPARE(pie.calls.last(), QStringLiteral("back")); // then the item's context, or back

        // The surface hidden mid-press (IN-3's paths): the engine's press is
        // cancelled too.
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(70, 70));
        area->setVisible(false);
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 70 70"), QStringLiteral("pointerCancelled")}));
        area->setVisible(true);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(70, 70));
        area->setParentItem(nullptr);
    }

    void aCancelledTouchChoosesNothing()
    {
        // The gesture vocabulary's rule 4: a press the compositor takes away
        // (KWin does for its three-finger swipe) ends with no gesture. It is
        // no lift: it chooses no slice, opens no item's context, and a hold
        // running with no pie open summons nothing.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockCancelController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        const auto strokes = [&] {
            return pie.calls.filter(QRegularExpression(QStringLiteral("^(back|pointer(Pressed|Released|Cancelled))")));
        };
        const auto cancel = [&] {
            QTouchEvent e(QEvent::TouchCancel, screen.get());
            QCoreApplication::sendEvent(&window, &e);
        };

        // A short press, then one held past the hold time.
        for (const int wait : {0, 650}) {
            pie.calls.clear();
            QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
            QTest::qWait(wait);
            cancel();
            QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerCancelled")}));
            QVERIFY(!area->property("activateHeld").toBool());
        }

        // No pie open, cancelled before the hold time.
        pie.open = false;
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        cancel();
        QTest::qWait(650);
        QCOMPARE(summon.count(), 0);
        QCOMPARE(strokes(), QStringList());

        // A hold that summoned, cancelled while the finger slides: the pie
        // stays as it is and its press ends.
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTRY_COMPARE_WITH_TIMEOUT(summon.count(), 1, 1500);
        pie.open = true;
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(120, 60));
        cancel();
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerCancelled")}));

        // And the next touch is a whole new press.
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(60, 60));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(60, 60));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 60 60"), QStringLiteral("pointerReleased 60 60")}));
        area->setParentItem(nullptr);
    }

    void aSecondFingerCancelsTheFirstPress()
    {
        // Rule 4 again. Over an open control the first finger's press used to
        // be let go where it was, which picked an entry on the reel.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockCancelController control; // controlActive
        auto area = makeArea(&control);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        const auto strokes = [&] {
            return control.calls.filter(QRegularExpression(QStringLiteral("^(back|pointer(Pressed|Released|Cancelled))")));
        };
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::touchEvent(&window, screen.get()).stationary(0).press(1, QPoint(120, 50));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(50, 50)).release(1, QPoint(120, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerCancelled")}));

        // The finger that summoned by a hold is a press too.
        control.open = false;
        control.controlActive = false;
        control.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTRY_COMPARE_WITH_TIMEOUT(summon.count(), 1, 1500);
        control.open = true;
        QTest::touchEvent(&window, screen.get()).stationary(0).press(1, QPoint(120, 50));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(50, 50)).release(1, QPoint(120, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerCancelled")}));
        area->setParentItem(nullptr);
    }

    void aLateTimerMakesNoHold()
    {
        // Rule 5 with no pie open, where the hold acts while the finger is
        // down: on a busy computer the timer and a quick tap's lift come due
        // together, and the tap must not summon. Here the lift is handled
        // right after the timer, in the same round of the event loop.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        MockCancelController pie;
        pie.open = false;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        const auto touch = [&](QEvent::Type type, QEventPoint::State state, quint64 at) {
            QTouchEvent e(type, screen.get(), Qt::NoModifier, {QEventPoint(0, state, QPointF(50, 50), QPointF(50, 50))});
            e.setTimestamp(at);
            QCoreApplication::sendEvent(area.get(), &e);
        };
        touch(QEvent::TouchBegin, QEventPoint::Pressed, 10000);
        QTimer::singleShot(560, Qt::PreciseTimer, area.get(), [&] { // the hold timer is coarse: 500 ms give or take 25
            touch(QEvent::TouchEnd, QEventPoint::Released, 10100);
        });
        QTest::qSleep(650);
        QTest::qWait(200);
        QCOMPARE(summon.count(), 0);

        // A finger still down then does summon.
        touch(QEvent::TouchBegin, QEventPoint::Pressed, 20000);
        QTest::qSleep(600);
        QTRY_COMPARE_WITH_TIMEOUT(summon.count(), 1, 1000);
        touch(QEvent::TouchEnd, QEventPoint::Released, 20700);
        QCOMPARE(summon.count(), 1);
    }

    void aLongStrokeIsNoHold()
    {
        // Rule 3: lifted farther away than the hold distance, with no move
        // reported on the way, a long press is a stroke.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockCancelController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::qWait(650);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(150, 50));
        QVERIFY2(pie.calls.contains(QStringLiteral("pointerReleased 150 50")), qPrintable(pie.calls.join(u';')));
        QVERIFY(!pie.calls.contains(QStringLiteral("back")));
        area->setParentItem(nullptr);
    }

    void anOwnedMousePressHoldsEverythingElse()
    {
        // The reel's letters (the maintainer, 2026-12-18): from the press to
        // its release, nothing but that pointer reaches the controller.
        QQuickWindow window;
        window.resize(200, 200);
        MockOwningController pie;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        const auto wheel = [&](Qt::KeyboardModifiers mods) {
            QWheelEvent e(QPointF(5, 5), QPointF(5, 5), QPoint(), QPoint(0, 120), Qt::LeftButton, mods, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(area.get(), &e);
        };
        const auto keyUp = [&](int k) {
            QKeyEvent e(QEvent::KeyRelease, k, Qt::NoModifier);
            QCoreApplication::sendEvent(area.get(), &e);
        };

        // Only the stroke: Qt Quick's hover on the way to a press comes and goes.
        const auto strokes = [&] {
            const QStringList all = std::exchange(pie.calls, {});
            return all.mid(std::max<qsizetype>(0, all.indexOf(QRegularExpression(QStringLiteral("^pointerPressed.*")))));
        };
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        QTest::mouseMove(&window, QPoint(60, 50));
        QTest::mousePress(&window, Qt::RightButton, Qt::NoModifier, QPoint(60, 50));
        QTest::mouseRelease(&window, Qt::RightButton, Qt::NoModifier, QPoint(60, 50));
        QTest::mousePress(&window, Qt::MiddleButton, Qt::NoModifier, QPoint(60, 50)); // let go after the stroke
        wheel(Qt::NoModifier);
        wheel(Qt::ControlModifier);
        for (const int k : {Qt::Key_Up, Qt::Key_Left, Qt::Key_PageDown, Qt::Key_Tab, Qt::Key_Space, Qt::Key_Menu, Qt::Key_K, Qt::Key_Return}) {
            key(area.get(), k);
        }
        key(area.get(), Qt::Key_Plus, Qt::ControlModifier);
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("B")), Q_ARG(bool, true));
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 1), Q_ARG(qreal, 0));
        QTest::mouseMove(&window, QPoint(80, 50));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(90, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerMoved 60 50"), QStringLiteral("pointerMoved 80 50"),
                                         QStringLiteral("pointerMoved 90 50"), QStringLiteral("pointerReleased 90 50")}));
        QCOMPARE(area->property("activeInput").toString(), QStringLiteral("mouse")); // no key took over
        // What went down meanwhile does nothing as it is let go.
        pie.calls.clear();
        keyUp(Qt::Key_Return); // Enter would choose
        QTest::mouseRelease(&window, Qt::MiddleButton, Qt::NoModifier, QPoint(90, 50));
        QCOMPARE(pie.calls, QStringList());
        // A right button that went down meanwhile, let go after the left.
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        QTest::mousePress(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        QTest::mouseRelease(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerReleased 50 50")}));

        // Everything answers again at once.
        pie.calls.clear();
        wheel(Qt::NoModifier);
        key(area.get(), Qt::Key_Up);
        QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("turn 1"), QStringLiteral("step 1"), QStringLiteral("back")}));

        // Esc and Meta are the ways out.
        pie.calls.clear();
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        key(area.get(), Qt::Key_Escape);
        key(area.get(), Qt::Key_Meta);
        keyUp(Qt::Key_Meta);
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("back"), QStringLiteral("dismiss")}));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));

        // A press that does not own the pointer (a dial's): as ever.
        pie.calls.clear();
        pie.owns = false;
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        wheel(Qt::NoModifier);
        QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier, QPoint(50, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("turn 1"), QStringLiteral("back")}));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        area->setParentItem(nullptr);
    }

    void anOwnedFingerHoldsTheOthers()
    {
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockOwningController pie;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        // A second finger comes, twists, pinches and goes; a third stays on.
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(50, 50));
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(60, 50));
        QTest::touchEvent(&window, screen.get()).stationary(0).press(1, QPoint(150, 50));
        QTest::touchEvent(&window, screen.get()).stationary(0).move(1, QPoint(150, 150));
        QTest::touchEvent(&window, screen.get()).stationary(0).move(1, QPoint(70, 190));
        QTest::touchEvent(&window, screen.get()).stationary(0).release(1, QPoint(70, 190));
        QTest::touchEvent(&window, screen.get()).move(0, QPoint(70, 50));
        QTest::touchEvent(&window, screen.get()).stationary(0).press(2, QPoint(20, 150));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(80, 50)).stationary(2);
        QTest::touchEvent(&window, screen.get()).move(2, QPoint(30, 160));
        QTest::touchEvent(&window, screen.get()).release(2, QPoint(30, 160));
        QCOMPARE(pie.calls.mid(pie.calls.indexOf(QStringLiteral("pointerPressed 50 50"))), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerMoved 60 50"), QStringLiteral("pointerMoved 70 50"),
                                         QStringLiteral("pointerReleased 80 50")}));

        // Held still past the hold's time and lifted: a release, not a hold.
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(60, 60));
        QTest::qWait(650);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(60, 60));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("pointerPressed 60 60"), QStringLiteral("pointerReleased 60 60")}));

        // The grab taken away: cancelled, and the next touch is a new one.
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(70, 70));
        area->setVisible(false);
        QCOMPARE(pie.calls, QStringList({QStringLiteral("pointerPressed 70 70"), QStringLiteral("pointerCancelled")}));
        area->setVisible(true);
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(70, 70));
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(40, 40));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(40, 40));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("pointerPressed 40 40"), QStringLiteral("pointerReleased 40 40")}));
        area->setParentItem(nullptr);
    }

    void strokesOutlastADeactivation()
    {
        // A window that opens while the pie is up is activated, which
        // deactivates the pie's window for a moment, and Qt Quick drops its
        // pointer grabs. The click or touch in progress still ends with its
        // release on the open pie (rule 1.11); on a closed pie it is
        // forgotten, as before.
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        QQuickWindow window;
        window.resize(200, 200);
        MockCancelController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        area->setParentItem(window.contentItem());
        area->setSize(QSizeF(200, 200));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QQuickWindow other; // the window that opens
        other.resize(100, 100);
        const auto activate = [](QWindow *w) {
            w->requestActivate();
            return QTest::qWaitForWindowActive(w);
        };
        QVERIFY(activate(&window));
        const auto strokes = [&] {
            return pie.calls.filter(QRegularExpression(QStringLiteral("^pointer(Pressed|Released|Cancelled)")));
        };

        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
        other.show();
        QVERIFY(activate(&other));
        QVERIFY(!window.isActive());
        QTest::mouseMove(&window, QPoint(120, 50));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(130, 50));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 50 50"), QStringLiteral("pointerReleased 130 50")}));

        // The same with the release while the pie's window is active again.
        pie.calls.clear();
        QVERIFY(activate(&window));
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(60, 60));
        QVERIFY(activate(&other));
        QVERIFY(activate(&window));
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(140, 60));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 60 60"), QStringLiteral("pointerReleased 140 60")}));

        // A finger.
        pie.calls.clear();
        QTest::touchEvent(&window, screen.get()).press(0, QPoint(70, 70));
        QVERIFY(activate(&other));
        QTest::touchEvent(&window, screen.get()).release(0, QPoint(150, 70));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 70 70"), QStringLiteral("pointerReleased 150 70")}));

        // The pie closes while the window is not active: the press is over.
        pie.calls.clear();
        QVERIFY(activate(&window));
        QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, QPoint(80, 80));
        QVERIFY(activate(&other));
        area->setVisible(false);
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 80 80"), QStringLiteral("pointerCancelled")}));
        area->setVisible(true);
        QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, QPoint(80, 80));
        QCOMPARE(strokes(), QStringList({QStringLiteral("pointerPressed 80 80"), QStringLiteral("pointerCancelled")}));
        area->setParentItem(nullptr);
    }

    void zoomSettingsFromTicktockrc()
    {
        // ticktockrc [Input] (the input kcfg): a switched-off input zooms nothing.
        auto write = [](bool wheel) {
            KConfig c(QStringLiteral("ticktockrc"));
            c.group(QStringLiteral("Input")).writeEntry("ZoomWheel", wheel);
            c.sync();
        };
        write(false);
        MockController pie;
        pie.controlActive = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        ctrlWheel(area.get(), 1);
        QVERIFY(!pie.calls.contains(QStringLiteral("zoomBy 1")));
        write(true);
        auto again = makeArea(&pie);
        ctrlWheel(again.get(), 1);
        QVERIFY(pie.calls.contains(QStringLiteral("zoomBy 1")));

        // Written with no change notification (as when kwriteconfig6
        // --notify's signal is lost): the area that is already there reads
        // the file again as the setting comes to matter.
        pie.calls.clear();
        QTest::qWait(20); // a later modification time
        write(false);
        ctrlWheel(again.get(), 1);
        QVERIFY(!pie.calls.contains(QStringLiteral("zoomBy 1")));
        QTest::qWait(20);
        write(true);
        ctrlWheel(again.get(), 1);
        QVERIFY(pie.calls.contains(QStringLiteral("zoomBy 1")));
    }

    void metaAltTOpensTheStatusPie()
    {
        // Format 12, TP-15: Meta+Alt+T with no pie open asks for the
        // Timepiece's status pie.
        MockController pie;
        pie.open = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy summon(area.get(), SIGNAL(summonRequested(QString, qreal, qreal, bool, int)));
        key(area.get(), Qt::Key_T, Qt::MetaModifier | Qt::AltModifier);
        QCOMPARE(summon.count(), 1);
        QCOMPARE(summon.at(0).at(0).toString(), QStringLiteral("status"));
        QCOMPARE(summon.at(0).at(3).toBool(), false);
    }

    void altTapOpensTheMenuBar()
    {
        // Format 6, rule 2.36: Alt tapped alone with no pie open asks for the
        // menu bar's pie where the tap was; with a pie open it is held.
        MockController pie;
        pie.open = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy menuBar(area.get(), SIGNAL(menuBarRequested(qreal, qreal)));
        QMetaObject::invokeMethod(area.get(), "modifierTapped", Q_ARG(QString, QStringLiteral("Alt")), Q_ARG(qreal, 300), Q_ARG(qreal, 200));
        QCOMPARE(menuBar.count(), 1);
        QCOMPARE(menuBar.at(0).at(0).toReal(), 300.0);
        QCOMPARE(menuBar.at(0).at(1).toReal(), 200.0);
        pie.open = true;
        QMetaObject::invokeMethod(area.get(), "modifierTapped", Q_ARG(QString, QStringLiteral("Alt")), Q_ARG(qreal, 300), Q_ARG(qreal, 200));
        QCOMPARE(menuBar.count(), 1);
        QCOMPARE(pie.calls, QStringList());
    }

    void timepieceZoom()
    {
        // Format 5: with no pie open, Ctrl and the wheel or Ctrl with plus or
        // minus zoom the bare Timepiece, and only where the host says the
        // input is over it.
        MockController pie;
        pie.open = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QCOMPARE(area->property("lastError").toString(), QString());
        QSignalSpy zoom(area.get(), SIGNAL(timepieceZoomRequested(int)));

        ctrlWheel(area.get(), 1);
        key(area.get(), Qt::Key_Plus, Qt::ControlModifier);
        QCOMPARE(zoom.count(), 0); // not over the clock: nothing

        area->setProperty("onTimepiece", true);
        ctrlWheel(area.get(), 1);
        ctrlWheel(area.get(), -1);
        key(area.get(), Qt::Key_Minus, Qt::ControlModifier);
        QCOMPARE(zoom.count(), 3);
        QCOMPARE(zoom.at(0).at(0).toInt(), 1);
        QCOMPARE(zoom.at(1).at(0).toInt(), -1);
        QCOMPARE(zoom.at(2).at(0).toInt(), -1);
        QCOMPARE(pie.calls, QStringList()); // the clock's zoom, not the pie's

        // With a pie open, the pie zooms as before.
        pie.open = true;
        ctrlWheel(area.get(), 1);
        QCOMPARE(zoom.count(), 3);
        QCOMPARE(pie.calls, QStringList({QStringLiteral("zoomBy 1")}));

        // A Timepiece's area with no controller works too.
        auto bare = makeArea(nullptr);
        QVERIFY(bare);
        bare->setProperty("onTimepiece", true);
        QSignalSpy bareZoom(bare.get(), SIGNAL(timepieceZoomRequested(int)));
        ctrlWheel(bare.get(), 1);
        QCOMPARE(bareZoom.count(), 1);
    }

    // The pie mode for an input, for a pie opened outside the input surface
    // (rule 1.9): on PieInputArea, and on the ModuleInfo singleton from the
    // installed matrix (here TICKTOCK_INPUT_MATRIX).
    void modeFor()
    {
        MockController pie;
        auto area = makeArea(&pie);
        QVERIFY(area);
        auto mode = [&](const char *input) {
            int m = -2;
            QMetaObject::invokeMethod(area.get(), "modeFor", Q_RETURN_ARG(int, m), Q_ARG(QString, QString::fromLatin1(input)));
            return m;
        };
        QCOMPARE(mode("mouse"), 0); // node chain
        QCOMPARE(mode("touch-screen"), 0);
        QCOMPARE(mode("keyboard"), 1); // child ring
        QCOMPARE(mode("controller"), 1); // the release 2 draft, loaded here
        QCOMPARE(mode("nothing"), -1);

        qputenv("TICKTOCK_INPUT_MATRIX", MATRIX_FILE);
        QQmlComponent component(&m_engine);
        component.setData("import QtQml\nimport org.ticktock.input\nQtObject {\n"
                          "  property int mouse: ModuleInfo.modeFor(\"mouse\")\n"
                          "  property int keyboard: ModuleInfo.modeFor(\"keyboard\")\n"
                          "  property int controller: ModuleInfo.modeFor(\"controller\")\n"
                          "  property int touchHold: ModuleInfo.holdTiming(\"touch-screen\").ms\n"
                          "  property string error: ModuleInfo.lastError\n}",
                          QUrl());
        std::unique_ptr<QObject> o(component.create());
        QVERIFY2(o, qPrintable(component.errorString()));
        QCOMPARE(o->property("mouse").toInt(), 0);
        QCOMPARE(o->property("keyboard").toInt(), 1);
        QCOMPARE(o->property("controller").toInt(), -1); // release 1 only: no draft
        QCOMPARE(o->property("touchHold").toInt(), 500);
        QCOMPARE(o->property("error").toString(), QString());
    }

    // Format 16: the shared values in QML, with no PieInputArea and no pie.
    void gestureValuesInQml()
    {
        qputenv("TICKTOCK_INPUT_MATRIX", MATRIX_FILE);
        QQmlComponent component(&m_engine);
        component.setData("import QtQml\nimport org.ticktock.input\nQtObject {\n"
                          "  property var v: [GestureValues.pressHoldMs, GestureValues.pressHoldDistance, GestureValues.timepieceMoveHoldMs,\n"
                          "    GestureValues.listHoldMs, GestureValues.overlayHoldMs, GestureValues.controllerHoldMs, GestureValues.overlaySpreadHoldMs,\n"
                          "    GestureValues.flickSpeed, GestureValues.pinchNotch, GestureValues.twistLock, GestureValues.zoomLock,\n"
                          "    GestureValues.stickCenter, GestureValues.triggerPress].join(\"; \")\n"
                          "  property bool guess: GestureValues.isGuess(\"press-hold\")\n"
                          "  property bool given: GestureValues.isGuess(\"controller-hold\")\n}",
                          QUrl());
        std::unique_ptr<QObject> o(component.create());
        QVERIFY2(o, qPrintable(component.errorString()));
        QCOMPARE(o->property("v").toString(), QStringLiteral("500; 12; 600; 500; 500; 2000; 2000; 600; 0.12; 8; 0.06; 0.15; 0.5"));
        QCOMPARE(o->property("guess").toBool(), true);
        QCOMPARE(o->property("given").toBool(), false);
    }

    // Format 16: the area and ModuleInfo take the handheld's rows on a
    // handheld, unless told not to.
    void handheldRowsOnAHandheld()
    {
        const auto unset = qScopeGuard([] {
            qunsetenv("TICKTOCK_INPUT_DEVICE");
            qunsetenv("TICKTOCK_HANDHELD");
        });
        qputenv("TICKTOCK_INPUT_MATRIX", MATRIX_FILE);
        qputenv("TICKTOCK_HANDHELD", "1");
        const auto info = [](QObject *o) {
            return QStringLiteral("%1 %2 %3 %4").arg(o->property("handheld").toBool()).arg(o->property("device").toString()).arg(o->property("touch").toInt()).arg(o->property("mouse").toInt());
        };
        for (const bool on : {false, true}) {
            if (on) {
                qunsetenv("TICKTOCK_INPUT_DEVICE");
            } else {
                qputenv("TICKTOCK_INPUT_DEVICE", "desktop");
            }
            QQmlEngine engine; // its own ModuleInfo
            QQmlComponent component(&engine);
            component.setData("import QtQml\nimport org.ticktock.input\nQtObject {\n"
                              "  property bool handheld: ModuleInfo.handheld\n  property string device: ModuleInfo.device\n"
                              "  property int touch: ModuleInfo.modeFor(\"touch-screen\")\n  property int mouse: ModuleInfo.modeFor(\"mouse\")\n}",
                              QUrl());
            std::unique_ptr<QObject> o(component.create());
            QVERIFY2(o, qPrintable(component.errorString()));
            QCOMPARE(info(o.get()), on ? QStringLiteral("1 pc-handheld 1 0") : QStringLiteral("1 desktop 0 0"));

            MockController pie;
            pie.open = false;
            auto area = makeArea(&pie); // with the controller draft added
            QVERIFY(area);
            QCOMPARE(area->property("lastError").toString(), QString());
            for (const char *input : {"touch-screen", "controller"}) {
                int mode = -2;
                QMetaObject::invokeMethod(area.get(), "modeFor", Q_RETURN_ARG(int, mode), Q_ARG(QString, QLatin1String(input)));
                QCOMPARE(mode, on || qstrcmp(input, "controller") == 0 ? 1 : 0);
            }
        }
    }

    // On a handheld a pie is a ring or a chain by what is used in it, also
    // when its host opened it in the other mode and that input was the active
    // one all along.
    void handheldPieFollowsTheInputInUse()
    {
        const auto unset = qScopeGuard([] {
            qunsetenv("TICKTOCK_INPUT_DEVICE");
        });
        std::unique_ptr<QPointingDevice> screen(QTest::createTouchDevice(QInputDevice::DeviceType::TouchScreen));
        for (const bool handheld : {true, false}) {
            qputenv("TICKTOCK_INPUT_DEVICE", handheld ? "pc-handheld" : "desktop");
            QQuickWindow window;
            window.resize(400, 400);
            MockNotifyingController pie;
            pie.controlActive = false;
            pie.open = false;
            auto area = makeArea(&pie);
            QVERIFY(area);
            area->setParentItem(window.contentItem());
            area->setSize({400, 400});
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            const auto tap = [&] {
                QTest::touchEvent(&window, screen.get()).press(0, QPoint(100, 100), &window);
                QTest::touchEvent(&window, screen.get()).release(0, QPoint(100, 100), &window);
            };
            pie.setOpen(true);
            tap();
            QCOMPARE(pie.mode, handheld ? 1 : 0);
            pie.setOpen(false);
            pie.mode = 0; // the next one, opened by the mouse on the host's own widget
            pie.setOpen(true);
            tap();
            QCOMPARE(pie.mode, handheld ? 1 : 0);
            pie.setOpen(false);
            pie.input = QStringLiteral("mouse");
            QTest::mouseMove(&window, QPoint(200, 200));
            pie.setOpen(true);
            QTest::mouseMove(&window, QPoint(210, 200));
            pie.setOpen(false);
            pie.mode = handheld ? 1 : 0; // opened by a finger on the host's own widget
            pie.input = QStringLiteral("touch");
            pie.setOpen(true);
            QTest::mouseMove(&window, QPoint(220, 200));
            QCOMPARE(pie.mode, 0);
            QCOMPARE(pie.input, handheld ? QStringLiteral("mouse") : QStringLiteral("touch"));
        }
    }

    // A matrix that says so changes the recognisers: the stick's center and
    // the pinch notch here (format 16).
    void theRecognisersUseTheMatrixsValues()
    {
        QFile f(QStringLiteral(MATRIX_FILE));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray data = f.readAll();
        data.replace(R"("stick-center": { "percent": 15)", R"("stick-center": { "percent": 40)");
        data.replace(R"("pinch-notch": { "percent": 12)", R"("pinch-notch": { "percent": 50)");
        QTemporaryDir dir;
        QFile changed(dir.filePath(QStringLiteral("matrix.json")));
        QVERIFY(changed.open(QIODevice::WriteOnly));
        changed.write(data);
        changed.close();
        MockControlHost host;
        auto area = makeArea(&host);
        QVERIFY(area);
        area->setProperty("matrixPath", changed.fileName());
        QCOMPARE(area->property("lastError").toString(), QString());
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0.3), Q_ARG(qreal, 0));
        QCOMPARE(host.calls, QStringList()); // centered still
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0.5), Q_ARG(qreal, 0));
        QCOMPARE(host.calls, QStringList({QStringLiteral("aim 90 0.5")}));
        host.open = false;
        host.controlActive = false;
        area->setProperty("overList", true);
        QSignalSpy zoom(area.get(), SIGNAL(listZoomRequested(int)));
        QMetaObject::invokeMethod(area.get(), "touchPinch", Q_ARG(qreal, 1.0));
        QCOMPARE(zoom.count(), 1); // ln 2 / ln 1.5
    }

    void overlayGesture()
    {
        MockController pie;
        pie.open = false;
        auto area = makeArea(&pie);
        QVERIFY(area);
        QSignalSpy overlay(area.get(), SIGNAL(overlayRequested()));
        QMetaObject::invokeMethod(area.get(), "gesture", Q_ARG(QString, QStringLiteral("pinch-out-4")));
        QCOMPARE(overlay.count(), 1);
        QCOMPARE(pie.calls, QStringList());
    }
};

QTEST_MAIN(PieInputAreaTest)
#include "pieinputarea_test.moc"
