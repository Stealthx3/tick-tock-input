// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "autoshow.h"
#include "logging.h"

#include <KConfig>
#include <KConfigGroup>
#include <kconfig_version.h>

#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace
{
const QString service = u"org.kde.KWin"_s;
const QString keyboardPath = u"/VirtualKeyboard"_s;
const QString keyboardInterface = u"org.kde.kwin.VirtualKeyboard"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;
const QString modeProperty = u"mode"_s;
const QString enabledProperty = u"enabled"_s;
constexpr int never = 0; // KWin's VirtualKeyboardVisibility::Never
constexpr int anyInput = 2; // KWin's VirtualKeyboardVisibility::AnyInput

bool same(const QVariant &a, const QVariant &b)
{
    return a.isValid() && b.isValid() && a.toInt() == b.toInt();
}

QVariant typed(const QString &property, const QVariant &value)
{
    return property == enabledProperty ? QVariant(value.toBool()) : QVariant(value.toInt());
}

QString shown(const QString &property, const QVariant &value)
{
    if (property == enabledProperty) {
        return value.toBool() ? u"on"_s : u"off"_s;
    }
    switch (value.toInt()) {
    case 0:
        return u"0 (never)"_s;
    case 1:
        return u"1 (touch and pen)"_s;
    case 2:
        return u"2 (any input)"_s;
    }
    return QString::number(value.toInt());
}

bool showAlwaysValue(const QByteArray &entry)
{
    const QByteArray prefix = "KWIN_IM_SHOW_ALWAYS=";
    return entry.startsWith(prefix) && entry.mid(prefix.size()).toInt() != 0;
}

// Was KWin started with KWIN_IM_SHOW_ALWAYS=1? KWin's own environment cannot be
// read (kwin_wayland has file capabilities, so /proc/<pid>/environ is root's),
// so ask where it came from:
//   1. the user's plasma-kwin_wayland.service, while it runs (a drop-in's
//      Environment=, the way the Tick-Tock session sets it);
//   2. this process's environment, for a session that exports it everywhere;
//   3. /proc/<pid>/environ, where it is readable (a KWin without capabilities).
bool kwinShowsAlways(const QDBusConnection &bus)
{
    const QString systemd = u"org.freedesktop.systemd1"_s;
    const QString unit = u"/org/freedesktop/systemd1/unit/plasma_2dkwin_5fwayland_2eservice"_s;
    auto unitProperty = [&](const QString &interface, const QString &name) {
        QDBusMessage get = QDBusMessage::createMethodCall(systemd, unit, properties, u"Get"_s);
        get << interface << name;
        const QDBusMessage reply = bus.call(get, QDBus::Block, 1000);
        return reply.type() == QDBusMessage::ReplyMessage && !reply.arguments().isEmpty()
            ? reply.arguments().constFirst().value<QDBusVariant>().variant()
            : QVariant();
    };
    if (unitProperty(u"org.freedesktop.systemd1.Unit"_s, u"ActiveState"_s).toString() == u"active"_s) {
        for (const QString &entry : unitProperty(u"org.freedesktop.systemd1.Service"_s, u"Environment"_s).toStringList()) {
            if (showAlwaysValue(entry.toUtf8())) {
                qCDebug(lcKeyboard) << "plasma-kwin_wayland.service sets KWIN_IM_SHOW_ALWAYS";
                return true;
            }
        }
    }
    if (qEnvironmentVariableIntValue("KWIN_IM_SHOW_ALWAYS") != 0) {
        qCDebug(lcKeyboard) << "the session sets KWIN_IM_SHOW_ALWAYS";
        return true;
    }
    const QDBusReply<uint> pid = bus.interface()->servicePid(service);
    QFile environ(pid.isValid() ? u"/proc/%1/environ"_s.arg(pid.value()) : QString());
    if (pid.isValid() && environ.open(QIODevice::ReadOnly)) {
        for (const QByteArray &entry : environ.readAll().split('\0')) {
            if (showAlwaysValue(entry)) {
                qCDebug(lcKeyboard) << "KWin's environment has KWIN_IM_SHOW_ALWAYS";
                return true;
            }
        }
    }
    return false;
}

struct StoredValue {
    QString property;
    QVariant user;
    QVariant applied;
};

// The state file: what to put back (if anything) and, on KWin 6.7+, whether
// the user declined auto-show.
struct StoredState {
    std::optional<StoredValue> saved;
    bool declined = false;
};

StoredState readState(const QString &path)
{
    StoredState state;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return state;
    }
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    state.declined = o.value(u"declinedMode"_s).toBool();
    const QString property = o.value(u"property"_s).toString();
    if ((property == modeProperty || property == enabledProperty) && o.contains(u"user"_s) && o.contains(u"applied"_s)) {
        state.saved = StoredValue{property, typed(property, o.value(u"user"_s).toInt()), typed(property, o.value(u"applied"_s).toInt())};
    } else if (!property.isEmpty() || (!state.declined && !o.isEmpty())) {
        qCWarning(lcKeyboard) << "ignoring an unreadable state file" << path;
    }
    return state;
}

