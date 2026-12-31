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

using namespace Qt::StringLiterals;

namespace
{
const QString service = u"org.kde.KWin"_s;
const QString keyboardPath = u"/VirtualKeyboard"_s;
const QString keyboardInterface = u"org.kde.kwin.VirtualKeyboard"_s;
const QString properties = u"org.freedesktop.DBus.Properties"_s;
const QString modeProperty = u"mode"_s;
const QString enabledProperty = u"enabled"_s;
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

struct StoredState {
    QString property;
    QVariant user;
    QVariant applied;
};

std::optional<StoredState> readState(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    const QString property = o.value(u"property"_s).toString();
    if ((property != modeProperty && property != enabledProperty) || !o.contains(u"user"_s) || !o.contains(u"applied"_s)) {
        qCWarning(lcKeyboard) << "ignoring an unreadable state file" << path;
        return std::nullopt;
    }
    return StoredState{property, typed(property, o.value(u"user"_s).toInt()), typed(property, o.value(u"applied"_s).toInt())};
}
}

AutoShow::AutoShow(const QDBusConnection &bus, const QString &stateFile, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_stateFile(stateFile.isEmpty() ? defaultStateFile() : stateFile)
    , m_showAlwaysProbe(kwinShowsAlways)
{
    loadState();
    auto *watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &AutoShow::onServiceOwnerChanged);
    for (const QString &signal : {u"modeChanged"_s, u"enabledChanged"_s, u"availableChanged"_s, u"activeClientSupportsTextInputChanged"_s}) {
        m_bus.connect(service, keyboardPath, keyboardInterface, signal, this, SLOT(read()));
    }
    read();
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
        const bool changed = backend != m_backend;
        m_backend = backend;
        if (changed) {
            Q_EMIT backendChanged();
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
            apply();
        }
    });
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
        return *m_present ? std::nullopt : std::optional<QVariant>(anyInput);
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
    const QString prop = property();
    if (m_saved && m_saved->property != prop) {
        qCInfo(lcKeyboard).noquote() << u"KWin has %1 now, not %2 as when the value was saved; nothing to put back"_s.arg(prop, m_saved->property);
        m_saved.reset();
        saveState();
    }
    if (m_saved && !same(m_current, m_saved->applied)) {
        qCInfo(lcKeyboard).noquote() << u"the user set %1 to %2; it stays, and nothing is put back"_s.arg(prop, shown(prop, m_current));
        m_saved.reset();
        saveState();
    }
    const std::optional<QVariant> t = target();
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
    if (m_present != false || m_backend == Backend::None) {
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
    if (!m_saved) {
        return true;
    }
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
    if (!same(current, saved.applied)) {
        qCInfo(lcKeyboard).noquote() << u"the user set %1 to %2; it stays"_s.arg(saved.property, shown(saved.property, current));
        saveState();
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
    const std::optional<StoredState> state = readState(path);
    if (!state) {
        return true;
    }
    if (bus.isConnected() && bus.interface()->isServiceRegistered(service)) {
        AutoShow a(bus, path);
        return a.restore();
    }
    // No KWin: kwinrc itself, as KWin would write it.
    KConfig kwinrc(u"kwinrc"_s, KConfig::SimpleConfig);
    KConfigGroup wayland = kwinrc.group(u"Wayland"_s);
    const bool mode = state->property == modeProperty;
    const char *key = mode ? "VirtualKeyboardMode" : "VirtualKeyboardEnabled";
    const QVariant current = mode ? QVariant(wayland.readEntry(key, 1)) : QVariant(wayland.readEntry(key, true));
    if (same(current, state->applied)) {
        if (mode) {
            wayland.writeEntry(key, state->user.toInt());
        } else {
            wayland.writeEntry(key, state->user.toBool());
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
        qCInfo(lcKeyboard).noquote() << u"put %1 back to %2 in kwinrc"_s.arg(QLatin1StringView(key), shown(state->property, state->user));
    } else {
        qCInfo(lcKeyboard).noquote() << u"%1 was changed since; it stays"_s.arg(QLatin1StringView(key));
    }
    QFile::remove(path);
    return true;
}

void AutoShow::loadState()
{
    if (const std::optional<StoredState> s = readState(m_stateFile)) {
        m_saved = Saved{s->property, s->user, s->applied};
        qCInfo(lcKeyboard).noquote() << u"a previous run set %1 to %2; the user's value was %3"_s.arg(s->property, shown(s->property, s->applied), shown(s->property, s->user));
    }
}

void AutoShow::saveState()
{
    if (!m_saved) {
        QFile::remove(m_stateFile);
        return;
    }
    QDir().mkpath(QFileInfo(m_stateFile).absolutePath());
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly)) {
        qCWarning(lcKeyboard) << "cannot write" << m_stateFile;
        return;
    }
    const QJsonObject o{{u"property"_s, m_saved->property}, {u"user"_s, m_saved->user.toInt()}, {u"applied"_s, m_saved->applied.toInt()}};
    file.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        qCWarning(lcKeyboard) << "cannot write" << m_stateFile;
    }
}
