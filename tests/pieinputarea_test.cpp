// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// PieInputArea applies the matrix's intents to a controller by name: a
// gamepad's stick, trigger and D-pad, the keys' second axis and the overlay
// gesture (matrix format version 3). A mock stands in for tick-tock-controls'
// ControlHost, which has aim, pull and step2, and for a plain PieController,
// which has none of them.

#include <QCoreApplication>
#include <QKeyEvent>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

class MockController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open MEMBER open)
    Q_PROPERTY(bool controlActive MEMBER controlActive)
    Q_PROPERTY(int mode MEMBER mode)

public:
    bool open = true;
    bool controlActive = true;
    int mode = 0;
    QStringList calls;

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
};

// What tick-tock-controls' ControlHost adds for open controls.
class MockControlHost : public MockController
{
    Q_OBJECT

public:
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
};

class PieInputAreaTest : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;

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

    static void key(QQuickItem *item, int k)
    {
        QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier);
        QCoreApplication::sendEvent(item, &press);
    }

private Q_SLOTS:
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

    void plainPieController()
    {
        // A controller with one axis takes step2 as a step; aim and pull do
        // not reach a controller that lacks them.
        MockController pie;
        auto area = makeArea(&pie);
        QVERIFY(area);
        key(area.get(), Qt::Key_Right);
        QMetaObject::invokeMethod(area.get(), "gamepadStick", Q_ARG(QString, QStringLiteral("left")), Q_ARG(qreal, 0), Q_ARG(qreal, -1));
        QMetaObject::invokeMethod(area.get(), "gamepadTrigger", Q_ARG(QString, QStringLiteral("right")), Q_ARG(qreal, 1));
        QCOMPARE(pie.calls, QStringList({QStringLiteral("step 1")}));

        // With no control open, the D-pad steps the ring and A selects.
        pie.controlActive = false;
        pie.calls.clear();
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("DpadLeft")), Q_ARG(bool, true));
        QMetaObject::invokeMethod(area.get(), "gamepadButton", Q_ARG(QString, QStringLiteral("A")), Q_ARG(bool, true));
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
