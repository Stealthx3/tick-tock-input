// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "accessibilityfocus.h"
#include "logging.h"

#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>

using namespace Qt::StringLiterals;

namespace
{
const QString registryService = u"org.a11y.atspi.Registry"_s;
const QString registryPath = u"/org/a11y/atspi/registry"_s;
const QString registryInterface = u"org.a11y.atspi.Registry"_s;
const QString objectEvents = u"org.a11y.atspi.Event.Object"_s;
const QString focusedEvent = u"object:state-changed:focused"_s;
const QString connectionName = u"tick-tock-keyboard-a11y"_s;
// AtspiStateType (at-spi2-core's atspi-constants.h).
constexpr int stateEditable = 7;
constexpr int stateReadOnly = 43;

bool hasState(const QList<uint> &words, int state)
{
    const int word = state / 32;
    return word < words.size() && (words.at(word) >> (state % 32)) & 1u;
}
}

AccessibilityFocus::AccessibilityFocus(const std::optional<QDBusConnection> &a11yBus, QObject *parent)
    : QObject(parent)
    , m_bus(a11yBus)
{
    qDBusRegisterMetaType<QList<uint>>(); // GetState's "au"
}

AccessibilityFocus::~AccessibilityFocus()
{
    setListening(false);
    if (m_ownBus) {
        QDBusConnection::disconnectFromBus(connectionName);
    }
}

bool AccessibilityFocus::connectBus()
{
    if (m_bus) {
        return m_bus->isConnected();
    }
    // The AT-SPI bus's address, from its launcher on the session bus.
    const QDBusMessage call = QDBusMessage::createMethodCall(u"org.a11y.Bus"_s, u"/org/a11y/bus"_s, u"org.a11y.Bus"_s, u"GetAddress"_s);
    const QDBusReply<QString> address = QDBusConnection::sessionBus().call(call, QDBus::Block, 3000);
    if (!address.isValid() || address.value().isEmpty()) {
        qCWarning(lcKeyboard) << "no accessibility bus; the fallback for XWayland apps is off:" << address.error().message();
        return false;
    }
    m_bus = QDBusConnection::connectToBus(address.value(), connectionName);
    m_ownBus = true;
    if (!m_bus->isConnected()) {
        qCWarning(lcKeyboard) << "cannot connect to the accessibility bus:" << m_bus->lastError().message();
        return false;
    }
    return true;
}

void AccessibilityFocus::setListening(bool on)
{
    if (on == m_listening) {
        return;
    }
    if (on && !connectBus()) {
        return;
    }
    m_listening = on;
    subscribe(on);
    qCInfo(lcKeyboard) << (on ? "listening for focus on editable text (accessibility)" : "stopped listening for focus on editable text");
}

void AccessibilityFocus::subscribe(bool on)
{
    if (!m_bus || on == m_subscribed) {
        return;
    }
    m_subscribed = on;
    if (on) {
        // Toolkits send an event only while someone has registered for it.
        QDBusMessage reg = QDBusMessage::createMethodCall(registryService, registryPath, registryInterface, u"RegisterEvent"_s);
        reg << focusedEvent << QStringList() << QString();
        auto *w = new QDBusPendingCallWatcher(m_bus->asyncCall(reg), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *c) {
            c->deleteLater();
            if (c->isError()) {
                // An older registry takes the event name alone.
                QDBusMessage old = QDBusMessage::createMethodCall(registryService, registryPath, registryInterface, u"RegisterEvent"_s);
                old << focusedEvent;
                m_bus->asyncCall(old);
            }
        });
        m_bus->connect(QString(), QString(), objectEvents, u"StateChanged"_s, this, SLOT(onStateChanged(QDBusMessage)));
    } else {
        m_bus->disconnect(QString(), QString(), objectEvents, u"StateChanged"_s, this, SLOT(onStateChanged(QDBusMessage)));
        QDBusMessage dereg = QDBusMessage::createMethodCall(registryService, registryPath, registryInterface, u"DeregisterEvent"_s);
        dereg << focusedEvent << QString();
        m_bus->asyncCall(dereg);
    }
}

void AccessibilityFocus::onStateChanged(const QDBusMessage &message)
{
    // StateChanged(s kind, i detail1, i detail2, v value, ...): "focused", 1 = gained.
    const QList<QVariant> args = message.arguments();
    if (!m_listening || args.size() < 2 || args.at(0).toString() != u"focused"_s || args.at(1).toInt() != 1) {
        return;
    }
    QDBusMessage get = QDBusMessage::createMethodCall(message.service(), message.path(), u"org.a11y.atspi.Accessible"_s, u"GetState"_s);
    auto *w = new QDBusPendingCallWatcher(m_bus->asyncCall(get, 1000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, from = message.service(), path = message.path()](QDBusPendingCallWatcher *c) {
        c->deleteLater();
        const QDBusPendingReply<QList<uint>> reply = *c;
        if (!m_listening || !reply.isValid()) {
            return;
        }
        const QList<uint> states = reply.value();
        const bool editable = hasState(states, stateEditable) && !hasState(states, stateReadOnly);
        qCDebug(lcKeyboard) << "focus moved to" << from << path << (editable ? "(editable text)" : "(not editable text)");
        if (editable) {
            Q_EMIT editableTextFocused();
        }
    });
}
