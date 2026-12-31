// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The keyboard watcher's parts on a private session bus (dbus-run-session):
// AutoShow against stand-ins for KWin's /VirtualKeyboard (6.7 and later with
// `mode`, 6.6 with `enabled`), and AccessibilityFocus against a stand-in AT-SPI
// registry and app. The KWin stand-in runs in its own thread, as KWin is its
// own process: AutoShow's restore() waits for KWin's answer.

#include "accessibilityfocus.h"
#include "autoshow.h"

#include <QCoreApplication>
#include <QDBusAbstractAdaptor>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>

#include <atomic>

using namespace Qt::StringLiterals;

// KWin 6.7 and later.
class FakeKWinMode : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.VirtualKeyboard")
    Q_PROPERTY(bool available READ available)
    Q_PROPERTY(int mode READ mode WRITE setMode)
    Q_PROPERTY(bool active READ active WRITE setActive)
    Q_PROPERTY(bool visible READ visible)
    Q_PROPERTY(bool activeClientSupportsTextInput READ textInput)

public:
    std::atomic<int> m_mode{1};
    std::atomic<bool> m_visible{false};
    std::atomic<bool> m_textInput{true};
    std::atomic<int> forced{0};
    std::atomic<int> writes{0};
    bool available() const
    {
        return true;
    }
    int mode() const
    {
        return m_mode;
    }
    void setMode(int m)
    {
        ++writes;
        m_mode = m;
        Q_EMIT modeChanged();
    }
    bool active() const
    {
        return m_visible;
    }
    void setActive(bool on)
    {
        m_visible = on;
        Q_EMIT visibleChanged();
    }
    bool visible() const
    {
        return m_visible;
    }
    bool textInput() const
    {
        return m_textInput;
    }
    /// The user picks a mode (the Timepiece's pie, the applet).
    Q_INVOKABLE void userSetsMode(int m)
    {
        m_mode = m;
        Q_EMIT modeChanged();
    }
    Q_INVOKABLE void setVisibleTo(bool on)
    {
        m_visible = on;
        Q_EMIT visibleChanged();
    }

public Q_SLOTS:
    Q_SCRIPTABLE void forceActivate()
    {
        ++forced;
        setActive(true);
    }

Q_SIGNALS:
    void modeChanged();
    void visibleChanged();
    void activeClientSupportsTextInputChanged();
};

// KWin 6.6.
class FakeKWinEnabled : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.VirtualKeyboard")
    Q_PROPERTY(bool available READ available)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled)
    Q_PROPERTY(bool active READ active)
    Q_PROPERTY(bool visible READ visible)
    Q_PROPERTY(bool activeClientSupportsTextInput READ textInput)

public:
    std::atomic<bool> m_enabled{true};
    std::atomic<bool> m_available{true};
    std::atomic<bool> m_visible{false};
    std::atomic<int> writes{0};
    bool available() const
    {
        return m_available;
    }
    bool visible() const
    {
        return m_visible;
    }
    Q_INVOKABLE void setVisibleTo(bool on)
    {
        m_visible = on;
        Q_EMIT visibleChanged();
    }
    Q_INVOKABLE void setAvailableTo(bool on)
    {
        m_available = on;
        Q_EMIT availableChanged();
    }
    bool enabled() const
    {
        return m_enabled;
    }
    void setEnabled(bool on)
    {
        ++writes;
        m_enabled = on;
        Q_EMIT enabledChanged();
    }
    bool active() const
    {
        return false;
    }
    bool textInput() const
    {
        return true;
    }
    Q_INVOKABLE void userSetsEnabled(bool on)
    {
        m_enabled = on;
        Q_EMIT enabledChanged();
    }

Q_SIGNALS:
    void enabledChanged();
    void visibleChanged();
    void availableChanged();
};

// The user's systemd manager: plasma-kwin_wayland.service, with a drop-in's
// Environment= (how the Tick-Tock session gives KWin 6.6 the variable).
class FakeUnit : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Unit")
    Q_PROPERTY(QString ActiveState READ activeState)