bool writeState(const QString &path, const StoredState &state)
{
    if (!state.saved && !state.declined) {
        QFile::remove(path);
        return true;
    }
    QJsonObject o;
    if (state.saved) {
        o.insert(u"property"_s, state.saved->property);
        o.insert(u"user"_s, state.saved->user.toInt());
        o.insert(u"applied"_s, state.saved->applied.toInt());
    }
    if (state.declined) {
        o.insert(u"declinedMode"_s, true);
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcKeyboard) << "cannot write" << path;
        return false;
    }
    file.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        qCWarning(lcKeyboard) << "cannot write" << path;
        return false;
    }
    return true;
}
}

AutoShow::AutoShow(const QDBusConnection &bus, const QString &stateFile, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_stateFile(stateFile.isEmpty() ? defaultStateFile() : stateFile)
    , m_showAlwaysProbe(kwinShowsAlways)
{
    m_settle = new QTimer(this);
    m_settle->setSingleShot(true);
    m_settle->setInterval(12000);
    connect(m_settle, &QTimer::timeout, this, &AutoShow::settled);
    loadState();
    auto *watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &AutoShow::onServiceOwnerChanged);
    for (const QString &signal : {u"modeChanged"_s, u"enabledChanged"_s, u"availableChanged"_s, u"visibleChanged"_s, u"activeClientSupportsTextInputChanged"_s}) {
        m_bus.connect(service, keyboardPath, keyboardInterface, signal, this, SLOT(read()));
    }
    read();
}

void AutoShow::setSettleTime(int ms)
{
    m_settle->setInterval(ms);
}

QString AutoShow::defaultStateFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/tick-tock/keyboard-autoshow.json"_s;
}

void AutoShow::onServiceOwnerChanged(const QString &, const QString &, const QString &newOwner)
{
    // KWin came or went: read it afresh, and apply once it is read.
    m_kwinRead = false;
    if (newOwner.isEmpty() && m_backend != Backend::None) {
        m_backend = Backend::None;
        qCInfo(lcKeyboard) << "KWin left the session bus";
        Q_EMIT backendChanged();
    }
    read();
}

void AutoShow::read()
{
    const int generation = ++m_generation;
    QDBusMessage all = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"GetAll"_s);
    all << keyboardInterface;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(all), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, generation](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (generation != m_generation) {
            return; // a newer read or one of our writes came since
        }
        const QDBusPendingReply<QVariantMap> reply = *c;
        const QVariantMap p = reply.isValid() ? reply.value() : QVariantMap();
        Backend backend = Backend::None;
        const QVariant before = m_current;
        if (p.contains(modeProperty)) {
            backend = Backend::Mode;
            m_current = p.value(modeProperty).toInt();
        } else if (p.contains(enabledProperty)) {
            backend = Backend::Enabled;
            m_current = p.value(enabledProperty).toBool();
        } else {
            m_current = QVariant();
        }
        m_textInput = p.value(u"activeClientSupportsTextInput"_s).toBool();
        const bool wasVisible = m_visible;
        const bool wasAvailable = m_available;
        m_visible = p.value(u"visible"_s).toBool();
        m_available = p.value(u"available"_s, true).toBool();
        const bool changed = backend != m_backend;
        m_backend = backend;
        if (changed) {
            Q_EMIT backendChanged();
        }
        if (backend != Backend::None && m_kwinRead && !changed) {
            // KWin changed something while the watcher runs.
            if (backend == Backend::Mode) {
                if (m_saved && m_saved->property == modeProperty && !same(m_current, m_saved->applied)) {
                    // Away from the 2 the watcher set; "Show keyboard" items
                    // never move it away from 2, so this is the user's.
                    declined(u"the user set mode to %1"_s.arg(shown(modeProperty, m_current)));
                }
                if (m_declined && (!same(before, m_current) || wasVisible != m_visible)) {
                    m_settle->start(); // judged once it has settled
                }
            } else {
                followHandShown(wasVisible);
                if (m_available && !wasAvailable) {
                    qCInfo(lcKeyboard) << "KWin has an on-screen keyboard now";
                    apply();
                }
            }
            return;
        }
        if (backend != Backend::None && (changed || !m_kwinRead)) {
            m_kwinRead = true;
            m_showAlways = backend == Backend::Enabled && m_showAlwaysProbe && m_showAlwaysProbe(m_bus);
            if (backend == Backend::Mode) {
                qCInfo(lcKeyboard).noquote() << u"KWin has the keyboard mode; it is %1"_s.arg(shown(modeProperty, m_current));
            } else {
                qCInfo(lcKeyboard).noquote() << u"KWin has no keyboard mode (6.6); the keyboard is %1, and KWin shows it %2"_s.arg(
                    shown(enabledProperty, m_current),
                    m_showAlways ? u"on every field (KWIN_IM_SHOW_ALWAYS=1)"_s : u"on touch only"_s);
            }
            if (backend == Backend::Mode && m_declined && same(m_current, anyInput)) {
                // Read at the start: settled. The user picked 2 again.
                m_declined = false;
                saveState();
                qCInfo(lcKeyboard) << "the user set mode to 2 (any input) again; auto-show is back";
            }
            apply();
        }
    });
}

