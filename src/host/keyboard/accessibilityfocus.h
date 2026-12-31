// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The accessibility fallback for apps KWin cannot see typing into (XWayland
// and X11-only apps take no Wayland text input): listens on the AT-SPI bus for
// focus moving to an editable text object. Only while listening (no real
// keyboard), and cheaply: one event type, one state query per focus change,
// no walks through the accessibility tree.
//
// Only apps that already send accessibility events are heard; this does not
// turn accessibility on for every app (org.a11y.Status IsEnabled).

#pragma once

#include <QDBusConnection>
#include <QDBusMessage>
#include <QObject>

#include <optional>

class AccessibilityFocus : public QObject
{
    Q_OBJECT

public:
    /// `a11yBus`: the AT-SPI bus to use (tests); empty asks the session bus
    /// for its address (org.a11y.Bus) when listening starts.
    explicit AccessibilityFocus(const std::optional<QDBusConnection> &a11yBus = std::nullopt, QObject *parent = nullptr);
    ~AccessibilityFocus() override;

    bool listening() const
    {
        return m_listening;
    }

public Q_SLOTS:
    void setListening(bool on);

Q_SIGNALS:
    /// Focus went to an editable, writable text object.
    void editableTextFocused();

private Q_SLOTS:
    void onStateChanged(const QDBusMessage &message);

private:
    bool connectBus();
    void subscribe(bool on);

    std::optional<QDBusConnection> m_bus;
    bool m_ownBus = false;
    bool m_listening = false;
    bool m_subscribed = false;
};