public:
    explicit FakeUnit(QObject *parent)
        : QDBusAbstractAdaptor(parent)
    {
    }
    QString state = u"active"_s;
    QString activeState() const
    {
        return state;
    }
};

class FakeService : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Service")
    Q_PROPERTY(QStringList Environment READ environment)
public:
    explicit FakeService(QObject *parent)
        : QDBusAbstractAdaptor(parent)
    {
    }
    QStringList env;
    QStringList environment() const
    {
        return env;
    }
};

// The AT-SPI registry and one app's focused object.
class FakeRegistry : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.a11y.atspi.Registry")
public:
    QStringList events;
public Q_SLOTS:
    Q_SCRIPTABLE void RegisterEvent(const QString &event, const QStringList &, const QString &)
    {
        events << event;
    }
    Q_SCRIPTABLE void DeregisterEvent(const QString &event, const QString &)
    {
        events.removeAll(event);
    }
};

class FakeAccessible : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.a11y.atspi.Accessible")
public:
    QList<uint> states{0, 0};
public Q_SLOTS:
    Q_SCRIPTABLE QList<uint> GetState()
    {
        return states;
    }
};

namespace
{
constexpr uint editable = 1u << 7;
constexpr uint focusable = 1u << 11;
constexpr uint readOnly = 1u << (43 - 32);

// Runs `f` in the stand-in's thread and waits.
template<typename F>
void inThread(QObject *o, F f)
{
    QMetaObject::invokeMethod(o, f, Qt::BlockingQueuedConnection);
}
}

class KeyboardWatcherTest : public QObject
{
    Q_OBJECT
    QThread kwinThread;
    QObject threadAnchor;
    QDBusConnection kwin{u"unused"_s};
    QTemporaryDir dir;

    QString stateFile() const
    {
        return dir.filePath(u"state/keyboard-autoshow.json"_s);
    }

    template<typename T>
    T *startKWin()
    {
        auto *k = new T;
        k->moveToThread(&kwinThread);
        bool ok = false;
        inThread(k, [&] {
            ok = kwin.registerObject(u"/VirtualKeyboard"_s, k, QDBusConnection::ExportAllContents) && kwin.registerService(u"org.kde.KWin"_s);
        });
        if (!ok) {
            qWarning() << "cannot register the KWin stand-in";
        }
        return k;
    }

    template<typename T>
    void stopKWin(T *k)
    {
        inThread(k, [&] {
            kwin.unregisterService(u"org.kde.KWin"_s);
            kwin.unregisterObject(u"/VirtualKeyboard"_s);
        });
        k->deleteLater();
        QTest::qWait(50);
    }