void AutoShow::declined(const QString &why)
{
    m_saved.reset();
    m_declined = true;
    m_handOn = false;
    saveState();
    qCInfo(lcKeyboard).noquote() << why + u"; the watcher leaves the mode alone until the user sets it to 2 (any input) again"_s;
}

void AutoShow::settled()
{
    if (m_backend == Backend::Mode && m_declined && same(m_current, anyInput) && !m_visible) {
        m_declined = false;
        saveState();
        qCInfo(lcKeyboard) << "the user set mode to 2 (any input) again; auto-show is back";
    }
}

void AutoShow::followHandShown(bool wasVisible)
{
    // KWin 6.6 started with the variable and a real keyboard: the watcher
    // keeps `enabled` off, and anything that turns it on shows the keyboard by
    // hand (the lock screen's button, "Show keyboard"). Once it has shown and
    // hidden, `enabled` goes off again, or KWin would show it on every field.
    // If it never shows, it stays on until the next show and hide.
    if (!m_showAlways || m_present != true || !m_keptOff) {
        m_handOn = false;
        return;
    }
    if (!m_current.toBool()) {
        m_handOn = false;
        return;
    }
    if (!m_handOn) {
        m_handOn = true;
        m_handSawVisible = m_visible;
        qCInfo(lcKeyboard) << "the keyboard was turned on by hand; it goes off again once shown and hidden";
        return;
    }
    if (m_visible) {
        m_handSawVisible = true;
    } else if (wasVisible || m_handSawVisible) {
        m_handOn = false;
        qCInfo(lcKeyboard) << "the keyboard shown by hand was hidden; turning enabled off again";
        write(enabledProperty, false);
    }
}

QString AutoShow::property() const
{
    switch (m_backend) {
    case Backend::Mode:
        return modeProperty;
    case Backend::Enabled:
        return enabledProperty;
    case Backend::None:
        break;
    }
    return QString();
}

std::optional<QVariant> AutoShow::target() const
{
    // Empty: put the user's value back (or leave it, if nothing was changed).
    if (!m_present) {
        return std::nullopt;
    }
    if (m_backend == Backend::Mode) {
        // 0 ("never") is no release's default: whoever set it, before or while a
        // keyboard was connected, meant it.
        if (*m_present || (!m_saved && same(m_current, never))) {
            return std::nullopt;
        }
        return QVariant(anyInput);
    }
    if (!*m_present) {
        return QVariant(true);
    }
    // A KWin that shows on every field would show it with a keyboard too.
    return m_showAlways ? std::optional<QVariant>(false) : std::nullopt;
}

void AutoShow::setKeyboardPresent(bool present)
{
    if (m_present == present) {
        return;
    }
    m_present = present;
    qCInfo(lcKeyboard) << (present ? "a real keyboard is connected" : "no real keyboard is connected");
    apply();
}

