// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Shows the on-screen keyboard by itself while no real keyboard is connected,
// through KWin's /VirtualKeyboard (org.kde.kwin.VirtualKeyboard), the
// interface Plasma's On-Screen Keyboard applet and the Timepiece's keyboard
// pie turn.
//
// KWin 6.7 and later have `mode` (0 never, 1 touch and pen, 2 any input):
// with no keyboard it is set to 2; when one comes back, the value it had is
// put back.
// KWin 6.6 has only `enabled`, and shows on every text field only when it was
// started with KWIN_IM_SHOW_ALWAYS=1 (the Tick-Tock session does that): with
// no keyboard `enabled` is turned on; with one, off, since that KWin would
// otherwise show it on every field. Without the variable, `enabled` is only
// turned on with no keyboard and put back with one.
//
// The value the user had is put back when the watcher ends (the session
// ends). A change the user made in the meantime (the Timepiece's pie, the
// applet) is theirs: it is never overwritten, and then nothing is put back.
// What to put back is kept in a small state file, so a session that crashed
// is put right by the next run (or by `keyboard-watcher --restore`).
//
// On KWin 6.7+, a mode the user picks away from the 2 the watcher set
// ("Never by itself", "With touch") is remembered in the state file: the
// watcher then leaves `mode` alone, at later logins and at each plug or
// unplug, until the user picks 2 themselves. "Show keyboard" items set 2 for a
// moment and put the old value back, so a 2 counts as the user's only once it
// has settled: the keyboard hidden and the value unchanged for settleTime(),
// or as read when the watcher starts. Not on 6.6: there the way back would be
// turning `enabled` on, which is also what showing the keyboard by hand does
// (the lock screen's button leaves it on), so the two cannot be told apart.
//
// KWin 6.6 with KWIN_IM_SHOW_ALWAYS=1 and a real keyboard: when something else
// turns `enabled` on to show the keyboard by hand, the watcher turns it off
// again once the keyboard has shown and hidden, as a keyboard shown by hand
// should. While KWin has no on-screen keyboard set up (`available` false), the
// watcher changes nothing on 6.6.

#pragma once

#include <QDBusConnection>
#include <QObject>
#include <QVariant>

#include <functional>
#include <optional>

class QTimer;

class AutoShow : public QObject
{
    Q_OBJECT

public:
    enum class Backend { None, Mode, Enabled };
    Q_ENUM(Backend)

    /// `stateFile`: where what to put back is kept (empty: the default,
    /// $XDG_STATE_HOME/tick-tock/keyboard-autoshow.json).
    explicit AutoShow(const QDBusConnection &bus = QDBusConnection::sessionBus(), const QString &stateFile = QString(), QObject *parent = nullptr);

    Backend backend() const
    {
        return m_backend;
    }
    /// The last keyboard verdict, if any.
    std::optional<bool> keyboardPresent() const
    {
        return m_present;
    }
    QString stateFile() const
    {
        return m_stateFile;
    }

    /// Whether KWin was started with KWIN_IM_SHOW_ALWAYS=1 (KWin 6.6 only).
    /// The default asks the user's plasma-kwin_wayland.service, then this
    /// process's environment, then KWin's where readable; tests replace it.
    void setShowAlwaysProbe(std::function<bool(const QDBusConnection &)> probe)
    {
        m_showAlwaysProbe = std::move(probe);
    }

    /// KWin 6.7+: the user has moved `mode` away from what the watcher set,
    /// and auto-show stays off until they pick 2 themselves.
    bool userDeclined() const
    {
        return m_declined;
    }
    /// How long a value must stay unchanged, with the keyboard hidden, before
    /// a 2 counts as the user's choice (default 12 s: "Show keyboard" items
    /// put the old value back within 10 s).
    void setSettleTime(int ms);

    /// Puts back the user's value now (blocking, for the end of the session).
    /// True when nothing is left to put back.
    bool restore();

    /// Puts back a crashed session's value with no watcher running: through
    /// KWin when it runs, else in kwinrc. Returns false on error.
    static bool restoreOffline(const QDBusConnection &bus = QDBusConnection::sessionBus(), const QString &stateFile = QString());

    static QString defaultStateFile();

public Q_SLOTS:
    void setKeyboardPresent(bool present);
    /// The accessibility fallback: focus went to an editable text object. Shows
    /// a plain keyboard when the active window's app takes no Wayland text
    /// input (an XWayland app) and no real keyboard is connected.
    void editableTextFocused();

Q_SIGNALS:
    void backendChanged();
    /// A value was written to KWin (tests).
    void wrote(const QString &property, const QVariant &value);
    void forceActivated();

private Q_SLOTS:
    void read();
    void onServiceOwnerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);

private:
    struct Saved {
        QString property;
        QVariant user;
        QVariant applied;
    };
    void apply();
    void declined(const QString &why);
    void settled();
    void followHandShown(bool wasVisible);
    void write(const QString &property, const QVariant &value);
    QString property() const;
    std::optional<QVariant> target() const;
    void loadState();
    void saveState();

    QDBusConnection m_bus;
    QString m_stateFile;
    Backend m_backend = Backend::None;
    bool m_showAlways = false;
    QVariant m_current;
    bool m_textInput = false;
    std::optional<bool> m_present;
    std::optional<Saved> m_saved;
    bool m_kwinRead = false;
    bool m_available = true;
    bool m_visible = false;
    bool m_declined = false;
    bool m_handOn = false; ///< 6.6: `enabled` turned on by hand while a keyboard is connected.
    bool m_handSawVisible = false;
    bool m_keptOff = false; ///< 6.6: the watcher keeps `enabled` off (a keyboard, the variable).
    QTimer *m_settle = nullptr;
    int m_generation = 0;
    std::function<bool(const QDBusConnection &)> m_showAlwaysProbe;
};
