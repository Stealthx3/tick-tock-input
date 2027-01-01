// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The renderer side of the input layer: an item that takes every Qt input
// event over the pie's surface, turns it into a RawEvent for the matrix row of
// the device it came from, and applies the resulting intents to a pie
// controller (org.ticktock.pieengine's PieController, used through its
// QObject interface so this module needs no link to the engine), or to
// tick-tock-controls' ControlHost, which takes the same calls and passes them
// to the pie or to the control open in its place. Turn, twist, jump, aim,
// pull, step2, stepStop, primaryAction and secondaryAction reach only a
// controller that has them (a controller without step2 gets a step; without
// the last three, nothing).
// A controller whose `ownsPointer` is true while a press is down (the A to Z
// reel's letters) keeps that press's pointer to itself: until its release it
// gets only that pointer's moves and the release, and what leaves the pie
// from the keyboard (Esc, Meta). Everything else is held and does nothing.
// Qt has no gamepad input: a gamepad source (release 2, or a test) reports
// buttons, sticks and triggers through gamepadButton, gamepadStick and
// gamepadTrigger, as the controller row of the matrix names them.
// While a pie is open it accepts everything, so no other application
// receives the input (rule 1.11).

#pragma once

#include <KConfigWatcher>

#include <QBasicTimer>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHash>
#include <QPointer>
#include <QQuickItem>
#include <QVariantMap>
#include <qqmlregistration.h>

#include <input.h>

#include <memory>
#include <optional>
#include <set>
#include <string>

class PieInputArea : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    /// The PieController to drive.
    Q_PROPERTY(QObject *controller READ controller WRITE setController NOTIFY controllerChanged)
    /// The matrix document; empty: the installed desktop rows.
    Q_PROPERTY(QString matrixPath READ matrixPath WRITE setMatrixPath NOTIFY matrixChanged)
    /// More matrix documents whose rows are added, such as
    /// controller-release2-draft.json (a draft no release 1 host loads).
    Q_PROPERTY(QStringList extraMatrixPaths READ extraMatrixPaths WRITE setExtraMatrixPaths NOTIFY matrixChanged)
    /// The input over this area is over the bare Timepiece: with no pie open,
    /// the matrix's `when: timepiece` bindings apply (format 5), and its zoom
    /// comes as timepieceZoomRequested. The Timepiece's host sets it.
    Q_PROPERTY(bool onTimepiece READ onTimepiece WRITE setOnTimepiece NOTIFY onTimepieceChanged)
    /// The area lies over a scrollable list (format 7, `when: list`): with no
    /// pie open, the wheel, keys and controller scroll it through
    /// listScrollRequested(). Such an area takes no presses, touches or
    /// hover, so the list's rows and its own drag handling get them.
    Q_PROPERTY(bool overList READ overList WRITE setOverList NOTIFY overListChanged)
    /// That list's older entries lie toward the top of the screen (recall on
    /// the bottom edge): listScrollRequested's sign flips, except for "ends".
    Q_PROPERTY(bool listOlderUp READ listOlderUp WRITE setListOlderUp NOTIFY listOlderUpChanged)
    Q_PROPERTY(QString activeInput READ activeInput NOTIFY activeInputChanged)
    /// The activate input is down on an open pie (InputRouter::activateHeld),
    /// for pressed-state drawing such as a hub's highlight. A controller with
    /// activationHeld(bool) is called on each change.
    Q_PROPERTY(bool activateHeld READ activateHeld NOTIFY activateHeldChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY matrixChanged)