void AutoShow::apply()
{
    if (m_backend == Backend::None || !m_kwinRead || !m_present) {
        return;
    }
    if (m_backend == Backend::Enabled && !m_available) {
        qCDebug(lcKeyboard) << "KWin has no on-screen keyboard set up; nothing changes";
        m_keptOff = false;
        return;
    }
    const QString prop = property();
    if (m_handOn) {
        // A keyboard shown by hand is not the user's setting: with the
        // keyboard still connected it goes off after its show and hide
        // (followHandShown); once the keyboard is gone, judge from the value
        // the watcher would have kept (off).
        if (m_present == true) {
            return;
        }
        m_handOn = false;
        m_current = m_saved ? m_saved->applied : QVariant(false);
    }
    if (m_saved && m_saved->property != prop) {
        qCInfo(lcKeyboard).noquote() << u"KWin has %1 now, not %2 as when the value was saved; nothing to put back"_s.arg(prop, m_saved->property);
        m_saved.reset();
        saveState();
    }
    if (m_saved && !same(m_current, m_saved->applied)) {
        if (m_backend == Backend::Mode) {
            declined(u"the user set mode to %1"_s.arg(shown(prop, m_current)));
        } else {
            qCInfo(lcKeyboard).noquote() << u"the user set %1 to %2; it stays, and nothing is put back"_s.arg(prop, shown(prop, m_current));
            m_saved.reset();
            saveState();
        }
    }
    if (m_backend == Backend::Mode && m_declined) {
        qCDebug(lcKeyboard) << "the user declined auto-show; the mode stays as they set it";
        return;
    }
    const std::optional<QVariant> t = target();
    // 6.6: from here on the watcher keeps `enabled` off (followHandShown).
    m_keptOff = m_backend == Backend::Enabled && t && !t->toBool();
    if (m_saved) {
        if (!t || same(*t, m_saved->user)) {
            const QVariant user = m_saved->user;
            m_saved.reset();
            saveState();
            qCInfo(lcKeyboard).noquote() << u"putting %1 back to %2"_s.arg(prop, shown(prop, user));
            write(prop, user);
        } else if (!same(*t, m_saved->applied)) {
            m_saved->applied = *t;
            saveState();
            write(prop, *t);
        }
        return;
    }
    if (!t || same(*t, m_current)) {
        return;
    }
    m_saved = Saved{prop, m_current, *t};
    saveState();
    qCInfo(lcKeyboard).noquote() << u"setting %1 to %2 (it was %3)"_s.arg(prop, shown(prop, *t), shown(prop, m_current));
    write(prop, *t);
}

void AutoShow::write(const QString &prop, const QVariant &value)
{
    ++m_generation; // a read sent before this write must not undo it in the cache
    m_current = typed(prop, value);
    QDBusMessage call = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"Set"_s);
    call << keyboardInterface << prop << QVariant::fromValue(QDBusVariant(typed(prop, value)));
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [prop](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        if (c->isError()) {
            qCWarning(lcKeyboard).noquote() << u"KWin refused %1: %2"_s.arg(prop, c->error().message());
        }
    });
    Q_EMIT wrote(prop, typed(prop, value));
}

void AutoShow::editableTextFocused()
{
    if (m_present != false || m_backend == Backend::None || (m_backend == Backend::Mode && (m_declined || same(m_current, never)))) {
        return;
    }
    // Asked afresh: the window that took focus may have changed a moment ago.
    QDBusMessage get = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"Get"_s);
    get << keyboardInterface << u"activeClientSupportsTextInput"_s;
    auto *w = new QDBusPendingCallWatcher(m_bus.asyncCall(get), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<QDBusVariant> reply = *c;
        if (!reply.isValid() || m_present != false) {
            return;
        }
        if (reply.value().variant().toBool()) {
            qCDebug(lcKeyboard) << "editable text focused in an app with Wayland text input; KWin shows the keyboard itself";
            return;
        }
        qCInfo(lcKeyboard) << "editable text focused in an app without Wayland text input; showing a plain keyboard";
        m_bus.asyncCall(QDBusMessage::createMethodCall(service, keyboardPath, keyboardInterface, u"forceActivate"_s));
        Q_EMIT forceActivated();
    });
}