    void writeState(const QString &property, int user, int applied)
    {
        QDir().mkpath(QFileInfo(stateFile()).absolutePath());
        QFile f(stateFile());
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(QJsonObject{{u"property"_s, property}, {u"user"_s, user}, {u"applied"_s, applied}}).toJson());
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(dir.isValid());
        // kwinrc for restoreOffline(), in the temporary folder.
        qputenv("XDG_CONFIG_HOME", dir.filePath(u"config"_s).toLocal8Bit());
        qDBusRegisterMetaType<QList<uint>>();
        kwinThread.start();
        threadAnchor.moveToThread(&kwinThread);
        kwin = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"kwin-standin"_s);
        QVERIFY(kwin.isConnected());
    }

    void cleanupTestCase()
    {
        inThread(&threadAnchor, [this] {
            threadAnchor.moveToThread(QCoreApplication::instance()->thread());
        });
        kwinThread.quit();
        kwinThread.wait();
    }

    void cleanup()
    {
        QFile::remove(stateFile());
        // A failed test leaves its stand-in registered: take it away.
        QObject *left = nullptr;
        inThread(&threadAnchor, [&] {
            left = kwin.objectRegisteredAt(u"/VirtualKeyboard"_s);
            kwin.unregisterService(u"org.kde.KWin"_s);
            kwin.unregisterObject(u"/VirtualKeyboard"_s);
        });
        if (left) {
            left->deleteLater();
        }
    }

    bool stateDeclined() const
    {
        QFile f(stateFile());
        return f.open(QIODevice::ReadOnly) && QJsonDocument::fromJson(f.readAll()).object().value(u"declinedMode"_s).toBool();
    }

    void withoutKWin()
    {
        AutoShow a(QDBusConnection::sessionBus(), stateFile());
        a.setKeyboardPresent(false);
        QTest::qWait(200);
        QCOMPARE(a.backend(), AutoShow::Backend::None);
        QVERIFY(!QFile::exists(stateFile()));
        QVERIFY(a.restore());
    }

    // KWin 6.7 and later: no keyboard sets mode 2; a keyboard puts it back.
    void modeFollowsTheKeyboard()
    {
        auto *k = startKWin<FakeKWinMode>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
            a.setKeyboardPresent(true);
            QTest::qWait(100);
            QCOMPARE(k->writes.load(), 0); // with a keyboard nothing changes
            a.setKeyboardPresent(false);
            QTRY_COMPARE(k->m_mode.load(), 2);
            QVERIFY(QFile::exists(stateFile()));
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_mode.load(), 1);
            QTRY_VERIFY(!QFile::exists(stateFile()));
            QCOMPARE(k->writes.load(), 2);
        }
        stopKWin(k);
    }

    // The verdict can come before KWin is read; it applies once it is.
    void keyboardBeforeKWin()
    {
        AutoShow a(QDBusConnection::sessionBus(), stateFile());
        a.setKeyboardPresent(false);
        auto *k = startKWin<FakeKWinMode>();
        QTRY_COMPARE(k->m_mode.load(), 2);
        QVERIFY(a.restore());
        QCOMPARE(k->m_mode.load(), 1);
        QVERIFY(!QFile::exists(stateFile()));
        stopKWin(k);
    }

    // A mode the user picked while no keyboard was connected stays.
    void userChoiceStays()
    {
        auto *k = startKWin<FakeKWinMode>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
            a.setKeyboardPresent(false);
            QTRY_COMPARE(k->m_mode.load(), 2);
            inThread(k, [k] {
                k->userSetsMode(0);
            });
            QTest::qWait(100);
            QTRY_VERIFY(a.userDeclined()); // remembered at once
            QVERIFY(stateDeclined());
            a.setKeyboardPresent(true);
            QTest::qWait(150);
            QCOMPARE(k->m_mode.load(), 0);
            QVERIFY(a.restore());
            QCOMPARE(k->m_mode.load(), 0);
            // Unplugged again: the user's 0 stays.
            a.setKeyboardPresent(false);
            QTest::qWait(150);
            QCOMPARE(k->m_mode.load(), 0);
            QVERIFY(stateDeclined());
        }
        stopKWin(k);
    }

    // A mode picked in the Timepiece's pie lasts: at the next login the
    // watcher leaves it, until the user picks 2 (any input) themselves.
    void userChoiceLastsAcrossLogins()
    {
        auto *k = startKWin<FakeKWinMode>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
            a.setKeyboardPresent(false);
            QTRY_COMPARE(k->m_mode.load(), 2);
            inThread(k, [k] {
                k->userSetsMode(1);
            });
            QTRY_VERIFY(a.userDeclined());
            QVERIFY(a.restore()); // the session ends
            QCOMPARE(k->m_mode.load(), 1);
        }
        // --restore keeps the remembered choice.
        QVERIFY(AutoShow::restoreOffline(QDBusConnection::sessionBus(), stateFile()));
        QVERIFY(stateDeclined());
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile()); // the next login
            a.setSettleTime(300);
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
            QVERIFY(a.userDeclined());
            a.setKeyboardPresent(false);
            a.setKeyboardPresent(true);
            a.setKeyboardPresent(false);
            QTest::qWait(200);
            QCOMPARE(k->m_mode.load(), 1);
            QCOMPARE(k->writes.load(), 1); // only the first session's 2
            // The user picks 2 themselves: once it has settled, auto-show is back.
            inThread(k, [k] {
                k->userSetsMode(2);
            });
            QTRY_VERIFY(!a.userDeclined());
            QTRY_VERIFY(!QFile::exists(stateFile()));
        }
        stopKWin(k);
    }

    // "Never" set while a keyboard was connected, when the watcher had nothing
    // of its own in place: unplugging does not override it.
    void neverStaysNever()
    {
        auto *k = startKWin<FakeKWinMode>();
        AutoShow a(QDBusConnection::sessionBus(), stateFile());
        QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
        a.setKeyboardPresent(true);
        inThread(k, [k] {
            k->userSetsMode(0);
        });
        QTest::qWait(200);
        a.setKeyboardPresent(false);
        QTest::qWait(200);
        QCOMPARE(k->m_mode.load(), 0);
        QCOMPARE(k->writes.load(), 0);
        // Picking "With touch" afterwards gives the watcher the mode again.
        a.setKeyboardPresent(true);
        inThread(k, [k] {
            k->userSetsMode(1);
        });
        QTest::qWait(200);
        a.setKeyboardPresent(false);
        QTRY_COMPARE(k->m_mode.load(), 2);
    }

    // A "Show keyboard" item sets 2 for a moment and puts the old value back:
    // that neither ends the remembered choice nor counts as a new one.
    void twoAndBackKeepsTheChoice()
    {
        auto *k = startKWin<FakeKWinMode>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setSettleTime(400);
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
            a.setKeyboardPresent(false);
            QTRY_COMPARE(k->m_mode.load(), 2);
            inThread(k, [k] {
                k->userSetsMode(0);
            });
            QTRY_VERIFY(a.userDeclined());
            // Shown and hidden by hand, put back within the settle time.
            inThread(k, [k] {
                k->userSetsMode(2);
                k->setVisibleTo(true);
            });
            QTest::qWait(150);
            inThread(k, [k] {
                k->setVisibleTo(false);
                k->userSetsMode(0);
            });
            QTest::qWait(800);
            QVERIFY(a.userDeclined());
            QCOMPARE(k->m_mode.load(), 0);
            // Up for longer than the settle time, then put back: still the user's 0.
            inThread(k, [k] {
                k->userSetsMode(2);
                k->setVisibleTo(true);
            });
            QTest::qWait(800);
            QVERIFY(a.userDeclined());
            inThread(k, [k] {
                k->setVisibleTo(false);
                k->userSetsMode(0);
            });
            QTest::qWait(800);
            QVERIFY(a.userDeclined());
            QVERIFY(stateDeclined());
            QVERIFY(a.restore());
            QCOMPARE(k->m_mode.load(), 0);
        }
        stopKWin(k);
    }

    // A user who already had mode 2: nothing to change, nothing to put back.
    void alreadyAnyInput()
    {
        auto *k = startKWin<FakeKWinMode>();
        k->m_mode = 2;
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);
            a.setKeyboardPresent(false);
            a.setKeyboardPresent(true);
            QTest::qWait(150);
            QCOMPARE(k->writes.load(), 0);
            QCOMPARE(k->m_mode.load(), 2);
        }
        stopKWin(k);
    }

    // A crashed run left mode 2: the next run puts the user's value back.
    void crashedRunIsPutRight()
    {
        writeState(u"mode"_s, 1, 2);
        auto *k = startKWin<FakeKWinMode>();
        k->m_mode = 2;
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_mode.load(), 1);
            QTRY_VERIFY(!QFile::exists(stateFile()));
        }
        // KWin no longer has what the previous run set: the user moved it
        // away from 2, so that is remembered and nothing is put back.
        writeState(u"mode"_s, 1, 2);
        k->m_mode = 0;
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setKeyboardPresent(true);
            QTRY_VERIFY(a.userDeclined());
            QVERIFY(stateDeclined());
            a.setKeyboardPresent(false);
            QTest::qWait(100);
            QCOMPARE(k->m_mode.load(), 0);
        }
        stopKWin(k);
    }

    void restoreOffline()
    {
        // With KWin running: through D-Bus.
        writeState(u"mode"_s, 1, 2);
        auto *k = startKWin<FakeKWinMode>();
        k->m_mode = 2;
        QVERIFY(AutoShow::restoreOffline(QDBusConnection::sessionBus(), stateFile()));
        QCOMPARE(k->m_mode.load(), 1);
        QVERIFY(!QFile::exists(stateFile()));
        stopKWin(k);
        // With no KWin: in kwinrc (XDG_CONFIG_HOME points into the temporary folder).
        const QString kwinrc = dir.filePath(u"config/kwinrc"_s);
        QDir().mkpath(QFileInfo(kwinrc).absolutePath());
        {
            QFile f(kwinrc);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("[Wayland]\nVirtualKeyboardMode=2\n");
        }
        writeState(u"mode"_s, 0, 2);
        QVERIFY(AutoShow::restoreOffline(QDBusConnection::sessionBus(), stateFile()));
        QVERIFY(!QFile::exists(stateFile()));
        QFile f(kwinrc);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY2(f.readAll().contains("VirtualKeyboardMode=0"), "kwinrc not put back");
    }

    // KWin 6.6 started with KWIN_IM_SHOW_ALWAYS=1 (the Tick-Tock session).
    void enabledWithShowAlways()
    {
        auto *k = startKWin<FakeKWinEnabled>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setShowAlwaysProbe([](const QDBusConnection &) {
                return true;
            });
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Enabled);
            // With a keyboard: off, or KWin would show it on every field.
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_enabled.load(), false);
            a.setKeyboardPresent(false);
            QTRY_COMPARE(k->m_enabled.load(), true);
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_enabled.load(), false);
            // The session ends: the user's own value (on) goes back.
            QVERIFY(a.restore());
            QCOMPARE(k->m_enabled.load(), true);
            QVERIFY(!QFile::exists(stateFile()));
        }
        stopKWin(k);
    }

    // KWin 6.6 without the variable: only "no keyboard" changes anything.
    void enabledWithoutShowAlways()
    {
        auto *k = startKWin<FakeKWinEnabled>();
        k->m_enabled = false;
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setShowAlwaysProbe([](const QDBusConnection &) {
                return false;
            });
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Enabled);
            a.setKeyboardPresent(true);
            QTest::qWait(100);
            QCOMPARE(k->writes.load(), 0);
            a.setKeyboardPresent(false);
            QTRY_COMPARE(k->m_enabled.load(), true);
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_enabled.load(), false);
            QVERIFY(!QFile::exists(stateFile()));
        }
        stopKWin(k);
    }

    // KWin 6.6: the variable read from plasma-kwin_wayland.service (the
    // default probe; this test's own environment does not set it).
    void showAlwaysFromTheUnit_data()
    {
        QTest::addColumn<QString>("state");
        QTest::addColumn<QStringList>("env");
        QTest::addColumn<bool>("turnedOff");
        QTest::newRow("drop-in sets it") << u"active"_s << QStringList{u"FOO=1"_s, u"KWIN_IM_SHOW_ALWAYS=1"_s} << true;
        QTest::newRow("set to 0") << u"active"_s << QStringList{u"KWIN_IM_SHOW_ALWAYS=0"_s} << false;
        QTest::newRow("not set") << u"active"_s << QStringList{u"FOO=1"_s} << false;
        QTest::newRow("unit not running") << u"inactive"_s << QStringList{u"KWIN_IM_SHOW_ALWAYS=1"_s} << false;
    }

    void showAlwaysFromTheUnit()
    {
        QFETCH(QString, state);
        QFETCH(QStringList, env);
        QFETCH(bool, turnedOff);
        QVERIFY(qEnvironmentVariableIsEmpty("KWIN_IM_SHOW_ALWAYS"));
        auto *systemd = new QObject;
        auto *unit = new FakeUnit(systemd);
        auto *service = new FakeService(systemd);
        unit->state = state;
        service->env = env;
        systemd->moveToThread(&kwinThread);
        const QString path = u"/org/freedesktop/systemd1/unit/plasma_2dkwin_5fwayland_2eservice"_s;
        inThread(systemd, [&] {
            kwin.registerObject(path, systemd, QDBusConnection::ExportAdaptors);
            kwin.registerService(u"org.freedesktop.systemd1"_s);
        });
        auto *k = startKWin<FakeKWinEnabled>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Enabled);
            a.setKeyboardPresent(true);
            QTest::qWait(150);
            QCOMPARE(!k->m_enabled.load(), turnedOff);
            QVERIFY(a.restore());
            QCOMPARE(k->m_enabled.load(), true);
        }
        stopKWin(k);
        inThread(systemd, [&] {
            kwin.unregisterService(u"org.freedesktop.systemd1"_s);
            kwin.unregisterObject(path);
        });
        systemd->deleteLater();
    }

    // KWin 6.6 with the variable and a keyboard: a keyboard shown by hand
    // (the lock screen's button: `enabled` on, then forceActivate) goes off
    // again once shown and hidden. The user's own value still comes back at
    // the end.
    void handShownKeyboardTurnsOffAgain()
    {
        auto *k = startKWin<FakeKWinEnabled>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setShowAlwaysProbe([](const QDBusConnection &) {
                return true;
            });
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Enabled);
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_enabled.load(), false);
            const int writes = k->writes;
            inThread(k, [k] {
                k->userSetsEnabled(true);
            });
            QTest::qWait(200);
            QCOMPARE(k->m_enabled.load(), true); // not before it has shown
            inThread(k, [k] {
                k->setVisibleTo(true);
            });
            QTest::qWait(150);
            QCOMPARE(k->m_enabled.load(), true);
            inThread(k, [k] {
                k->setVisibleTo(false);
            });
            QTRY_COMPARE(k->m_enabled.load(), false);
            QCOMPARE(k->writes.load(), writes + 1);
            // A second time, hidden by a "Show keyboard" item that also turns
            // it off itself: the same value, no fight.
            inThread(k, [k] {
                k->userSetsEnabled(true);
                k->setVisibleTo(true);
            });
            QTest::qWait(150);
            inThread(k, [k] {
                k->setVisibleTo(false);
                k->userSetsEnabled(false);
            });
            QTest::qWait(300);
            QCOMPARE(k->m_enabled.load(), false);
            // Shown by hand, then the keyboard is unplugged: auto-show on.
            inThread(k, [k] {
                k->userSetsEnabled(true);
            });
            QTest::qWait(150);
            a.setKeyboardPresent(false);
            QTest::qWait(150);
            QCOMPARE(k->m_enabled.load(), true);
            a.setKeyboardPresent(true);
            QTRY_COMPARE(k->m_enabled.load(), false);
            // The session ends: the user's own value (on) goes back.
            QVERIFY(a.restore());
            QCOMPARE(k->m_enabled.load(), true);
            QVERIFY(!QFile::exists(stateFile()));
        }
        stopKWin(k);
    }

    // The same over a user's own "off", the session ending while it is up.
    void handShownOverTheUsersOff()
    {
        auto *k = startKWin<FakeKWinEnabled>();
        k->m_enabled = false;
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setShowAlwaysProbe([](const QDBusConnection &) {
                return true;
            });
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Enabled);
            a.setKeyboardPresent(true);
            QTest::qWait(100);
            QCOMPARE(k->writes.load(), 0);
            inThread(k, [k] {
                k->userSetsEnabled(true);
                k->setVisibleTo(true);
            });
            QTest::qWait(200);
            QVERIFY(a.restore());
            QCOMPARE(k->m_enabled.load(), false);
        }
        stopKWin(k);
    }

    // KWin 6.6 with no on-screen keyboard set up: nothing changes until one is.
    void notAvailableChangesNothing()
    {
        auto *k = startKWin<FakeKWinEnabled>();
        k->m_available = false;
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setShowAlwaysProbe([](const QDBusConnection &) {
                return true;
            });
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Enabled);
            a.setKeyboardPresent(true);
            a.setKeyboardPresent(false);
            a.setKeyboardPresent(true);
            QTest::qWait(200);
            QCOMPARE(k->writes.load(), 0);
            QVERIFY(a.restore());
            QCOMPARE(k->writes.load(), 0);
            inThread(k, [k] {
                k->setAvailableTo(true);
            });
            QTRY_COMPARE(k->m_enabled.load(), false);
            QVERIFY(a.restore());
            QCOMPARE(k->m_enabled.load(), true);
        }
        stopKWin(k);
    }

    // A state file from KWin 6.6 met by KWin 6.7: nothing to put back.
    void otherKWinRelease()
    {
        writeState(u"enabled"_s, 0, 1);
        auto *k = startKWin<FakeKWinMode>();
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            a.setKeyboardPresent(true);
            QTRY_VERIFY(!QFile::exists(stateFile()));
            QTest::qWait(100);
            QCOMPARE(k->writes.load(), 0);
        }
        stopKWin(k);
    }

    // The accessibility fallback: editable text focused, no keyboard.
    void accessibilityFallback()
    {
        auto *k = startKWin<FakeKWinMode>();
        QDBusConnection registryBus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"registry-standin"_s);
        QDBusConnection app = QDBusConnection::connectToBus(QDBusConnection::SessionBus, u"app-standin"_s);
        FakeRegistry registry;
        FakeAccessible field;
        QVERIFY(registryBus.registerObject(u"/org/a11y/atspi/registry"_s, &registry, QDBusConnection::ExportAllContents));
        QVERIFY(registryBus.registerService(u"org.a11y.atspi.Registry"_s));
        QVERIFY(app.registerObject(u"/org/a11y/atspi/accessible/7"_s, &field, QDBusConnection::ExportAllContents));
        {
            AutoShow a(QDBusConnection::sessionBus(), stateFile());
            AccessibilityFocus focus(QDBusConnection::sessionBus());
            connect(&focus, &AccessibilityFocus::editableTextFocused, &a, &AutoShow::editableTextFocused);
            QSignalSpy editableSpy(&focus, &AccessibilityFocus::editableTextFocused);
            QSignalSpy forced(&a, &AutoShow::forceActivated);
            QTRY_COMPARE(a.backend(), AutoShow::Backend::Mode);

            auto focusIn = [&](int gained) {
                QDBusMessage s = QDBusMessage::createSignal(u"/org/a11y/atspi/accessible/7"_s, u"org.a11y.atspi.Event.Object"_s, u"StateChanged"_s);
                s << u"focused"_s << gained << 0 << QVariant::fromValue(QDBusVariant(0)) << QVariantMap();
                QVERIFY(app.send(s));
            };

            // With a keyboard: not listening.
            a.setKeyboardPresent(true);
            focus.setListening(false);
            field.states = {editable | focusable, 0};
            focusIn(1);
            QTest::qWait(150);
            QCOMPARE(editableSpy.count(), 0);

            a.setKeyboardPresent(false);
            focus.setListening(true);
            QTRY_COMPARE(registry.events, QStringList{u"object:state-changed:focused"_s});
            // An app with Wayland text input: KWin shows it itself.
            focusIn(1);
            QTRY_COMPARE(editableSpy.count(), 1);
            QTest::qWait(150);
            QCOMPARE(k->forced.load(), 0);
            // An XWayland app: a plain keyboard.
            k->m_textInput = false;
            focusIn(1);
            QTRY_COMPARE(k->forced.load(), 1);
            QCOMPARE(forced.count(), 1);
            // Focus lost, a button, a read-only field: nothing.
            focusIn(0);
            field.states = {focusable, 0};
            focusIn(1);
            field.states = {editable | focusable, readOnly};
            focusIn(1);
            QTest::qWait(200);
            QCOMPARE(editableSpy.count(), 2);
            QCOMPARE(k->forced.load(), 1);
            // A keyboard is plugged in: listening stops.
            a.setKeyboardPresent(true);
            focus.setListening(false);
            QTRY_VERIFY(registry.events.isEmpty());
            field.states = {editable, 0};
            focusIn(1);
            QTest::qWait(150);
            QCOMPARE(k->forced.load(), 1);
            QVERIFY(a.restore());
        }
        app.unregisterObject(u"/org/a11y/atspi/accessible/7"_s);
        registryBus.unregisterService(u"org.a11y.atspi.Registry"_s);
        registryBus.unregisterObject(u"/org/a11y/atspi/registry"_s);
        stopKWin(k);
    }
};

QTEST_GUILESS_MAIN(KeyboardWatcherTest)
#include "keyboardwatcher_test.moc"