public:
    explicit PieInputArea(QQuickItem *parent = nullptr);
    ~PieInputArea() override;

    QObject *controller() const;
    void setController(QObject *controller);
    QString matrixPath() const;
    void setMatrixPath(const QString &path);
    QStringList extraMatrixPaths() const;
    void setExtraMatrixPaths(const QStringList &paths);
    bool onTimepiece() const;
    bool overList() const;
    void setOverList(bool on);
    bool listOlderUp() const;
    void setListOlderUp(bool up);
    void setOnTimepiece(bool on);
    QString activeInput() const;
    QString lastError() const;
    bool activateHeld() const;

    /// A key opened the pie, at the focused item (the Menu key, rule 2.18), on
    /// a surface this area has not seen the pointer on yet: where it is first
    /// found is where it rests, not motion, so it aims nothing. Without this
    /// the pie pointed at the slice nearest a mouse nobody touched, and the
    /// arrow keys went on from there. Call it as the pie opens.
    Q_INVOKABLE void openedByKey();

    /// The host reports a modifier tapped alone, which KWin delivers through
    /// its modifier-only shortcuts (Meta), with the pointer position.
    Q_INVOKABLE void modifierTapped(const QString &key, qreal x, qreal y);
    /// Learn the pointer position again: call when the pie surface is shown.
    Q_INVOKABLE void resetPointer();

    /// A gamepad button ("A", "B", "DpadUp", "DpadLeft", ...) went down or up.
    Q_INVOKABLE void gamepadButton(const QString &button, bool pressed);
    /// A stick ("left" or "right") moved: x from -1 (left) to 1 (right), y
    /// from -1 (up) to 1 (down). Inside the dead zone it reads as centered.
    Q_INVOKABLE void gamepadStick(const QString &stick, qreal x, qreal y);
    /// An analog trigger ("left" or "right") at `amount`, 0 (let go) to 1.
    Q_INVOKABLE void gamepadTrigger(const QString &trigger, qreal amount);
    /// A touchpad gesture the compositor recognised, such as "pinch-out-4".
    Q_INVOKABLE void gesture(const QString &name);
    /// A two-finger touch pinch the host saw, as the change in scale (0.1:
    /// 10% larger). For an area over a list, which takes no touches: a
    /// PinchHandler on the list calls it.
    Q_INVOKABLE void touchPinch(qreal change);
    /// The matrix row's press and hold timing (format 4): {ms, tolerance,
    /// isGuess, note}, or an empty map when the row has none. Hosts read it
    /// instead of hard-coding a hold time.
    Q_INVOKABLE QVariantMap holdTiming(const QString &input);
    /// The row's pie mode as PieController.Mode (0 node chain, 1 child ring),
    /// or -1 when the matrix has no row for `input`. For a pie opened outside
    /// the input surface, which still unfolds as its input's row says (rule 1.9).
    Q_INVOKABLE int modeFor(const QString &input);