bool AutoShow::restore()
{
    if (m_handOn && !m_saved) {
        // Shown by hand over the user's own "off": put that back.
        m_handOn = false;
        QDBusMessage set = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"Set"_s);
        set << keyboardInterface << enabledProperty << QVariant::fromValue(QDBusVariant(false));
        m_bus.call(set, QDBus::Block, 2000);
        m_current = false;
        return true;
    }
    if (!m_saved) {
        return true;
    }
    const bool handOn = m_handOn;
    m_handOn = false;
    const Saved saved = *m_saved;
    QDBusMessage get = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"Get"_s);
    get << keyboardInterface << saved.property;
    const QDBusMessage now = m_bus.call(get, QDBus::Block, 2000);
    if (now.type() != QDBusMessage::ReplyMessage || now.arguments().isEmpty()) {
        if (m_bus.interface()->isServiceRegistered(service)) {
            // KWin runs but has no such property (another KWin release).
            qCInfo(lcKeyboard).noquote() << u"KWin has no %1 now; nothing to put back"_s.arg(saved.property);
            m_saved.reset();
            saveState();
            return true;
        }
        qCWarning(lcKeyboard).noquote() << u"cannot reach KWin to put %1 back; kept in %2"_s.arg(saved.property, m_stateFile);
        return false;
    }
    const QVariant current = now.arguments().constFirst().value<QDBusVariant>().variant();
    m_saved.reset();
    if (!same(current, saved.applied) && !handOn) {
        if (saved.property == modeProperty) {
            declined(u"the user set mode to %1"_s.arg(shown(saved.property, current)));
        } else {
            qCInfo(lcKeyboard).noquote() << u"the user set %1 to %2; it stays"_s.arg(saved.property, shown(saved.property, current));
            saveState();
        }
        return true;
    }
    QDBusMessage set = QDBusMessage::createMethodCall(service, keyboardPath, properties, u"Set"_s);
    set << keyboardInterface << saved.property << QVariant::fromValue(QDBusVariant(typed(saved.property, saved.user)));
    const QDBusMessage done = m_bus.call(set, QDBus::Block, 2000);
    if (done.type() != QDBusMessage::ReplyMessage) {
        qCWarning(lcKeyboard).noquote() << u"KWin refused to put %1 back: %2"_s.arg(saved.property, done.errorMessage());
        m_saved = saved;
        return false;
    }
    qCInfo(lcKeyboard).noquote() << u"put %1 back to %2"_s.arg(saved.property, shown(saved.property, saved.user));
    m_current = typed(saved.property, saved.user);
    saveState();
    return true;
}

bool AutoShow::restoreOffline(const QDBusConnection &bus, const QString &stateFile)
{
    const QString path = stateFile.isEmpty() ? defaultStateFile() : stateFile;
    StoredState state = readState(path);
    if (!state.saved) {
        return true; // nothing to put back; a remembered choice stays
    }
    if (bus.isConnected() && bus.interface()->isServiceRegistered(service)) {
        AutoShow a(bus, path);
        return a.restore();
    }
    // No KWin: kwinrc itself, as KWin would write it.
    KConfig kwinrc(u"kwinrc"_s, KConfig::SimpleConfig);
    KConfigGroup wayland = kwinrc.group(u"Wayland"_s);
    const StoredValue saved = *state.saved;
    const bool mode = saved.property == modeProperty;
    const char *key = mode ? "VirtualKeyboardMode" : "VirtualKeyboardEnabled";
    const QVariant current = mode ? QVariant(wayland.readEntry(key, 1)) : QVariant(wayland.readEntry(key, true));
    if (same(current, saved.applied)) {
        if (mode) {
            wayland.writeEntry(key, saved.user.toInt());
        } else {
            wayland.writeEntry(key, saved.user.toBool());
        }
#if KCONFIG_VERSION >= QT_VERSION_CHECK(6, 33, 0)
        const bool synced = kwinrc.syncNow();
#else
        const bool synced = kwinrc.sync();
#endif
        if (!synced) {
            qCWarning(lcKeyboard) << "cannot write kwinrc";
            return false;
        }
        qCInfo(lcKeyboard).noquote() << u"put %1 back to %2 in kwinrc"_s.arg(QLatin1StringView(key), shown(saved.property, saved.user));
    } else {
        qCInfo(lcKeyboard).noquote() << u"%1 was changed since; it stays"_s.arg(QLatin1StringView(key));
        if (mode) {
            state.declined = true; // the user moved it away from 2
        }
    }
    state.saved.reset();
    return writeState(path, state);
}

void AutoShow::loadState()
{
    const StoredState state = readState(m_stateFile);
    m_declined = state.declined;
    if (m_declined) {
        qCInfo(lcKeyboard) << "the user declined auto-show earlier (KWin 6.7+); the mode stays as they set it";
    }
    if (const std::optional<StoredValue> &s = state.saved) {
        m_saved = Saved{s->property, s->user, s->applied};
        qCInfo(lcKeyboard).noquote() << u"a previous run set %1 to %2; the user's value was %3"_s.arg(s->property, shown(s->property, s->applied), shown(s->property, s->user));
    }
}

void AutoShow::saveState()
{
    StoredState state;
    state.declined = m_declined;
    if (m_saved) {
        state.saved = StoredValue{m_saved->property, m_saved->user, m_saved->applied};
    }
    writeState(m_stateFile, state);
}