Q_SIGNALS:
    void controllerChanged();
    void matrixChanged();
    void activeInputChanged();
    void activateHeldChanged();
    void onTimepieceChanged();
    void overListChanged();
    void listOlderUpChanged();
    /// A summon intent: the host decides which menu (`kind` is "home" or
    /// "context") and calls the controller's summon. `mode` is PieController.Mode.
    void summonRequested(const QString &kind, qreal x, qreal y, bool held, int mode);
    /// The first pointer position the surface learned after it was shown
    /// (the check-first question: where the pointer is when Meta is pressed).
    void pointerSeen(qreal x, qreal y);
    /// The overlay intent (rule 5.7): open or close the widget overlay on the
    /// screen in use. In a session the KWin script (src/host/overlaygesture)
    /// does this itself; the signal serves a host that reports gestures here.
    void overlayRequested();
    /// Alt tapped alone with no pie open (format 6, rule 2.36): open the
    /// focused app's menu bar as a pie at (x, y). In a Tick-Tock session the
    /// KWin script tick-tock-menubar-alt delivers this tap instead.
    void menuBarRequested(qreal x, qreal y);
    /// Over a list, no pie open (format 7): scroll it by `amount` in `unit`
    /// ("rows", "pixels", "pages", "ends"); positive goes toward older
    /// entries. For "ends", -1 is the newest and +1 the oldest.
    void listScrollRequested(qreal amount, const QString &unit);
    /// Zoom on the bare Timepiece, no pie open (format 5): grow (+) or shrink
    /// (-) the clock by `delta` notches (rule 1.15).
    void timepieceZoomRequested(int delta);
    /// Zoom on a list, no pie open: grow (+) or shrink (-) it by `delta` notches.
    void listZoomRequested(int delta);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void hoverEnterEvent(QHoverEvent *event) override;
    void hoverMoveEvent(QHoverEvent *event) override;
    void touchEvent(QTouchEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool event(QEvent *event) override;
    void timerEvent(QTimerEvent *event) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void mouseUngrabEvent() override;
    void touchUngrabEvent() override;

private Q_SLOTS:
    /// The controller's `open` changed: a pie that closed ends the strokes on it.
    void controllerOpenChanged();

private:
    void loadMatrix();
    bool pieOpen() const;
    bool controlActive() const;
    bool pullAimed() const;
    /// The controller keeps the pointer of the press it has now (its
    /// `ownsPointer`), from the press until its release.
    bool strokeOwned() const;
    /// While strokeOwned(): whether `raw` does nothing. A button or key that
    /// went down meanwhile does nothing as it is let go either, later too.
    bool withhold(const ticktock::input::RawEvent &raw);
    /// A touch event while one finger's stroke is owned: only that finger's
    /// moves and lift count.
    void ownedTouch(QTouchEvent *event);
    /// The shared timings and distances: the loaded matrix's, or the
    /// installed one's while none is.
    const ticktock::input::GestureValues &values() const;
    /// The touch screen's press and hold.
    ticktock::input::HoldTiming touchHold() const;
    /// How long the touch that `end` lifts was down, by the events' times.
    qint64 touchHeldFor(const QTouchEvent *end) const;
    /// The finger's press ends with no gesture and chooses nothing: a second
    /// finger landed, or the compositor cancelled the touch.
    void dropTouchPress();
    bool controllerHas(const char *signature) const;
    /// Sets the controller's `input` to the active input, for its hints; or
    /// its pie's, when the controller has a `pie` and no `input` of its own.
    void tellInput() const;
    /// Publishes the router's activateHeld when it changed.
    void updateActivateHeld();
    void dropActivate();
    /// The engine's press will get no release (a touch hold lifted, a second
    /// finger): PieController.pointerCancelled() clears it without choosing.
    void cancelPointer();
    /// The releases of the strokes in progress will not come here, or no
    /// longer belong to the pie they began on: forget them (the hold timer,
    /// two fingers, pinch leftovers, the router's held presses). `inputs`
    /// empty: every input's.
    void cancelStrokes(const QStringList &inputs = {});
    /// Whether the event is held: it gave intents, or matched a binding that
    /// gave none (InputRouter::matched). Unheld input with no pie open goes
    /// on to what lies below.
    bool route(const ticktock::input::RawEvent &raw);
    void apply(const ticktock::input::Intent &intent);
    QString deviceOf(const QPointerEvent *event) const;
    QString buttonOf(const QString &device, Qt::MouseButton button) const;
    /// The key as the matrix's keyboard row names it ("Ctrl++", "Enter").
    static QString keyControl(const QKeyEvent *event);
    void notePointer(QPointF p);
    /// A pen's tablet event over this area (IN-19): Qt Quick gives tablet
    /// events only to pointer handlers, so the area takes them from its
    /// window. Returns whether the event is held.
    bool penEvent(QTabletEvent *event);
    /// The input a hover came from. Qt Quick makes hover from its own idea of
    /// the mouse, so after the touchpad a hover still counts as the touchpad.
    QString hoverDevice(const QHoverEvent *event) const;
    /// Adds a pinch's change in scale, in log scale (ln of the ratio), to
    /// `acc` and routes each whole notch as `device`'s pinch at `at` (IN-9:
    /// growing to x2 and shrinking to x0.5 are as many notches).
    void pinchNotches(const char *device, qreal logScale, QPointF at, qreal &acc);
    /// One update of a two-finger gesture (touchpad or touch screen): a
    /// change in scale and a turn in degrees. Over an open control the
    /// gesture locks to the first of a twist or a zoom to pass its threshold,
    /// so a pinch does not also turn the control (IN-7).
    void twoFinger(const char *device, qreal logScale, qreal degrees, QPointF at, qreal &acc);
    void resetTwoFinger();
    void noteFinger(const QTouchEvent *e);
    bool hoverOfFinger(const QHoverEvent *e) const;
    bool m_fingerOnWindow = false; ///< A finger is down anywhere on this window.
    std::optional<QPointF> m_fingerAt; ///< Where the last one was, in the scene.
    bool m_restsNext = false; ///< openedByKey(): the next pointer report only says where it rests.
    /// Whether a pointer report at `p` is motion: false when the pointer is
    /// where it last was (Qt Quick re-sends hover events at a still pointer
    /// whenever the scene changes under it, also when a key opens a pie).
    bool movedTo(QPointF p);
    void pointerIsAt(QPointF p);
    /// Whether a pointer grab taken away now is taken by the window's
    /// deactivation while the pie is open: the stroke then goes on.
    bool grabLostToDeactivation() const;
    /// Gives this area back the grabs its window's deactivation took, at the
    /// next pointer event of the strokes it holds.
    void regrab(QPointerEvent *event);

    QPointer<QObject> m_controller;
    bool m_enginePressed = false; ///< The controller got a pointerPressed whose release has not come: cancelPointer() ends it.
    std::string m_strokeDevice; ///< What made that press: its matrix row and button.
    std::string m_strokeControl;
    int m_strokeTouch = -1; ///< The finger that began the touch, by its point id.
    std::set<std::string> m_withheld; ///< "<input>:<control>" that went down under an owned stroke and is not up yet.
    QPointer<QQuickWindow> m_window; ///< The window whose tablet events, and mouse while this area is hidden, are watched.
    bool m_penDown = false; ///< A pen press here is not let go yet: its moves and release are this area's.
    bool m_regrabMouse = false; ///< The window's deactivation took the mouse grab mid-press: take it back at the next mouse event.
    bool m_regrabTouch = false; ///< The same for the touch screen's fingers that are down.
    QMetaObject::Connection m_openWatch; ///< To the controller's `open` notify signal.
    bool m_controllerOpen = false; ///< `open` as last seen.
    QString m_matrixPath;
    QStringList m_extraMatrixPaths;
    void applySettings();
    /// ticktockrc in the user's config folder.
    static QString settingsPath();
    /// Reads ticktockrc again if the file changed since it was last read: the
    /// change notification alone can be lost.
    void rereadSettingsIfChanged();
    KConfigWatcher::Ptr m_watcher;
    QDateTime m_settingsTime; ///< ticktockrc's modification time when last read.
    bool m_onTimepiece = false;
    bool m_activateHeld = false;
    bool m_overList = false;
    bool m_listOlderUp = false;
    QString m_lastError;
    std::unique_ptr<ticktock::input::InputRouter> m_router;
    bool m_pointerSeen = false;
    bool m_metaAlone = false; ///< Meta went down with a pie open and nothing else since: its release is a tap.
    std::optional<QPointF> m_lastPointer; ///< Where the last pointer report or summon was.
    bool m_pointerLeft = false; ///< It has been somewhere else since, while this area was hidden.
    QBasicTimer m_holdTimer; ///< Press and hold on a touch screen.
    bool m_holdTimerLate = false; ///< The timer came; what was already waiting is handled before the hold counts.
    bool m_holdArmed = false; ///< The touch down has not moved on, nor been dropped: it may still be a hold.
    bool m_holdSummoned = false; ///< Its hold already summoned (no pie was open): the lift is only the release.
    quint64 m_touchBeginTime = 0; ///< TouchBegin's timestamp: a hold is judged by the events' own times (SH-C3).
    QElapsedTimer m_touchClock; ///< For sources whose events carry no timestamp.
    QPointF m_touchStart;
    qreal m_hostPinch = 0; ///< As m_pinch, for touchPinch().
    QElapsedTimer m_hostPinchClock; ///< Since the last touchPinch(): a pause ends that pinch.
    enum class TwoFinger { Undecided, Zoom, Twist, Both };
    TwoFinger m_twoFinger = TwoFinger::Undecided; ///< What the two-finger gesture under way does.
    qreal m_pendingTurn = 0; ///< Degrees, while the gesture is undecided.
    qreal m_pendingScale = 0; ///< Log scale, while the gesture is undecided.
    qreal m_pinch = 0; ///< A touchpad pinch's log scale not yet turned into a zoom notch.
    // Two fingers on a touch screen: a twist and a pinch.
    bool m_multiTouch = false; ///< Two fingers came down: the single-finger stroke is over.
    int m_touchesDown = 0; ///< Fingers down, as the last touch event here said.
    bool m_touchLifted = false; ///< The last touch event here lifted a finger (Qt Quick then ungrabs it).
    qreal m_touchAngle = 0;
    qreal m_touchDistance = 0;
    qreal m_touchPinch = 0;
    QHash<QString, QPointF> m_sticks; ///< The last position reported per stick.
    QHash<QString, qreal> m_triggers; ///< The last amount reported per trigger.
};
